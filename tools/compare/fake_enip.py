#!/usr/bin/env python3
"""A fake EtherNet/IP controller (a Logix CPU behind a backplane: CIP explicit messages through the UCMM) that writes
down every request it gets (Python standard library only).

    python fake_enip.py --port 48001 --log requests.jsonl --tags "W4:INT=5,Arr:DINT*10=0,Name:STRING=abc"
                        [--set "Arr[2]=7"] [--route 1,0] [--plan "t:cmd,..."]

Log lines (JSON, in the order the requests came, no times):
    ["conn"]                                           a connection was accepted
    ["reg", answer]                                    RegisterSession
    ["M", services, answer]                            a Multiple Service Packet (its services are logged each)
    ["R", "arr", element, count, answer]               a Read Tag (the tag in lower case, the first element)
    ["W", "w4", element, [value], "tag"|"bit", answer] a Write Tag (the value as the type holds it) / a Read Modify
                                                       Write (["b5", 0|1]: the bit it sets)
    ["X", service, answer]                             another service (refused: 08 service not supported)
    ["plan", "<command>"]
answer: "ok", "stXX" (the CIP general status), "route" (the Unconnected Send could not deliver it), "encapXXXX" (the
encapsulation status of the whole message), "none" (no answer), "broken" (an answer with another sender context).
--tags: name:TYPE[*n]=value - BOOL, SINT, INT, DINT, LINT, USINT, UINT, UDINT, REAL, LREAL, STRING (the Logix STRING);
*n: an array of n elements (each the value). --set: name[i]=value, after the tags.
--route: the route the messages have to come through ("1,0", the default: port 1, slot 0); "" - none: the messages
come straight (an Unconnected Send is taken too).
Plan (t = seconds on the runtime's clock of --click - --start-log; a step comes between two rounds of
reads: plan_clock.py), the steps of fake_s7.py:
    excw / normal                    writes get 0F (privilege violation) / are taken again
    refuse+Name/XX / unrefuse+Name   every access of the tag (an element of an array: of the array) gets status XX
    down / up                        connections are closed and refused / accepted again
    set+Name/value                   another station changes a tag (Arr[3]/50: an element)
    slowr+ms                         every read is answered that much later (slowr+0: back to normal)
    silent / answer                  nothing is answered (the connection stays) / answered again
    broken / fixed                   every answer carries another sender context / the right one
    route+fail / route+ok            every Unconnected Send is answered 01 / 0312 (no module at that slot) / delivered
    encap+XXXX / encap+0             every SendRRData gets that encapsulation status (0064: invalid session) / normal
    nomsp / msp                      the Multiple Service Packet is answered 08 (not supported) / taken again
    cut / whole                      every SendRRData answer goes out cut: its first half only, the rest never comes, the
                                     connection stays (logged "cut") / whole again (RegisterSession stays whole)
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

TYPES = {'BOOL': (0xC1, 1), 'SINT': (0xC2, 1), 'INT': (0xC3, 2), 'DINT': (0xC4, 4), 'LINT': (0xC5, 8),
         'USINT': (0xC6, 1), 'UINT': (0xC7, 2), 'UDINT': (0xC8, 4), 'REAL': (0xCA, 4), 'LREAL': (0xCB, 8),
         'STRING': (0x02A0, 88)}
STRING_HANDLE = 0x0FCE
SIGNED = {0xC2, 0xC3, 0xC4, 0xC5}


def parse_args(argv):
    o = {'port': 44818, 'log': None, 'start-log': None, 'tags': '', 'set': '', 'route': '1,0', 'plan': ''}
    i = 0
    while i < len(argv):
        k = argv[i].lstrip('-')
        if k not in o or i + 1 >= len(argv):
            sys.exit('fake_enip: unknown or incomplete option %s' % argv[i])
        o[k] = argv[i + 1]
        i += 2
    return o


def u16(b, at):
    return b[at] | b[at + 1] << 8


def u32(b, at):
    return u16(b, at) | u16(b, at + 2) << 16


class Tag:
    def __init__(self, tname, n):
        self.tname = tname
        self.code, self.size = TYPES[tname]
        self.dims = n
        self.data = bytearray(self.size * max(1, n))

    def elements(self):
        return max(1, self.dims)

    def put(self, element, value):
        at = element * self.size
        if self.tname == 'STRING':
            s = str(value).encode('latin-1')[:82]
            b = struct.pack('<I', len(s)) + s
            self.data[at:at + 88] = b + bytes(88 - len(b))
        elif self.tname == 'REAL':
            self.data[at:at + 4] = struct.pack('<f', float(value))
        elif self.tname == 'LREAL':
            self.data[at:at + 8] = struct.pack('<d', float(value))
        else:
            v = int(float(value)) & ((1 << (8 * self.size)) - 1)
            self.data[at:at + self.size] = v.to_bytes(self.size, 'little')

    def show(self, raw):
        """The value of the bytes of one element, for the log."""
        if self.tname == 'STRING':
            n = min(u32(raw, 0), 82)
            return bytes(raw[4:4 + n]).decode('latin-1')
        if self.tname == 'REAL':
            return round(struct.unpack('<f', bytes(raw[:4]))[0], 6)
        if self.tname == 'LREAL':
            return struct.unpack('<d', bytes(raw[:8]))[0]
        v = int.from_bytes(bytes(raw[:self.size]), 'little')
        if self.code in SIGNED and v >= 1 << (8 * self.size - 1):
            v -= 1 << (8 * self.size)
        return v


def split_name(s):
    """'Arr[3]' -> ('arr', 3); 'W4' -> ('w4', None)."""
    s = s.strip()
    if s.endswith(']') and '[' in s:
        n, i = s[:-1].split('[', 1)
        return n.lower(), int(i)
    return s.lower(), None


def reply(service, status, data=b'', ext=()):
    b = bytes([service | 0x80, 0, status, len(ext)])
    for e in ext:
        b += struct.pack('<H', e)
    return b + bytes(data)


class Device:
    def __init__(self, o):
        self.tags = {}
        for p in filter(None, o['tags'].split(',')):
            k, v = p.split('=', 1)
            name, t = k.split(':')
            n = 0
            if '*' in t:
                t, n = t.split('*')
                n = int(n)
            tag = Tag(t.upper(), n)
            for e in range(tag.elements()):
                tag.put(e, v)
            self.tags[name.lower()] = tag
        for p in filter(None, o['set'].split(',')):
            k, v = p.split('=', 1)
            n, e = split_name(k)
            self.tags[n].put(e or 0, v)
        self.route = bytes(int(x) for x in o['route'].split(',')) if o['route'].strip() else b''
        self.plan = [(float(p.split(':', 1)[0]), p.split(':', 1)[1]) for p in filter(None, o['plan'].split(','))]
        self.excw = False
        self.refused = {}
        self.slowr = 0.0
        self.silent = False
        self.broken = False
        self.cut = False
        self.route_fail = False
        self.encap = 0
        self.msp = True
        self.down = False
        self.conns = []
        self.session = 0x1000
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
            elif cmd == 'refuse':
                n, st = arg.split('/')
                self.refused[n.lower()] = int(st, 16)
            elif cmd == 'unrefuse':
                self.refused.pop(arg.lower(), None)
            elif cmd == 'set':
                k, v = arg.split('/')
                n, e = split_name(k)
                self.tags[n].put(e or 0, v)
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
            elif cmd == 'route':
                self.route_fail = arg == 'fail'
            elif cmd == 'encap':
                self.encap = int(arg, 16)
            elif cmd == 'nomsp':
                self.msp = False
            elif cmd == 'msp':
                self.msp = True
            elif cmd == 'cut':
                self.cut = True
            elif cmd == 'whole':
                self.cut = False
            else:
                raise SystemExit('fake_enip: unknown plan step ' + c)
        self.log('plan', c)

# ---------------------------------------------------------------- CIP

    def resolve(self, p):
        """The tag a request path names: (key, tag, element) - element None when it is outside the array; tag None
        when there is no such tag."""
        key, idx, i = '', [], 0
        while i < len(p):
            if p[i] == 0x91:
                n = p[i + 1]
                if idx:
                    key += '[%s]' % ','.join(str(x) for x in idx)
                    idx = []
                key += ('.' if key else '') + bytes(p[i + 2:i + 2 + n]).decode('latin-1').lower()
                i += 2 + n + (n % 2)
            elif p[i] == 0x28:
                idx.append(p[i + 1])
                i += 2
            elif p[i] == 0x29:
                idx.append(u16(p, i + 2))
                i += 4
            elif p[i] == 0x2A:
                idx.append(u32(p, i + 2))
                i += 6
            else:
                return key, None, 0
        t = self.tags.get(key)
        if t is None:
            return key, None, 0
        if not idx:
            return key, t, 0
        if len(idx) != 1 or not t.dims or idx[0] >= t.dims:
            return key, t, None
        return key, t, idx[0]

    def service(self, cip, label, evs):
        """The reply to one CIP request (label: what happens to it on the way - None: it is answered). evs gets
        the log lines."""
        if len(cip) < 2:
            evs.append(['X', -1, label or 'st08'])
            return reply(0, 0x08)
        svc = cip[0]
        path = cip[1] * 2
        p, d = cip[2:2 + path], cip[2 + path:]
        if svc == 0x0A:
            n = u16(d, 0)
            subs = []
            for k in range(n):
                a = u16(d, 2 + 2 * k)
                b = u16(d, 2 + 2 * (k + 1)) if k + 1 < n else len(d)
                subs.append(d[a:b])
            if label is None and not self.msp:
                evs.append(['M', n, 'st08'])
                return reply(svc, 0x08)
            evs.append(['M', n, label or 'ok'])
            reps = [self.service(s, label, evs) for s in subs]
            if label is not None:
                return None
            data = struct.pack('<H', n)
            off = 2 + 2 * n
            for r in reps:
                data += struct.pack('<H', off)
                off += len(r)
            failed = any(r[2] for r in reps)
            return reply(svc, 0x1E if failed else 0, data + b''.join(reps))
        if svc not in (0x4C, 0x4D, 0x4E):
            evs.append(['X', svc, label or 'st08'])
            return reply(svc, 0x08)
        key, t, element = self.resolve(p)
        where = 0 if element is None else element
        if svc == 0x4C:
            ev = ['R', key, where, u16(d, 0) if len(d) >= 2 else 0]
        elif svc == 0x4D:
            ev = ['W', key, where, None, 'tag']
            if t is not None:
                at = 4 if u16(d, 0) == 0x02A0 else 2
                ev[3] = [t.show(d[at + 2:])]
        else:
            n = u16(d, 0)
            orm, andm = int.from_bytes(bytes(d[2:2 + n]), 'little'), int.from_bytes(bytes(d[2 + n:2 + 2 * n]), 'little')
            bit = (orm or (~andm & ((1 << (8 * n)) - 1))).bit_length() - 1
            ev = ['W', key, where, ['b%d' % bit, 1 if orm else 0], 'bit']
        if label is not None:
            evs.append(ev + [label])
            return None
        st, ext, data = self.access(svc, t, element, d, key)
        evs.append(ev + ['ok' if st == 0 else 'st%02X' % st])
        return reply(svc, st, data, ext)

    def access(self, svc, t, element, d, key):
        if t is None:
            return 0x04, (0,), b''
        if key.split('[')[0] in self.refused:
            return self.refused[key.split('[')[0]], (), b''
        if element is None:
            return 0xFF, (0x2105,), b''
        if svc == 0x4C:
            count = u16(d, 0)
            if count == 0 or element + count > t.elements():
                return 0xFF, (0x2105,), b''
            head = struct.pack('<H', t.code) + (struct.pack('<H', STRING_HANDLE) if t.tname == 'STRING' else b'')
            with self.lock:
                return 0, (), head + bytes(t.data[element * t.size:(element + count) * t.size])
        if self.excw:
            return 0x0F, (), b''
        if svc == 0x4D:
            code = u16(d, 0)
            at = 2
            if code == 0x02A0:
                at = 4
            if code != t.code:
                return 0xFF, (0x2107,), b''
            count = u16(d, at)
            raw = d[at + 2:]
            if len(raw) != count * t.size or element + count > t.elements():
                return 0x13, (), b''
            with self.lock:
                t.data[element * t.size:(element + count) * t.size] = raw
            return 0, (), b''
        n = u16(d, 0)
        if n != t.size or t.tname in ('REAL', 'LREAL', 'STRING', 'BOOL'):
            return 0xFF, (0x2107,), b''
        with self.lock:
            v = t.data[element * t.size:(element + 1) * t.size]
            for k in range(n):
                v[k] = (v[k] | d[2 + k]) & d[2 + n + k]
            t.data[element * t.size:(element + 1) * t.size] = v
        return 0, (), b''

    # ---------------------------------------------------------------- encapsulation

    def serve(self, c):
        def rx(n):
            b = b''
            while len(b) < n:
                x = c.recv(n - len(b))
                if not x:
                    raise OSError
                b += x
            return b
        session = 0
        try:
            while True:
                self.clock.done()
                h = rx(24)
                cmd, ln = u16(h, 0), u16(h, 2)
                body = rx(ln)
                self.clock.got()
                ctx = h[12:20]
                if cmd == 0x65:                                          # RegisterSession
                    if self.silent:
                        self.log('reg', 'none')
                        continue
                    with self.lock:
                        self.session += 1
                        session = self.session
                    self.log('reg', 'ok')
                    c.sendall(struct.pack('<HHII', 0x65, 4, session, 0) + ctx + b'\0\0\0\0' + struct.pack('<HH', 1, 0))
                    continue
                if cmd == 0x66:                                          # UnRegisterSession
                    break
                if cmd != 0x6F or u32(h, 4) != session or not session:
                    self.log('X', 'cmd%04X' % cmd, 'encap0064')
                    c.sendall(struct.pack('<HHII', cmd, 0, u32(h, 4), 0x64) + ctx + b'\0\0\0\0')
                    break
                n = u16(body, 14)
                msg = body[16:16 + n]
                cip, route_ok = msg, True
                if msg and msg[0] == 0x52:                               # Unconnected Send
                    p = 2 + msg[1] * 2
                    m = u16(msg, p + 2)
                    cip = msg[p + 4:p + 4 + m]
                    at = p + 4 + m + (m % 2)
                    route_ok = bytes(msg[at + 2:at + 2 + 2 * msg[at]]) == self.route and not self.route_fail
                elif self.route:
                    route_ok = False
                label = None
                if self.silent:
                    label = 'none'
                elif self.encap:
                    label = 'encap%04X' % self.encap
                elif not route_ok:
                    label = 'route'
                elif self.broken:
                    label = 'broken'
                evs = []
                if cip and cip[0] == 0x4C and self.slowr and label is None:
                    self.clock.sleep(self.slowr)
                elif cip and cip[0] == 0x0A and self.slowr and label is None and self.msp:
                    self.clock.sleep(self.slowr)
                rep = self.service(cip, label if label != 'broken' else None, evs)
                if label == 'broken':
                    evs = [e[:-1] + ['broken'] if e[0] in ('R', 'W', 'M', 'X') else e for e in evs]
                for e in evs:
                    self.log(*e)
                if label == 'none':
                    continue
                status = 0
                if label and label.startswith('encap'):
                    c.sendall(struct.pack('<HHII', 0x6F, 0, session, self.encap) + ctx + b'\0\0\0\0')
                    continue
                if label == 'route':
                    rep = reply(0x52, 0x01, b'\0', (0x0312,))
                if label == 'broken':
                    ctx = bytes([ctx[0] ^ 0xFF]) + ctx[1:]
                cpf = struct.pack('<IHHHHHH', 0, 0, 2, 0, 0, 0xB2, len(rep)) + rep
                self.send(c, struct.pack('<HHII', 0x6F, len(cpf), session, status) + ctx + b'\0\0\0\0' + cpf)
        except (OSError, IndexError, struct.error):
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
