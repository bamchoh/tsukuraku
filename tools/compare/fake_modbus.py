#!/usr/bin/env python3
"""A fake Modbus TCP device that writes down every request it gets (Python standard library only).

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
  --maxq N --over MODE         at most N registers / bits in one request; with more: exc (exception 3), ignore (no
                               answer), close (closes the connection), short (answers N)
  --refuse area:addr,...       a read or write that touches the address gets exception 2 (an address it does not have)
  --plan "t:cmd,t:cmd,..."     t = seconds after the first connection. cmd:
       refuse+area/addr  unrefuse+area/addr       as --refuse, from now on / no longer
       busyw / normal                             writes get exception 6 (busy) / are taken again
       down / up                                  connections are closed and refused / accepted again
       set+area/addr/value                        another station (or the PLC program) changes a value
       slow+ms                                    every answer comes that much later (slow+0: back to normal)
"""
import json
import socket
import struct
import sys
import threading
import time

AREAS = ('holding', 'input', 'coil', 'discrete')
RD = {1: 'coil', 2: 'discrete', 3: 'holding', 4: 'input'}


def parse_args(argv):
    o = {'port': 502, 'log': None, 'set': '', 'units': '', 'maxq': 100000, 'over': 'exc', 'refuse': '', 'plan': ''}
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
        self.busyw = False
        self.down = False
        self.slow = 0.0
        self.conns = []
        self.lock = threading.Lock()
        self.logf = open(o['log'], 'w', encoding='utf-8') if o['log'] else None
        self.first_conn = threading.Event()

    def log(self, *x):
        if self.logf:
            with self.lock:
                self.logf.write(json.dumps(list(x)) + '\n')
                self.logf.flush()

    def run_plan(self):
        self.first_conn.wait()
        t0 = time.monotonic()
        for t, c in self.plan:
            d = t0 + t - time.monotonic()
            if d > 0:
                time.sleep(d)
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
                else:
                    raise SystemExit('fake_modbus: unknown plan step ' + c)
            self.log('plan', c)

    def touches_refused(self, area, a, q):
        return any((area, x) in self.refused for x in range(a, a + q))

    def pdu(self, p, unit):
        fc = p[0]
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

    def serve(self, c):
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
                h = rx(7)
                if not h:
                    break
                tid, _, ln, unit = struct.unpack('>HHHB', h)
                p = rx(ln - 1)
                if p is None:
                    break
                if self.units and unit not in self.units:
                    self.log('unit-silent', unit)
                    continue
                if self.slow:
                    time.sleep(self.slow)
                r = self.pdu(p, unit)
                if r is None:
                    continue
                if r == 'close':
                    break
                c.sendall(struct.pack('>HHHB', tid, 0, len(r) + 1, unit) + r)
        except OSError:
            pass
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
        dev.first_conn.set()
        threading.Thread(target=dev.serve, args=(c,), daemon=True).start()


if __name__ == '__main__':
    main()
