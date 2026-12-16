#!/usr/bin/env python3
"""Ground truth for the CAMERA GEOLOCATION end-to-end test, written apart from CameraGeo.cpp.

A vehicle holds still over the Inn valley with a known attitude; a camera fixed to it
(known mount and angle of view) sees magenta crosses on chosen pixels. Each pixel's ray
is marched over the same SRTM tile the GCS reads, giving the ground point under it.
Writes scenario.json, frame.png and scene.h264 (looped by tools/rtsp-sim.py --file) to
$CAMGEO_DIR (default: corv-camgeo-test in the temporary folder). The tile N47E011 comes
from CAMGEO_HGT or a folder of CORV_TOPO_DIRS; the GCS must read the same file.
"""
import importlib.util
import json
import math
import os
import sys
import tempfile

import numpy as np
from PIL import Image, ImageDraw, ImageFont

WORK = os.environ.get("CAMGEO_DIR") or os.path.join(tempfile.gettempdir(), "corv-camgeo-test")
os.makedirs(WORK, exist_ok=True)
OUT = WORK


def find_hgt():
    if os.environ.get("CAMGEO_HGT"):
        return os.environ["CAMGEO_HGT"]
    for d in os.environ.get("CORV_TOPO_DIRS", "").split(";"):
        for name in ("N47E011.HGT", "N47E011.hgt"):
            if d and os.path.exists(os.path.join(d, name)):
                return os.path.join(d, name)
    sys.exit("N47E011.hgt not found: set CAMGEO_HGT or CORV_TOPO_DIRS")


HGT = find_hgt()
M_PER_DEG = 111320.0
R_EFF = 6371000.0 / (1 - 0.13)
W, H = 1280, 720

SCENARIO = {
    "lat": 47.2603, "lon": 11.3439,          # the Inn valley at Innsbruck
    "agl": 220.0,                            # above the ground under the vehicle
    "roll": 6.0, "pitch": -4.0, "yaw": 155.0,  # deg, towards the mountains south
    "mount": {"pitch": -24.0, "yaw": 12.0, "roll": 2.0, "hfov": 81.0},
    "pixels": [(0.50, 0.50), (0.20, 0.30), (0.80, 0.30), (0.15, 0.80), (0.85, 0.82), (0.50, 0.90), (0.62, 0.18)],
}


def load_tile():
    raw = np.fromfile(HGT, dtype=">i2")
    n = int(round(math.sqrt(raw.size)))
    return raw.reshape(n, n).astype(np.float64), n


TILE, N = load_tile()


def ground(lat, lon):
    """Bilinear, row 0 on the north edge of N47E011 (as HgtTile::elevation)."""
    fy = (47 + 1 - lat) * (N - 1)
    fx = (lon - 11) * (N - 1)
    r0 = np.minimum(np.floor(fy).astype(int), N - 2)
    c0 = np.minimum(np.floor(fx).astype(int), N - 2)
    ty, tx = fy - r0, fx - c0
    a, b = TILE[r0, c0], TILE[r0, c0 + 1]
    c, d = TILE[r0 + 1, c0], TILE[r0 + 1, c0 + 1]
    return (a * (1 - tx) + b * tx) * (1 - ty) + (c * (1 - tx) + d * tx) * ty


def rodrigues(v, axis, ang):
    axis = axis / np.linalg.norm(axis)
    return v * math.cos(ang) + np.cross(axis, v) * math.sin(ang) + axis * np.dot(axis, v) * (1 - math.cos(ang))


def turn(basis, yaw, pitch, roll):
    """Intrinsic turns of a (forward, right, down) basis: about its down, then its new right, then its new forward."""
    f, r, d = basis
    f, r = rodrigues(f, d, yaw), rodrigues(r, d, yaw)
    f, d = rodrigues(f, r, pitch), rodrigues(d, r, pitch)
    r, d = rodrigues(r, f, roll), rodrigues(d, f, roll)
    return f, r, d


def camera_basis(s):
    rad = math.radians
    ned = (np.array([1.0, 0, 0]), np.array([0, 1.0, 0]), np.array([0, 0, 1.0]))
    body = turn(ned, rad(s["yaw"]), rad(s["pitch"]), rad(s["roll"]))
    m = s["mount"]
    return turn(body, rad(m["yaw"]), rad(m["pitch"]), rad(m["roll"]))


def march(s, alt0, u, v):
    f, r, d = camera_basis(s)
    t = math.tan(math.radians(s["mount"]["hfov"]) / 2)
    ray = f + r * (2 * u - 1) * t + d * (2 * v - 1) * t / (W / H)
    ray /= np.linalg.norm(ray)
    ts = np.arange(0.0, 6000.0, 0.25)
    n, e = ts * ray[0], ts * ray[1]
    lat = s["lat"] + n / M_PER_DEG
    lon = s["lon"] + e / (M_PER_DEG * math.cos(math.radians(s["lat"])))
    alt = alt0 - ts * ray[2] + (n * n + e * e) / (2 * R_EFF)
    g = ground(lat, lon)
    below = np.nonzero(alt <= g)[0]
    if below.size == 0:
        return None
    i = below[0]
    # Linear between the last sample above and the first below
    h0, h1 = alt[i - 1] - g[i - 1], alt[i] - g[i]
    w = h0 / (h0 - h1)
    la, lo = lat[i - 1] + (lat[i] - lat[i - 1]) * w, lon[i - 1] + (lon[i] - lon[i - 1]) * w
    return {"lat": float(la), "lon": float(lo), "alt": float(ground(np.array([la]), np.array([lo]))[0]),
            "range": float(ts[i - 1] + 0.25 * w)}


def main():
    s = SCENARIO
    g0 = float(ground(np.array([s["lat"]]), np.array([s["lon"]]))[0])
    alt0 = g0 + s["agl"]
    targets = []
    for k, (u, v) in enumerate(s["pixels"]):
        hit = march(s, alt0, u, v)
        if not hit:
            sys.exit(f"pixel {u},{v} sees no ground")
        targets.append({"n": k + 1, "u": u, "v": v, **hit})
        print(f"T{k + 1}: u={u:.2f} v={v:.2f} -> {hit['lat']:.6f}, {hit['lon']:.6f}, ground {hit['alt']:.1f} m, range {hit['range']:.0f} m")

    img = Image.new("RGB", (W, H), (46, 52, 58))
    dr = ImageDraw.Draw(img)
    for x in range(0, W, 80):
        dr.line([(x, 0), (x, H)], fill=(62, 70, 78), width=1)
    for y in range(0, H, 80):
        dr.line([(0, y), (W, y)], fill=(62, 70, 78), width=1)
    try:
        font = ImageFont.truetype("DejaVuSans-Bold.ttf", 22)
    except OSError:
        font = ImageFont.load_default()
    for t in targets:
        # Pixel centres: u = 0 is the left edge of pixel 0, so the centre of the cross is at u W - 0.5
        cx, cy = t["u"] * W - 0.5, t["v"] * H - 0.5
        dr.rectangle([cx - 14, cy - 2.5, cx + 14, cy + 2.5], fill=(255, 0, 255))
        dr.rectangle([cx - 2.5, cy - 14, cx + 2.5, cy + 14], fill=(255, 0, 255))
        dr.text((cx + 18, cy - 30), f"T{t['n']}", fill=(235, 235, 235), font=font)
    img.save(os.path.join(OUT, "frame.png"))

    out = {"vehicle": {"lat": s["lat"], "lon": s["lon"], "alt": alt0, "ground": g0,
                       "roll": s["roll"], "pitch": s["pitch"], "yaw": s["yaw"]},
           "mount": s["mount"], "size": [W, H], "targets": targets}
    with open(os.path.join(OUT, "scenario.json"), "w") as fp:
        json.dump(out, fp, indent=1)
    # The encoder this ffmpeg has, as tools/rtsp-sim.py finds it
    spec = importlib.util.spec_from_file_location("rtsp_sim", os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "rtsp-sim.py"))
    sim = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(sim)
    with open(os.path.join(OUT, "scene.h264"), "wb") as fp:
        fp.write(sim.encode("h264", None, 30, ["-loop", "1", "-framerate", "30", "-i", os.path.join(OUT, "frame.png")]))
    print(f"vehicle {alt0:.1f} m AMSL ({g0:.1f} ground + {s['agl']:.0f})")


if __name__ == "__main__":
    main()
