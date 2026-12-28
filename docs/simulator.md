---
title: Simulator
nav_order: 11
description: ArduPilot SITL with one click, the ROV on Lake Garda, and connecting to your own simulator
---

# Simulator

**SETUP → TOOLS → SIMULATION** runs ArduPilot's software-in-the-loop simulator (SITL) — the real
autopilot firmware, flying a physics model on the PC — and connects to it. Everything in the GCS
works against it: missions, modes, parameters, failsafes, logs. ArduPilot:
[SITL](https://ardupilot.org/dev/docs/sitl-simulator-software-in-the-loop.html),
[using SITL for testing](https://ardupilot.org/dev/docs/using-sitl-for-ardupilot-testing.html).

![SITL launcher](images/setup-simulation.jpg)

## Launch

| Field | |
|-------|---|
| **VEHICLE TYPE** | See the list below |
| **VERSION** | Stable, Beta or Latest (development) firmware |
| **HOME POSITION** | Latitude and longitude of the start; the altitude is taken from the terrain under it (0 m for a ROV, see below) |
| **SPEED MULTIPLIER** | Run the simulation up to 10× faster than real time |

| Button | |
|--------|---|
| **DOWNLOAD** | Downloads the firmware of the chosen vehicle and version only (from `firmware.ardupilot.org`, kept in the app's data folder) — do it while you have a network, to launch later offline. |
| **LAUNCH & CONNECT** | Downloads the firmware if it is not there yet, starts the simulator and connects to it over TCP. |
| **STOP** | Disconnects and ends the simulator. |

The launch waits for the elevation of the home, so the vehicle starts on the ground and not under it. The
line underneath shows the state (*Not running*, downloading, running, an error). On Windows the
Linux binary runs inside **WSL**, which must be installed (`wsl --install` in an administrator
terminal, then a reboot). When a launch fails, the line says why:

| *Launch failed:* | What to do |
|------------------|------------|
| *WSL is not ready on this computer* | `wsl --install` in an administrator terminal, then restart Windows |
| *WSL has no Linux distribution* | `wsl --install -d Ubuntu`, then open Ubuntu once to create its user |
| *WSL cannot start its virtual machine* | Turn virtualization on in the BIOS (often off on handhelds and gaming PCs) and install the Windows component with `wsl --install --no-distribution` |
| *The default WSL distribution has no bash* | `wsl --install -d Ubuntu`, then `wsl --set-default Ubuntu` |
| Anything else | The last line the simulator printed; all of it is in the debug log (`data/debug/corv-gcs-debug.log`) |

| Vehicle | Model |
|---------|-------|
| Copter (Quad) | ArduCopter, standard quad |
| Copter 12S High-Speed | ArduCopter on a fast 12S quad frame |
| Tricopter 12S | ArduCopter, symmetric 12S tricopter (3 × Hobbywing X8 G2) |
| Helicopter | ArduCopter built for helicopters, with a set-up of its own (`default_params_heli.parm`): the rotor runs up on the interlock, **channel 7 high** (gamepad or RC override), and the simulated RPM sensor feeds the [rotor load](flight-screen.md#rotor-load) |
| Plane | ArduPlane on a 22 kg jet model: 300 km/h cruise, about 660 km/h top speed (needs ArduPlane 4.7+) |
| QuadPlane | ArduPlane VTOL (`default_params_quadplane.parm`) |
| Rover | ArduRover (`default_params_rover.parm`) |
| Boat (ArduRover, waves on Lake Garda) | ArduRover on the `motorboat` model |
| Sailboat (ArduRover, wing sail and wind vane) | ArduRover on the `sailboat` model, set up like the AutoSail drone |
| ROV · Sub (BlueROV2, vectored) | ArduSub, with GPS |
| ROV · no GPS (dead reckoning) | ArduSub with no GPS at all |

## The boat

**Boat** launches ArduRover on SITL's motorboat (`default_params_boat.parm`) and moves the home to the
southern basin of Lake Garda (45.4960 N, 10.6490 E). It is set up as a sonar survey boat: at most
2 m/s on the lanes, a 5 m/s southerly with gusts, and 0.5 m waves 12 m long coming from the south, so
the hull rolls, pitches and heaves in the telemetry. SITL's boat makes waves only once armed, and heaves
only with `SIM_WAVE_ENABLE 2`. Parameters changed while the simulator runs (WP_SPEED,
for one) are kept in its storage and are still there at the next launch.

## The sailboat

**Sailboat** launches ArduRover on SITL's sailboat (`default_params_sailboat.parm`) at the same spot
of Lake Garda as the boat, with the same southerly 5 m/s and chop. It is set up like the AutoSail
wing-sail drone: no motor, the rudder on output 1 (GroundSteering, ±35° at full steering), a wing turned by a
servo (MastRotation) and a wind vane that reads the apparent wind with no anemometer
(`WNDVN_TYPE 10`, `WNDVN_SPEED_TYPE 0`). The flight screen draws the
[SAIL · RUDDER](flight-screen.md#rotor-load) dials from it: the angle
commanded on each output and the apparent wind.

SITL's hull reads the wing on output 5, ±90° for 1000–2000 µs (`SIM_SAIL_TYPE 1`), so MastRotation is
on output 5 with `SAIL_ANGLE_MAX 90` — on AutoSail it is output 4 with `SAIL_ANGLE_MAX 180`. The hull
takes the rudder's 1000–2000 µs as ±35°, the same full steering as AutoSail's 1403–1597 µs on its
±180° servo; with AutoSail's narrow range the simulated hull would get only 7° of rudder and could not
bear away once stopped head to wind. With no motor, the wing is the throttle stick (RC3) in MANUAL;
AUTO and ACRO sail and tack by themselves.

## The ROV

Choosing a ROV moves the home to the **centre of Lake Garda** (45.60319 N, 10.67127 E), unless you
typed a home of your own. It is always launched at **0 m**: ArduSub's simulator keeps the water
surface at 0 m MSL whatever the home altitude, and a sub launched at the lake's own height (62 m in the
elevation data) floats in the air and cannot dive. The GCS puts that 0 on the lake surface, as it does
for a real ROV — the depth then reads correctly and the 3D view shows the vehicle under the lake. See
[Subs and ROVs](3D-NAVIGATION.md#4-subs-and-rovs).

**ROV · no GPS** starts ArduSub with the GPS driver and the simulated GPS off
(`default_params_subnogps.parm`): the autopilot has no position at all, as a ROV without DVL or USBL.
Launching it switches the [relative navigation mode](3D-NAVIGATION.md#5-navigation-without-gps) on;
**STOP** puts it back as it was. ArduSub's simulator has a flat bottom 50 m under the surface, so
neither ROV dives deeper.

Driving a ROV: a gamepad in [SETUP → Joystick / RC](setup.md#joystick--rc), or `MANUAL_CONTROL` from another
program on the simulator's second port (TCP 5762). ArduSub only takes pilot input from its own GCS
system ID (`SYSID_MYGCS`, `MAV_GCS_SYSID` from 4.7; 255), and reacts when that input stops for a few seconds
([pilot control failsafe](https://ardupilot.org/sub/docs/pilot-control-failsafe.html)) — in the
simulator it disarmed the vehicle.

## Your own simulator

**SITL MANUAL CONNECTION** connects over UDP to a simulator started elsewhere — MAVProxy's output,
`sim_vehicle.py`, a Gazebo setup — on `127.0.0.1:14550` by default. A TCP simulator
(`tcp:127.0.0.1:5760`) connects from [SETUP → COMMS → CONNECTION](getting-started.md#connect-a-vehicle).
To fly several simulators together, start each one with its own instance and SYS ID
(`sim_vehicle.py -I 1 --sysid 2` listens on TCP 5770, `-I 2 --sysid 3` on 5780) and add one link per
port — see [Several vehicles at once](getting-started.md#several-vehicles-at-once).
