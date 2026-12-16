#!/usr/bin/env python3
"""A fake Siemens S7 CPU (S7comm over ISO-on-TCP, "PUT/GET") that writes down every request it gets (Python standard
library only).

    python fake_s7.py --port 38301 --log requests.jsonl [--set DB1:4:2=5,M:10:1=3] [--plan "t:cmd,..."]

Log lines (JSON, in the order the requests came, no times):
    ["conn"]                                         a connection was accepted
    ["hello", answer]                                the ISO connection request (COTP CR)
    ["setup", answer]                                setup communication
    ["R", "DB1", 4, bytes, "byte"|"bit", answer]     an item of a read var (04); a bit item: byte "4.3"
    ["W", "DB1", 4, [bytes], "byte"|"bit", answer]   write var (05)
    ["X", function, answer]                          another function (header error 8104)
    ["plan", "<command>"]
answer: "ok", "codeXX" (the item return code), "errXXXX" (the header error class / code), "none" (no answer),
"broken" (an answer to another request).
--set: area:byte:size=value - size bytes, big-endian, from that byte on (DB1:4:2=5, M:10:1=3, Q:0:1=1, DB1:10:4=1078530011).
Plan (t = seconds on the runtime's clock of --click - --start-log; a step comes between two rounds of
reads: plan_clock.py), the steps of fake_slmp.py and fake_modbus.py:
    excw / normal                  writes get item code 03 (access denied) / are taken again
    refuse+DB1/20 / unrefuse+DB1/20   a read or write item that touches the byte gets code 05 (address out of range)
    down / up                      connections are closed and refused / accepted again
    set+DB1/4/2/value              another station changes `2` bytes from byte 4 on
    slowr+ms                       every read is answered that much later (slowr+0: back to normal)
    silent / answer                nothing is answered (the connection stays) / answered again
    broken / fixed                 every answer carries another PDU reference / the right one
    hdrerr+8104 / hdrerr+0         every read / write gets that header error (class, code) / normal answers again
    cut / whole                    every answer to a read / write goes out cut: its first half only, the rest never
                                   comes, the connection stays (logged "cut") / whole again (connect, setup stay whole)
"""
import json
import os
import socket
import struct
import sys
import threading
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from plan_clock import PlanClock  # noqa: E402 (beside this file; run with -I)

AREAS = {0x81: 'I', 0x82: 'Q', 0x83: 'M', 0x84: 'DB'}
PDU = 480            # the PDU length it agrees to; a read whose answer would be longer gets header error 8500


def parse_args(argv):
    o = {'port': 102, 'log': None, 'start-log': None, 'set': '', 'plan': ''}
    i = 0
    while i < len(argv):
        k = argv[i].lstrip('-')
        if k not in o or i + 1 >= len(argv):
            sys.exit('fake_s7: unknown or incomplete option %s' % argv[i])
        o[k] = argv[i + 1]
        i += 2
    return o


class Device:
    def __init__(self, o):
        self.mem = {}
        for p in filter(None, o['set'].split(',')):
            k, v = p.split('=')
            a, b, n = k.split(':')
            self.put(a, int(b), int(n), int(v))
        self.plan = [(float(p.split(':', 1)[0]), p.split(':', 1)[1]) for p in filter(None, o['plan'].split(','))]
        self.excw = False
        self.refused = set()
        self.slowr = 0.0
        self.silent = False
        self.broken = False
        self.cut = False
        self.hdrerr = 0
        self.down = False
        self.conns = []
        self.lock = threading.Lock()
        self.logf = open(o['log'], 'w', encoding='utf-8') if o['log'] else None
        self.clock = PlanClock(o['start-log'])

    def area(self, a):
        return self.mem.setdefault(a, bytearray(65536))

    def put(self, a, byte, size, value):
        self.area(a)[byte:byte + size] = (value & ((1 << (8 * size)) - 1)).to_bytes(size, 'big')

    def log(self, *x):
        if self.cut and x and x[0] in ('R', 'W', 'M', 'X') and x[-1] not in ('none', 'close'):
            x = x[:-1] + ('cut',)   # its answer goes out cut (send)
        if self.logf:
            with self.lock:
                self.logf.write(json.dumps(list(x)) + '\n')
                self.logf.flush()

    def send(self, c, data):
        """An answer to a request; with the plan step cut only its first half - the header says the whole length, the rest
        never comes, the connection stays."""
        c.sendall(data[:len(data) // 2] if self.cut else data)

    def run_plan(self):
        self.clock.run(self.plan, self.take)

    def take(self, c):
        """One step of the plan (plan_clock.py says when)."""
        cmd, _, arg = c.partition('+')
        with self.lock:
            if cmd == 'excw':
                self.excw = True
            elif cmd == 'normal':
                self.excw = False
            elif cmd in ('refuse', 'unrefuse'):
                a, n = arg.split('/')
                (self.refused.add if cmd == 'refuse' else self.refused.discard)((a, int(n)))
            elif cmd == 'set':
                a, b, n, v = arg.split('/')
                self.put(a, int(b), int(n), int(v))
            elif cmd == 'down':
                self.down = True
                for s in self.conns:
                    try:
                        s.shutdown(socket.SHUT_RDWR)
                        s.close()
                    except OSError:
                        pass
                self.conns = []
            elif cmd == 'up':
                self.down = False
            elif cmd == 'slowr':
                self.slowr = float(arg) / 1000
            elif cmd == 'silent':
                self.silent = True
            elif cmd == 'answer':
                self.silent = False
            elif cmd == 'broken':
                self.broken = True
            elif cmd == 'fixed':
                self.broken = False
            elif cmd == 'hdrerr':
                self.hdrerr = int(arg, 16)
            elif cmd == 'cut':
                self.cut = True
            elif cmd == 'whole':
                self.cut = False
            else:
                raise SystemExit('fake_s7: unknown plan step ' + c)
        self.log('plan', c)

    @staticmethod
    def var(p):
        """An item of a request: 12 0A 10 | transport | count (2) | DB (2) | area | address (3) -> name, byte, bit, count."""
        transport, count, db, area = p[3], p[4] << 8 | p[5], p[6] << 8 | p[7], p[8]
        address = p[9] << 16 | p[10] << 8 | p[11]
        name = AREAS.get(area, hex(area)) + (str(db) if area == 0x84 else '')
        return name, address // 8, (address % 8) if transport == 0x01 else -1, 1 if transport == 0x01 else count

    def touches_refused(self, name, byte, n):
        return any((name, x) in self.refused for x in range(byte, byte + n))

    def answer(self, s7, ref, act):
        """The S7 bytes of the answer to a job, and the log lines (act False: only what it is, answered with nothing)."""
        param = s7[6] << 8 | s7[7]
        fn = s7[10]
        evs = []
        if fn == 0x04:
            n = s7[11]
            items = [self.var(s7[12 + 12 * i:24 + 12 * i]) for i in range(n)]
            if act and self.slowr:
                self.clock.sleep(self.slowr)
            data = b''
            for i, (name, byte, bit, count) in enumerate(items):
                where, kind = ('%d.%d' % (byte, bit), 'bit') if bit >= 0 else (byte, 'byte')
                if not act or self.hdrerr:
                    evs.append(['R', name, where, count, kind, 'none' if not act else 'err%04X' % self.hdrerr])
                    continue
                if self.touches_refused(name, byte, count):
                    evs.append(['R', name, where, count, kind, 'code05'])
                    data += b'\x05\x00\x00\x00'
                    continue
                with self.lock:
                    raw = bytes(self.area(name)[byte:byte + count])
                if bit >= 0:
                    data += bytes([0xFF, 0x03, 0x00, 0x01, (raw[0] >> bit) & 1])
                    ln = 1
                else:
                    data += bytes([0xFF, 0x04]) + struct.pack('>H', count * 8) + raw
                    ln = count
                if ln % 2 and i + 1 < n:
                    data += b'\x00'
                evs.append(['R', name, where, count, kind, 'ok'])
            if not act:
                return None, evs
            if self.hdrerr:
                return ack(ref, b'', b'', self.hdrerr), evs
            if len(ack(ref, bytes([0x04, n]), data)) > PDU:   # longer than the PDU length agreed on
                return ack(ref, b'', b'', 0x8500), [e[:-1] + ['err8500'] for e in evs]
            return ack(ref, bytes([0x04, n]), data), evs
        if fn == 0x05:
            name, byte, bit, _ = self.var(s7[12:24])
            d = s7[10 + param:]
            transport, ln = d[1], d[2] << 8 | d[3]
            vals = [d[4]] if transport == 0x03 else list(d[4:4 + ln // 8])
            where, kind = ('%d.%d' % (byte, bit), 'bit') if bit >= 0 else (byte, 'byte')
            if not act:
                return None, [['W', name, where, vals, kind, 'none']]
            if self.hdrerr:
                return ack(ref, b'', b'', self.hdrerr), [['W', name, where, vals, kind, 'err%04X' % self.hdrerr]]
            code = 0xFF
            if self.touches_refused(name, byte, len(vals)):
                code = 0x05
            elif self.excw:
                code = 0x03
            else:
                with self.lock:
                    m = self.area(name)
                    if bit >= 0:
                        m[byte] = (m[byte] | (1 << bit)) if vals[0] else (m[byte] & ~(1 << bit) & 0xFF)
                    else:
                        m[byte:byte + len(vals)] = bytes(vals)
            return ack(ref, b'\x05\x01', bytes([code])), [['W', name, where, vals, kind, 'ok' if code == 0xFF else 'code%02X' % code]]
        if not act:
            return None, [['X', fn, 'none']]
        return ack(ref, b'', b'', 0x8104), [['X', fn, 'err8104']]

    def serve(self, c):
        def rx(n):
            b = b''
            while len(b) < n:
                d = c.recv(n - len(b))
                if not d:
                    raise OSError
                b += d
            return b

        def tpkt(cotp_and_data):
            c.sendall(b'\x03\x00' + struct.pack('>H', 4 + len(cotp_and_data)) + cotp_and_data)
        try:
            while True:
                self.clock.done()
                h = rx(4)
                if h[:2] != b'\x03\x00':
                    break
                body = rx((h[2] << 8 | h[3]) - 4)
                self.clock.got()
                if len(body) >= 2 and body[1] == 0xE0:                 # COTP connection request
                    if self.silent:
                        self.log('hello', 'none')
                        continue
                    self.log('hello', 'ok')
                    tpkt(bytes([0x11, 0xD0, 0x00, 0x01, 0x00, 0x02, 0x00, 0xC0, 0x01, 0x0A, 0xC1, 0x02, 0x01, 0x00,
                                0xC2, 0x02, 0x01, body[-1]]))
                    continue
                if len(body) < 3 + 10 or body[1] != 0xF0 or body[3] != 0x32 or body[4] != 0x01:
                    break
                s7 = body[3:]
                ref = s7[4] << 8 | s7[5]
                silent = self.silent
                if s7[10] == 0xF0:                                       # setup communication
                    self.log('setup', 'none' if silent else 'ok')
                    if not silent:
                        tpkt(b'\x02\xF0\x80' + ack(ref, bytes([0xF0, 0x00, 0x00, 0x01, 0x00, 0x01]) + struct.pack('>H', PDU), b''))
                    continue
                ans, evs = self.answer(s7, ref, not silent)
                if self.broken and ans is not None:
                    ans = ans[:4] + struct.pack('>H', (ref + 1) & 0xFFFF) + ans[6:]
                    evs = [e[:-1] + ['broken'] for e in evs]
                for e in evs:
                    self.log(*e)
                if ans is not None:
                    self.send(c, b'\x03\x00' + struct.pack('>H', 7 + len(ans)) + b'\x02\xF0\x80' + ans)
        except OSError:
            pass
        self.clock.done()
        try:
            c.close()
        except OSError:
            pass


def ack(ref, param, data, error=0):
    """The S7 bytes of an answer (ack data): header with the error class / code, parameters, data."""
    return (bytes([0x32, 0x03, 0x00, 0x00]) + struct.pack('>HHHH', ref, len(param), len(data), error)
            + bytes(param) + bytes(data))


def main():
    o = parse_args(sys.argv[1:])
    dev = Device(o)
    threading.Thread(target=dev.run_plan, daemon=True).start()
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(('127.0.0.1', int(o['port'])))
    s.listen(8)
    print('ready', flush=True)
    while True:
        c, _ = s.accept()
        if dev.down:
            c.close()
            continue
        with dev.lock:
            dev.conns.append(c)
        dev.log('conn')
        dev.clock.connected()
        threading.Thread(target=dev.serve, args=(c,), daemon=True).start()


if __name__ == '__main__':
    main()
