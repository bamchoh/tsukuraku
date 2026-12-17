#!/usr/bin/env python3
"""Write the seeds of the fuzz targets (#798) to tests/fuzz/corpus/<target>/: good answers of each device, as the
drivers get them. Each file is one input: a first byte that chooses (see the target's source), then the bytes.
Python standard library only.   python tests/fuzz/make_seeds.py
"""
import glob
import hashlib
import json
import os
import struct

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))


def crc16(b):
    c = 0xFFFF
    for x in b:
        c ^= x
        for _ in range(8):
            c = (c >> 1) ^ 0xA001 if c & 1 else c >> 1
    return struct.pack('<H', c)


def lrc(b):
    return (-sum(b)) & 0xFF


def s7():
    read = bytes([0x32, 0x03, 0x00, 0x00, 0x00, 0x01, 0x00, 0x02, 0x00, 0x0C, 0x00, 0x00, 0x04, 0x02,
                  0xFF, 0x04, 0x00, 0x08, 0xAB, 0x00, 0xFF, 0x04, 0x00, 0x10, 0x12, 0x34])
    write = bytes([0x32, 0x03, 0x00, 0x00, 0x00, 0x02, 0x00, 0x02, 0x00, 0x01, 0x00, 0x00, 0x05, 0x01, 0xFF])
    setup = bytes([0x32, 0x03, 0x00, 0x00, 0x00, 0x01, 0x00, 0x08, 0x00, 0x00, 0x00, 0x00,
                   0xF0, 0x00, 0x00, 0x01, 0x00, 0x01, 0x01, 0xE0])
    refused = bytes([0x32, 0x03, 0x00, 0x00, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00, 0x81, 0x04])
    confirm = bytes([0x11, 0xD0, 0x00, 0x01, 0x00, 0x02, 0x00, 0xC0, 0x01, 0x0A, 0xC1, 0x02, 0x01, 0x00, 0xC2, 0x02, 0x01, 0x01])
    packet = b'\x03\x00' + struct.pack('>H', 7 + len(read)) + b'\x02\xF0\x80' + read
    return {'read': b'\x02' + read, 'write': b'\x01' + write, 'setup': b'\x00' + setup, 'refused': b'\x01' + refused,
            'confirm': b'\x00' + confirm, 'cotp_data': b'\x00' + b'\x02\xF0\x80' + read, 'packet': b'\x02' + packet}


def enip():
    def encap(cmd, data, status=0):
        return struct.pack('<HHII', cmd, len(data), 0x11223344, status) + b'ctx12345' + b'\0\0\0\0' + data

    def rr(cip):
        return encap(0x6F, struct.pack('<IHH', 0, 0, 2) + struct.pack('<HH', 0, 0) + struct.pack('<HH', 0xB2, len(cip)) + cip)
    dint = bytes([0xCC, 0x00, 0x00, 0x00, 0xC4, 0x00]) + struct.pack('<i', 123456)
    ints = bytes([0xCC, 0x00, 0x00, 0x00, 0xC3, 0x00]) + struct.pack('<hhh', 1, -2, 3)
    string = bytes([0xCC, 0x00, 0x00, 0x00, 0xA0, 0x02, 0xCE, 0x0F]) + struct.pack('<I', 3) + b'abc' + bytes(79)
    write = bytes([0xCD, 0x00, 0x00, 0x00])
    refused = bytes([0xCC, 0x00, 0x05, 0x01, 0x00, 0x00])
    parts = [dint, refused]
    head = 2 + 2 * len(parts)
    offs, at = [], head
    for x in parts:
        offs.append(at)
        at += len(x)
    msp = bytes([0x8A, 0x00, 0x00, 0x00]) + struct.pack('<H', len(parts)) + b''.join(struct.pack('<H', o) for o in offs) + b''.join(parts)
    return {'register': b'\x00' + encap(0x65, struct.pack('<HH', 1, 0)), 'read_dint': b'\x00' + rr(dint),
            'read_ints': b'\x02' + rr(ints), 'read_string': b'\x00' + rr(string), 'write': b'\x00' + rr(write),
            'refused': b'\x00' + rr(refused), 'multiple': b'\x02' + rr(msp), 'bad_session': b'\x00' + encap(0x6F, b'', 0x64),
            'route': b'\x00' + b'1,0', 'route_long': b'\x00' + b'1,0,2,192.168.1.10,1,3'}


def fins():
    def frame(sid, mrc, src, end, data):
        return bytes([0xC0, 0x00, 0x02, 0x00, 0x0A, 0x00, 0x00, 0x01, 0x00, sid, mrc, src]) + struct.pack('>H', end) + data

    def tcp(command, body, error=0):
        return b'FINS' + struct.pack('>III', 8 + len(body), command, error) + body
    read = frame(1, 1, 1, 0, struct.pack('>HHHH', 5, 0x1234, 0x0000, 0x9999))
    return {'handshake': b'\x00' + tcp(1, struct.pack('>II', 10, 1)), 'read': b'\x00' + tcp(2, read),
            'write': b'\x00' + tcp(2, frame(2, 1, 2, 0, b'')), 'refused': b'\x00' + tcp(2, frame(3, 1, 1, 0x1103, b'')),
            'tcp_error': b'\x00' + tcp(2, b'', 3), 'udp_read': b'\x00' + read}


def slmp():
    def e3(end, data):
        return b'\xD0\x00\x00\xFF\xFF\x03\x00' + struct.pack('<HH', len(data) + 2, end) + data

    def e4(serial, end, data):
        return b'\xD4\x00' + struct.pack('<H', serial) + b'\x00\x00\x00\xFF\xFF\x03\x00' + struct.pack('<HH', len(data) + 2, end) + data
    words = struct.pack('<HHH', 5, 0xFFFF, 1)
    return {'3e_read': b'\x00' + e3(0, words), '3e_bits': bytes([16 << 1]) + e3(0, b'\x10\x01\x11\x00\x01\x10\x00\x00'),
            '3e_write': b'\x00' + e3(0, b''), '3e_refused': b'\x00' + e3(0xC051, b'\x00\xFF\xFF\x03\x00\x01\x04\x00\x00'),
            '4e_read': b'\x01' + e4(7, 0, words), '4e_bits': bytes([(8 << 1) | 1]) + e4(8, 0, b'\x11\x00\x10\x01')}


def modbus():
    rtu_read = bytes([1, 3, 6, 0, 5, 0xFF, 0xFF, 0x12, 0x34])
    rtu_coils = bytes([2, 1, 1, 0x05])
    rtu_write = bytes([1, 6, 0, 10, 0, 50])
    rtu_exc = bytes([1, 0x83, 2])
    out = {}
    for name, adu in (('rtu_read', rtu_read), ('rtu_coils', rtu_coils), ('rtu_write', rtu_write), ('rtu_exception', rtu_exc)):
        f = adu + crc16(adu)
        out[name] = bytes([min(255, len(f))]) + f
        out[name + '_start'] = bytes([3]) + f
    ascii_line = (':' + adu_hex(rtu_read) + '%02X' % lrc(rtu_read) + '\r\n').encode()
    out['ascii_read'] = b'\x00' + ascii_line
    return out


def modbus_tcp():
    """Answers to the requests of fuzz_modbus_tcp's driver, in its order: one round reads holding 0 (u16), 1 (s16),
    2 (u32), 4 (float), coil 3, discrete 0, input 7 (s32), unit 2's holding 0. The first byte: the requests that get no
    answer (bit k: request k % 8)."""
    def mbap(tid, unit, pdu):
        return struct.pack('>HHHB', tid, 0, len(pdu) + 1, unit) + pdu
    reads = [(1, b'\x03\x02\x04\xd2'), (1, b'\x03\x02\xff\xfe'), (1, b'\x03\x04\x00\x01\x00\x02'),
             (1, b'\x03\x04\x00\x00\x3f\xc0'), (1, b'\x01\x01\x01'), (1, b'\x02\x01\x00'),
             (1, b'\x04\x04\xff\xff\xff\xfe'), (2, b'\x03\x02\x00\x07')]

    def rounds(n, change=None):
        out, tid = b'', 1
        for _ in range(n):
            for i, (unit, pdu) in enumerate(reads):
                if change and i in change:
                    pdu = change[i]
                out += mbap(tid, unit, pdu)
                tid += 1
        return out
    return {'round': b'\x00' + rounds(1), 'rounds': b'\x00' + rounds(3),
            'exception': b'\x00' + rounds(2, {0: b'\x83\x02', 4: b'\x81\x01'}),
            'gateway': b'\x00' + rounds(2, {7: b'\x83\x0b'}),
            'short': b'\x00' + rounds(1, {2: b'\x03\x02\x00\x01'}),
            'late': b'\x01' + rounds(2)}


def lua():
    """The Lua code of the projects (scripts/*.lua and every "code" of project.json and the screens), and a few lines
    that reach each function of the sandbox. The whole input is the code."""
    out = {
        'tags': b'tag.a = tag.a + 1\ntag.f = tag.f * 2\ntag.s = tag.s .. "!"\nlog(tag.a, tag.f, tag.s, tag_ok("a"))',
        'screens': b'goto_screen("main")\nback()\nlog(current_screen())\ncall("nothing")\nrun("nothing")',
        'strings': b'local s = string.rep("ab", 100)\nlog(s:find("(a+)b"), s:gsub("a", "x"), s:match("%w+"))\n'
                   b'for w in s:gmatch("b") do end',
        'errors': b'local ok, e = pcall(function() error("x") end)\nlog(ok, e)\n'
                  b'xpcall(function() local t = nil; return t.x end, function(m) return m end)',
        'coroutine': b'local co = coroutine.create(function(a) local b = coroutine.yield(a + 1) return b * 2 end)\n'
                     b'log(coroutine.resume(co, 1))\nlog(coroutine.resume(co, 5))',
        'time': b'log(os.time(), os.date("%Y-%m-%d %H:%M:%S"), os.clock(), os.difftime(10, 5), millis())',
        'meta': b'local t = setmetatable({}, { __index = function(_, k) return k end, __gc = function() end })\nlog(t.x)',
        'loop': b'local n = 0\nwhile true do n = n + 1 end',
        'utf8': b'log(utf8.len("\xe3\x81\x82\xe3\x81\x84"), utf8.char(12354), table.concat({1, 2, 3}, ","), math.floor(2.5))',
    }

    def codes(v):
        if isinstance(v, dict):
            for k, x in v.items():
                if k == 'code' and isinstance(x, str):
                    yield x
                else:
                    yield from codes(x)
        elif isinstance(v, list):
            for x in v:
                yield from codes(x)
    found = []
    for f in sorted(glob.glob(os.path.join(ROOT, 'projects', '*', 'scripts', '*.lua'))):
        found.append(open(f, 'rb').read())
    for f in sorted(glob.glob(os.path.join(ROOT, 'projects', '*', 'project.json')) +
                    glob.glob(os.path.join(ROOT, 'projects', '*', 'screens', '*.json'))):
        try:
            found += [c.encode('utf-8') for c in codes(json.load(open(f, encoding='utf-8')))]
        except (ValueError, UnicodeDecodeError):
            pass
    for code in found:
        if 0 < len(code) <= 16384:
            out['project-' + hashlib.sha1(code).hexdigest()[:12]] = code
    return out


def project():
    """The projects of projects/ (with plc_check/), of tests/compare/ and the skill's example, each project.json with its
    screen files written into it ("screens": [ { ... } ]): the target has only the one file. The whole input is the file."""
    files = sorted(glob.glob(os.path.join(ROOT, 'projects', '*', 'project.json')) +
                   glob.glob(os.path.join(ROOT, 'projects', 'plc_check', '*', 'project.json')) +
                   glob.glob(os.path.join(ROOT, 'tests', 'compare', '*', 'project.json')) +
                   [os.path.join(ROOT, 'tools', 'skill', 'hml-screens', 'examples', 'project.json')])
    out = {}
    for f in files:
        here = os.path.dirname(f)
        try:
            p = json.load(open(f, encoding='utf-8'))
        except (OSError, ValueError, UnicodeDecodeError):
            continue
        screens = []
        for s in p.get('screens', []):
            if isinstance(s, str):
                try:
                    s = json.load(open(os.path.join(here, s), encoding='utf-8'))
                except (OSError, ValueError, UnicodeDecodeError):
                    continue
            screens.append(s)
        p['screens'] = screens
        name = os.path.relpath(here, ROOT).replace(os.sep, '-').replace('projects-', '').replace('tests-compare-', 'compare-')
        name = name.replace('tools-skill-hml-screens-examples', 'skill-example')
        out[name] = json.dumps(p, ensure_ascii=False, separators=(',', ':')).encode('utf-8')
    return out


def adu_hex(b):
    return ''.join('%02X' % x for x in b)


def main():
    for target, seeds in (('s7', s7()), ('enip', enip()), ('fins', fins()), ('slmp', slmp()), ('modbus', modbus()), ('modbus_tcp', modbus_tcp()), ('lua', lua()),
                          ('project', project())):
        d = os.path.join(HERE, 'corpus', target)
        os.makedirs(d, exist_ok=True)
        for name, data in seeds.items():
            with open(os.path.join(d, name), 'wb') as f:
                f.write(data)
        print(target, len(seeds), 'seeds')


if __name__ == '__main__':
    main()
