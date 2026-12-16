#!/usr/bin/env python3
"""A fake Modbus TCP device that writes down every request it gets (Python standard library only) - or, with
--framing rtu, a Modbus RTU line of several units reached through TCP (a serial-to-Ethernet gateway).

    python fake_modbus.py --port 38001 --log requests.jsonl [options]

Every request is one JSON line in --log, in the order the device got them (no times: the comparison looks at the order):
    ["conn"]                                   a connection was accepted
    ["R", area, addr, count, unit, answer]      a read (answer: "ok", "exc2", "none", "close", "short")
    ["W", area, addr, [values], unit, answer]   a write (fc 5 / 15: coils, fc 6 / 16: holding)
    ["plan", "<command>"]                      a step of the plan was done
    ["unit-silent", unit]                      a request for a unit the device does not answer

Options
  --set area:addr=value,...    initial values (area: holding, input, coil, discrete)
  --units 1,255                the units that answer (default: all); a request for another one gets no answer
  --framing tcp|rtu            Modbus TCP (default), or RTU frames (unit, PDU, CRC) through the TCP connection: a
                               "modbus_rtu" driver with "host" / "port". The units share the memory.
  --maxq N --over MODE         at most N registers / bits in one request; with more: exc (exception 3), ignore (no
                               answer), close (closes the connection), short (answers N)
  --refuse area:addr,...       a read or write that touches the address gets exception 2 (an address it does not have)
  --plan "t:cmd,t:cmd,..."     t = seconds on the runtime's clock of --click (--start-log runtime.log), a step
                               between two rounds of reads (plan_clock.py). cmd:
       refuse+area/addr  unrefuse+area/addr       as --refuse, from now on / no longer
       busyw / normal                             writes get exception 6 (busy) / are taken again
       down / up                                  connections are closed and refused / accepted again
       set+area/addr/value                        another station (or the PLC program) changes a value
       slow+ms                                    every answer comes that much later (slow+0: back to normal)
       silent+unit / answer+unit                  the unit stops answering (switched off) / answers again
       late+unit/ms / ontime+unit                 the unit's answers come ms later (a slow unit behind a gateway: on
                                                  Modbus TCP an answer after the client's timeout carries the old
                                                  transaction id) / come at once again
       late1+unit/ms                              only the unit's NEXT answer comes ms later (one slow scan of a PLC)
       gw0a+unit / gw0b+unit / gwok+unit          a gateway answers for the unit with exception 0x0A (no path) /
                                                  0x0B (the target did not respond) / passes it on again
       cut / whole                                every answer goes out cut: its first half only, the rest never
                                                  comes, the connection stays (logged "cut") / whole again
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

AREAS = ('holding', 'input', 'coil', 'discrete')
RD = {1: 'coil', 2: 'discrete', 3: 'holding', 4: 'input'}


def parse_args(argv):
    o = {'port': 502, 'log': None, 'start-log': None, 'set': '', 'units': '', 'maxq': 100000, 'over': 'exc', 'refuse': '', 'plan': '', 'framing': 'tcp'}
    i = 0
    while i < len(argv):
        k = argv[i].lstrip('-')
        if k not in o or i + 1 >= len(argv):
            sys.exit('fake_modbus: unknown or incomplete option %s' % argv[i])
        o[k] = argv[i + 1]
        i += 2
    return o


class Device:
    def __init__(self, o):
        self.mem = {a: [0] * 65536 for a in AREAS}
        for p in filter(None, o['set'].split(',')):
            k, v = p.split('=')
            a, n = k.split(':')
            self.mem[a][int(n)] = int(v)
        self.units = set(int(x) for x in o['units'].split(',') if x) or None
        self.maxq = int(o['maxq'])
        self.over = o['over']
        self.refused = set()
        for p in filter(None, o['refuse'].split(',')):
            a, n = p.split(':')
            self.refused.add((a, int(n)))
        self.plan = []
        for p in filter(None, o['plan'].split(',')):
            t, c = p.split(':', 1)
            self.plan.append((float(t), c))
        self.rtu = o['framing'] == 'rtu'
        self.silent = set()
        self.cut = False
        self.gwfail = {}
        self.late = {}
        self.late1 = {}                 # unit -> s: only its next answer is late (late1)
        self.busyw = False
        self.down = False
        self.slow = 0.0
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
            if cmd == 'refuse':
                a, n = arg.split('/')
                self.refused.add((a, int(n)))
            elif cmd == 'unrefuse':
                a, n = arg.split('/')
                self.refused.discard((a, int(n)))
            elif cmd == 'busyw':
                self.busyw = True
            elif cmd == 'normal':
                self.busyw = False
            elif cmd == 'set':
                a, n, v = arg.split('/')
                self.mem[a][int(n)] = int(v)
            elif cmd == 'slow':
                self.slow = float(arg) / 1000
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
            elif cmd == 'silent':
                self.silent.add(int(arg))
            elif cmd == 'answer':
                self.silent.discard(int(arg))
            elif cmd in ('gw0a', 'gw0b'):
                self.gwfail[int(arg)] = 0x0A if cmd == 'gw0a' else 0x0B
            elif cmd == 'gwok':
                self.gwfail.pop(int(arg), None)
            elif cmd == 'late':
                u, ms = arg.split('/')
                self.late[int(u)] = float(ms) / 1000
            elif cmd == 'late1':
                u, ms = arg.split('/')
                self.late1[int(u)] = float(ms) / 1000
            elif cmd == 'ontime':
                self.late.pop(int(arg), None)
            elif cmd == 'cut':
                self.cut = True
            elif cmd == 'whole':
                self.cut = False
            else:
                raise SystemExit('fake_modbus: unknown plan step ' + c)
        self.log('plan', c)

    def touches_refused(self, area, a, q):
        return any((area, x) in self.refused for x in range(a, a + q))

    def pdu(self, p, unit):
        fc = p[0]
        if unit in self.gwfail:
            x = self.gwfail[unit]
            self.log('gw', fc, unit, 'exc%X' % x)
            return bytes([fc | 0x80, x])
        if fc in RD:
            a, q = struct.unpack('>HH', p[1:5])
            area = RD[fc]
            if q > self.maxq:
                if self.over in ('ignore', 'close'):
                    self.log('R', area, a, q, unit, 'none' if self.over == 'ignore' else 'close')
                    return None if self.over == 'ignore' else 'close'
                if self.over == 'exc':
                    self.log('R', area, a, q, unit, 'exc3')
                    return bytes([fc | 0x80, 3])
                q2 = self.maxq
            else:
                q2 = q
            if self.touches_refused(area, a, q2):
                self.log('R', area, a, q, unit, 'exc2')
                return bytes([fc | 0x80, 2])
            self.log('R', area, a, q, unit, 'ok' if q2 == q else 'short')
            with self.lock:
                v = self.mem[area][a:a + q2]
            if fc in (1, 2):
                out = bytearray((q2 + 7) // 8)
                for i, x in enumerate(v):
                    if x:
                        out[i // 8] |= 1 << (i % 8)
                return bytes([fc, len(out)]) + bytes(out)
            d = struct.pack('>%dH' % q2, *v)
            return bytes([fc, len(d)]) + d
        if fc in (5, 6, 15, 16):
            area = 'coil' if fc in (5, 15) else 'holding'
            if fc in (5, 6):
                a, raw = struct.unpack('>HH', p[1:5])
                vals = [(1 if raw == 0xFF00 else 0) if fc == 5 else raw]
            else:
                a, q, _ = struct.unpack('>HHB', p[1:6])
                if fc == 15:
                    vals = [(p[6 + i // 8] >> (i % 8)) & 1 for i in range(q)]
                else:
                    vals = [struct.unpack('>H', p[6 + 2 * i:8 + 2 * i])[0] for i in range(q)]
            if self.touches_refused(area, a, len(vals)):
                self.log('W', area, a, vals, unit, 'exc2')
                return bytes([fc | 0x80, 2])
            if self.busyw:
                self.log('W', area, a, vals, unit, 'exc6')
                return bytes([fc | 0x80, 6])
            with self.lock:
                for i, x in enumerate(vals):
                    self.mem[area][a + i] = x
            self.log('W', area, a, vals, unit, 'ok')
            return p[:5]
        self.log('X', fc, unit, 'exc1')
        return bytes([fc | 0x80, 1])

    def answers(self, unit):
        if (self.units and unit not in self.units) or unit in self.silent:
            self.log('unit-silent', unit)
            return False
        return True

    def serve_rtu(self, c):
        """RTU frames: unit, PDU, CRC-16 (little end first). The requests of a client: FC 1 - 6 are 8 bytes, FC 15 / 16
        9 + their byte count."""
        buf = b''
        try:
            while True:
                self.clock.done()
                d = c.recv(512)
                if not d:
                    break
                buf += d
                while len(buf) >= 8:
                    n = 9 + buf[6] if buf[1] in (15, 16) else 8
                    if len(buf) < n:
                        break
                    fr, buf = buf[:n], buf[n:]
                    self.clock.got()
                    if crc16(fr[:-2]) != fr[-2:]:
                        self.log('X', 'crc', fr[0], 'none')
                        continue
                    unit = fr[0]
                    if not self.answers(unit):
                        continue
                    if self.slow:
                        self.clock.sleep(self.slow)
                    if unit in self.late:
                        self.clock.sleep(self.late[unit])
                    if unit in self.late1:
                        self.clock.sleep(self.late1.pop(unit))
                    r = self.pdu(fr[1:-2], unit)
                    if r is None:
                        continue
                    if r == 'close':
                        raise OSError
                    body = bytes([unit]) + r
                    self.send(c, body + crc16(body))
        except OSError:
            pass
        self.clock.done()
        try:
            c.close()
        except OSError:
            pass

    def serve(self, c):
        if self.rtu:
            return self.serve_rtu(c)

        def rx(n):
            b = b''
            while len(b) < n:
                d = c.recv(n - len(b))
                if not d:
                    return None
                b += d
            return b
        try:
            while True:
                self.clock.done()
                h = rx(7)
                if not h:
                    break
                tid, _, ln, unit = struct.unpack('>HHHB', h)
                p = rx(ln - 1)
                if p is None:
                    break
                self.clock.got()
                if not self.answers(unit):
                    continue
                if self.slow:
                    self.clock.sleep(self.slow)
                if unit in self.late:
                    self.clock.sleep(self.late[unit])
                if unit in self.late1:
                    self.clock.sleep(self.late1.pop(unit))
                r = self.pdu(p, unit)
                if r is None:
                    continue
                if r == 'close':
                    break
                self.send(c, struct.pack('>HHHB', tid, 0, len(r) + 1, unit) + r)
        except OSError:
            pass
        self.clock.done()
        try:
            c.close()
        except OSError:
            pass


def crc16(b):
    c = 0xFFFF
    for x in b:
        c ^= x
        for _ in range(8):
            c = (c >> 1) ^ 0xA001 if c & 1 else c >> 1
    return struct.pack('<H', c)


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
