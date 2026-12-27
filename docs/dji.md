---
title: DJI
nav_order: 12
description: DJI aircraft in CORV GCS through the bridge app on their controller - connecting, what each value is worth, the aircraft known and the DUML fields
---

# DJI

DJI is one of the flight stacks of CORV GCS, beside ArduPilot, INAV and Betaflight. It shows the live
telemetry of the aircraft: position and attitude on the HUD and in the 3D
view, speed, battery, home point, flight mode, wind and the aircraft's own warnings. It is recorded
as a `.tlog` like any other flight, replays in LOG REPLAY, and can be mirrored to another program
from **SETUP → TELEMETRY FORWARD**.

**The link only listens.** The GCS has no code that makes a DJI frame and never writes to this link:
no arming, modes, missions or parameters. The aircraft is flown from its own controller, and the
command bar is greyed out.

{: .warning }
> Checked against the recording of one real flight of an Air 3S with an RC Pro 2 (December 2026), not
> yet used live over many. The layouts not confirmed there come from public sources that tested other
> DJI models ([below](#fields)). Compare with DJI Fly before relying on any number.

## What you need

- A DJI aircraft, checked on an Air 3S with an **RC Pro 2**, and DJI Fly running: no aircraft data without it.
- The bridge app (*DJI MAVLink Bridge*, repository Dji-mavlink) on the controller, with **passive
  capture** switched on.

## Connect

In **SYS CONFIG → FLIGHT STACK**, *DJI · telemetry only* pre-selects the link, greys out the
pages that need an autopilot and sets the LIDAR page on the aircraft's obstacle map. Then **SETUP → COMMS → CONNECTION**:

| CONNECTION TYPE | On the controller | On the PC |
|-----------------|-------------------|-----------|
| **DJI Bluetooth / serial** | Pair the PC, switch on the Bluetooth serial port in the app | **Windows**: add an *outgoing* COM port towards "DUML Serial" in the Bluetooth settings, then SCAN. **Linux**: run the bridge script below and write its port in **OR PORT PATH** |
| **DJI USB (ADB)** | USB debugging on, cable connected, the app open (2.8 or later) | Android platform-tools (`adb`) installed, then CONNECT: the GCS runs `adb forward` by itself |
| **DJI Wi-Fi (UDP)** | Write the PC's address in the app, `192.168.x.x:14651` | CONNECT; the firewall has to let UDP 14651 in |

```bash
# Linux, Bluetooth: makes the serial port /tmp/ttyDUML0
python3 pc-bridge/usb_mavlink_serial_bridge.py --bluetooth AA:BB:CC:DD:EE:FF --create-linux-pty /tmp/ttyDUML0
```

The Bluetooth link is a classic serial port (SPP), not Bluetooth Low Energy. It transmits on 2.4 GHz:
set the DJI video link to 5.8 GHz where that is allowed.

**The USB cable is the better link**: no radio at 2.4 GHz beside the one to the aircraft, and the live view
comes over it too.

### Live view over USB {#live-view}

The picture of the camera alone, **without the figures and buttons of DJI Fly**, is its live stream, sent to the
GCS over the cable instead of to a web site:

1. With the cable connected and USB debugging on, press **FPV** (or switch on PEOPLE AND VEHICLES). The GCS says
   that it is waiting for the stream.
2. In DJI Fly, **Transmission → Live Streaming Platforms → RTMP**, write `rtmp://127.0.0.1:1935/live/dji` and
   start the stream. If it asks for a key by itself, the address is `rtmp://127.0.0.1:1935/live` and the key `dji`.

- In this order: DJI Fly gives an error when nobody answers, and does not try again by itself. Once started,
  the stream stays up when the FPV view is closed and opened again.
- An Air 3S with an RC Pro 2 sent 1280 × 720 at 60 pictures a second, H.264 (December 2026).
- `127.0.0.1` is right: the cable (`adb reverse`) brings that address of the controller to the PC, with no
  network. The GCS takes the stream from its own computer only. The sound in it is not used.
- The stream comes later than the telemetry: set **VIDEO DELAY** in
  [SETUP → CAMERA → CAMERA GEOLOCATION](setup.md#camera-geolocation).
- **SETUP → CAMERA → FPV CAMERA STREAM → SOURCE** is on *DJI Fly live stream (USB)*, with the telemetry or without. *DJI controller screen (USB)* is the way of versions up to
  2.2.3: nothing to start in DJI Fly, which has to stay in front, but **its figures and buttons are on the picture**.
  Of the 16:10 screen of the RC Pro 2 the status bar and the bands of photo mode are cut away.
- The GCS looks for `adb` in the `PATH`, in `adb` next to the program and in the Android SDK.
- Nothing is sent to the aircraft.

## Beside other vehicles

A DJI link can stay open together with ArduPilot and INAV ones, and is picked in the **SYS ID** selector
like the others. DJI aircraft have no MAVLink system id: the GCS gives each the first one free **from 101**.
Several controllers can send to the same UDP port: each address is an aircraft of its own.

## Aircraft

The GCS tells the model from the telemetry and writes it beside AUTOPILOT on the SETUP page. The protocol is the same over
the generation, the aircraft differ in gimbal and cameras: what the telemetry does not say is in one table,
`libs/link/dji/DjiAircraft.cpp`, a row each. For now only the **Air 3S** has its figures: the ends of the
gimbal's travel and the focal length of its long camera. The other models in it (Mavic 3, Air 3, Mini 4 Pro, Mavic 4
Pro…) are known by name only: their gimbal has no ends drawn, and nothing of them was tried.

## What to know when reading it

- **Altitude** is the height above take-off, which DJI measures well, added to the elevation data at the
  take-off point: the altitude DJI gives that point can be tens of metres off, and is used only where
  there is no elevation data. **SYS CONFIG → ALTITUDE OFFSET** corrects what is left.
- The **gimbal** shows beside the rotor load: red at the ends of its travel, for an Air 3S −90° and +60° of
  tilt and 27° of pan each way (DJI's data sheet; the pan only follows the aircraft, the pilot does not
  command it).
- **FRAME PREVIEW** (GCS OPTIONS) draws the edge of the picture on the ground. The camera in
  use and its zoom come from the aircraft: the line under the switch says which (*WIDE · 1.8×*, *TELE · 3.0×*,
  counted as DJI Fly does) and the picture on the ground follows, 4:3 in photo mode and 16:9 in video. Where they do not come, the zoom is typed
  in there, 1 to 9.
- **Points on the picture**: with the FPV stream on, a click on it
  [marks the ground](flight-screen.md#locating-points-on-the-picture), along the gimbal's direction and with
  the camera's own angle of view.
- **ROTOR LOAD** shows the four motors, from the flight log the aircraft sends along with its telemetry:
  the arc is the share of full voltage each motor gets (about 30–37% in hover on an Air 3S), the number
  its RPM. While the log does not come, a gauge of the electric power takes their place.
- **LIDAR** can draw the aircraft's obstacle map: [below](#obstacle-map).
- The **LiDAR** cell is the distance of the ground read by the infrared sensor under the aircraft, up to about
  7.5 m (8 m on DJI's data sheet). *NO CONTACT*: it sees no ground, being too high, or no longer sends anything.
  **SENSORS → DISTANCE AND FLOW** has it as *DOWN*, beside *UP*, the distance of what is overhead.
- **Airspeed** repeats the ground speed: the aircraft has no airspeed sensor.
- **Satellites**, HDOP, VDOP and the accuracies come with the flight log: until it comes, or on a drone that
  does not send it, satellites and HDOP show `--`.
- The **LINK** cell has the quality of the radio link in percent, with the bars of DJI Fly.
- The aircraft DJI's **AirSense** receives are on the map and in TRAFFIC, with the others.
- **ARMED** means the motors are turning.
- The **mode** is the flight controller's own: *GPS* is DJI Fly's N, *SPORT* its S.

| Message | Meaning |
|---------|---------|
| No data from DJI … in 5 s | Port open, nothing arriving: passive capture or the Bluetooth serial port is off in the app |
| DJI controller connected, no aircraft data | Frames arrive, but not the flight controller's: start DJI Fly, switch the aircraft on |
| DJI telemetry in a layout this version does not know | The aircraft's frames do not match the tables below: nothing is shown rather than wrong values |

In the last case the debug log has, every 10 s, the commands heard with their count and length
(`03:43 x98 85B, …`), and the bridge app keeps a capture (`capture_*.ndjson`). Those are what it takes
to add the layout. A capture holds your position and serial numbers: do not publish it.

## EKF, sensors and vibration

The aircraft's flight log also has what its navigation filter and its sensors read. They are on the left
edge of the flight view, **EKF STATUS** and **SENSORS**.

**DJI sends no variances and no innovations**, so there is no OK / HIGH / BAD here. The EKF STATUS charts are:

| Chart | What it shows | On the flight it was checked on |
|-------|---------------|------------------|
| **EKF − SENSORS** | The filter less its sensors, worked out by the GCS: speed and horizontal position against the GNSS, height against the barometer. The filter counts from a zero of its own, so the horizontal distance is the one built up since the link came up | Speed under 0.15 m/s nearly always, position within 1 to 2 m, height 1 to 2 m |
| **GPS ACCURACY** | The receiver's accuracies; FIX, SATS, HDOP and VDOP above | 0.5 m and 0.3 m in the air, HDOP 0.5, VDOP 0.8 |
| **GYROSCOPE BIAS** | What the filter takes off the gyroscopes; VIBE above | Under 0.1 °/s |

*GROUND SENSOR* in the header: the filter is using the distance of the ground below. It goes off above some
15 m and comes back under 11: no fault.

- The **vibration** is computed from the accelerometer as ArduPilot does, but the aircraft smooths it and sends
  15 samples a second: some hundredths of m/s² in hover, up to 1 in a brisk manoeuvre. Compare one flight with
  another; 30 and 60 m/s² are for ArduPilot.
- The **pressure** is not sent: it is worked back from the barometric altitude.
- The **compass** is raw and its scale approximate, told from the strength of the Earth's field.
- **INTERFERENCE** is the receiver's own indicator, 0 to 255, and **SIGNAL** the mean of the satellites in use.

## Obstacle map

In flight an Air 3S sends, ten times a second, the distance of the nearest obstacle in 72 directions
around it. **SETUP → TOOLS → LIDAR → SOURCE → DJI aircraft** turns it into a point cloud, with the same
map, colours, **CLEAR MAP** and **SAVE MAP .PLY** as a Livox.

- It is the map DJI makes from its cameras and its LiDAR, at the height of the aircraft: not the points of
  the LiDAR. One turn gives one slice; change height to add others. The ground below the aircraft is added
  as it flies over it, within the 7.5 m of the sensor below, and so is what is overhead.
- **READINGS THAT HAVE TO AGREE**, 5: one reading can be wrong, and half of the 25 cm cells of a flight are seen
  only once. A point is the mean of its zone, and is kept when this many, a fifth of a second apart at least, have
  fallen in it or right beside it. Of the ground below, which the aircraft flies on from, it is the mean of five
  readings in a row, if four of them agree within 40 cm. 1 keeps every reading, as it comes.
- **Attitude**: the map round the aircraft comes already levelled, so only the heading turns it. The distance
  below is not stretched by a tilt either: on the recorded flights it stayed the height over the ground up to
  some 20°, where a beam fixed to the aircraft would have read 6% more. Where on the ground it was taken is
  less sure, so over 10° of tilt the points below and above are left out.
- **DIRECTIONS → Field of the LiDAR only** keeps the 60° ahead that the LiDAR looks at, and drops the rest and
  the ground. The aircraft does not say which sensor saw what: ahead too its cameras take part, though in the
  dark, when it reports its cameras as unavailable, what is left there is mostly the LiDAR's.
- **DRAW ONLY WHILE TURNING SLOWER THAN**, 10 °/s: the map and the heading reach the GCS up to some tenths of a
  second apart, and in a turn at 60 °/s a tenth is 6°. Above that, and for 0.4 s after, nothing is drawn and the
  strip says so (no message comes up for it). Turn slowly, or in steps, to map all around. 0 draws always.
- Directions are 5° apart: about 0.9 m at 10 m. The farthest obstacle seen so far was at 23 m.
- Over a lit scene it is better: in the dark the aircraft itself says its sensing is reduced.
- The mount, the lever arm and MIN RANGE are of the Livox and are not applied. The EKF is not
  asked for, as DJI does not say its state, and HDOP only while the aircraft sends it.

### As a 3D mesh

**DRAW AS**, in the same page, or the last button of the LIDAR strip on the flight screen: *Points*, *3D mesh*,
or both. The map has one height at a time, so the mesh is made for what is mostly round an aircraft, fairly
regular surfaces: fronts, pitched roofs, ground.

- **Zones**: the returns of a 30 cm cell are averaged into one patch of surface, used when it and those beside it
  have 6 readings. A patch that the aircraft later sees through is taken away.
- **One height** gives an upright strip, 30 to 60 cm high, all around.
- **More heights** are joined when they are up to 2.2 m apart along the surface, with the slope they show: upright for a
  front, inclined for a roof. Never past the edge of what was seen.

![A flight along a wall: the points of the obstacle map, and the mesh of version 2.2 made from them](images/dji-mesh.jpg)

![The mesh of version 2.2 and the points on the synthetic terrain](images/dji-mesh-terrain.jpg)

- It is made from what is 0.5 to 25 m away, all around, and from the ground read by the infrared sensor below.
  Ahead the LiDAR takes part, at the sides and behind only the cameras: in poor light set **MESH FROM A FIELD OF**
  to 50°.
- Nothing measured while it yaws faster than 10 °/s, nor for 0.4 s after, whatever limit is set for the points.
- So fly round the object **in straight sides, nose to it**, at 1 to 2 m/s and 3 to 5 m away, stop to turn at the
  corners, and go round again every 0.5 m of height, up to above the ridge. At 1 m a front still closes; a roof of 30°
  has passes 2 m apart along it, the most that is joined.
- Hedges and trees are no regular surface: they come out as ragged pieces.
- **MESH CELL**, 0.3 m, is the size of the patches, and **MIN SAMPLES**, 2, how much they must have been seen, three
  readings counting one. Changing them, or switching to the mesh in flight, makes it again from the returns kept
  since CLEAR MAP.
- **MESH COLOR**: height, on the scale of the points, distance from the vehicle, roughness, or grey lines.
- It keeps the 2 048 chunks of 16³ voxels nearest the aircraft. SAVE MAP .PLY saves the points, not the mesh.

Tried on a simulated flight round a house of 8 x 10 m with a 30° roof, with noise, wrong readings and a drifting
position: with a pass every 0.5 m walls and roof came out within some 10 cm, the walls typically 3 to 7° off their slope
and the roof 15 to 17°, more at the ridge and the eaves. Not yet on a real flight round a building.

{: .warning }
> A picture of what was seen, not a warning system: an empty direction means that nothing was detected
> there, not that nothing is there.

## Try it without the drone

`tools/dji-sim.py` in the source stands in for the bridge, with a simulated Air 3S or a capture:

```bash
tools/dji-sim.py --pty /tmp/ttyDUML0                        # then DJI Bluetooth / serial
tools/dji-sim.py --tcp 14650 --replay capture_2026….ndjson  # then DJI USB
```

## Looking for a value

DJI Fly shows things whose place in the stream is not known. `tools/dji-find.py`
looks for them in a capture of the bridge app:

```bash
tools/dji-find.py capture.ndjson              # the commands heard, their length and rate
tools/dji-find.py capture.ndjson --find zoom  # the fields that follow the zoom
```

For the second, on the ground and with the propellers off, set the zoom to 1, 2, 3 and 5 and at each step
press the marker of the app with the text `zoom 1`, `zoom 2`…, about five seconds each. It lists the fields
that are always the same multiple of the number, or of its inverse as a focal length or an angle would be.

## In the code

DJI is a family of vehicles like the others, in four tables and one class:

| What | Where |
|------|-------|
| The protocol, made into MAVLink: `DumlParser`, `DjiSession` behind the `ProtocolSession` interface it shares with `MspSession` (INAV, Betaflight) | `libs/link/dji/` |
| The kinds of link: name, medium, port proposed | `libs/link/LinkTypes.cpp` |
| The aircraft | `libs/link/dji/DjiAircraft.cpp` |
| What the vehicle does and tells: takes no commands, smooths its accelerometer, its height counts from the take-off point | `libs/vehicle/Ecosystem.cpp` |
| The flight stack of SYS CONFIG: which pages and mission features, and why not | `libs/mission/Platforms.cpp` |

The interface asks these tables and not who made the vehicle. In a recording a DJI aircraft is told by the mode
number (`0x444A0000` added) and its model by AUTOPILOT_VERSION (vendor `0x2CA3`, product = aircraft type).

## Fields

DJI does not publish this protocol (DUML). The layouts below are facts gathered from public research;
the code was written from them, without taking any of theirs. Values are little endian; offsets are
bytes of the payload.

How far each is confirmed:

- **A** — seen on an Air 3S with an RC Pro 2.
- **B** — checked by others on a drone of the same generation, or on many flight logs.
- **C** — documented, not confirmed on recent drones.

### `03:43` flight state, about 10 Hz

| Offset | Type | Field | MAVLink | |
|-------:|------|-------|---------|---|
| 0, 8 | f64 | Longitude, latitude, radians; zeros without a fix | GLOBAL_POSITION_INT, GPS_RAW_INT | B |
| 16 | i16 | Height above take-off, 0.1 m | GLOBAL_POSITION_INT | B |
| 18, 20, 22 | i16 | Speed north, east, down, 0.1 m/s | GLOBAL_POSITION_INT, VFR_HUD | B |
| 24, 26, 28 | i16 | Pitch, roll, yaw, 0.1° | ATTITUDE | B |
| 30 | u8 | Bits 0–6 flight mode, bit 7 controller signal lost | HEARTBEAT | B |
| 32 | u32 | State: `0x04` in the air, `0x08` motors on, `0x200` battery: return, `0x400` battery: land, `0x8000` GNSS in use, `0x10000` compass error, `0x08000000` motor blocked, `0x10000000` not enough thrust | HEARTBEAT, SYS_STATUS, STATUSTEXT | B |
| 36 | u8 | Satellites (frames up to 55 bytes), or a signal level 0–5 (85 bytes) | GPS_RAW_INT | B |
| 37 | u8 | Why it takes off, returns or lands by itself | STATUSTEXT | B |
| 38 | u8 | Why the motors do not start | SYS_STATUS (pre-arm), STATUSTEXT | B |
| 48 | u8 | Aircraft type, 105 = Air 3S | AUTOPILOT_VERSION, STATUSTEXT | B |
| 63, 64 | u8 | Wind, 0.1 m/s, and the eighth it comes from, 1 = north | WIND | B |
| 69 | u8 | Satellites (73-byte frames) | GPS_RAW_INT | B |

Byte 40, the battery charge on drones up to 2019, is a counter on recent ones and is not read.
The other bits of the state word are left out: the sources disagree on their order.

### `03:44` home point, about 2 Hz

| Offset | Type | Field | MAVLink | |
|-------:|------|-------|---------|---|
| 0, 8 | f64 | Longitude, latitude, radians | HOME_POSITION | B |
| 16 | f32 | Altitude above sea level, 0.1 m | HOME_POSITION | B |
| 20 | u16 | Bit 0: home point recorded | | A |
| 22 | u16 | Return height, m | STATUSTEXT | B |

### `0D:02` battery, about 1 Hz

A reply, unlike a push, has a status byte first: every offset moves by one.

| Offset | Type | Field | MAVLink | |
|-------:|------|-------|---------|---|
| 1 | i32 | Voltage, mV | SYS_STATUS, BATTERY_STATUS | B |
| 5 | i32 | Current, mA | SYS_STATUS, BATTERY_STATUS | B |
| 9, 13 | u32 | Capacity when full, capacity left, mAh | BATTERY_STATUS | B |
| 17 | i16 | Temperature, 0.1 °C | BATTERY_STATUS | B |
| 19 | u8 | Cells | BATTERY_STATUS | B |
| 20 | u8 | Charge, % | SYS_STATUS, BATTERY_STATUS | B |

### Others

| Command | Content | MAVLink | |
|---------|---------|---------|---|
| `0D:03` | Index, number of cells, then a u16 in mV per cell | BATTERY_STATUS | B |
| `03:51` | Flight time left (0, u16 s), voltage (24, u16 mV), charge (26, %): the last two only while `0D:02` is missing | BATTERY_STATUS | C |
| `0D:01` | Design capacity (1, u32 mAh), charge cycles (5, u16); a status byte first in a reply | SMART_BATTERY_INFO | B |
| `04:05` | Gimbal pitch, roll from the horizon, yaw from the north (0, 2, 4, i16 0.1°). In the 49-byte frame that yaw is the gimbal's own and stands 2 to 9° off the aircraft's, differently at every flight: the pan is taken from its joint (8, i16 0.1°, A) and added to the aircraft's heading; byte 10 the axes at their end: `0x01` pitch, `0x02` roll, `0x04` yaw | GIMBAL_DEVICE_ATTITUDE_STATUS | C |
| `02:87` | 35 mm equivalent of the camera in use, tenths of mm: widest, longest, now (23, 25, 27, u16): 240–696 the wide camera, 720–2160 the tele, which is of 70 mm. Checked against the size of sensor in `02:8A` | CAMERA_FOV_STATUS, CAMERA_SETTINGS | A |
| `02:8A` | Width and height of the sensor in use (0, 4, u32 µm), photo or video (8, u32), focal length (12, u32 µm): the angle of view and the shape of the picture, 4:3 in photo mode and 16:9 in video. Without it 16:9 | CAMERA_FOV_STATUS | A |
| `02:80` | Taking a picture (0, bit 3), recording (0, bits 6–7), photo or video (4), memory and what is free of it (5, 9, u32 MiB), seconds recorded (29, u16) | CAMERA_CAPTURE_STATUS, STORAGE_INFORMATION | A |
| `02:84` | File just saved: kind (0 JPG, 1 DNG, 3 MP4), number (19, u16). Once for each picture, with the aircraft's position | CAMERA_IMAGE_CAPTURED | A |
| `09:08` | Quality of the radio link, % (bits 0–6), each direction by itself (bit 7; which is which is not confirmed). It goes by the five bars of DJI Fly: 15, 30, 55, 70, 90. The worse of the two is the one shown | RADIO_STATUS, SYS_STATUS | A |
| `09:75`, `51:04` | The bars, 0 to 5 (0 and 3), while `09:08` does not come | RADIO_STATUS | A |
| `06:AE` | Sticks: roll, pitch, throttle, yaw, gimbal and zoom wheels (5 to 15, u16, 364–1684 round 1024), Sport / Normal / Cine switch (2, bits 0–1) | RC_CHANNELS | A |
| `11:08` | AirSense: number of aircraft (1), then 26 bytes each: ICAO code (0, 6 characters), latitude, longitude (8, 12, i32 1e-6°), heading (16, u16 0.1°), altitude (18, i16 m), speed (20, u16 m/s). No callsign | ADSB_VEHICLE | A |
| `02:81` | Optical and digital zoom (87, 89, u16, hundredths), only in frames of 91 bytes: the one layout published, from older cameras | CAMERA_FOV_STATUS | C |

### `24:08` obstacle map, 10 Hz, in flight

| Offset | Type | Field | MAVLink | |
|-------:|------|-------|---------|---|
| 2 | u16 | Distance of what is overhead, mm; 60000 = nothing seen. Read from 0.6 to 4.7 m, not yet against a ceiling of known height | DISTANCE_SENSOR, up | A |
| 4 | u16 | Distance of the ground below, mm; 60000 = out of range. Up to some 7.5 m it repeats the sensor of `0x0010`; past that it goes on up to 24 m with something else, probably the cameras, seen 4.8 m off: not used | DISTANCE_SENSOR, down, while `0x0010` does not come | A |
| 6 | u16 | Number of directions, 360 | | A |
| 8 | u16 × 360 | Distance per degree, mm, clockwise from the nose; 60000 = nothing seen. Equal over 5° round each multiple of 5 | OBSTACLE_DISTANCE | A |

Checked on the recording: over a full turn the obstacles keep their place on the ground, a flat wall stays
flat and at the same bearing from four headings, and moving back 0.6 m lengthens the distance ahead and
shortens the one behind.

### `03:D7`, `03:8F` flight log

Three bytes, then records one after the other: `0x55`, length (u16), CRC-8 of those three bytes, type (u16),
clock (u32), data XORed with the low byte of the clock, CRC-16 of the whole record. The CRCs are those of
DUML. Type `0x276A` has the four motors, about 15 times a second, 43 bytes each, in the order front right,
front left, rear left, rear right:

| Offset | Type | Field | MAVLink | |
|-------:|------|-------|---------|---|
| 7 | i16 | Speed, RPM | ESC_TELEMETRY_1_TO_4 | A |
| 9 | u16 | Voltage, 0.01 V | ESC_TELEMETRY_1_TO_4 | A |
| 11 | u16 | Temperature, 0.1 °C | ESC_TELEMETRY_1_TO_4 | A |
| 15 | i16 | Output, 32767 = full voltage | SERVO_OUTPUT_RAW, 1000–2000 | C |

The other types read. The names are those that public tools give to the records of older drones; the fields were
checked on the recording, against each other and against the telemetry.

| Type | Content | MAVLink | |
|------|---------|---------|---|
| `0x0010` | The infrared sensor under the aircraft, in the record of the old ultrasonic one: distance (0, u16 mm; 65535 without one), valid (2, u8), a counter at 20 Hz (3, u8), of which the log has every second or fourth | DISTANCE_SENSOR, down | A |
| `0x0800`, `0x0801` | The two inertial units, 5 and 15 Hz: barometric altitude (16, f32 m), acceleration (20, 3 × f32 g), turn rate (32, 3 × f32 rad/s), compass (100, 3 × i16, reversed, about 33 per µT), temperature of the unit and of the barometer (106 and 110, i16, 0.01 °C) | SCALED_IMU, SCALED_IMU2, SCALED_PRESSURE, VIBRATION | A |
| `0x0811` | Flags of the filter (52, u16): `0x00C0` the distance of the ground is in use | NAMED_VALUE_FLOAT `EKF_GROUND` | A |
| `0x0830` | GNSS receiver, 5 Hz: longitude, latitude (8, 12, i32 1e-7°), speed (20, 3 × f32 cm/s), HDOP and PDOP (32, 36, f32, hundredths), fix (40, f32), accuracies (44, 48, f32 mm; 52, f32 cm/s), satellites (64, u16). VDOP from the other two | GPS_RAW_INT | A |
| `0x083C` | Interference indicator (16, u8) | NAMED_VALUE_FLOAT `GNSS_JAM` | C |
| `0x0840` | A byte per satellite: signal in dB-Hz, bit 7 in use | NAMED_VALUE_FLOAT `GNSS_CN0`, the mean | A |
| `0x08A3` | The filter, 1 Hz: position and speed north, east, down (0 and 12, 3 × f32), gyroscope bias (40, 3 × f32 rad/s), accelerometer bias (52, 3 × f32 g, C) | DEBUG_VECT `EKF_DIFF`, `EKF_GBIAS`, `EKF_ABIAS` | A |
| `0xCE30` | Processor load (0, u32, 0.01 %), every 5 s | SYS_STATUS | C |

`00:10` is a text with the temperatures; the highest of `e3`, the main processor, goes in MCU_STATUS.

The order of the motors was told from which of them speed up when the aircraft rolls, pitches and yaws.

The mode number goes in the heartbeat's `custom_mode` with `0x444A0000` added, so a recorded flight
keeps DJI's mode names.

### Sources

- [o-gs/dji-firmware-tools](https://github.com/o-gs/dji-firmware-tools): the frame format and the
  Wireshark dissectors, from the Phantom 3 to the Mavic.
- [lvauvillier/dji-log-parser](https://github.com/lvauvillier/dji-log-parser): the same records in the
  flight logs, up to the drones of 2025, with the Air 3S among the known types.
- [YStreamer, pull request 9](https://github.com/YLabs-FPV/YStreamer/pull/9): flight state, home point
  and battery checked live on an Avata 2 (73 bytes) and a Neo 2 (85 bytes).
- [danusha2345/dji-mavic4-battery-tester](https://github.com/danusha2345/dji-mavic4-battery-tester):
  the battery messages, read from a Mavic 4 battery.
- [danusha2345/SkylabFCCfree](https://github.com/danusha2345/SkylabFCCfree), change log only: that
  port 40009 of the RC Pro 2 carries the telemetry of an Air 3S, `03:44` included.
- [sworrl/GlassFalcon](https://github.com/sworrl/GlassFalcon): the flight state on a Mavic 2.
