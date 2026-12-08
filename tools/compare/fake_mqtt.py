#!/usr/bin/env python3
"""A fake MQTT 3.1.1 broker that writes down every message it gets (Python standard library only). It is no broker:
nothing is passed on to subscribers - it takes CONNECT, PUBLISH (QoS 0 / 1), SUBSCRIBE, PINGREQ and DISCONNECT, enough
for a runtime that publishes its tags. With --send it plays a peer that sends commands: each [seconds, topic, payload]
goes (QoS 0, not retained) to the connection that subscribed to the topic, that many seconds after its first SUBSCRIBE.
With --refuse the topics named there are refused (SUBACK 0x80): nothing of --send goes to them.

    python fake_mqtt.py --port 0 --log broker.jsonl [--send '[[2, "cmd/sp", "50"], [3, "cmd/sp", "500"]]'] [--refuse '["cmd/x"]']

Prints "ready <port>" when it listens (--port 0: a free port the system gives). Every message is one JSON line in --log,
in the order the broker got them:
    ["conn"]                       a connection was accepted (CONNECT answered)
    ["P", topic, payload, retain]   a PUBLISH
    ["S", topic]                   a topic subscribed to
    ["S", topic, "refused"]        a topic refused (--refuse)
    ["sent", topic, payload]       a message of --send went out
"""
import json
import socket
import struct
import sys
import threading
import time


def parse_args(argv):
    o = {'port': '0', 'log': None, 'send': '[]', 'refuse': '[]'}
    i = 0
    while i < len(argv):
        k = argv[i].lstrip('-')
        if k not in o or i + 1 >= len(argv):
            sys.exit('fake_mqtt: unknown or incomplete option %s' % argv[i])
        o[k] = argv[i + 1]
        i += 2
    return o


LOCK = threading.Lock()


def note(log, event):
    with LOCK:
        with open(log, 'a', encoding='utf-8') as f:
            f.write(json.dumps(event) + '\n')


def rx(c, n):
    b = b''
    while len(b) < n:
        d = c.recv(n - len(b))
        if not d:
            raise OSError('closed')
        b += d
    return b


def packet(kind, body):
    n, out = len(body), b''
    while True:
        b, n = n % 128, n // 128
        out += bytes([b | (0x80 if n else 0)])
        if not n:
            return bytes([kind]) + out + body


def sender(c, wlock, plan, topics, log):
    """The messages of --send, at their times after the first SUBSCRIBE, to the topics this connection subscribed."""
    t0 = time.monotonic()
    for at, topic, payload in sorted(plan, key=lambda x: x[0]):
        time.sleep(max(0.0, t0 + at - time.monotonic()))
        if topic not in topics:
            continue
        t = topic.encode('utf-8')
        try:
            with wlock:
                c.sendall(packet(0x30, struct.pack('>H', len(t)) + t + payload.encode('utf-8')))
        except OSError:
            return
        note(log, ['sent', topic, payload])


def serve(c, log, plan, refuse):
    wlock, topics, started = threading.Lock(), set(), False

    def send(b):
        with wlock:
            c.sendall(b)
    try:
        while True:
            h = rx(c, 1)[0]
            n, m = 0, 1
            while True:
                b = rx(c, 1)[0]
                n += (b & 127) * m
                m *= 128
                if not b & 128:
                    break
            body = rx(c, n) if n else b''
            kind = h >> 4
            if kind == 1:                                   # CONNECT
                send(packet(0x20, b'\x00\x00'))
                note(log, ['conn'])
            elif kind == 3:                                 # PUBLISH
                ln = struct.unpack('>H', body[:2])[0]
                topic, rest = body[2:2 + ln].decode('utf-8', 'replace'), body[2 + ln:]
                qos = (h >> 1) & 3
                if qos:
                    send(packet(0x40 if qos == 1 else 0x50, rest[:2]))
                    rest = rest[2:]
                note(log, ['P', topic, rest.decode('utf-8', 'replace'), h & 1])
            elif kind == 6:                                 # PUBREL (QoS 2)
                send(packet(0x70, body[:2]))
            elif kind == 8:                                 # SUBSCRIBE
                i, granted = 2, b''
                while i < len(body):
                    ln = struct.unpack('>H', body[i:i + 2])[0]
                    topic = body[i + 2:i + 2 + ln].decode('utf-8', 'replace')
                    if topic in refuse:
                        note(log, ['S', topic, 'refused'])
                        granted += bytes([0x80])
                    else:
                        topics.add(topic)
                        note(log, ['S', topic])
                        granted += bytes([min(body[i + 2 + ln], 1)])
                    i += 3 + ln
                send(packet(0x90, body[:2] + granted))
                if plan and not started:
                    started = True
                    threading.Thread(target=sender, args=(c, wlock, plan, topics, log), daemon=True).start()
            elif kind == 12:                                # PINGREQ
                send(b'\xd0\x00')
            elif kind == 14:                                # DISCONNECT
                return
    except OSError:
        pass
    finally:
        c.close()


def main():
    o = parse_args(sys.argv[1:])
    plan = json.loads(o['send'])
    refuse = set(json.loads(o['refuse']))
    s = socket.socket()
    s.bind(('127.0.0.1', int(o['port'])))
    s.listen(5)
    print('ready %d' % s.getsockname()[1], flush=True)
    while True:
        c, _ = s.accept()
        threading.Thread(target=serve, args=(c, o['log'], plan, refuse), daemon=True).start()


if __name__ == '__main__':
    main()
