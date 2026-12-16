#!/usr/bin/env python3
"""Write the seeds of the fuzz targets (#798) to tests/fuzz/corpus/<target>/: good answers of each device, as the
drivers get them. Each file is one input: a first byte that chooses (see the target's source), then the bytes.
Python standard library only.   python tests/fuzz/make_seeds.py
"""
import os
import struct

HERE = os.path.dirname(os.path.abspath(__file__))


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


def adu_hex(b):
    return ''.join('%02X' % x for x in b)


def main():
    for target, seeds in (('s7', s7()), ('enip', enip()), ('fins', fins()), ('slmp', slmp()), ('modbus', modbus())):
        d = os.path.join(HERE, 'corpus', target)
        os.makedirs(d, exist_ok=True)
        for name, data in seeds.items():
            with open(os.path.join(d, name), 'wb') as f:
                f.write(data)
        print(target, len(seeds), 'seeds')


if __name__ == '__main__':
    main()
