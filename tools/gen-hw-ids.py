#!/usr/bin/env python3
"""The names behind ArduPilot's numbers, for SETUP -> FUNCTIONAL VIEW:
resources/params/hw-ids.json with the sensor chips of the device ids
(COMPASS_DEV_ID, INS_ACC_ID, BARO1_DEVID, ARSPD_DEVID) and the boards of
AUTOPILOT_VERSION.board_version.

    tools/gen-hw-ids.py ~/ardupilot [revision]

Read from the ArduPilot tree at that revision (origin/master by default), not
from its working copy, so the additions of a fork stay out: the enums of the
sensor back ends and Tools/AP_Bootloader/board_types.txt.
"""
import json
import pathlib
import re
import subprocess
import sys

ENUMS = {
    "compass": ("libraries/AP_Compass/AP_Compass_Backend.h", "DevTypes"),
    "imu": ("libraries/AP_InertialSensor/AP_InertialSensor_Backend.h", "DevTypes"),
    "baro": ("libraries/AP_Baro/AP_Baro_Backend.h", "DevTypes"),
    "airspeed": ("libraries/AP_Airspeed/AP_Airspeed_Backend.h", "DevType"),
}
PREFIXES = re.compile(r"^(DEVTYPE_)?(ACC_|GYR_|INS_|BARO_)?")
# Not in the enum any more, or one entry for several chips
EXTRA = {"compass": {0x19: "LIS2MDL"}}
NAMES = {"HMC5883_OLD": "HMC5883", "RM3100_2": "RM3100", "AK09916": "AK0991x", "UAVCAN": "DroneCAN", "SERIAL": "External AHRS",
         "ZEROONE_FPGA_SCH16T": "SCH16T"}


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    tree = pathlib.Path(sys.argv[1]).expanduser()
    rev = sys.argv[2] if len(sys.argv) > 2 else "origin/master"

    def show(path):
        return subprocess.run(["git", "-C", tree, "show", f"{rev}:{path}"], check=True, capture_output=True, text=True).stdout

    out = {}
    for kind, (path, enum) in ENUMS.items():
        text = re.sub(r"//.*|/\*.*?\*/", "", show(path), flags=0)
        body = re.search(r"enum\s+(?:class\s+)?" + enum + r"\b[^{]*\{(.*?)\}", text, re.S).group(1)
        table = {}
        for name, value in re.findall(r"(\w+)\s*=\s*(0x[0-9A-Fa-f]+|\d+)", body):
            name = PREFIXES.sub("", name)
            table[int(value, 0)] = NAMES.get(name, name)
        table.update(EXTRA.get(kind, {}))
        if len(table) < 10:
            sys.exit(f"{path}: only {len(table)} entries, has the enum changed?")
        out[kind] = {str(k): table[k] for k in sorted(table)}

    boards = {}
    for line in show("Tools/AP_Bootloader/board_types.txt").splitlines():
        m = re.match(r"\s*(\w+)\s+(\d+)\b", line.split("#")[0])
        if not m:
            continue
        name = re.sub(r"^(TARGET_HW|AP_HW|EXT_HW)_", "", m.group(1))
        names = boards.setdefault(int(m.group(2)), [])
        if name not in names:
            names.append(name)
    out["boards"] = {str(k): " / ".join(boards[k][:3]) for k in sorted(boards)}

    commit = subprocess.run(["git", "-C", tree, "rev-parse", "--short=10", rev], check=True, capture_output=True, text=True).stdout.strip()
    target = pathlib.Path(__file__).resolve().parent.parent / "resources/params/hw-ids.json"
    target.write_text(json.dumps({"source": f"ArduPilot {commit}", **out}, indent=0, ensure_ascii=False) + "\n", encoding="utf-8")
    print(target, {k: len(v) for k, v in out.items()})


if __name__ == "__main__":
    main()
