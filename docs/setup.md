---
title: Vehicle setup (SETUP)
nav_order: 9
description: Every SETUP page field by field — connection, cellular link, telemetry forwarding, RTK, calibrations, joystick, flight modes, failsafes, servos and relays, Remote ID, tuning, parameters, tools
---

# Vehicle setup (SETUP)

The **SETUP** tab groups its pages in four menus on the left: **COMMS**, **VEHICLE SETUP**,
**TUNING**, **TOOLS**. Click a menu title to fold it. A **green dot** beside a page means that
feature is active right now (a link connected, a calibration running, the LiDAR or ROS streaming). On
an INAV or Betaflight link (MSP) the pages that only speak MAVLink are greyed out, each saying where
that setting lives instead. The settings of the GCS itself are on the [SYS CONFIG](sys-config.md)
tab.

Calibration, failsafes and tuning change how the vehicle flies: follow the ArduPilot page linked in
each section for your vehicle type and firmware version. Most pages have **READ FROM VEHICLE** (load
the current values) and **WRITE** (send yours): always read first, so you start from what is on the
vehicle.

| Menu | Pages |
|------|-------|
| COMMS | [Connection](#connection) · [Cellular link](#cellular-link) · [Telemetry forward](#telemetry-forward) · [RTK / GPS inject](#rtk--gps-inject) |
| VEHICLE SETUP | [Functional view](#functional-view) · [Accelerometer](#accelerometer) · [Compass](#compass) · [Gyro / Baro](#gyro--baro) · [Radio cal](#radio-cal) · [Joystick / RC](#joystick--rc) · [Camera](#camera) · [Flight modes](#flight-modes) · [Failsafe](#failsafe) · [Servo / relay](#servo--relay) · [Drone ID](#drone-id) |
| TUNING | [PID tuning](#pid-tuning) · [Ext tuning](#ext-tuning) · [Vibrations](#vibrations) · [Parameters](#parameters) |
| TOOLS | [Simulation](#simulation) · [LiDAR](#lidar) · [ROS](#ros) |

---

## COMMS

### Connection

![Connection](images/setup-connection.jpg)

**CONNECTION** panel:

| Field | |
|-------|---|
| **CONNECTION TYPE** | MAVLink Serial, MAVLink UDP, MAVLink TCP, MSP Serial (INAV / Betaflight), MSP TCP (INAV SITL), DJI Bluetooth / serial, DJI USB (ADB), DJI Wi-Fi (UDP). A hint under it says what each is for. Only the fields of the chosen type are shown. |
| **POLL RATE** (MSP) | MSP is request / response, so the poll rate is the telemetry rate: *Normal* for USB or 115 200 baud, *Slow link* for a long-range radio. |
| **SERIAL PORT** + **SCAN** | SCAN lists the serial ports of the PC (USB telemetry radio, the autopilot's USB). |
| **BAUD RATE** | 9 600 to 921 600. 57 600 for SiK / RFD radios, 115 200 on the autopilot's USB. |
| **UDP HOST / UDP PORT** | `127.0.0.1:14550` by default: the GCS listens on that port for MAVProxy, mavlink-router, a companion computer, Herelink. |
| **TCP HOST / TCP PORT** | `127.0.0.1:5760`: a SITL, also on another PC or in WSL. |
| **OR PORT PATH** (DJI) | The serial port the bridge script makes on Linux, which SCAN does not list. The DJI links are in [DJI](dji.md). |
| **CONNECT / DISCONNECT** | Opens the link and requests the data streams; closes it. |

**FIRMWARE INFO** shows what answered: **AUTOPILOT** (ArduPilot, INAV…), **VEHICLE TYPE** and
**SYSTEM ID**. The connection types in detail are in
[Getting started](getting-started.md#connect-a-vehicle). Every connection starts clean: the pre-arm
state, the servo outputs, the RPM and the rest of the vehicle connected before are forgotten.

### Cellular link

A link over the mobile network to an **LTEtelem** module on the vehicle, through a relay server.
Everything after the handshake is encrypted end to end with AES-256: the relay forwards the records
but cannot read or alter them.

Every module has its own key, and the relay holds none: modules do not have to be registered on it.
The module and the GCS both prove they have the key by signing the relay's challenge with an Ed25519
key derived from it, and the relay pairs them by that key. A wrong key is therefore not refused: the
GCS simply never meets the module, which stays *offline on the relay*. The MODULE line then shows the
key fingerprint, to compare with `e2e_key_fp` on the module (`~cfg GET`).

The flight controller behind the module speaks MAVLink; the GCS keeps the module's own MAVLink
(signal and LTE cell) apart from the vehicle's telemetry.

| Panel / field | |
|---------------|---|
| **CELLULAR MODULE → MODULE ID** | The module's ID (e.g. `CRV-4B58`), shown by the relay and in the status; the key, not the ID, selects the module. |
| **AES-256 KEY** + **SHOW** | The module's 64-hex-character key; SHOW reveals it while typing. |
| **REMEMBER KEY ON THIS COMPUTER** | Stores the key encrypted by the operating system's keychain (never in plain text). |
| **CONNECT / DISCONNECT** | Starts / stops the link. Once up, it is the vehicle link: the header shows `LTE` and the signal in dBm. |
| **RELAY → HOST / PORT** | The relay server: the CORV relay `94.177.202.247`, port 5765, by default. |
| **CERT SHA-256** + **PIN** | The certificate of the relay to trust. A relay with a self-signed certificate, as the CORV relay, needs it: the first **CONNECT** is refused and says so; press **PIN**, which takes the fingerprint of the certificate the relay has just presented, then **CONNECT** again. From then on a different certificate is refused. Not needed for a relay whose certificate is signed by a public authority. |
| **LINK STATUS** | STATE, MODULE (online or not), MODULE SESSION, RELAY TLS, RECORDS IN / OUT, REJECTED (records failing authentication or replayed), TRAFFIC, LAST DATA (age), RECONNECTS, LAST ERROR. |
| **LTE CELL MAP** | The cell the module reports (`CORV_CELL_INFO`, every 2 s): SERVING CELL (operator, eNB, sector, PCI, EARFCN with band and downlink frequency), SIGNAL (RSRP, RSRQ, SINR, RSSI), NEIGHBOURS, CELL CHANGES, MAST (position and where it comes from, or not found). **SHOW CELL SITES ON THE MAP** and **ALL OPERATORS** set the map overlay ([LTE cells](flight-screen.md#lte-cells)). The databases, first one wins: **ADDED** (files downloaded or imported here), **BUILT-IN** (Italy, San Marino, Vatican City: OpenCelliD of the installer's date, OpenCelliD June 2024, Mozilla Location Service March 2024), **DOWNLOADED** (OpenCelliD June 2024 around the vehicle, or a whole country with **DOWNLOAD 2024 COPY**), **ONLINE LOOKUPS** (serving cells found in beaconDB / the OpenCelliD API). **LOOK UP MISSING CELLS ONLINE** turns the lookup off. **OPENCELLID TOKEN** (free account at opencellid.org) enables the OpenCelliD API lookup and **DOWNLOAD FROM OPENCELLID**, today's file of the chosen country (OpenCelliD allows two downloads of a file a day). **IMPORT CSV** adds a file in the OpenCelliD or MLS layout. **CLEAR** deletes downloaded, imported and looked-up cells; the built-in ones stay. |

### Telemetry forward

Copies of the vehicle telemetry for other equipment — an antenna tracker, an OSD, a second GCS.
Several outputs can run at once.

**ADD OUTPUT** panel:

| Field | |
|-------|---|
| **OUTPUT TYPE** | **UDP Client** — sends to a HOST and PORT (another GCS on `14550`); **UDP Server** — listens on a LISTEN PORT and sends to whoever connects; **Serial Port** — a SERIAL PORT (⟳ rescans) at a BAUD RATE (2 400 – 115 200); **WebSocket (ArduConfigurator)** — for a page in the browser, see [below](#arduconfigurator). |
| **PROTOCOL** | **MAVLink Passthrough**: every packet as received; **LTM** (Lightweight Telemetry): position, attitude and status in the compact one-way format of antenna trackers and OSDs. |
| **WRITE ACCESS (BIDIRECTIONAL)** | MAVLink only: packets received from this output are injected into the vehicle link, so a second GCS can also send commands. Leave off for display-only copies. |
| **ADD OUTPUT** | Starts it; errors (port busy) are shown under the button. |

**ACTIVE OUTPUTS** lists the running outputs with their state and a **REMOVE** button. **CURRENT
DATA** shows the LAT, LON, ALT, HEADING and GROUNDSPEED being forwarded.

#### ArduConfigurator

[ArduConfigurator](https://arduconfigurator.com) is a configurator for ArduPilot that runs in the
browser. With the **WebSocket** output it works on the vehicle CORV GCS is connected to, over the same
link, while the serial port stays with the GCS.

1. Connect the vehicle and select it. It has to be an **ArduPilot** one: the output cannot be added for
   DJI, INAV, Betaflight or PX4, and nothing of theirs goes through it.
2. **OUTPUT TYPE → WebSocket (ArduConfigurator)**, **LISTEN PORT** `14550`. Switch on **WRITE ACCESS**:
   without it ArduConfigurator cannot read the parameters, nor change them. **ADD OUTPUT**.
3. In Chrome or Edge **on the same computer** open arduconfigurator.com, choose **WebSocket** with the
   address `ws://127.0.0.1:14550` and connect. If the browser asks whether the site may reach devices or
   programs on this computer, allow it.

- The output is for one vehicle, the one selected when it was added. With several vehicles connected,
  the others are neither shown nor reached; add an output on another port for each.
- Only this computer can connect, and only a page of arduconfigurator.com or one served by this
  computer. Another site that tries is turned away and named in ACTIVE OUTPUTS.
- To the vehicle the two programs are the same ground station. Do not calibrate, download logs or
  transfer files in both at once: the answers would get mixed.
- What is changed there takes effect at once, also in flight: a warning is shown while the vehicle is
  armed.
- On a slow radio the parameters ArduConfigurator reads take their share of the link.
- Flashing the firmware still needs the autopilot's USB cable, and the GCS disconnected from it.

#### ArduPilot Methodic Configurator

[ArduPilot Methodic Configurator](https://github.com/ArduPilot/MethodicConfigurator) is a desktop program
(Python) that reads the vehicle's parameters and changes them step by step. It cannot use the WebSocket
output; it takes a **UDP Client** one:

1. **OUTPUT TYPE → UDP Client**, **HOST** `127.0.0.1`, **PORT** `14550`, **WRITE ACCESS** on, **ADD OUTPUT**.
2. In the Methodic Configurator connection window choose `udp:127.0.0.1:14550` (or start it with
   `--device udp:127.0.0.1:14550`).

It connects, reads the firmware version and all the parameters and writes them back as it does over a
cable. Without **WRITE ACCESS** it cannot connect (its first request, AUTOPILOT_VERSION, never reaches
the vehicle). The **UDP Server** output does not work for it: that one sends only to whoever has written
first, and Methodic Configurator waits for the heartbeat before it writes. The same cautions as for
ArduConfigurator apply, and here nothing limits the output to ArduPilot: use it on one only.

### RTK / GPS inject

Corrections for centimetre positioning, forwarded to the vehicle as `GPS_RTCM_DATA`.

| Panel / field | |
|---------------|---|
| **CORRECTION SOURCE → SOURCE** | *NTRIP Caster (Internet)* or *Serial Base Station*; the line below shows the connection state. |
| **NTRIP CASTER → HOST / PORT** | The caster (port 2101 usually). |
| **MOUNTPOINT** + **LIST** | The stream to use; LIST downloads the caster's sourcetable and shows it in **SOURCETABLE** to pick from. |
| **USERNAME / PASSWORD**, **USE TLS** | Credentials; TLS for casters on HTTPS. |
| **GGA UPLOAD (VRS)** | Network (VRS) casters need the rover's position: *Vehicle position* (from the telemetry), *Manual position* (**LAT / LON / ALT** fields appear), or *Off* for a single base. **GGA INTERVAL** 1–30 s. |
| **SERIAL BASE STATION → SERIAL PORT** (⟳) / **BAUD RATE** | A base receiver on a USB port of the PC. |
| **CONNECT / DISCONNECT** | Start / stop the corrections. |
| **RTK STREAM STATUS** | STATUS, SOURCE, MSG RATE, TOTAL MSGS, BYTES RX, GGA SENT, RECONNECTS, and the **RTCM MESSAGE TYPES** received, by number and name (1005 base position, 1074/1077 GPS, 1084/1087 GLONASS, 1094/1097 Galileo, 1124/1127 BeiDou, 1230 GLONASS biases). |
| **DRONE RTK STATUS** | What the vehicle's receiver does with them: GPS FIX (RTK float / RTK fixed), SATELLITES, HDOP and VDOP, BASELINE (distance to the base), ACCURACY, IAR HYPOTHESES (ambiguity resolution candidates — fewer is closer to fixed). |

ArduPilot: [RTK correction](https://ardupilot.org/copter/docs/common-rtk-correction.html),
[GPS for yaw](https://ardupilot.org/copter/docs/common-gps-for-yaw.html).

---

## VEHICLE SETUP

### Functional view

A diagram of what the autopilot is set to talk to, drawn from the parameters: the flight controller in
the middle, the sensors on its board at the left, its buses and ports with the device on each at the
right. It needs all the parameters: **READ PARAMETERS** loads them if they are not there yet. ArduPilot
only.

![Functional view: the board at the left, the buses and their devices at the right](images/functional-view.jpg)

| | |
|-|-|
| **Boxes** | A bus shows its protocol and baud or bit rate; a device its driver and its I²C address, CAN node or serial rate. |
| **Flight controller** | Firmware, vehicle type and system id. Click it for the board, its id and revision, every IMU, compass and barometer with chip, bus and reading, and the subsystems the autopilot reports. |
| **Colour of a box** | **Green**: data goes in or out. **Red**: it is set, and nothing comes from it or the autopilot reports it unhealthy. **Grey**: the vehicle sends nothing that tells. A plain servo never answers: green says the signal goes out to it, no more. |
| **Lines** | The colour is the type of the bus (serial, CAN, I²C, SPI, network, servo outputs, RC, analog, digital pins, MAVLink, scripts), the dash its number: SERIAL1 and CAN1 have the same dash. The legend is at the bottom. |
| **SHOW SILENT** | The red boxes and the ports not in use are left out until you ask for them; the number says how many. A box that was green since you opened the page and goes silent stays, in red. |
| **NO PORT** | Drivers that are set while no port has their protocol: they cannot work until one does. |
| **DERIVED** | Data the autopilot works out itself, with no device of its own. |

A click on the flight controller:

![The panel of the flight controller: IMUs, compasses, barometers and subsystems](images/functional-view-fc.jpg)

With **SHOW SILENT**: the same vehicle, with a GPS port no driver reads, a gimbal that is not there and
three compasses whose CAN nodes are gone.

![The silent boxes shown, in red](images/functional-view-silent.jpg)

**Changing the settings.** Click a box: the panel lists its parameters, those of the port it is on, and
under **OTHER PARAMETERS** the rest with the same prefix. Changed values turn orange; **WRITE** sends
them, **DISCARD** drops them. They are the same changes as in [Parameters](#parameters), where a click on
the name takes you. Disarmed only. Where a parameter needs it, the panel offers the **REBOOT**. After
giving a port or a sensor a new type, reboot and press **READ AGAIN**: ArduPilot shows some parameters
only then. To put a new device on a free port, press **SHOW SILENT** and click the port.

![Two changed settings of a rangefinder, waiting for WRITE](images/functional-view-settings.jpg)

{: .warning }
> Changing the protocol or the baud rate of the port your own link is on cuts the link at the next
> reboot.

The page asks for more messages while it is open, and gives the rates back when you leave it. The bytes
through the serial ports come from `@SYS/uarts.txt` (MAVLink FTP), and with the vehicle disarmed the
DroneCAN nodes are heard through CAN forwarding: on firmware without them, more boxes stay grey. In
the first seconds many boxes are grey, until the figures arrive. Which device sits on an I²C bus is
known only from what the parameters say, never from a scan.

ArduPilot: [serial ports](https://ardupilot.org/copter/docs/common-serial-options.html) ·
[CAN bus](https://ardupilot.org/copter/docs/common-canbus-setup-advanced.html).

### Accelerometer

| Panel | |
|-------|---|
| **ACCELEROMETER CALIBRATION** | The six-position calibration as Mission Planner runs it, disarmed. **CALIBRATE ACCEL**, keep the vehicle still while the gyros are measured, then for each position the autopilot asks for — **level, left side, right side, nose down, nose up, on its back** — the matching drawing lights up: hold the vehicle still that way on a flat surface and press **CONTINUE**. **ABORT** stops. The log underneath shows the autopilot's messages and the result. |
| **LEVEL** | **CALIBRATE LEVEL** sets `AHRS_TRIM` so the attitude reads level when the vehicle sits level: place it level and still, as it flies. |
| **SIMPLE ACCEL CAL** | One position only (level, still), for vehicles too large to turn over. Less accurate; Copter firmware. |
| **STORED CALIBRATION** | **READ FROM VEHICLE** lists the offsets and scale factors of every accelerometer and the level trim. Scales far from 1.0 or large offsets point to a bad calibration or a damaged IMU. |

ArduPilot: [accelerometer calibration](https://ardupilot.org/copter/docs/common-accelerometer-calibration.html).

### Compass

**ONBOARD MAG CALIBRATION**:

| Control | |
|---------|---|
| **START** | Starts the autopilot's onboard calibration. Turn the vehicle slowly through every attitude — nose down, tail down, each side down, upside down — until **every compass's bar** is full. Keep away from metal, cars and cables. |
| **ACCEPT** | Saves a good result that was not saved automatically. |
| **CANCEL** | Stops the calibration. |
| **FITNESS** | `COMPASS_CAL_FIT`: how close to a sphere the samples must be — Very strict (4), Strict (8), Default (16), Relaxed (32). Relax it only for a vehicle with unavoidable interference. |
| **AUTO-ACCEPT A GOOD RESULT** | Saves a good result as soon as it is found, without ACCEPT (default on). |
| **REBOOT AUTOPILOT** | Appears after a saved result: the new offsets are used after a reboot. |

The **3D view** beside it plots every magnetometer sample around the vehicle and shades the sphere
green where the autopilot has samples; the latest sample is a **white marker** and the nearest
section still missing is **orange**: turn the vehicle until the marker reaches the orange patch.
Drag to turn the view, scroll to zoom, double-click to reset. Its toolbar: **MAG 1 / 2 / 3** (which
compass the sphere shows), the sample count, **CLEAR** (drop the samples drawn), **RESET VIEW**.
After the calibration a table shows each compass's result, fitness (mG), offsets, scale and detected
orientation; a failure says why (*BAD ORIENTATION — check COMPASS_ORIENT*, *BAD RADIUS*, *RESIDUALS
HIGH*…).

**COMPASSES** — **READ FROM VEHICLE** lists the compasses in priority order: device, bus, whether it
is used, internal / external mount, orientation, offsets.

**LARGE VEHICLE MAGCAL** — for a vehicle too large to turn: point its nose at a known **true**
heading, with a GPS fix, type it in **NOSE HEADING (° TRUE)** and press **CALIBRATE FROM HEADING**;
the offsets come from the world magnetic model.

ArduPilot: [compass calibration](https://ardupilot.org/copter/docs/common-compass-calibration-in-mission-planner.html),
[large vehicle MagCal](https://ardupilot.org/copter/docs/common-compass-calibration-in-mission-planner.html#large-vehicle-magcal).

### Gyro / Baro

| Panel | |
|-------|---|
| **GYROSCOPES → CALIBRATE GYROS** | Measures the gyro offsets: keep the vehicle completely still for a few seconds. ArduPilot also does this at every boot unless `INS_GYR_CAL` is 0. |
| **BAROMETER → CALIBRATE BARO** | Takes the current pressure as ground level: the altitude reads zero here. Vehicle still, out of the wind and the prop wash. |

The result of each appears under its button.

### Radio cal

Live bars of every RC input channel (the PWM the receiver delivers).

1. **START CALIBRATION** (it becomes **STOP CALIBRATION**).
2. Move every stick and switch to both ends; the bars record minimum and maximum.
3. Centre the sticks, press **STOP CALIBRATION**, then **SAVE CALIBRATION** to write `RCn_MIN`,
   `RCn_MAX`, `RCn_TRIM`.

**RESET** discards what was recorded. ArduPilot:
[radio control calibration](https://ardupilot.org/copter/docs/common-radio-control-calibration.html).

### Joystick / RC

![Joystick](images/setup-joystick.jpg)

Fly with a gamepad through RC override (`RC_CHANNELS_OVERRIDE`): the GCS sends the stick positions as
RC channels.

| Control | |
|---------|---|
| **ENABLE RC OVERRIDE** | Asks for confirmation, then starts sending. While on, the gamepad overrides the RC receiver on the channels it maps. |
| **GAMEPAD** + **SCAN** | The gamepads the PC sees; press a button on the pad if it does not appear, then SCAN. |
| **SEND RATE** | 10, 25 (default) or 50 Hz. |
| **STATUS** | Disabled, active, or **SUSPENDED** — the pad was unplugged or sends no data: the RC channels are released to the receiver, and override resumes when the pad comes back. |
| **AXIS MAPPING** | One row per axis: **AX n**, the **RC channel** it drives, **INV** (reverse), **DZ** (dead zone 0–50 %, ignored around the centre), a live bar and value. |
| **CHANNEL OUTPUT (PWM)** | The PWM being sent on CH1–CH18. |
| **RC SWITCH BUTTONS** | Four switches, SW 1–4: a button, an **RC channel** and a position (0 % = 1000, 100 % = 2000 PWM). A press puts the channel at that position, the next press at zero. The channel is sent with the sticks, so RC override must be on; it starts from zero each time override is enabled. Two buttons on the same channel give it two positions (half and full flaps): the last one pressed holds it. A channel already used by an input row is refused, with a warning. |
| **FPV LOOK BUTTONS** | Buttons that look around in first person while held, like the arrow keys; they work without a vehicle too. Only while the GCS window has the focus; the sticks and the switches work in the background too. |

At least eight inputs (IN 1–8), each an axis or a button and the RC channel it drives; a button moves
its channel between 1000 and 2000. The mapping is kept; override is switched on
again at every start.

**Flaps on a button** (ArduPlane): give a switch a free channel, for example CH6, and set `RC6_OPTION` = 208
(Flap) and the function of the flap output, `SERVOn_FUNCTION`, to 3 (FlapAuto) or 2 (Flap). The vehicle
scales the channel with `RC6_MIN` and `RC6_MAX`: set them to 1000 and 2000 for the flaps to go exactly where
the switch says. If the pad is unplugged the channel is released like the others; when it comes back, the
switch is where it was.

ArduPilot: [joystick](https://ardupilot.org/copter/docs/common-joystick.html). A sub only takes pilot
input from its own GCS system ID (`SYSID_MYGCS`, `MAV_GCS_SYSID` from firmware 4.7; 255), and reacts when the input stops for a few
seconds ([pilot control failsafe](https://ardupilot.org/sub/docs/pilot-control-failsafe.html)).

### Camera

Where the FPV picture comes from, and how the camera sits on the vehicle.

![The CAMERA page](images/setup-camera.jpg)

#### FPV CAMERA STREAM {#fpv-camera-stream}

The video for the [FPV button](flight-screen.md#fpv-video):

| Field | |
|-------|---|
| **SOURCE** | *DJI Fly live stream (USB)*, the standard one: the [camera's picture alone](dji.md#live-view) from a DJI controller on the USB cable. *RTSP camera*: SIYI and similar, on the network. *Auto*: the first while the telemetry of the DJI controller comes over the cable, the second otherwise. *DJI controller screen (USB)*: the screen, with the figures and buttons of DJI Fly on it. Changed while the video is on, it goes over to the new one at once. |
| **ADDRESS** | The address in use. For DJI Fly it is the one to write there, `rtmp://127.0.0.1:1935/live/dji`; for a camera the one the three fields below make, `rtsp://IP:PORT/PATH`. It can be selected and copied. |
| **IP ADDRESS**, **RTSP PORT**, **STREAM PATH** | Of an RTSP camera only: 192.168.144.25, 8554 and /main.264, those of SIYI. |
| **TARGET FPS** | 30 (1–60): the most frames shown a second. A stream that sends more is decoded in full and thinned out. |
| **STREAM** | *off*, *connecting…*, or the size, codec and decoder in use, e.g. `1920×1080 · H265 · VAAPI`. |

Up to version 2.2.3 the source was *Auto* unless another was chosen. An installation where the address of a camera on
the network was typed in stays on *Auto*; one that used the SIYI address without touching it has to choose *RTSP camera*.

For an RTSP camera the PC's network adapter needs a static IP in the camera's subnet (for SIYI 192.168.144.x, e.g.
192.168.144.100). Nothing else has to be installed: the program decodes H.264 and H.265 itself. Any
RTSP camera without a password works with its own address and path.

#### CAMERA GEOLOCATION {#camera-geolocation}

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

### Flight modes

The mode switch on the radio:

| Field | |
|-------|---|
| **MODE CHANNEL** | The RC channel of the mode switch (5–8; `FLTMODE_CH`). |
| **MODE 1 … MODE 6** | The mode for each PWM band of that channel: 1000–1230, 1231–1360, 1361–1490, 1491–1620, 1621–1749, 1750–2000 µs (`FLTMODE1…6`). A 3-position switch uses modes 1, 4 and 6. |
| **READ FROM VEHICLE / WRITE TO VEHICLE** | Load / send the six modes and the channel. |

What each mode does: [Flight modes](flight-modes.md). ArduPilot:
[flight mode configuration](https://ardupilot.org/copter/docs/common-rc-transmitter-flight-mode-configuration.html).

### Failsafe

| Panel / field | Parameter | |
|---------------|-----------|---|
| **BATTERY → LOW VOLTAGE / CRITICAL VOLTAGE** | `BATT_LOW_VOLT`, `BATT_CRT_VOLT` | Thresholds in volts (under load). |
| **LOW ACTION / CRITICAL ACTION** | `BATT_FS_LOW_ACT`, `BATT_FS_CRT_ACT` | Disabled, Land, RTL, SmartRTL or RTL, SmartRTL or Land, Terminate. |
| **RC / GCS → RC FAILSAFE** | `FS_THR_ENABLE` | Disabled; Enabled – Always RTL; Continue Auto; Always Land. |
| **RC PWM THRESHOLD** | `FS_THR_VALUE` | The throttle PWM below which the receiver is considered lost (975 by default; set the receiver's failsafe output below it). |
| **GCS FAILSAFE** | `FS_GCS_ENABLE` | What happens when the GCS heartbeat is lost — same choices. |
| **READ FAILSAFE PARAMS / WRITE FAILSAFE PARAMS** | | Load / send them all. |

What each action does is the vehicle's: ArduPilot
[Copter](https://ardupilot.org/copter/docs/failsafe-landing-page.html),
[Plane](https://ardupilot.org/plane/docs/apms-failsafe-function.html),
[Rover](https://ardupilot.org/rover/docs/rover-failsafes.html),
[Sub](https://ardupilot.org/sub/docs/failsafe-landing-page.html) failsafes, and the Copter
[dead-reckoning failsafe](https://ardupilot.org/copter/docs/deadreckoning-failsafe.html) for a GPS lost
in flight.

### Servo / relay

| Panel | |
|-------|---|
| **SERVO OUTPUT** | Live bars of every servo output (`SERVO_OUTPUT_RAW`): what the autopilot sends to motors and servos. |
| **RELAY CONTROL** | **RELAY 1–4**: each button toggles the relay ON / OFF (`MAV_CMD_DO_SET_RELAY`) — a camera trigger, a light, a payload release. |
| **MANUAL SERVO TEST** | **SERVO #** (1–12), a PWM slider (1000–2000 µs) and **SEND** (`MAV_CMD_DO_SET_SERVO`): moves a servo to check its travel and direction. Never on a motor output with propellers fitted. |

ArduPilot: [servo](https://ardupilot.org/copter/docs/common-servo.html),
[relay](https://ardupilot.org/copter/docs/common-relay.html),
[auxiliary functions](https://ardupilot.org/copter/docs/common-auxiliary-functions.html).

### Drone ID

Remote ID (OpenDroneID, ASTM F3411 / ASD-STAN EN 4709-002): what the vehicle broadcasts so that
anyone nearby can identify it, as the rules of the EU and other countries require for many flights.
ArduPilot sends it through a Remote ID transmitter: a module on a serial port or on CAN, or the Wi-Fi
of the board on the MINI AHRS boards with the ESP32-S31 port of ArduPilot. The page reads the `DID_`
parameters when it opens on a vehicle that has not been read yet.

| Panel / field | |
|---------------|---|
| **BROADCAST ON THIS BOARD → STATE** | What the parameters read say: OFF, ON with the Wi-Fi broadcast (with or without the Wi-Fi telemetry), or ON with an external transmitter. |
| **WI-FI USE** | `DID_WIFI_MODE`: *Telemetry only*, *Remote ID only* (the Wi-Fi carries no telemetry: keep another link) or *Telemetry and Remote ID* (the access point moves to channel 6). |
| **WI-FI NAN / WI-FI BEACON** | `DID_WIFI_TX`: the Wi-Fi transports, both by default. Beacon reaches every phone that scans Wi-Fi, NAN the phones with Wi-Fi Aware. |
| **TX POWER (dBm)** | `DID_WIFI_PWR`: in the EU 20 dBm EIRP at most, antenna gain included. |
| **ENABLE / DISABLE BROADCAST** | ENABLE writes `DID_ENABLE` 1 and the Wi-Fi use (Telemetry only becomes Telemetry and Remote ID), DISABLE writes 0 to both; then the reboot the board needs is offered (not while armed). |
| **IDENTITY** | **UA TYPE**, **ID TYPE** and **UAS ID** (the serial number, 20 characters), **OPERATOR ID** and **SELF ID** (23 characters, optional). **SEND** sends them (`OPEN_DRONE_ID_BASIC_ID`, `_OPERATOR_ID`, `_SELF_ID`) and reads back what the vehicle stored; an empty field is not sent. |
| **OPERATOR ID** | Type the EU registration number with its 3 secret characters (`ITA…-xxx`): the page checks its check character with them and sends only the 16 public characters. The secret characters never leave the GCS. |
| **ON THE VEHICLE** + **READ** | The identity the vehicle keeps across reboots, read over MAVLink FTP from `@SYS/persistent.parm`. A vehicle without that store forgets it at each boot: send it again after the boot. A UAS ID locked on the vehicle shows *(locked)*. |
| **FORGET** | `DID_OPTIONS` bit 3: the vehicle removes the stored UAS ID (unless locked), operator ID and self ID. |
| **CLASSIFICATION AND OPERATOR** | **EU CATEGORY** (`DID_EU_CAT`) and **EU CLASS** (`DID_EU_CLASS`, undeclared for a privately built aircraft); **OPERATOR LOCATION** (`DID_OPL_TYPE`): *Takeoff point* (the position at arming) or *Sent by the GCS*, which needs a ground station that sends its own position (this one does not); the `DID_OPTIONS` bits: block arming until Remote ID is complete, accept a position without GPS, lock the UAS ID at its first reception. |
| **EXTERNAL TRANSMITTER** | `DID_ENABLE`, `DID_MAVPORT`, `DID_CANDRIVER` and `DID_BARO_ACC`, for a module on a serial port or on CAN. |
| **READ / WRITE DRONE ID PARAMS** | All the `DID_` parameters of the page; WRITE sends only the ones the firmware has. |

`DID_WIFI_MODE`, `DID_WIFI_TX`, `DID_WIFI_PWR`, `DID_EU_CAT`, `DID_EU_CLASS`, `DID_OPL_TYPE` and the
stored identity come from the ESP32-S31 port; an ArduPilot from ardupilot.org has the others, and takes
the identity from the GCS at every boot.

ArduPilot: [Remote ID](https://ardupilot.org/copter/docs/common-remoteid.html).

---

## TUNING

### PID tuning

**READ FROM VEHICLE** loads every value on the page, **WRITE ALL** sends them all; the status beside
them reports progress. The panels shown depend on the vehicle type reported:

| Vehicle | Panels |
|---------|--------|
| **Copter, Sub** | **RATE PID** — roll, pitch, yaw P / I / D (`ATC_RAT_*`); **ANGLE P** — roll, pitch, yaw (`ATC_ANG_*_P`); **PRIMARY CONFIG** — THR HOVER (`MOT_THST_HOVER`), SPIN ARM / SPIN MIN, CLIMB P / I (`PSC_ACCZ_P/I`), RC FEEL (`ATC_INPUT_TC`), ANGLE MAX, WP SPEED (`WPNAV_SPEED`), RTL ALT |
| **Plane** | **RATE PID** — roll and pitch P / I / D / FF (`RLL_RATE_*`, `PTCH_RATE_*`), yaw damper (`YAW2SRV_*`); **ATTITUDE LIMITS** — time constants and rate limits (`RLL2SRV_*`, `PTCH2SRV_*`); **TECS — SPEED / HEIGHT** — climb and sink rates, time constant, damping, integrator, speed weight, pitch limits, `TECS_RLL2THR`, `TECS_VERT_ACC`; **PRIMARY CONFIG** — cruise airspeed, min / max airspeed, roll and pitch limits, trim / min / max throttle |

ArduPilot: [tuning process](https://ardupilot.org/copter/docs/tuning-process-instructions.html),
[AutoTune](https://ardupilot.org/copter/docs/autotune.html),
[Plane tuning](https://ardupilot.org/plane/docs/tuning-quickstart.html),
[TECS](https://ardupilot.org/plane/docs/tecs-total-energy-control-system-for-speed-height-tuning-guide.html).

### Ext tuning

Sliders for the values tuned most often on a copter: **RATE ROLL/PITCH** (moves `ATC_RAT_RLL_P` and
`ATC_RAT_PIT_P` together), **RATE YAW**, **LOITER SPEED**, **WP SPEED**, **RTL ALT** and **PILOT SPEED
UP** (cm/s or cm, as ArduPilot stores them). **READ FROM VEHICLE / WRITE TO VEHICLE**.

### Vibrations

Vibration on the three axes (`VIBRATION`, m/s²) as a live chart with its history, the current X / Y /
Z values and the **clipping** counts of the three accelerometers (each clip is a moment the sensor hit
its limit). Under 30 m/s² is good, 30–60 marginal, over 60 high — the numbers behind the VIBE
annunciator. ArduPilot: [measuring vibration](https://ardupilot.org/copter/docs/common-measuring-vibration.html).

A DJI aircraft smooths its accelerometer before sending it: the chart has a scale of its own, and 30 and 60
do not apply.

### Parameters

![Parameters](images/parameters.jpg)

The full parameter editor, in two parts.

**PARAM LIST** (left) — every parameter name the GCS knows, to read **only what you need**: on a slow
long-range radio a full read is thousands of packets and several minutes.

| Control | |
|---------|---|
| Search box | Type part of a name. |
| **All groups** | Filter by group (`ATC_`, `BATT_`, `COMPASS_`…). |
| Timeout | 2, 4 (default), 8 or 15 s per request: raise it on a high-latency link. |
| Click a name | Reads that one parameter and explains it in the strip under the table. |
| ☆ / ★ | Star a parameter for quick re-reading (remembered). |
| **READ LISTED** | Reads every parameter currently listed (after a search or group filter). |
| **READ ★** | Reads all starred parameters. |
| Queue | The requests in progress and those that timed out. |

**Editor** (right):

| Control | |
|---------|---|
| **READ ALL** | Loads the whole list. On ArduPilot it comes as one file over MAVLink FTP (`@PARAM/param.pck`, a few dozen packets, seconds even on a telemetry radio); the counter beside the bar says *FTP* and the time it took. A vehicle that does not answer FTP is read the old way, one PARAM_VALUE per parameter (*no FTP · one by one…*, minutes on a slow link). |
| **WRITE CHANGED** | Sends every value you edited (an edited value gets an orange border) and reports how many were written. |
| Filter box | Filters the loaded parameters by name. |
| **SAVE .PARAM** | Saves the loaded list to a Mission Planner-compatible `.param` file (`NAME,VALUE` per line) — a backup before you change anything. |
| **LOAD .PARAM** | Opens a `.param` file and **writes every parameter in it to the vehicle straight away**, one by one, then says how many were loaded. There is no preview: load only a file made for this vehicle and firmware, disarmed. |
| Table | NAME, VALUE (a list where the parameter has listed values, ▦ for the bits of a bitmask, else click to edit and Enter to confirm), UNITS, MEANING / RANGE, DESCRIPTION. |
| Strip under the table | The selected parameter: what it does, its range, and **every number with its meaning** (the 48 protocols of `SERIALn_PROTOCOL`, for example) or every bit; click one to set it. *UP TO FIRMWARE 4.6.3* marks a parameter that newer ArduPilot releases renamed or dropped. |
| **UPDATE DESCRIPTIONS** | Downloads ArduPilot's documentation of the release the vehicle runs (the latest one when that release has none); **BUNDLED** goes back to the one shipped with the GCS, which covers the current firmware and the stable releases from 4.2 on. |

The reference is ArduPilot's [Copter](https://ardupilot.org/copter/docs/parameters.html) /
[Plane](https://ardupilot.org/plane/docs/parameters.html) /
[Rover](https://ardupilot.org/rover/docs/parameters.html) /
[Sub](https://ardupilot.org/sub/docs/parameters.html) parameter lists.

---

## TOOLS

### Simulation

ArduPilot SITL with one click — vehicle type, version, home, speed-up, **DOWNLOAD**, **LAUNCH &
CONNECT**, **STOP**, and a manual UDP connection. See [Simulator](simulator.md).

### LiDAR

A Livox Mid-360 read directly over the network and mapped live as a point cloud from the telemetry —
see [LiDAR point cloud](LIDAR.md).

### ROS

LiDAR, echo sounder and sonar data from ROS through rosbridge, averaged into a 3D surface — see
[ROS surface](ROS.md), with every setting of this page explained.
