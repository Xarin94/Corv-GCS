#!/usr/bin/env python3
"""Drive a running CORV GCS (--debug-port) through the CAMERA GEOLOCATION test.

    python3 -I drive.py PORT [--latency MS] [--gimbal]

Sets the camera of scenario.json in SYS CONFIG, starts the FPV stream, finds the magenta
crosses in a grab of the window, clicks each with a real mouse event and compares the
marks the GCS places with the ground truth. Grabs go to $CAMGEO_DIR with scenario.json.
--gimbal, with mockvehicle.py --gimbal: the mount set in SYS CONFIG is wrong on purpose, the
GCS is to follow the gimbal. Exit status 1 when a point misses its target by 3 m or more.
"""
import json
import math
import os
import socket
import sys
import tempfile
import time

import numpy as np
from PIL import Image

WORK = os.environ.get("CAMGEO_DIR") or os.path.join(tempfile.gettempdir(), "corv-camgeo-test")
os.makedirs(WORK, exist_ok=True)
HERE = WORK
SC = json.load(open(os.path.join(HERE, "scenario.json")))
PORT = int(sys.argv[1])


def rpc(method, params=None, timeout=30):
    msg = {"jsonrpc": "2.0", "id": 1, "method": method}
    if params is not None:
        msg["params"] = params
    with socket.create_connection(("127.0.0.1", PORT), timeout=timeout) as s:
        s.sendall((json.dumps(msg) + "\n").encode())
        buf = b""
        while not buf.endswith(b"\n"):
            chunk = s.recv(1 << 20)
            if not chunk:
                break
            buf += chunk
    r = json.loads(buf.decode())
    if "error" in r:
        raise RuntimeError(f"{method} {params}: {r['error']}")
    return r.get("result")


def get(obj, prop):
    return rpc("get", {"object": obj, "property": prop})


def call(target, *args):
    return rpc("call", {"target": target, "args": list(args)})


def script(line):
    return rpc("script", {"line": line})


def grab(name):
    path = os.path.join(HERE, name)
    rpc("screenshot", {"file": path})
    return path


def wait(what, fn, timeout=20):
    t = time.time()
    while time.time() - t < timeout:
        try:
            v = fn()
            if v:
                return v
        except (OSError, RuntimeError):
            pass
        time.sleep(0.25)
    sys.exit(f"timed out waiting for {what}")


def metres(a, b):
    dn = (a["lat"] - b["lat"]) * 111320
    de = (a["lon"] - b["lon"]) * 111320 * math.cos(math.radians(b["lat"]))
    return math.hypot(dn, de)


def find_crosses(png, scale):
    """Centroids of the magenta blobs, in window coordinates."""
    a = np.asarray(Image.open(png).convert("RGB")).astype(int)
    r, g, b = a[..., 0], a[..., 1], a[..., 2]
    mask = (r > 170) & (b > 170) & (g < 110)
    ys, xs = np.nonzero(mask)
    blobs = []
    for x, y in zip(xs, ys):
        for bl in blobs:
            if abs(bl["cx"] - x) < 40 and abs(bl["cy"] - y) < 40:
                bl["xs"].append(x)
                bl["ys"].append(y)
                bl["cx"], bl["cy"] = np.mean(bl["xs"]), np.mean(bl["ys"])
                break
        else:
            blobs.append({"xs": [x], "ys": [y], "cx": x, "cy": y})
    out = []
    for bl in blobs:
        if len(bl["xs"]) < 40:
            continue
        # The centre of a cross: the middle of its extent on both arms (+ 0.5: pixel centres)
        out.append(((min(bl["xs"]) + max(bl["xs"]) + 1) / 2 / scale, (min(bl["ys"]) + max(bl["ys"]) + 1) / 2 / scale, len(bl["xs"])))
    return out


def main():
    latency = 150
    if "--latency" in sys.argv:
        latency = float(sys.argv[sys.argv.index("--latency") + 1])
    wait("debug server", lambda: rpc("stats") is not None or True)
    m = dict(SC["mount"])
    if "--gimbal" in sys.argv:
        m.update(pitch=-70, yaw=-50, roll=0)
    for k, v in {"ip": "127.0.0.1", "port": 8554, "path": "/main.264", "fps": 30}.items():
        call("SysConfig.setJsonField", "fpv-settings", k, v)
    for k, v in {"enabled": True, "pitch": m["pitch"], "yaw": m["yaw"], "roll": m["roll"], "hfov": m["hfov"], "k1": 0,
                 "latency": latency, "ground": "terrain", "attSigma": 1, "terrainSigma": 10, "maxRange": 5000}.items():
        call("SysConfig.setJsonField", "camera-geo", k, v)
    print("settings in")

    veh = SC["vehicle"]
    st = wait("vehicle position", lambda: (lambda s: s if abs(s.get("lat", 0) - veh["lat"]) < 1e-6 else None)(rpc("state")))
    print(f"vehicle: {st['lat']:.6f} {st['lon']:.6f} alt {st.get('rawAlt')} roll {math.degrees(st['roll']):.1f} "
          f"pitch {math.degrees(st['pitch']):.1f} yaw {math.degrees(st['yaw']):.1f}")

    script("tab 0")
    time.sleep(1.5)
    call("Fpv.click")
    wait("FPV stream", lambda: get("Fpv", "connected"))
    print("stream:", get("Fpv", "streamInfo"))
    time.sleep(3)

    win_w = get("window", "width")
    png = grab("01-camera.png")
    scale = Image.open(png).size[0] / win_w
    crosses = find_crosses(png, scale)
    print(f"{len(crosses)} crosses on screen (grab scale {scale:.2f})")
    sw, sh = get("scene", "width"), get("scene", "height")
    # Which cross is which: the scene-relative positions the crop predicts, shifted by the
    # scene's offset in the window, found as the mean difference
    fa = SC["size"][0] / SC["size"][1]
    def predicted(u, v):
        ca = sw / sh
        cx, cy = (ca / fa, 1.0) if fa > ca else (1.0, fa / ca)
        return ((u - 0.5) / cx + 0.5) * sw, ((v - 0.5) / cy + 0.5) * sh
    visible = []
    for t in SC["targets"]:
        px, py = predicted(t["u"], t["v"])
        if 0 <= px <= sw and 0 <= py <= sh:
            visible.append((t, px, py))
    if len(crosses) != len(visible):
        print(f"expected {len(visible)} crosses inside the view, found {len(crosses)}")
    # The scene's offset in the window: the shift that lines up the most crosses with their predictions
    best_o, best_n = (0.0, 0.0), -1
    for c in crosses:
        for _, px, py in visible:
            o = (c[0] - px, c[1] - py)
            n = sum(1 for _, qx, qy in visible if any(math.hypot(d[0] - qx - o[0], d[1] - qy - o[1]) < 5 for d in crosses))
            if n > best_n:
                best_o, best_n = o, n
    offx, offy = best_o
    pairs, hidden = [], []
    for t, px, py in visible:
        near = [c for c in crosses if math.hypot(c[0] - px - offx, c[1] - py - offy) < 5]
        if near:
            c = near[0]
            pairs.append((t, c, math.hypot(c[0] - px - offx, c[1] - py - offy)))
        else:
            hidden.append(t)
    print(f"scene at window offset {offx:.1f}, {offy:.1f}; crop residuals (px):",
          " ".join(f"T{t['n']}={r:.2f}" for t, _, r in pairs), "; covered by the interface:", " ".join(f"T{t['n']}" for t in hidden) or "none")

    for mk in get("CamGeo", "marks"):
        call("CamGeo.remove", mk["id"])
    results = []
    for t, c, _ in pairs:
        n0 = get("CamGeo", "count")
        script(f"click {c[0]:.2f} {c[1]:.2f}")
        time.sleep(1.3)
        mk = max(get("CamGeo", "marks"), key=lambda m: m["id"]) if get("CamGeo", "count") > n0 else None
        results.append((t, mk, "click"))
        if mk:
            call("CamGeo.remove", mk["id"])   # the list of the marks would grow over the next crosses
    # The crosses under the interface: their frame coordinates straight to the locator
    for t in hidden:
        n0 = get("CamGeo", "count")
        call("CamGeo.locateFrame", t["u"], t["v"])
        time.sleep(0.5)
        mk = max(get("CamGeo", "marks"), key=lambda m: m["id"]) if get("CamGeo", "count") > n0 else None
        results.append((t, mk, "frame"))
    print(f"\n{'':4}{'via':>6}{'truth lat, lon':>26}{'GCS lat, lon':>26}{'error':>9}{'GCS ±':>9}{'range':>8}")
    worst = 0
    for t, mk, via in results:
        if not mk:
            print(f"T{t['n']:<3}{via:>6}  no mark")
            worst = float("inf")
            continue
        e = metres(mk, t)
        worst = max(worst, e)
        print(f"T{t['n']:<3}{via:>6}{t['lat']:>13.6f}{t['lon']:>13.6f}{mk['lat']:>13.6f}{mk['lon']:>13.6f}{e:>8.2f}m"
              f"{mk['errorText']:>9}{t['range']:>7.0f}m")
    new = [mk for _, mk, _ in results]
    for t, _, via in results:
        if via == "click":
            call("CamGeo.locateFrame", t["u"], t["v"])
    time.sleep(1)
    grab("02-camera-marks.png")
    print(f"\nworst horizontal miss: {worst:.2f} m")
    return worst, new


if __name__ == "__main__":
    worst, _ = main()
    sys.exit(0 if worst < 3 else 1)
