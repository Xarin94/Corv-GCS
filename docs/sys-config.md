---
title: GCS settings (SYS CONFIG)
nav_order: 10
description: Every SYS CONFIG panel field by field — flight stack, navigation, rotor load, stream rates, 3D view, HUD fields, camera stream, camera geolocation, airspace (ADS-B, geo zones), battery gauge, offline download, FFT from logs, application (language, debug log)
---

# GCS settings (SYS CONFIG)

The **SYS CONFIG** tab holds the settings of the ground station itself — what it shows and how — as
opposed to [SETUP](setup.md), which configures the vehicle. Everything here is remembered between
sessions on this computer, except where noted. One panel writes to the vehicle: **MAVLINK STREAM
RATES**.

![SYS CONFIG](images/sysconfig.jpg)

The page is three columns, one theme each, read top to bottom:

| VEHICLE & LINK | DISPLAY | DATA & TOOLS |
|----------------|---------|--------------|
| [FLIGHT STACK](#flight-stack) — ArduPilot, INAV or Betaflight | [3D VIEW](#3d-view) — model, terrain, light, quality and range | [AIRSPACE](#airspace) — ADS-B traffic, UAS geo zones |
| [NAVIGATION](#navigation) — absolute (GPS) or relative position | [HUD DATA FIELDS](#hud-data-fields) — the six data cells of the FLIGHT card | [BATTERY GAUGE](#battery-gauge) — cells and voltage per cell for the percentage |
| [ROTOR LOAD](#rotor-load) — the motor output schematic | [FPV CAMERA STREAM](#fpv-camera-stream) — the FPV video address | [OFFLINE DATA DOWNLOAD](#offline-data-download) — imagery and elevation ahead of time |
| [MAVLINK STREAM RATES](#mavlink-stream-rates) — how often the vehicle sends each group | [CAMERA GEOLOCATION](#camera-geolocation) — the fixed camera, for points located on the picture | [FFT FROM LOGS](#fft-from-logs) — resolution of the spectra computed from a `.bin` |
| | [SAR SURVEY](#sar-survey) — the ground already searched, marked on the terrain | [APPLICATION](#application) — language, debug log |
| | | [UPDATES](#updates) — the check for a new version |

Every row is a label on the left and its control on the right; a note under the rows says what is
not obvious from the name.

---

## FLIGHT STACK

| Field | |
|-------|---|
| **ENVIRONMENT** | *ArduPilot · Copter / Plane / Rover*, *INAV · waypoint missions over MSP*, *Betaflight · acro, no navigation*, *DJI · telemetry only*. Decides the link protocol suggested, which SETUP pages are available and which mission features can be planned. |
| **SUGGESTED LINK** | The connection type and baud rate that go with it (MAVLink serial 57 600, MSP serial 115 200). Choosing a stack pre-sets them on SETUP → CONNECTION; a live link is never touched. |

The note underneath says what changes: the SETUP pages the stack cannot use are greyed out, with the
reason in their tooltip, and on Betaflight, which has no navigation, and DJI, which is only listened
to, the FLIGHT PLAN tab too. Details in
[Getting started → choose the flight stack](getting-started.md#choose-the-flight-stack).

## NAVIGATION

<p align="center"><img src="images/syscfg-navigation.png" width="360" alt="NAVIGATION panel"/></p>

| Field | |
|-------|---|
| **POSITION** | *GPS · absolute, map and terrain* (default) or *Relative · no GPS, plane at zero* — for a vehicle that has never had a GPS: a ROV, a flight with no GNSS. The 3D view then shows no terrain, imagery or traffic but a grid on zero, the mini-map no map, and the position box the velocity (VX · VY · VZ) instead of latitude and longitude. |
| **VELOCITY SOURCE** | What the GCS dead-reckons on when the vehicle sends no local position of its own: *Auto*, *Airspeed + heading*, *Ground speed + heading*, *EKF velocity*. |
| **WATER (DEPTH SENSOR)** | *Fresh* (997 kg/m³) or *Sea* (1 025 kg/m³) water, to turn a sub's pressure into depth. |
| **ESTIMATE** + **RESET ESTIMATE** | Where the position comes from right now; RESET ESTIMATE starts the relative position and its track again from zero. |

Everything about the relative mode — what it draws, the dead reckoning, what ArduPilot sends without
GPS — is in [navigation without GPS](3D-NAVIGATION.md#5-navigation-without-gps).

## ROTOR LOAD

<p align="center"><img src="images/syscfg-rotor-load.png" width="300" alt="The ROTOR LOAD panel"/></p>

The schematic at the bottom right of the flight screen, each motor coloured by its output, and the
FLAPS indicator over it when the vehicle has flaps or flaperons. On a sailboat, the wing and rudder dials (see [flight screen](flight-screen.md#rotor-load)).

| Field | Default | |
|-------|---------|---|
| **SCHEMATIC** — *Show rotor load schematic* | on | The same switch as **SHOW ROTOR LOAD** in the side panel. |
| **FRAME** | AUTO (servo outputs, MAV_TYPE) | Or force: sailboat (wing + rudder), helicopter (RPM, collective, tail), single rotor (plane / heli), tricopter, quad, hexa, octo, deca, dodeca. AUTO draws the motors the outputs are assigned to (`SERVOn_FUNCTION`), and the vehicle type until those are known; it picks the sailboat dials for a Rover with `SAIL_ENABLE` or a MastRotation output. The servo parameters are read from the vehicle only while the schematic is on. |
| PWM SCALE · **MOTORS OFF (MIN)** | 1000 | The PWM at which the gauges read empty. |
| **FULL (MAX)** | 2000 | The PWM at which they read full. |
| **GREEN ABOVE** | 1100 | Below it a motor reads **blue** (stopped). |
| **ORANGE ABOVE** | 1500 | |
| **RED ABOVE** | 1700 | A motor in the red for long is near its limit: no control margin left on that arm. |
| SINGLE ROTOR & SAIL · **MAIN ROTOR CHANNEL** | 3 | For a plane or helicopter, the output shown as the main rotor: ArduPlane throttle = 3, heli RSC = 8. |
| **RUDDER MAX (DEG)** | 35 | Sailboat: the rudder angle at full steering (`SERVOn_MIN` / `_MAX` of the rudder output). A property of the boat, not an ArduPilot parameter (AutoSail: 35). |

| ROTOR RPM · **SOURCE** | AUTO | Where the speed of a helicopter's rotor, or of a single propeller, comes from: AUTO (RPM sensor 1, then 2, then the ESC on the rotor's output), RPM sensor 1 or 2 (`RPM1_TYPE`, `RPM2_TYPE`), ESC / CAN bus, off. |
| **GEAR RATIO (MOTOR : ROTOR)** | 1 | Turns of the ESC's motor for one turn of the rotor. A sensor has its own scale (`RPM1_SCALING`). |
| **RPM SCALE MAX** | 2000 | Full scale of the RPM arc. |
| **GREEN FROM / TO (RPM)** | 0 / 0 | The green band of the rotor: green inside, amber outside, blue stopped. 0 and 0 for none. |
| COLLECTIVE (PWM) · **SCALE MIN / MAX** | 0 / 0 | Ends of the collective slider in µs; 0 takes `H_COL_MIN` and `H_COL_MAX`. |
| **GREEN FROM / TO (PWM)** | 0 / 0 | Green band of the collective; 0 and 0 for none. |
| TAIL ROTOR (PWM) · **SCALE MIN / MAX** | 0 / 0 | Ends of the tail slider in µs; 0 takes `SERVOn_MIN` and `SERVOn_MAX` of the tail's output. |
| **GREEN FROM / TO (PWM)** | 0 / 0 | Green band of the tail rotor; 0 and 0 for none. |

The collective is the value ArduPilot asks of the swashplate, worked back from its servos
(`SERVO_OUTPUT_RAW`, with their `_TRIM` and `_REVERSED`); with `H_SW_TYPE` 1 the collective has a
servo of its own. `ESC_TLM_MAV_OFS`, when set, is taken into account to find the ESC of an output.

On a healthy multirotor in a hover all motors sit in the same colour; one constantly higher shows a
centre of gravity off to that side, a weak motor or a twisted arm.

## MAVLINK STREAM RATES

How many times a second the vehicle sends each group of messages (`SR0_*`, the rates of the
autopilot's first MAVLink port, normally its USB; from firmware 4.7 on the same parameters are called
`MAV1_*`, and the GCS uses whichever the vehicle has):

| Field | Parameter | Default | Carries |
|-------|-----------|---------|---------|
| **RAW SENSORS** | `SR0_RAW_SENS` | 2 | IMU, pressure, raw GPS |
| **EXT STATUS** | `SR0_EXT_STAT` | 2 | system status, battery, GPS status, mission current |
| **RC CHANNELS** | `SR0_RC_CHAN` | 5 | RC inputs, servo outputs (radio calibration, rotor load) |
| **RAW CTRL** | `SR0_RAW_CTRL` | 1 | |
| **POSITION** | `SR0_POSITION` | 3 | GLOBAL_POSITION_INT, LOCAL_POSITION_NED |
| **EXTRA1 (ATTITUDE)** | `SR0_EXTRA1` | 10 | ATTITUDE |
| **EXTRA2 (VFR HUD)** | `SR0_EXTRA2` | 10 | VFR_HUD (speeds, altitude, climb) |
| **EXTRA3** | `SR0_EXTRA3` | 1 | vibration, EKF status, terrain, battery details |
| **PARAMS** | `SR0_PARAMS` | 10 | parameter download rate (the one-by-one fallback; the FTP download does not depend on it) |

**READ** loads the vehicle's values; **WRITE** sends all nine (each field flashes green when
written, red on failure). Lower them on a slow radio (a 19 200-baud link cannot carry everything at
10 Hz); raise POSITION and EXTRA1 to 10 Hz or more for the [LiDAR](LIDAR.md) and [ROS](ROS.md)
surfaces, which place every point with the telemetry pose.

WRITE also applies the rates to the link in use, whatever port of the autopilot it arrives on (a
radio or the cellular module on TELEM1 or TELEM2): it requests each group at the new rate and pins
ATTITUDE, ATTITUDE_QUATERNION, VFR_HUD, RAW_IMU and VIBRATION to it. These link rates last until the
autopilot restarts; to keep them, set that port's `SR1_*` or `SR2_*` (`MAV2_*`, `MAV3_*`) in
[PARAMETERS](setup.md#parameters) as well. The autopilot refuses a rate above what its main loop
allows (STATUSTEXT *Requested rate … too fast. Increase SCHED_LOOP_RATE*). On the
[cellular link](setup.md#cellular-link) the GCS asks for the rates again whenever the module
restarts, for example when the drone is powered up.

---

## 3D VIEW

Three groups: the model, the terrain and its light, the rendering quality and range.

| Field | Default | |
|-------|---------|---|
| MODEL · **3D MODEL** | follows the vehicle | The aircraft model drawn in 3D: the `.glb` / `.gltf` files in the `models/` folder (quadcopter, hexa, octo, tricopter, plane, flying wing, quadplane VTOL, helicopter, rover, boat, ROV, submarine, airship, antenna tracker), plus your own. When a vehicle connects, the model switches to its type; choose another here to override. |
| **MODEL SCALE** | 1.0 | 0.1 to 5×: makes the model larger to find it at a distance, or true to size. |
| **TERRAIN CLIPPING** | Vehicle, camera, trail, mission | What is never drawn under the terrain model: where an altitude is below the ground (the elevation model is ±5 m, barometers drift) it is lifted onto the surface, so a landed vehicle sits on the ground. *Vehicle and camera only* leaves the trail and the route where they are; *Off* shows the true altitudes. Over water it does not apply (a ROV dives). |
| **MOTION SMOOTHING** | 0.15 | 0 to 0.5. Telemetry arrives at 25 Hz or less while the 3D view draws 60 frames a second. Above 0, the 3D view and the HUD carry the aircraft forward between samples (for at most 0.5 s after the last one, then it holds): the position on the reported velocity and acceleration, the attitude on the reported **angular velocity** and on how fast it is changing. Each new sample is blended in over the slider value × 0.5 s (75 ms at the default) instead of jumped to — the position, the angles and the angular velocity with them, so the horizon does not change pace at every sample. More of it is smoother and later: at 0.5 a hard manoeuvre reads a few degrees behind on a slow link. 0 = drawn exactly as received, with no propagation at all (moves in steps, most visible low and fast). |
| TERRAIN & LIGHT · **TERRAIN (HGT FOLDER)** → **SELECT HGT FOLDER** | | Load `.hgt` elevation tiles from a folder of your own (offline, or a better DEM). They are used where no Copernicus GLO-30 tile is on disk: GLO-30 tiles, downloaded automatically, come first — see [terrain and imagery](getting-started.md#terrain-and-imagery). The line under it shows what is loaded (`NO DATA` before any terrain), and under it the credit the Copernicus licence asks for. |
| TERRAIN & LIGHT · **VEHICLE TERRAIN DATA** | | Read only: the blocks of terrain sent to an autopilot that keeps its own database (`TERRAIN_ENABLE`), and what it reports pending and loaded — see [terrain following](mission-planning.md). |
| **ALTITUDE OFFSET (M)** | 0 | Added to every vehicle altitude in the 3D view and the altitude cell, to line the reported altitude up with the terrain model when they disagree (a barometer drift, a different geoid). Not remembered: it is a correction for the flight at hand. |
| **MAP BRIGHTNESS** | 0.85 | 0.3 to 1.6: the brightness of the satellite imagery, evenly lit, or of the whole schematic chart. |
| QUALITY & RANGE · **FRAME RATE** | 60 FPS | *60 FPS* or *30 FPS (ECO)*: 30 halves the rendering work — use it on battery or on a weak GPU. |
| **RESOLUTION** | BALANCED | *NATIVE*, *BALANCED* (at most 1.5 pixels per point) or *ECO* (1): the resolution the 3D scene is rendered at. HUD and text keep the display's resolution whatever is chosen. On a display at 100 % scaling the three are the same. |
| **SATELLITE DETAIL** | zoom 18 · 0.4 m | The sharpest imagery drawn around the aircraft: zoom 16 (off) to 20 (0.1 m per pixel). Each step doubles the detail and the download — see [satellite detail](flight-screen.md#satellite-detail). |
| **SATELLITE RADIUS** | 10 km | How far around the aircraft the 3D terrain has satellite imagery: 5, 10, 15, 20 or 30 km. Beyond it the terrain is coloured by height. A wider radius downloads more tiles (for offline flights, make the [offline download](#offline-data-download) box cover it) and asks more of the computer: on a weak one stay at 10–15 km. See [terrain range and haze](flight-screen.md#terrain-range-and-haze). |
| **TERRAIN RADIUS** | 35 km | How far around the aircraft the 3D terrain is built: 35, 50 or 70 km. The haze follows it: a farther edge, thinner haze. 50 km builds about twice the terrain of 35 km and 70 km four times, with more elevation tiles in memory (25 MB each). |

## HUD DATA FIELDS

The six data cells of the FLIGHT card, at the top of the flight screen's right column: **LEFT 1** and
**RIGHT 1** are the two large fields, one over the other; under them a 2×2 grid, **LEFT 2** and
**RIGHT 2** on its first row, **LEFT 3** and **RIGHT 3** on the second. Each row is the field, the
multiplier and the unit label:

| Control | |
|---------|---|
| Field | Airspeed, Ground Spd, Vert Speed, G-Load, Altitude (MSL), Terr Alt (AGL), LiDAR, Roll, Pitch, Heading, Battery V / A / %, GPS Sats, GPS HDOP, Link Qual, Vib X / Y / Z, AoA, SSA (sideslip), RTK Base (baseline, mm), RTK Acc (accuracy, mm) |
| Multiplier (×1) | The value is multiplied by it: ×3.6 shows m/s as km/h, ×1.944 as knots, ×3.281 metres as feet. |
| Unit | Your own unit label for the cell (`km/h`, `kt`, `ft`); empty = the field's own. |

**RESET DEFAULTS** goes back to Airspeed, Ground Spd, G-Load / Altitude, Terr Alt, LiDAR.

## FPV CAMERA STREAM

The video for the [FPV button](flight-screen.md#fpv-video):

| Field | Default (SIYI) |
|-------|----------------|
| **SOURCE** | *Auto*: the [live view of the DJI controller](dji.md#live-view) while its telemetry comes over the USB cable, the RTSP camera otherwise. Or always one of the two. |
| **IP ADDRESS** | 192.168.144.25 |
| **RTSP PORT** | 8554 |
| **STREAM PATH** | /main.264 |
| **TARGET FPS** | 30 (1–60): the most frames shown a second. A stream that sends more is decoded in full and thinned out. |
| **ADDRESS** | The address the fields make: `rtsp://IP:PORT/PATH`. |
| **STREAM** | *off*, *connecting…*, or the size, codec and decoder in use, e.g. `1920×1080 · H265 · VAAPI`. |

The PC's network adapter needs a static IP in the camera's subnet (for SIYI 192.168.144.x, e.g.
192.168.144.100). Nothing else has to be installed: the program decodes H.264 and H.265 itself. Any
RTSP camera without a password works with its own address and path.

---

## CAMERA GEOLOCATION

How the camera sits on the vehicle, so that a click on the [FPV picture](flight-screen.md#locating-points-on-the-picture)
becomes a point on the ground. The camera is taken as **fixed to the airframe**; for a
vehicle that sends its gimbal's attitude (a [DJI link](dji.md), a MAVLink gimbal) the direction and the
angle of view are the gimbal's and the camera's own, as in [FRAME PREVIEW](side-panel.md), and the
mount and lens below are not used.

| Field | Default | What it is |
|-------|---------|------------|
| **CLICK TO LOCATE** | on | A click on the picture places a mark. Off, the picture ignores clicks. |
| **TILT (°)** | 0 | The optical axis against the nose: up +, down −. 0 looks straight ahead, −90 straight down. |
| **PAN (°)** | 0 | The optical axis to the right of the nose +, to the left −. |
| **ROLL (°)** | 0 | The picture turned clockwise +, seen from behind the camera. |
| **HORIZONTAL FOV (°)** | 81 | The angle of view across the picture at the zoom in use (SIYI A8 mini: 81°). |
| **DISTORTION K1** | 0 | Radial lens distortion, OpenCV's k1 (negative for a barrel lens). With a value here, the FOV is the one of the focal length: 2·atan(width / 2·fx). |
| **VIDEO DELAY (ms)** | 150 | How much later the picture arrives than the telemetry. Each frame is matched with the attitude and position of the moment it was taken. |
| **GROUND** | Elevation data (GLO-30) | Where the ray from the camera stops: the elevation tiles, or a flat ground at the home altitude (sea, flat country, no tiles). |
| **MAX RANGE (m)** | 5000 | Past this distance a click finds no ground. |
| **ATTITUDE (±°)** | 1 | How far off the camera's pointing may be, for the error radius of each point. |
| **TERRAIN (±m)** | 10 | Height error of the elevation data, for the error radius (GLO-30: about 4 m in the open, more under trees and on steep slopes; SRTM: about 10 m). |
| **TELEMETRY** | | Attitude and position messages a second the locator receives. |
| **LAST POINT** | | The last point placed, or why a click placed none. |
| **MARKS** | | How many points there are; **DELETE ALL** asks first. |

**Setting it up.** Measure the tilt, pan and roll of the mount on the vehicle, and take the
angle of view from the camera's data sheet. Then fly over something easy to recognise, click it
on the picture and watch its mark: the marks are drawn back on the picture with the pose of every
frame, so one that stays on its object while the vehicle turns and climbs says the settings are
right. A mark that slides ahead of the motion or trails behind it means the **VIDEO DELAY** is off;
one that drifts as the vehicle pitches or rolls points at the tilt or the roll. If a tile is not
yet on disk the click waits up to 3 s for it, then falls back to the flat ground at home (the mark
says so with ▱).

The error radius combines the attitude and terrain errors above; the vehicle's own GPS error is not
in it. Close to the horizon a small error in the tilt moves the point a long way, and the radius
grows accordingly.

---

## SAR SURVEY

For a search: the ground the camera has already shown well enough is marked on the 3D terrain with
**green bands**, so that no strip is left out and none is flown twice.

![The strip searched along a straight flight, on the satellite imagery](images/sar-survey.jpg)

*A copter in simulation over Innsbruck, 100 m above the ground, the gimbal tilted down.*

| Field | Default | What it is |
|-------|---------|------------|
| **SEARCH MAP** | off | Marks the ground as it is seen. Off, the bands are hidden and nothing is added; what was checked is kept. |
| **GROUND RESOLUTION (cm/px)** | 10 | The coarsest the ground may be seen at to count as checked: centimetres of ground for each pixel of the picture. Changing it repaints what was flown already. |
| **PICTURE WIDTH (px)** | 1920 | Of the picture you look at: 1920 for Full HD, 3840 for 4K. While the FPV stream is on, the stream's own width is used. |
| **CAMERA** | | The camera in use, the width counted and the angle of view. |
| **CHECKED** | | The ground checked since the last reset. |

![The SAR SURVEY panel](images/sar-survey-settings.jpg)

**Choosing the resolution.** A person lying down is about 17 pixels long at 10 cm/px, 34 at 5 cm/px and
85 at 2 cm/px. Seen from straight above, someone standing is only some 5 pixels across at 10 cm/px. 10 is
enough to notice that something is there; to tell that it is a person, go lower, 2 to 5.

**How it is worked out.** Five times a second, for every 2 m of ground in the picture: the distance, the
angle the ground is seen at on its own slope, the lens with its zoom and the width of the picture give the
centimetres one pixel covers in its worst direction. Ground far ahead or seen at a low angle is coarser
than the ground below, and counts only if it is fine enough all the same. What a ridge hides is not
marked. The camera is the one of [FRAME PREVIEW](side-panel.md): the gimbal's, or the fixed one above.

**On the flight screen** the **SAR** strip says what the middle of the picture resolves now: *SEARCHING*;
*NEAR PART ONLY* when only the lower part of the picture is fine enough; *TOO COARSE*, go lower or zoom in;
or why nothing is marked. Beside it the ground checked, and **RESET MAP**, which asks first.

![The same strip on the synthetic view](images/sar-survey-synthetic.jpg)

{: .warning }
> The bands say that the camera showed that ground, not that someone looked, nor that nobody is there: trees,
> shade, snow and motion blur are not known to it. Positions are as good as the GPS, the gimbal's attitude and
> the elevation data, some metres in the open: overlap the strips. The map is lost when the program closes.

---

## AIRSPACE

What else is drawn in the air around the vehicle: manned traffic, and where drones may not fly.

| Field | Default | |
|-------|---------|---|
| **ADS-B TRAFFIC** — *Show manned traffic* | on | Manned aircraft from OpenSky and from an onboard receiver, in 3D, on the mini-map and in the traffic table. The same switch as **SHOW ADS-B TRAFFIC** in the side panel. See [ADS-B traffic](flight-screen.md#ads-b-traffic). |

### UAS GEO ZONES

Where drones may not fly, or only up to a height: see
[restricted zones](flight-screen.md#restricted-zones) for what is shown and the flags.

| Field | |
|-------|---|
| **RESTRICTED ZONES** | On / off, the same switch as in the side panel. Off by default. |
| **IN REACH** | How many zones are within 50 km of the vehicle and of the mission's points, and how many tiles are still being fetched. *No vehicle position and no mission* when there is nothing to look around. |
| **SOURCES** | The online sources asked for the places in reach, with tiles ready / needed and the last error if one failed: FAA (US), DFS DIPUL (DE), IGN / DGAC (FR), ENAIRE (ES), FOCA / BAZL (CH). *None in reach* elsewhere: import the state's file. |
| **IMPORTED FILES** | ED-269 / ED-318 files loaded, with their zone count; ✕ removes one. |
| **IMPORT FILE…** | Load a state's UAS geographical zones file (ED-269 or ED-318 JSON). Italy: [D-Flight](https://www.d-flight.it), profile page → **Download UAS Zone Geo** (unzip it first). Kept until removed; import a new copy when the state updates it. |
| **REFRESH** | Forget the downloaded zones and fetch them again now (they are fetched again by themselves every 6 hours). Imported files are kept. |

The downloads are kept under `data/geozones` and work offline once fetched.

## BATTERY GAUGE

The battery percentage when the vehicle does not report one (no current sensor or no capacity set): the pack voltage divided by the cells, placed between the empty and full voltage of a cell.

| Field | Default | |
|-------|---------|---|
| **CELLS** | AUTO | AUTO takes the cells the vehicle measures when it sends them (BATTERY_STATUS with one voltage per cell), otherwise counts them from the pack voltage: the highest since connecting, divided by 4.4 V (the most a cell holds, high-voltage LiPo included) and rounded up. Or choose 1S to 14S. |
| **IN USE** | | The count the gauge uses now and where it comes from (the voltage, the vehicle, set here), with the voltage per cell. |
| **EMPTY PER CELL (V)** | 3.2 V | The voltage of an empty cell: 0 %. |
| **FULL PER CELL (V)** | 4.2 V | The voltage of a full cell: 100 %. |

Under 2.5 V there is no pack to measure (a board powered by USB): the bar shows *--%* and no BATT LOW.

A pack connected nearly flat can count one cell short: a 6S under 22 V (3.67 V per cell) reads 5S. Check IN USE after connecting, and choose the count when it is wrong.

Example for a 6S Li-ion pack: CELLS 6S, empty 3.0 V, full 4.2 V.

From version 1.x and 2.0.4 a voltage range set by hand (MIN / MAX VOLTAGE) becomes a fixed count (max ÷ 4.2, rounded) and volts per cell at the first start; the untouched default 9.6 – 12.6 V becomes AUTO.

## OFFLINE DATA DOWNLOAD

Downloads an area ahead of a flight without network.

| Field | |
|-------|---|
| **LATITUDE N · S** / **LONGITUDE W · E** | The box, in whole degrees: north and south edge, west and east edge. |
| **SATELLITE ZOOM MAX** | The sharpest imagery to keep, 11–17 (16 ≈ 2 m per pixel; every level up is four times the tiles). |
| **CONTENT** — *Satellite tiles* / *Elevation (GLO-30, 30 m)* | What to download: imagery, 30 m elevation tiles (Copernicus GLO-30, about 40 MB each; SRTM where GLO-30 has none), or both. |
| **ESTIMATE** | How many tiles and how much data the choice means — check it before starting; *AREA TOO LARGE* asks for a smaller box or zoom. |
| **DOWNLOAD** / **CANCEL** | Start / stop; a progress bar and a status line follow. |

Tiles go to the same cache the GCS fills while flying, so they are used automatically. For a
mission area, a box of 1° × 1° at zoom 16 is a good start.

## FFT FROM LOGS

How finely the GCS computes the vibration spectra of the [FFT bar](flight-screen.md#vibration-fft)
from the IMU samples of a DataFlash log (`.bin`) in
[LOG REPLAY](side-panel.md#log-replay). The spectrum a connected vehicle sends (`HPF_FFT_ENABLE` = 1)
is computed by the firmware and does not change: 256 points at 800 Hz, a bin every 3.125 Hz, four
times a second. A change here recomputes the loaded log at once.

| Field | Default | |
|-------|---------|---|
| **FFT SIZE** | 1024 points | 256 to 8192. The frequency step is the log's sample rate divided by this: a gyro logged at 2 kHz gives 1.95 Hz with 1024 points, 0.49 Hz with 4096. More points separate closer lines (two motors at nearly the same speed) but each spectrum covers more of the log (0.5 s and 2 s there), so a change of throttle smears. |
| **AVERAGING** | none | 2, 4 or 8 windows, each overlapping the next by half, their spectra averaged (Welch). The noise floor gets steadier and weak lines come out of it; the stretch of log behind each spectrum grows: 2.5× the FFT for 4 windows. |
| **TIME STEP** | 0.25 s | A new spectrum every step of log time: the columns of the waterfall. |
| **LOG IN REPLAY** | | For the `.bin` loaded: the stream behind the gyro and the accelerometer spectra, the frequency step and the stretch of log per spectrum they get. **Left out, in fragments**: IMU samples the logger kept only in bursts, with holes between them (typically an 8 kHz gyro logged in full), that no FFT window fits in. |

The log needs IMU samples (ArduPilot: [raw IMU logging](https://ardupilot.org/copter/docs/common-raw-imu-logging.html)
and [IMU batch sampling](https://ardupilot.org/copter/docs/common-imu-batchsampling.html)). The GCS
uses, best first:

- **GYR / ACC**, every sample at the sensor rate (`LOG_BITMASK` bit IMU_RAW, or `INS_RAW_LOG_OPT` for
  the gyros). With `INS_RAW_LOG_OPT` "pre and post filter" each gyro is there twice, the second copy
  after the low-pass and notch filters: **IMUn · filtered**.
- **Batch sampler** (`INS_LOG_BAT_MASK`): `INS_LOG_BAT_CNT` samples in a row (1024 by default), the
  sensors in turn, so one spectrum every few seconds per sensor. An FFT never spans more than one
  batch: with more points or averaging than fit, the GCS uses the most that do and says so.
- **IMU** at the loop rate, filtered: the only choice on most logs, and enough for the slow end of
  the spectrum (half the loop rate: 200 Hz for a copter at 400 Hz, 25 Hz at 50 Hz). Records the
  logger dropped are filled in, as the firmware does for the live spectrum.

The levels are those of the live spectrum (dB of (rad/s)²/Hz for the gyro and (m/s²)²/Hz for the
accelerometer, three axes summed), so the same line reads the same live and from the log.

## APPLICATION

| Field | Default | |
|-------|---------|---|
| **LANGUAGE** | English | English or 中文 (Simplified Chinese), for the whole interface, changed at once. The HUD, the parameter documentation and this guide stay in English. |
| **SETTINGS OF 1.x** → **IMPORT…** | | Shown when CORV GCS 1.x is found on this computer: copies its settings (HUD fields, models, views, joystick, LiDAR, ROS, RTK, radio, battery, parameter favourites). The cellular key is not among them. |
| **DEVTOOLS** → **OPEN DEVTOOLS** | | 1.x only: 2.x has no developer tools, the debug log below has the same record. |
| **DEBUG LOG (LAST 5 MIN)** → **SAVE COPY…** | | Saves one file with the last 5 minutes of this session and of the previous one (connections, errors, autopilot messages, commands sent): **send it to support** when reporting a problem. The path saved to is shown underneath. |
| **SHOW FILE** | | Shows the live debug log file in the file manager (`data/debug/corv-gcs-debug.log`, rewritten every few seconds). |

## UPDATES

| Field | Default | |
|-------|---------|---|
| **VERSION** | | The version running. |
| **AT START** — *Check for a new version* | on | A few seconds after start the GCS asks GitHub for the list of releases of this repository, without an account. A newer version with a package for your system shows **UPDATE** at the top right (see [Getting started → Updates](getting-started.md#updates)). |
| **NOW** → **CHECK NOW** | | The same check, at once; the line underneath says what it found. |
| **RELEASES** | | The release page on GitHub. |

Nothing is downloaded until **INSTALL** in the update dialog, and then only the package for your
system, checked against the SHA-256 GitHub publishes for it.
