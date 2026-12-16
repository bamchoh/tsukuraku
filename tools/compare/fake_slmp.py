#!/usr/bin/env python3
"""A fake MELSEC (SLMP, 3E frame, binary) that writes down every request it gets (Python standard library only).

    python fake_slmp.py --port 38101 --log requests.jsonl [--set D100=5,M0=1] [--plan "t:cmd,..."]

A batch read of more than 960 words gets end code C051 (logged "endC051").
Log lines (JSON, in the order the requests came, no times):
    ["conn"]
    ["R", "D", 100, points, "word"|"bit", answer]     batch read (0401)
    ["W", "D", 100, [values], "word"|"bit", answer]   batch write (1401)
    ["plan", "<command>"]
Plan (t = seconds on the runtime's clock of --click - --start-log; a step comes between two rounds of
reads: plan_clock.py): excw / normal (writes get end code 0x4031 / are taken again),
down / up, set+D/100/value (another station changes a value), slowr+ms (every read is answered that much later;
slowr+0: back to normal), silent / answer (nothing is answered, the connection stays: logged with answer "none" / answered
again), broken / fixed (a read is answered one word short - an answer of another length, logged "broken" / right again), cut / whole
(every answer goes out cut: its first half only, the rest never comes, the connection stays; logged "cut" / whole again).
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

CODES = {0xA8: 'D', 0xB4: 'W', 0xAF: 'R', 0x90: 'M', 0x9C: 'X', 0x9D: 'Y', 0xA0: 'B', 0x92: 'L'}
BIT = {'M', 'X', 'Y', 'B', 'L'}
MAX_WORDS = 960      # points of one batch read in words; more: end code C051
NAMES = {v: k for k, v in CODES.items()}


def parse_args(argv):
    o = {'port': 5007, 'log': None, 'start-log': None, 'set': '', 'plan': ''}
    i = 0
    while i < len(argv):
        k = argv[i].lstrip('-')
        if k not in o or i + 1 >= len(argv):
            sys.exit('fake_slmp: unknown or incomplete option %s' % argv[i])
        o[k] = argv[i + 1]
        i += 2
    return o


def split_dev(s):
    n = s.rstrip('0123456789')
    return n, int(s[len(n):])


class Device:
    def __init__(self, o):
        self.mem = {}
        for p in filter(None, o['set'].split(',')):
            k, v = p.split('=')
            self.mem[split_dev(k)] = int(v)
        self.plan = [(float(p.split(':', 1)[0]), p.split(':', 1)[1]) for p in filter(None, o['plan'].split(','))]
        self.excw = False
        self.slowr = 0.0
        self.down = False
        self.silent = False
        self.broken = False
        self.cut = False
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
            elif cmd == 'set':
                dev, n, v = arg.split('/')
                self.mem[(dev, int(n))] = int(v)
            elif cmd == 'down':
                self.down = True
                for s in self.conns:
                    try:
                        s.shutdown(socket.SHUT_RDWR)
                        s.close()
                    except OSError:
                        pass
                self.conns = []
            elif cmd == 'slowr':
                self.slowr = float(arg) / 1000
            elif cmd == 'up':
                self.down = False
            elif cmd == 'silent':
                self.silent = True
            elif cmd == 'answer':
                self.silent = False
            elif cmd == 'broken':
                self.broken = True
            elif cmd == 'fixed':
                self.broken = False
            elif cmd == 'cut':
                self.cut = True
            elif cmd == 'whole':
                self.cut = False
            else:
                raise SystemExit('fake_slmp: unknown plan step ' + c)
        self.log('plan', c)

    def serve(self, c):
        def rx(n):
            b = b''
            while len(b) < n:
                d = c.recv(n - len(b))
                if not d:
                    raise OSError
                b += d
            return b
        try:
            while True:
                self.clock.done()
                h = rx(9)
                ln = struct.unpack('<H', h[7:9])[0]
                b = rx(ln)
                self.clock.got()
                cmd, sub = struct.unpack('<HH', b[2:6])
                d = b[6:]
                num = d[0] | d[1] << 8 | d[2] << 16
                dev = CODES.get(d[3], hex(d[3]))
                pts = struct.unpack('<H', d[4:6])[0]
                end, out = 0, b''
                kind = 'bit' if sub & 1 else 'word'
                if self.silent:          # (nothing is done and nothing is answered)
                    if cmd == 0x1401:
                        vals = ([(d[6 + i // 2] >> (4 if i % 2 == 0 else 0)) & 1 for i in range(pts)] if sub & 1 else
                                [struct.unpack('<H', d[6 + 2 * i:8 + 2 * i])[0] for i in range(pts)])
                        self.log('W', dev, num, vals, kind, 'none')
                    else:
                        self.log('R', dev, num, pts, kind, 'none')
                    continue
                if cmd == 0x0401 and not sub & 1 and pts > MAX_WORDS:
                    end = 0xC051         # (the number of points is out of range)
                    self.log('R', dev, num, pts, kind, 'endC051')
                elif cmd == 0x0401:
                    if self.slowr:
                        self.clock.sleep(self.slowr)
                    with self.lock:
                        for i in range(pts):
                            if sub & 1:      # in bits: two points a byte, high nibble first
                                pass
                            elif dev in BIT:  # a bit device read in words: 16 points a word
                                w = 0
                                for k in range(16):
                                    w |= (self.mem.get((dev, num + i * 16 + k), 0) & 1) << k
                                out += struct.pack('<H', w)
                            else:
                                out += struct.pack('<H', self.mem.get((dev, num + i), 0) & 0xFFFF)
                        if sub & 1:
                            bs = bytearray((pts + 1) // 2)
                            for i in range(pts):
                                if self.mem.get((dev, num + i), 0):
                                    bs[i // 2] |= 0x10 if i % 2 == 0 else 0x01
                            out = bytes(bs)
                    if self.broken and len(out) >= 2:
                        out = out[:-2]
                        self.log('R', dev, num, pts, kind, 'broken')
                    else:
                        self.log('R', dev, num, pts, kind, 'ok')
                elif cmd == 0x1401:
                    if sub & 1:
                        vals = [(d[6 + i // 2] >> (4 if i % 2 == 0 else 0)) & 1 for i in range(pts)]
                    else:
                        vals = [struct.unpack('<H', d[6 + 2 * i:8 + 2 * i])[0] for i in range(pts)]
                    if self.excw:
                        end = 0x4031
                        self.log('W', dev, num, vals, kind, 'end4031')
                    else:
                        with self.lock:
                            for i, v in enumerate(vals):
                                self.mem[(dev, num + i)] = v
                        self.log('W', dev, num, vals, kind, 'ok')
                else:
                    end = 0xC059
                    self.log('X', hex(cmd), hex(sub), 'endC059')
                if end:
                    out = h[2:7] + b[2:6]   # error information: the route and the command
                self.send(c, b'\xd0\x00' + h[2:7] + struct.pack('<HH', len(out) + 2, end) + out)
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
