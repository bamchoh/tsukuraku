#!/usr/bin/env python3
"""A fake OMRON PLC (FINS/TCP) that writes down every request it gets (Python standard library only).

    python fake_fins.py --port 38201 --log requests.jsonl [--set D100=5,W0=1] [--plan "t:cmd,..."]

Log lines (JSON, in the order the requests came, no times):
    ["conn"]                                          a connection was accepted
    ["hello", answer]                                 the node address request (FINS/TCP command 0)
    ["R", "D", 100, words, "word", answer]            memory area read (0101) of a word area
    ["R", "W", "0.03", bits, "bit", answer]           ... of a bit area (System > Addresses)
    ["W", "D", 100, [values], "word", answer]         memory area write (0102)
    ["W", "W", "0.03", [values], "bit", answer]
    ["X", mrc, src, answer]                           another command (end code 0401)
    ["plan", "<command>"]
answer: "ok", "endXXXX" (the end code it got), "none" (no answer), "broken" (an answer to another request).
--set: words (D100=5, CIO10=3, W0=1, H5=2, A0=1). A memory area read of more than 999 words gets end code 1104.
Plan (t = seconds on the runtime's clock of --click - --start-log; a step comes between two rounds of
reads: plan_clock.py), the steps of fake_slmp.py and fake_modbus.py:
    excw / normal                writes get end code 2101 (read only area) / are taken again
    refuse+D/200 / unrefuse+D/200   a read or write that touches the word gets end code 1103 / no longer
    down / up                    connections are closed and refused / accepted again
    set+D/100/value              another station changes a word
    slowr+ms                     every read is answered that much later (slowr+0: back to normal)
    silent / answer              nothing is answered (the connection stays) / answered again
    broken / fixed               every answer carries another SID (an answer to another request) / the right one
    endall+0205 / endall+0       every command is answered with that end code (a gateway's routing error: 0101 .. 0501) / not
    cut / whole                  every answer to a command goes out cut: its first half only, the rest never comes, the
                                 connection stays (logged "cut") / whole again (the node address answer stays whole)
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

WORD = {0x82: 'D', 0xB0: 'CIO', 0xB1: 'W', 0xB2: 'H', 0xB3: 'A', 0x89: 'TC'}
BIT = {0x02: 'D', 0x30: 'CIO', 0x31: 'W', 0x32: 'H', 0x33: 'A'}
CLIENT_NODE, SERVER_NODE = 10, 1
MAX_WORDS = 999      # words of one memory area read (CS / CJ); more: end code 1104


def parse_args(argv):
    o = {'port': 9600, 'log': None, 'start-log': None, 'set': '', 'plan': ''}
    i = 0
    while i < len(argv):
        k = argv[i].lstrip('-')
        if k not in o or i + 1 >= len(argv):
            sys.exit('fake_fins: unknown or incomplete option %s' % argv[i])
        o[k] = argv[i + 1]
        i += 2
    return o


def split_dev(s):
    n = s.rstrip('0123456789')
    return n, int(s[len(n):])


def area_name(code):
    return WORD.get(code) or BIT.get(code) or hex(code)


class Device:
    def __init__(self, o):
        self.mem = {}
        for p in filter(None, o['set'].split(',')):
            k, v = p.split('=')
            self.mem[split_dev(k)] = int(v) & 0xFFFF
        self.plan = [(float(p.split(':', 1)[0]), p.split(':', 1)[1]) for p in filter(None, o['plan'].split(','))]
        self.excw = False
        self.refused = set()
        self.slowr = 0.0
        self.silent = False
        self.broken = False
        self.cut = False
        self.endall = 0
        self.down = False
        self.conns = []
        self.lock = threading.Lock()
        self.logf = open(o['log'], 'w', encoding='utf-8') if o['log'] else None
        self.clock = PlanClock(o['start-log'])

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
                a, n, v = arg.split('/')
                self.mem[(a, int(n))] = int(v) & 0xFFFF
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
            elif cmd == 'endall':
                self.endall = int(arg, 16)
            elif cmd == 'cut':
                self.cut = True
            elif cmd == 'whole':
                self.cut = False
            else:
                raise SystemExit('fake_fins: unknown plan step ' + c)
        self.log('plan', c)

    def touches_refused(self, area, num, words):
        return any((area, x) in self.refused for x in range(num, num + words))

    def area_cmd(self, f, act=True):
        """The end code and the data of a memory area read / write (act False: only what it is, answered with nothing)."""
        mrc, src = f[10], f[11]
        code, num, bit, count = f[12], f[13] << 8 | f[14], f[15], f[16] << 8 | f[17]
        is_bit = code in BIT and code not in WORD
        area = area_name(code)
        where = '%d.%02d' % (num, bit) if is_bit else num
        kind = 'bit' if is_bit else 'word'
        if not act:
            vals = count if src == 0x01 else (list(f[18:18 + count]) if is_bit else
                                              [struct.unpack('>H', f[18 + 2 * i:20 + 2 * i])[0] for i in range(count)])
            return 0, b'', ('R' if src == 0x01 else 'W', area, where, vals, kind, 'none')
        if mrc == 0x01 and src == 0x01:
            if self.slowr:
                self.clock.sleep(self.slowr)
            if not is_bit and count > MAX_WORDS:
                return 0x1104, b'', ('R', area, where, count, kind, 'end1104')
            if self.touches_refused(area, num, (bit + count + 15) // 16 if is_bit else count):
                return 0x1103, b'', ('R', area, where, count, kind, 'end1103')
            out = b''
            with self.lock:
                for i in range(count):
                    if is_bit:
                        w = self.mem.get((area, num + (bit + i) // 16), 0)
                        out += bytes([(w >> ((bit + i) % 16)) & 1])
                    else:
                        out += struct.pack('>H', self.mem.get((area, num + i), 0))
            return 0, out, ('R', area, where, count, kind, 'ok')
        vals = list(f[18:18 + count]) if is_bit else [struct.unpack('>H', f[18 + 2 * i:20 + 2 * i])[0] for i in range(count)]
        if self.touches_refused(area, num, (bit + count + 15) // 16 if is_bit else count):
            return 0x1103, b'', ('W', area, where, vals, kind, 'end1103')
        if self.excw:
            return 0x2101, b'', ('W', area, where, vals, kind, 'end2101')
        with self.lock:
            for i, v in enumerate(vals):
                if is_bit:
                    k = (area, num + (bit + i) // 16)
                    m = 1 << ((bit + i) % 16)
                    self.mem[k] = (self.mem.get(k, 0) | m) if v else (self.mem.get(k, 0) & ~m)
                else:
                    self.mem[(area, num + i)] = v
        return 0, b'', ('W', area, where, vals, kind, 'ok')

    def serve(self, c):
        def rx(n):
            b = b''
            while len(b) < n:
                d = c.recv(n - len(b))
                if not d:
                    raise OSError
                b += d
            return b

        def tx(command, error, data):
            c.sendall(b'FINS' + struct.pack('>III', 8 + len(data), command, error) + data)
        try:
            while True:
                self.clock.done()
                h = rx(16)
                if h[:4] != b'FINS':
                    break
                ln, command = struct.unpack('>II', h[4:12])
                body = rx(ln - 8)
                self.clock.got()
                if command == 0:
                    if self.silent:
                        self.log('hello', 'none')
                        continue
                    self.log('hello', 'ok')
                    tx(1, 0, struct.pack('>II', CLIENT_NODE, SERVER_NODE))
                    continue
                if command != 2 or len(body) < 12:
                    break
                f = body
                silent = self.silent
                if f[10] == 0x01 and f[11] in (0x01, 0x02) and len(f) >= 18:
                    end, data, ev = self.area_cmd(f, not silent and not self.endall)
                    if self.endall and not silent:
                        end, data, ev = self.endall, b'', ev[:-1] + ('end%04X' % self.endall,)
                else:
                    end, data, ev = 0x0401, b'', ('X', f[10], f[11], 'end0401')
                if silent:
                    self.log(*ev[:-1], 'none')
                    continue
                sid = f[9]
                if self.broken:
                    sid = (sid + 1) & 0xFF
                    ev = ev[:-1] + ('broken',)
                self.log(*ev)
                r = bytes([0xC0, 0x00, 0x02, f[6], f[7], f[8], f[3], f[4], f[5], sid, f[10], f[11], end >> 8, end & 0xFF])
                self.send(c, b'FINS' + struct.pack('>III', 8 + len(r + data), 2, 0) + r + data)
        except OSError:
            pass
        self.clock.done()
        try:
            c.close()
        except OSError:
            pass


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
