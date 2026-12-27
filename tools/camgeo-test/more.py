#!/usr/bin/env python3
"""The rest of the CAMERA GEOLOCATION GUI test, on a running GCS (--debug-port PORT).

    python3 -I more.py PORT

Video delay, flat ground, AR / 3D / map / target views, SYS CONFIG, the error messages.
"""
import math
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import drive  # noqa: E402
import numpy as np  # noqa: E402
import scene  # noqa: E402
from drive import SC, call, get, grab, metres, rpc, script, wait  # noqa: E402

ok = True


def check(name, cond, detail=""):
    global ok
    ok &= bool(cond)
    print(f"{'PASS' if cond else 'FAIL'}  {name}  {detail}")


def newest():
    return max(get("CamGeo", "marks"), key=lambda m: m["id"])


def locate(u, v):
    n0 = get("CamGeo", "count")
    call("CamGeo.locateFrame", u, v)
    time.sleep(0.4)
    return newest() if get("CamGeo", "count") > n0 else None


def main():
    t1 = SC["targets"][0]
    script("tab 0")
    if get("Fpv", "mode") == 0:
        call("Fpv.click")
    wait("FPV stream", lambda: get("Fpv", "connected"))
    time.sleep(2)

    # ── Video delay: the frame is matched with the pose of (arrival - delay) ──
    call("SysConfig.setJsonField", "camera-geo", "latency", 3000)
    time.sleep(4)   # 4 s of the old heading in the history
    yaw_file = os.path.join(drive.WORK, "yaw.txt")
    with open(yaw_file, "w") as f:
        f.write(str(SC["vehicle"]["yaw"] + 90))
    t_turn = time.time()
    time.sleep(1.0)
    early = locate(t1["u"], t1["v"])
    e_early = metres(early, t1)
    check("delay 3000 ms, 1 s after a 90° turn: the old heading", e_early < 0.5, f"{e_early:.2f} m off T1")
    while time.time() - t_turn < 4.5:
        time.sleep(0.1)
    late = locate(t1["u"], t1["v"])
    e_late = metres(late, t1)
    check("delay 3000 ms, 4.5 s after it: the new heading", e_late > 200, f"{e_late:.0f} m off T1")
    os.remove(yaw_file)
    call("SysConfig.setJsonField", "camera-geo", "latency", 150)
    time.sleep(1.5)
    for m in (early, late):
        call("CamGeo.remove", m["id"])

    # ── Flat ground at the home altitude ──
    call("SysConfig.setJsonField", "camera-geo", "ground", "home")
    flat = locate(t1["u"], t1["v"])
    # Ground truth: the same ray down to the plane of the home (the ground under the vehicle)
    v = SC["vehicle"]
    f_, r_, d_ = scene.camera_basis(scene.SCENARIO)
    t = math.tan(math.radians(SC["mount"]["hfov"]) / 2)
    ray = f_ + r_ * (2 * t1["u"] - 1) * t + d_ * (2 * t1["v"] - 1) * t / (16 / 9)
    ray /= np.linalg.norm(ray)
    s = (v["alt"] - v["ground"]) / ray[2]
    want = {"lat": v["lat"] + s * ray[0] / 111320, "lon": v["lon"] + s * ray[1] / (111320 * math.cos(math.radians(v["lat"])))}
    e_flat = metres(flat, want)
    check("flat ground at home: on the plane", flat and flat["ground"] == "flat" and e_flat < 0.5,
          f"{e_flat:.2f} m off, ground {flat['alt']:.1f} m (home {v['ground']:.1f})")
    call("CamGeo.remove", flat["id"])
    call("SysConfig.setJsonField", "camera-geo", "ground", "terrain")

    # ── The sky: no ground, a message and no mark ──
    n0 = get("CamGeo", "count")
    call("SysConfig.setJsonField", "camera-geo", "pitch", 30)
    call("CamGeo.locateFrame", 0.5, 0.2)
    time.sleep(0.4)
    check("a click on the sky places nothing", get("CamGeo", "count") == n0, get("CamGeo", "lastText"))
    call("SysConfig.setJsonField", "camera-geo", "pitch", SC["mount"]["pitch"])

    # Two fresh marks on the picture for the views
    for tg in SC["targets"][:3]:
        locate(tg["u"], tg["v"])
    time.sleep(1)
    grab("03-camera.png")

    # ── AR: the 3D drawn over the picture ──
    call("Fpv.click")
    time.sleep(2.5)
    check("AR mode", get("Fpv", "mode") == 2)
    grab("04-ar.png")

    # ── Off: the 3D view with the marks on the terrain ──
    call("Fpv.click")
    time.sleep(1)
    n0 = get("CamGeo", "count")
    rpc("set", {"object": "scene", "property": "thirdPerson", "value": True})
    time.sleep(3)
    grab("05-3d.png")
    rpc("set", {"object": "scene", "property": "thirdPerson", "value": False})

    # ── Without video a click places nothing ──
    call("CamGeo.locateFrame", 0.5, 0.5)
    time.sleep(0.3)
    check("no video: no mark, a message", get("CamGeo", "count") == n0, get("CamGeo", "lastText"))

    # ── The map as the main view; one mark picked and made the GCS target ──
    mk = newest()
    call("CamGeo.select", mk["id"])
    call("CamGeo.setAsTarget", mk["id"])
    time.sleep(0.5)
    check("target set from a mark", get("Target", "active") and abs(get("Target", "lat") - mk["lat"]) < 1e-6,
          f"distance {get('Target', 'distance'):.0f} m")
    script("set flightView swapped true")
    time.sleep(3)
    grab("06-map.png")
    script("set flightView swapped false")

    # ── SETUP → CAMERA ──
    script("set setupPage current CAMERA")
    script("tab 2")
    time.sleep(1)
    py = get("camGeoPanel", "y")
    rpc("set", {"object": "cameraPage", "property": "contentY", "value": max(0, py - 10)})
    time.sleep(1)
    grab("07-camera.png")
    script("tab 0")
    print("\nall passed" if ok else "\nSOME FAILED")


if __name__ == "__main__":
    main()
    sys.exit(0 if ok else 1)
