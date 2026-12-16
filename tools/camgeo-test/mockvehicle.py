#!/usr/bin/env python3
"""A vehicle holding still with the attitude and position of scenario.json, over TCP.

    python3 -I mockvehicle.py [PORT] [--gimbal]

MAVLink 2: HEARTBEAT 1 Hz (armed copter in GUIDED), ATTITUDE 25 Hz, GLOBAL_POSITION_INT
10 Hz, HOME_POSITION 0.5 Hz (the ground under the vehicle). --gimbal: the camera of the
scenario is on a gimbal, its attitude sent at 10 Hz (GIMBAL_DEVICE_ATTITUDE_STATUS). What the GCS sends is read
and dropped. scenario.json and yaw.txt (a heading that overrides it) are in $CAMGEO_DIR.
"""
import json
import math
import os
import socket
import struct
import sys
import tempfile
import threading
import time

WORK = os.environ.get("CAMGEO_DIR") or os.path.join(tempfile.gettempdir(), "corv-camgeo-test")
os.makedirs(WORK, exist_ok=True)
HERE = WORK
CRC_EXTRA = {0: 50, 30: 39, 33: 104, 242: 104, 285: 137}
GIMBAL = "--gimbal" in sys.argv


def x25(data):
    crc = 0xFFFF
    for b in data:
        tmp = b ^ (crc & 0xFF)
        tmp = (tmp ^ (tmp << 4)) & 0xFF
        crc = ((crc >> 8) ^ (tmp << 8) ^ (tmp << 3) ^ (tmp >> 4)) & 0xFFFF
    return crc


def quat(roll, pitch, yaw):
    """Of a rotation by yaw, then pitch, then roll (deg): w, x, y, z."""
    (cr, sr), (cp, sp), (cy, sy) = [(math.cos(math.radians(a) / 2), math.sin(math.radians(a) / 2)) for a in (roll, pitch, yaw)]
    return (cr * cp * cy + sr * sp * sy, sr * cp * cy - cr * sp * sy, cr * sp * cy + sr * cp * sy, cr * cp * sy - sr * sp * cy)


def camera_quat(v, m):
    """The camera against the earth: the airframe's attitude, then the mount's."""
    a, b = quat(v["roll"], v["pitch"], v["yaw"]), quat(m["roll"], m["pitch"], m["yaw"])
    return (a[0] * b[0] - a[1] * b[1] - a[2] * b[2] - a[3] * b[3], a[0] * b[1] + a[1] * b[0] + a[2] * b[3] - a[3] * b[2],
            a[0] * b[2] - a[1] * b[3] + a[2] * b[0] + a[3] * b[1], a[0] * b[3] + a[1] * b[2] - a[2] * b[1] + a[3] * b[0])


class Packer:
    def __init__(self):
        self.seq = 0

    def frame(self, msgid, payload):
        hdr = struct.pack("<BBBBBBBHB", 0xFD, len(payload), 0, 0, self.seq & 0xFF, 1, 1, msgid & 0xFFFF, msgid >> 16)
        self.seq += 1
        crc = x25(hdr[1:] + payload + bytes([CRC_EXTRA[msgid]]))
        return hdr + payload + struct.pack("<H", crc)


def serve(conn, sc):
    v = sc["vehicle"]
    p = Packer()
    t0 = time.monotonic()
    nxt = {"hb": 0.0, "att": 0.0, "pos": 0.0, "home": 0.0, "gim": 0.0}
    stop = threading.Event()

    def drain():
        try:
            while not stop.is_set() and conn.recv(4096):
                pass
        except OSError:
            pass
        stop.set()

    threading.Thread(target=drain, daemon=True).start()
    lat, lon = int(round(v["lat"] * 1e7)), int(round(v["lon"] * 1e7))
    try:
        while not stop.is_set():
            now = time.monotonic() - t0
            boot = int(now * 1000)
            out = b""
            if now >= nxt["hb"]:
                # custom_mode 4 (GUIDED), MAV_TYPE_QUADROTOR, ArduPilot, armed | custom mode, active
                out += p.frame(0, struct.pack("<IBBBBB", 4, 2, 3, 128 | 1, 4, 3))
                nxt["hb"] = now + 1.0
            # yaw.txt next to the script turns the vehicle at once (the latency test)
            yaw = v["yaw"]
            try:
                with open(os.path.join(HERE, "yaw.txt")) as fy:
                    yaw = float(fy.read().strip())
            except (OSError, ValueError):
                pass
            if now >= nxt["att"]:
                out += p.frame(30, struct.pack("<I6f", boot, math.radians(v["roll"]), math.radians(v["pitch"]),
                                               math.radians(yaw), 0, 0, 0))
                nxt["att"] = now + 0.04
            if now >= nxt["pos"]:
                out += p.frame(33, struct.pack("<IiiiihhhH", boot, lat, lon, int(round(v["alt"] * 1000)),
                                               int(round((v["alt"] - v["ground"]) * 1000)), 0, 0, 0,
                                               int(round(v["yaw"] * 100)) % 36000))
                nxt["pos"] = now + 0.1
            if GIMBAL and now >= nxt["gim"]:
                # Roll, pitch and yaw locked, the yaw from north
                out += p.frame(285, struct.pack("<I7fIHBB", boot, *camera_quat(v, sc["mount"]), 0, 0, 0, 0, 4 | 8 | 16 | 64, 0, 0))
                nxt["gim"] = now + 0.1
            if now >= nxt["home"]:
                out += p.frame(242, struct.pack("<iii3f4f3f", lat, lon, int(round(v["ground"] * 1000)),
                                                0, 0, 0, 1, 0, 0, 0, 0, 0, 0))
                nxt["home"] = now + 2.0
            if out:
                conn.sendall(out)
            time.sleep(0.005)
    except OSError:
        pass
    finally:
        stop.set()
        conn.close()


def main():
    ports = [a for a in sys.argv[1:] if a.isdigit()]
    port = int(ports[0]) if ports else 5770
    with open(os.path.join(HERE, "scenario.json")) as fp:
        sc = json.load(fp)
    srv = socket.socket()
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(("127.0.0.1", port))
    srv.listen(1)
    print(f"mock vehicle on 127.0.0.1:{port}", flush=True)
    while True:
        conn, addr = srv.accept()
        print("GCS connected", addr, flush=True)
        threading.Thread(target=serve, args=(conn, sc), daemon=True).start()


if __name__ == "__main__":
    main()
