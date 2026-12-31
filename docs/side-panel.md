---
title: Side panel
nav_order: 4
description: The GCS controls panel on the left of the flight screen — vehicle, set home, trail, mission, reboot, ADS-B, rotor load, zones, mute, target, RTL options, battery thresholds, message log, log replay
---

# Side panel (GCS controls)

The **GCS OPTIONS** tab on the left edge of the screen slides out a panel of controls that are
needed less often than the command bar. It starts closed; the tab, or the ✕ at the top, closes it again.
Each section folds on a click on its title, so you can keep open only what you use: ACTIONS and GCS OPTIONS
start open, the others folded.

| Section | What it is for |
|---------|----------------|
| [Vehicle](#vehicle) | what is connected |
| [ACTIONS](#actions) | set home here, clear the trail, read the mission, reboot the autopilot |
| [GCS OPTIONS](#gcs-options) | simplified interface, ADS-B traffic, rotor load, restricted zones, frame preview, people and vehicles, mute the GCS |
| [INTERFACE](#interface) | one switch for each optional part of the screens |
| [TARGET](#target) | a reference point to fly to, with an arrow and a distance |
| [RTL OPTIONS](#rtl-options) | return-to-launch and Smart RTL parameters |
| [BATTERY THRESHOLDS](#battery-thresholds) | the cell voltages the battery colours go by |
| [MESSAGE LOG](#message-log) | every autopilot message of the session |
| [LOG REPLAY](#log-replay) | replay a `.tlog` or `.bin` flight log |

<p align="center"><img src="images/side-panel.png" width="260" alt="The side panel"/></p>

## Vehicle

The box at the top, always in sight.

| | |
|---|---|
| **VEHICLE** | The vehicle family from its heartbeat: Copter (multirotors and helicopters), Plane (fixed wing and VTOL), Rover (rovers and boats) or Sub |
| **SYS ID** | Its MAVLink system ID (1 unless changed with `SYSID_THISMAV`, `MAV_SYSID` from firmware 4.7) |
| **FW** | The firmware version it reports |

`--` everywhere means no vehicle is connected.

## ACTIONS

| Button | What it does |
|--------|--------------|
| **SET HOME** | After a confirmation, makes the vehicle's **current position** its new home (`MAV_CMD_DO_SET_HOME`): RTL and the relative altitudes then refer to it. A message says whether the autopilot took it; it needs a 3D GPS fix and a healthy EKF. Useful when the vehicle was armed somewhere else than where it should return, e.g. a boat launched from a pier. |
| **CLEAR TRAIL** | Erases the red trail of the path flown, in 3D and on the mini-map; it starts again from the current position. |
| **READ MISSION** | Asks the autopilot for its mission list (`MISSION_REQUEST_LIST`). To download the mission into the editor and see it on the map and in 3D, use **READ** on the [FLIGHT PLAN](mission-planning.md#upload-read-save) tab. |
| **WPT** | Active mission item / number of items, as the autopilot reports them (`MISSION_CURRENT`) — the same as **MISSION** in the NAVIGATION card of the flight screen. |
| **REBOOT FC** | After a confirmation, reboots the autopilot (`MAV_CMD_PREFLIGHT_REBOOT_SHUTDOWN`) — needed after some parameter changes (a new frame, a serial port protocol, a calibration that asks for it). **Greyed out while armed.** The link drops and comes back when the autopilot has restarted. |

## GCS OPTIONS

| Option | Default | |
|--------|---------|---|
| **SIMPLIFIED INTERFACE** | off | Hides the engineering and detail parts of the screens listed under [INTERFACE](#interface), leaving the flight instruments, the map and the commands. Turned off, everything is shown again. It reads as on only while all the switches of INTERFACE are at the simplified setting. **Remembered between sessions.** |
| **SHOW ADS-B TRAFFIC** | on | Manned-aircraft traffic in the 3D view, on the mini-map and in the traffic table. The same switch as SYS CONFIG → AIRSPACE → ADS-B TRAFFIC. See [ADS-B traffic](flight-screen.md#ads-b-traffic). |
| **SHOW ROTOR LOAD** | on | The rotor load schematic beside the mini-map. The same switch as SYS CONFIG → ROTOR LOAD → SCHEMATIC. See [rotor load](sys-config.md#rotor-load). |
| **RESTRICTED ZONES** | off | UAS geographical zones within 50 km of the vehicle and the mission on the mini-map, the FLIGHT PLAN map and the 3D terrain, with flags beside the altitude cells, TERR ALT flashing above a height limit (120 m in Europe, 400 ft in the US) and an alarm on arming inside a zone. The same switch as SYS CONFIG → UAS GEO ZONES. **Remembered between sessions.** See [restricted zones](flight-screen.md#restricted-zones). |
| **FRAME PREVIEW** | off | The edge of the camera's picture drawn on the ground, in the 3D view and on the mini-map, with a small ring where the camera looks. It is open on the side where the picture reaches the sky, or ground more than 3 km away. The direction comes from the **gimbal** when the vehicle has one (while it is silent nothing is drawn), else from the fixed mount of [SETUP → CAMERA → CAMERA GEOLOCATION](setup.md#camera-geolocation). The angle of view comes from the vehicle (CAMERA_FOV_STATUS: on ArduPilot set `CAM1_HFOV` and `CAM1_VFOV`), zoom included; without it, from the HORIZONTAL FOV of the same page narrowed by the **CAMERA ZOOM** typed under the switch. The line under the switch says which is in use. |
| **PEOPLE AND VEHICLES** | off | In the packages that carry the detector: looks for people and vehicles in the FPV stream and puts them on the ground, in the 3D view and on the 2D map, with distance, height difference and speed. See [people and vehicles](flight-screen.md#people-and-vehicles). |
| **LTE OVERLAY** | on | The CELLULAR LINK card of the flight screen's right column, on the cellular link. The cell sites on the maps have their own switch in CELLULAR LINK. See [LTE cells](flight-screen.md#lte-cells). |
| **MUTE GCS OUTPUT** | off | Stops **everything the GCS sends** to the vehicle: heartbeats, commands, mode changes, parameter writes, joystick RC override, RTK corrections, mission uploads. The GCS keeps receiving and displaying. For listening in on a vehicle flown by another ground station without interfering, or for replaying a link. The HUD says *GCS output MUTED — no messages will be sent*. **It is remembered between sessions**: if buttons seem to do nothing, check here first. Note that with the output muted the vehicle sees no GCS heartbeat, which can trigger its GCS failsafe if one is configured. |

## INTERFACE

One switch for each optional part of the screens; **SIMPLIFIED INTERFACE** sets them all at once, and
each can then be turned back on by itself. Nothing hidden stops working: the keys stay, a button that is
on stays in sight, and a drawer left open is closed. Remembered between sessions.

| Switch | Shown in the simplified interface | What it hides |
|--------|:---:|---------------|
| **NAVIGATION DETAILS** | no | latitude and longitude, cross-track error and time to the waypoint in the NAVIGATION card (mission bar, home and target stay) |
| **SPEED AND ALTITUDE TAPES** | no | the two tapes of the HUD; the FLIGHT card on the right then shows both figures |
| **HORIZON AND TRAJECTORY BUTTONS** | no | the two buttons of the view tools (keys `T` and `P` still work) |
| **FPS COUNTER** | no | the frames per second under the view tools |
| **EKF · SENSORS · FFT TABS** | no | the three engineering drawers on the left edge (the EKF chip in the top bar still opens EKF STATUS) |
| **ALTITUDE REFERENCE BUTTON** | no | the MSL / HAE / REL / AGL button of the bottom bar |
| **MISSION SPEED FIELD** | no | the SPD field and SET button of the bottom bar |
| **VEHICLE ID SELECTOR** | no | the vehicle chip of the top bar; it shows by itself with more than one vehicle |
| **TARGET · RTL · LOG SECTIONS** | no | those three sections of this panel (BATTERY THRESHOLDS stays) |

The ADS-B, rotor load, restricted zones, frame preview, people and vehicles and LTE switches of GCS
OPTIONS are separate and are not changed by SIMPLIFIED INTERFACE.

## TARGET

A point of reference for the pilot — a person to reach, a landing spot, the boat to return to.

1. Type its **LAT** and **LON** in decimal degrees (e.g. `45.60319`, `10.67127`).
2. Press **SET TARGET**.

Or press **SELECT BY CLICK** and click the point in the 3D view.

The target then appears as a **red pole with a sphere and a ring** in the 3D view and as a red dot on
the mini-map, and the NAVIGATION card of the flight screen shows **TARGET**: an orange arrow pointing
to it relative to the vehicle's nose (straight up = dead ahead) and the **distance** (m, or km beyond 1 km). **CLEAR** removes it.

The target is a display aid only: **nothing is sent to the vehicle**. To make the vehicle fly there,
plan a waypoint on it in FLIGHT PLAN, or fly there yourself following the arrow.

## RTL OPTIONS

The parameters that decide how the vehicle comes home, in user units (the GCS converts to the
centimetres ArduPilot stores):

| Field | Parameter | |
|-------|-----------|---|
| **RTL ALT (m)** | `RTL_ALT`, `RTL_ALT_M` from 4.7; Plane `RTL_ALTITUDE` | Height above home the vehicle climbs to (if lower) before flying back. 0 = return at the current height. |
| **RTL ALT FINAL (m)** | `RTL_ALT_FINAL`, `RTL_ALT_FINAL_M` from 4.7 | Height it descends to over home at the end: 0 = land; above 0 = hover there. |
| **RTL SPEED (m/s)** | `RTL_SPEED`, `RTL_SPEED_MS` from 4.7 | Horizontal speed on the way back; 0 = the waypoint speed (`WPNAV_SPEED`). |
| **SRTL POINTS** | `SRTL_POINTS` | Smart RTL: how many points of the path flown the vehicle remembers to retrace (0 disables Smart RTL; needs a reboot). |
| **SRTL ACCURACY (m)** | `SRTL_ACCURACY` | Smart RTL: how closely the remembered path follows the real one. |

**READ FROM VEHICLE** asks the vehicle for the ones the GCS does not hold yet, by the names its
firmware uses; a field the vehicle has no parameter for stays greyed (a plane has no Smart RTL).
**WRITE TO VEHICLE** sends only the fields you changed. ArduPilot:
[RTL mode](https://ardupilot.org/copter/docs/rtl-mode.html),
[Smart RTL](https://ardupilot.org/copter/docs/smartrtl-mode.html).

## BATTERY THRESHOLDS

The voltages of one cell, the same as in [SYS CONFIG](sys-config.md#battery-gauge):

| Field | |
|-------|---|
| **WARNING CELL (V)** | below it the battery turns amber |
| **CRITICAL CELL (V)** | below it, red |
| **EMPTY CELL (V)**, **FULL CELL (V)** | 0 % and 100 %, where the charge is worked out from the voltage |

**APPLY BATTERY LIMITS** puts them in use.

## MESSAGE LOG

Every text message the autopilot sent in the session (`STATUSTEXT`), oldest first, scrolled to the
newest: errors prefixed `[ERR]`, warnings `[WRN]`. The same messages appear briefly over the HUD; here
they stay, so a pre-arm failure or a calibration result can be read again. Select and copy the text
to paste it elsewhere. The full log, including the GCS's own events, is also in the
[debug log](sys-config.md#application).

## LOG REPLAY

Shown while no vehicle is connected.

1. **OPEN LOG FILE…** and choose an ArduPilot telemetry log (`.tlog`, written by any GCS — the GCS's
   own are in `data/logs`) or a DataFlash log (`.bin`, from the autopilot's SD card).
2. The panel shows **FILE**, **FORMAT**, **DUR** (duration) and **MSGS** (messages); the flight screen
   behaves as if the vehicle were connected: HUD, 3D, mini-map, annunciators, the mission.
3. The **REPLAY** timeline at the bottom right: **▶** play / **❚❚** pause, the time elapsed, the
   scrubber to jump anywhere, the total time, **×** to unload. The red trail is the whole recorded
   flight, on the maps and in 3D, from the moment the log is loaded and wherever the cursor is.
4. **UNLOAD** (or ×) ends the replay.

A `.bin` with IMU samples also feeds the [vibration spectra](flight-screen.md#vibration-fft): the
GCS computes them from the log at the resolution set in
[SYS CONFIG → FFT FROM LOGS](sys-config.md#fft-from-logs).

Replay works in the relative navigation mode too: a ROV dive without GPS replays with its
dead-reckoned position ([navigation without GPS](3D-NAVIGATION.md#5-navigation-without-gps)).
ArduPilot's [logs](https://ardupilot.org/copter/docs/common-logs.html) page explains the two kinds of log.
