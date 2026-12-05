#!/usr/bin/env python3
"""PCM fake device — speaks the PCM wire protocol v1 like the iPhone companion.

Lets you develop and test easyMirror (receiver, decoder, renderer, perf overlay)
without an iPhone:

    # 1. make a test stream (Annex-B, no B-frames, like VideoToolbox real-time)
    ffmpeg -f lavfi -i testsrc2=size=1170x2532:rate=60 -t 20 -c:v libx264 \
           -tune zerolatency -bf 0 -g 120 -pix_fmt yuv420p test.h264
    # 2. serve it
    python3 tools/fake_device.py test.h264 --width 1170 --height 2532 --fps 60
    # 3. start easyMirror with:   easyMirror.exe --fake-device 127.0.0.1:41720
    #    (or Settings > Advanced > "Nguồn giả lập (TCP)")

Without a file, --synthetic sends framing-valid dummy NAL units (not decodable),
which is enough for protocol tests (tools/pcm_probe).
"""
import argparse
import os
import socket
import struct
import sys
import threading
import time

MAGIC = 0x50434D31
VERSION = 1
HEADER = struct.Struct(">IBBHIQ")  # magic, version, type, flags, length, timestampUs

HELLO, CONFIG, VIDEO_CONFIG, VIDEO_FRAME, PING, PONG, REQ_KEY, STATS, TEXT, TEXT_ACK, BYE = (
    0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0F)
FLAG_KEY = 0x0001
CAP_TEXT_PASTE = 1 << 0


def now_us():
    return time.monotonic_ns() // 1000


def msg(mtype, payload=b"", flags=0, ts=None):
    return HEADER.pack(MAGIC, VERSION, mtype, flags, len(payload), now_us() if ts is None else ts) + payload


def str16(s):
    b = s.encode("utf-8")
    return struct.pack(">H", len(b)) + b


# ---------------------------------------------------------------------------
# Annex-B access-unit splitter (H.264 / HEVC)
# ---------------------------------------------------------------------------

def nal_units(data):
    """Yield (start_of_startcode, start_of_nal) for every NAL unit."""
    i, n = 0, len(data)
    while i + 3 <= n:
        if data[i] == 0 and data[i + 1] == 0:
            if data[i + 2] == 1:
                sc = i - 1 if i > 0 and data[i - 1] == 0 else i
                yield sc, i + 3
                i += 3
                continue
            if data[i + 2] != 0:
                i += 3
                continue
        i += 1


def split_access_units(data, hevc):
    starts = list(nal_units(data))
    aus, cur_start, has_slice = [], None, False
    for idx, (sc, ns) in enumerate(starts):
        hdr = data[ns]
        if hevc:
            t = (hdr >> 1) & 0x3F
            is_slice = t <= 31
            first_in_pic = is_slice and (data[ns + 2] & 0x80) != 0
            starts_au = t in (32, 33, 34, 35, 39) or first_in_pic  # VPS/SPS/PPS/AUD/prefix SEI
        else:
            t = hdr & 0x1F
            is_slice = t in (1, 5)
            first_in_pic = is_slice and (data[ns + 1] & 0x80) != 0  # first_mb_in_slice == 0
            starts_au = t in (6, 7, 8, 9) or first_in_pic
        if starts_au and has_slice:
            aus.append(data[cur_start:sc])
            cur_start, has_slice = sc, False
        if cur_start is None:
            cur_start = sc
        has_slice |= is_slice
    if cur_start is not None:
        aus.append(data[cur_start:])
    return aus


def is_keyframe(au, hevc):
    for _, ns in nal_units(au):
        t = ((au[ns] >> 1) & 0x3F) if hevc else (au[ns] & 0x1F)
        if (hevc and 16 <= t <= 21) or (not hevc and t == 5):
            return True
    return False


def parameter_sets(au, hevc):
    out = b""
    starts = list(nal_units(au)) + [(len(au), len(au))]
    for (sc, ns), (nsc, _) in zip(starts, starts[1:]):
        t = ((au[ns] >> 1) & 0x3F) if hevc else (au[ns] & 0x1F)
        if (hevc and t in (32, 33, 34)) or (not hevc and t in (7, 8)):
            out += b"\x00\x00\x00\x01" + au[ns:nsc]
    return out


def synthetic_units(count=600, gop=60):
    sps = b"\x00\x00\x00\x01\x67\x64\x00\x1f\xac\xd9"
    pps = b"\x00\x00\x00\x01\x68\xeb\xe3\xcb"
    aus = []
    for i in range(count):
        body = os.urandom(1500 if i % gop else 12000).replace(b"\x00\x00", b"\x00\x01")
        if i % gop == 0:
            aus.append(sps + pps + b"\x00\x00\x00\x01\x65\x88" + body)
        else:
            aus.append(b"\x00\x00\x00\x01\x41\x9a" + body)
    return aus


# ---------------------------------------------------------------------------
# Server
# ---------------------------------------------------------------------------

class Client:
    def __init__(self, sock, args, aus):
        self.sock = sock
        self.args = args
        self.aus = aus
        self.hevc = args.codec == "hevc"
        self.keys = [i for i, au in enumerate(aus) if is_keyframe(au, self.hevc)] or [0]
        self.lock = threading.Lock()
        self.alive = True
        self.configured = threading.Event()
        self.want_key = False
        self.sent = 0

    def send(self, data):
        with self.lock:
            self.sock.sendall(data)

    def reader(self):
        buf = b""
        while self.alive:
            try:
                chunk = self.sock.recv(65536)
            except OSError:
                break
            if not chunk:
                break
            buf += chunk
            while len(buf) >= HEADER.size:
                magic, ver, mtype, flags, length, ts = HEADER.unpack_from(buf)
                if magic != MAGIC or ver != VERSION:
                    print("protocol error from host", file=sys.stderr)
                    self.alive = False
                    return
                if len(buf) < HEADER.size + length:
                    break
                payload = buf[HEADER.size:HEADER.size + length]
                buf = buf[HEADER.size + length:]
                self.handle(mtype, payload)
        self.alive = False

    def handle(self, mtype, payload):
        if mtype == CONFIG:
            codec, flags, fps, bitrate, long_side, key_ms = struct.unpack(">BBHIHI", payload[:14])
            print(f"Config: codec={'HEVC' if codec == 2 else 'H.264'} fps={fps} bitrate={bitrate / 1e6:.1f}Mb/s "
                  f"maxLongSide={long_side} keyframe={key_ms}ms flags={flags:#x}")
            self.configured.set()
        elif mtype == PING:
            (host_send,) = struct.unpack(">Q", payload[:8])
            recv = now_us()
            self.send(msg(PONG, struct.pack(">QQQ", host_send, recv, now_us())))
        elif mtype == REQ_KEY:
            self.want_key = True
        elif mtype == TEXT:
            print("TextPaste:", payload.decode("utf-8", "replace"))
            self.send(msg(TEXT_ACK, b"\x01"))
        elif mtype == BYE:
            self.alive = False

    def run(self):
        a = self.args
        hello = struct.pack(">HIIIIHHI", VERSION, a.width, a.height, a.width // 3, a.height // 3, a.fps,
                            (1 << 1) if self.hevc else 1, CAP_TEXT_PASTE)
        hello += str16(a.name) + str16("fake-1.0") + str16("26.1")
        self.send(msg(HELLO, hello))
        threading.Thread(target=self.reader, daemon=True).start()
        if not self.configured.wait(5):
            print("host did not send Config", file=sys.stderr)
            return
        ps = parameter_sets(self.aus[self.keys[0]], self.hevc)
        vc = struct.pack(">BBHII", 2 if self.hevc else 1, a.rotation, 0, a.width, a.height) + ps
        self.send(msg(VIDEO_CONFIG, vc))

        interval = 1.0 / a.fps
        idx = self.keys[0]
        next_t = time.monotonic()
        last_stats = time.monotonic()
        while self.alive and (a.frames == 0 or self.sent < a.frames):
            if self.want_key:  # jump to the next keyframe, like VideoToolbox forcing an IDR
                self.want_key = False
                idx = next((k for k in self.keys if k >= idx), self.keys[0])
            au = self.aus[idx]
            key = is_keyframe(au, self.hevc)
            flags = (FLAG_KEY if key else 0) | ((a.rotation & 3) << 8)
            try:
                self.send(msg(VIDEO_FRAME, au, flags, now_us()))
            except OSError:
                break
            self.sent += 1
            idx = (idx + 1) % len(self.aus)
            if idx == 0 and self.keys[0] != 0:
                idx = self.keys[0]
            if time.monotonic() - last_stats > 1:
                last_stats = time.monotonic()
                self.send(msg(STATS, struct.pack(">IIIII", self.sent, 0, 1200, 0, 18000)))
            next_t += interval
            delay = next_t - time.monotonic()
            if delay > 0:
                time.sleep(delay)
            else:
                next_t = time.monotonic()
        try:
            self.send(msg(BYE))
        except OSError:
            pass
        print(f"client done, {self.sent} frames sent")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("stream", nargs="?", help="Annex-B .h264/.h265 file")
    ap.add_argument("--synthetic", action="store_true", help="send dummy NAL units instead of a file")
    ap.add_argument("--codec", choices=["h264", "hevc"], default="h264")
    ap.add_argument("--width", type=int, default=1170)
    ap.add_argument("--height", type=int, default=2532)
    ap.add_argument("--fps", type=int, default=60)
    ap.add_argument("--rotation", type=int, default=0, choices=[0, 1, 2, 3], help="quarter turns clockwise")
    ap.add_argument("--port", type=int, default=41720)
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--name", default="Fake iPhone")
    ap.add_argument("--frames", type=int, default=0, help="stop after N frames (0 = loop forever)")
    ap.add_argument("--once", action="store_true", help="exit after the first client disconnects")
    a = ap.parse_args()

    if a.synthetic or not a.stream:
        aus = synthetic_units()
        a.codec = "h264"
    else:
        with open(a.stream, "rb") as f:
            data = f.read()
        aus = split_access_units(data, a.codec == "hevc")
    print(f"{len(aus)} access units, {sum(map(len, aus)) / 1e6:.1f} MB; listening on {a.host}:{a.port}")

    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind((a.host, a.port))
    srv.listen(1)
    while True:
        sock, addr = srv.accept()
        sock.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
        print("host connected from", addr)
        Client(sock, a, aus).run()
        sock.close()
        if a.once:
            break


if __name__ == "__main__":
    main()
