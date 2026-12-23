#!/usr/bin/env python3
"""Stands in for the DJI bridge (Dji-mavlink): tries the DJI links without a drone.

    tools/dji-sim.py --pty /tmp/ttyDUML0        raw DUML, as over Bluetooth  (DJI Bluetooth / serial)
    tools/dji-sim.py --tcp 14650                NDJSON, as over USB          (DJI USB)
    tools/dji-sim.py --udp 127.0.0.1:14651      NDJSON, as over Wi-Fi        (DJI Wi-Fi)
    ... --replay capture_20261215_101500.ndjson a capture of the bridge, at its own pace

Without --replay it flies an Air 3S: take-off, circles, controller lost, return to home, landing.
The frames follow the layouts in docs/dji.md: this proves the GCS against them, not against a
real aircraft. A capture does. It only ever talks to the GCS, never to a controller.
"""
import argparse
import json
import math
import os
import socket
import struct
import sys
import time


def crc(data, value, poly):
    for b in data:
        value ^= b
        for _ in range(8):
            value = (value >> 1) ^ poly if value & 1 else value >> 1
    return value


def duml(f):
    """The frame as the bridge sends it over Bluetooth."""
    size = len(f["payload"]) + 13
    b = bytes([0x55, size & 0xFF, (size >> 8) & 3 | 4])
    b += bytes([crc(b, 0x77, 0x8C), f["snd"], f["rcv"]]) + struct.pack("<H", f["seq"] & 0xFFFF)
    b += bytes([f["type"], f["set"], f["id"]]) + f["payload"]
    return b + struct.pack("<H", crc(b, 0x3692, 0x8408))


def ndjson(f):
    """The line the bridge sends over USB and Wi-Fi."""
    return (json.dumps({"t": int(time.time() * 1000), "port": 40009, "kind": "duml", "snd": f["snd"], "rcv": f["rcv"],
                        "type": f["type"], "set": f["set"], "id": f["id"], "seq": f["seq"], "resp": f["type"] > 127,
                        "hex": f["payload"].hex()}, separators=(",", ":")) + "\n").encode()


class Flight:
    """Seconds since the start -> the frames due at that moment (called at 10 Hz)."""

    def __init__(self, lat, lon, ground, zoom):
        self.zoom = zoom
        self.lat0, self.lon0, self.ground = lat, lon, ground
        self.n = self.e = self.h = self.yaw = 0.0
        self.vn = self.ve = self.vd = 0.0
        self.seq = 0
        self.charge = 96.0

    def frame(self, cmd_set, cmd_id, payload):
        self.seq += 1
        # Relayed, with the app's address: what the RC Pro 2 gives
        return {"snd": 0xA2, "rcv": 0x82, "type": 0, "set": cmd_set, "id": cmd_id, "seq": self.seq, "payload": bytes(payload)}

    def step(self, t, dt=0.1):
        mode, action, flying, motors, rc_lost, speed, climb = 6, 0, True, True, False, 0.0, 0.0
        target = self.yaw
        if t < 8:
            flying = motors = False
        elif t < 10:
            mode, flying = 41, False
        elif t < 18:
            mode, action, climb = 11, 14, 4.0
        elif t < 78:
            mode = 31 if t > 48 else 6
            speed = 15.0 if mode == 31 else 8.0
            target = self.yaw + (12 if mode == 31 else 9) * dt
        else:
            rc_lost = t < 84
            away = math.hypot(self.n, self.e)
            if away > 2 and self.h > 1:
                mode, action, speed = 15, 15, min(12.0, away)
                target = math.degrees(math.atan2(-self.e, -self.n))
            elif self.h > 0.1:
                mode, action, climb = 12, 15, -min(3.0, max(0.5, self.h / 4))
            else:
                flying = motors = False
        turn = (target - self.yaw + 180) % 360 - 180
        turn = max(-60 * dt, min(60 * dt, turn))
        self.yaw = (self.yaw + turn + 180) % 360 - 180
        a = math.radians(self.yaw)
        before = (self.vn, self.ve)
        self.vn += (speed * math.cos(a) - self.vn) * 0.15
        self.ve += (speed * math.sin(a) - self.ve) * 0.15
        self.vd += (-climb - self.vd) * 0.3
        if not flying:
            self.vn = self.ve = self.vd = 0.0
        self.n += self.vn * dt
        self.e += self.ve * dt
        self.h = max(0.0, self.h - self.vd * dt)
        forward = (self.vn - before[0]) / dt * math.cos(a) + (self.ve - before[1]) / dt * math.sin(a)
        gs = math.hypot(self.vn, self.ve)
        pitch = -math.degrees(math.atan2(forward + gs * 0.12, 9.81))
        roll = math.degrees(math.atan2(gs * math.radians(turn / dt), 9.81))
        self.charge -= (0.02 if flying else 0.002) * dt * 10

        p = bytearray(85)
        lat = self.lat0 + self.n / 111320
        lon = self.lon0 + self.e / (111320 * math.cos(math.radians(self.lat0)))
        struct.pack_into("<dd7h", p, 0, math.radians(lon), math.radians(lat), round(self.h * 10), round(self.vn * 10), round(self.ve * 10),
                         round(self.vd * 10), round(pitch * 10), round(roll * 10), round(self.yaw * 10))
        p[30] = mode | (0x80 if rc_lost else 0)
        struct.pack_into("<I", p, 32, 0x8000 | (5 << 18) | (4 if flying else 0) | (8 if motors else 0))
        p[36], p[37], p[48] = 5, action, 105
        p[63], p[64] = 31, 8
        # To the ends of their travel and back
        tilt = max(-90.0, min(60.0, -45 + 60 * math.sin(t / 6)))
        pan = max(-27.0, min(27.0, 31 * math.sin(t / 5)))
        ends = (1 if tilt == -90 else 0) | (4 if abs(pan) == 27 else 0)
        pan = (self.yaw + pan + 180) % 360 - 180
        out = [self.frame(3, 0x43, p), self.frame(4, 5, struct.pack("<3h", round(tilt * 10), 0, round(pan * 10)) + bytes(4) + bytes([ends]) + bytes(9))]
        tick = round(t * 10)
        if tick % 5 == 0:
            h = bytearray(102)
            struct.pack_into("<ddfHH", h, 0, math.radians(self.lon0), math.radians(self.lat0), self.ground * 10, 0x47, 60)
            out.append(self.frame(3, 0x44, h))
        if tick % 10 == 0:
            pct = max(5, round(self.charge))
            cell = round(3500 + 6.5 * pct)
            b = bytearray(44)
            struct.pack_into("<BiiIIhBB", b, 0, 0, cell * 4, -round(6200 + 900 * gs / 8 - 1500 * self.vd) if flying else -700, 4150, 4150 * pct // 100, 312, 4, pct)
            out.append(self.frame(0x0D, 2, b))
            out.append(self.frame(0x0D, 3, struct.pack("<BB4H", 0, 4, cell + 4, cell - 2, cell, cell - 38)))
            out.append(self.frame(0x0D, 1, struct.pack("<BIH", 0, 4276, 19) + bytes(30)))
            if self.zoom:
                c = bytearray(91)
                struct.pack_into("<HH", c, 87, round(self.zoom * 100), 0)
                out.append(self.frame(2, 0x81, c))
            # What the GCS has no use for, and has to let by
            out.append(self.frame(6, 0xAE, bytes(17)))
        return out


def capture(path):
    """(seconds from the start, frame) of a capture file."""
    first = None
    with open(path, encoding="utf-8", errors="replace") as fh:
        for text in fh:
            try:
                o = json.loads(text)
            except ValueError:
                continue
            if o.get("kind") != "duml":
                continue
            first = o["t"] if first is None else first
            yield (o["t"] - first) / 1000, {**{k: o[k] for k in ("snd", "rcv", "type", "set", "id", "seq")},
                                             "payload": bytes.fromhex(o["hex"])}


def frames(args):
    """Frames in real time."""
    start = time.monotonic()
    if args.replay:
        for at, f in capture(args.replay):
            time.sleep(max(0.0, at / args.speed - (time.monotonic() - start)))
            yield f
        return
    flight, tick = Flight(args.lat, args.lon, args.ground, args.zoom), 0
    while True:
        yield from flight.step(tick / 10)
        tick += 1
        time.sleep(max(0.0, tick / 10 / args.speed - (time.monotonic() - start)))


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    to = ap.add_mutually_exclusive_group(required=True)
    to.add_argument("--pty", metavar="PATH", help="make a serial port with this name (Linux, macOS)")
    to.add_argument("--tcp", metavar="PORT", type=int, help="serve 127.0.0.1:PORT")
    to.add_argument("--udp", metavar="HOST:PORT", help="send datagrams there")
    ap.add_argument("--replay", metavar="FILE", help="a .ndjson capture of the bridge instead of the simulated flight")
    ap.add_argument("--speed", type=float, default=1.0)
    ap.add_argument("--lat", type=float, default=47.2632)
    ap.add_argument("--lon", type=float, default=11.3836)
    ap.add_argument("--ground", type=float, default=575.0, help="height of the take-off point above the sea, m")
    ap.add_argument("--zoom", type=float, default=0, help="report this zoom (02:81); 0: the camera does not say")
    args = ap.parse_args()

    if args.pty:
        import tty
        master, slave = os.openpty()
        tty.setraw(slave)
        os.set_blocking(master, False)
        if os.path.islink(args.pty):
            os.unlink(args.pty)
        os.symlink(os.ttyname(slave), args.pty)
        print(f"serial port {args.pty}", flush=True)
        try:
            for f in frames(args):
                try:
                    os.write(master, duml(f))
                except BlockingIOError:
                    pass   # nobody reads: live data is dropped
                try:
                    print("the GCS wrote", os.read(master, 4096).hex(), file=sys.stderr, flush=True)
                except BlockingIOError:
                    pass
        finally:
            os.unlink(args.pty)
    elif args.udp:
        host, port = args.udp.rsplit(":", 1)
        sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        for f in frames(args):
            sock.sendto(ndjson(f), (host, int(port)))
    else:
        srv = socket.create_server(("127.0.0.1", args.tcp))
        print(f"listening on 127.0.0.1:{args.tcp}", flush=True)
        while True:
            conn, _ = srv.accept()
            conn.setblocking(False)
            try:
                for f in frames(args):
                    conn.sendall(ndjson(f))
                    try:
                        data = conn.recv(4096)
                        if not data:
                            break
                        print("the GCS wrote", data.hex(), file=sys.stderr, flush=True)
                    except BlockingIOError:
                        pass
            except OSError:
                pass
            conn.close()
            print("disconnected", flush=True)


if __name__ == "__main__":
    try:
        main()
    except KeyboardInterrupt:
        pass
