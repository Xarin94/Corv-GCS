---
title: Flight screen
nav_order: 3
description: The FLIGHT DATA tab element by element — view buttons, HUD, the right column (flight, navigation, traffic), the rotor load, annunciators, restricted zones, ADS-B traffic, target, command bar, mini-map, strips, FPV, logs and replay
---

# Flight screen

The **FLIGHT DATA** tab: the terrain ahead in 3D, an aviation-style head-up display over it, the
annunciators beside it, a mini-map, and around it:

- the **right column** shows what the vehicle is doing, one glass card per function over the 3D
  view: FLIGHT (the six data cells in an aviation 2-column matrix: speeds and load on the left,
  altitudes and clearance on the right), NAVIGATION (the mission's progress, the waypoint, home, the
  target, coordinates), TRAFFIC and CELLULAR LINK; the annunciators stand at the top left, the
  rotor load floats by the mini-map;
- the **header** along the top has the tabs and, on its right, the health of link, GNSS, battery and
  navigation filter, each clickable to open its settings or diagnostics;
- the **command bar** along the bottom has the commands: altitude reference and flight time, the flight mode and
  mode buttons, the mission speed, and ARM / DISARM.

This page goes through it element by element.

![Flight screen](images/flight-hud.jpg)

| Where | What | Section |
|-------|------|---------|
| Top edge of the window | Title bar (minimise, maximise, close) — appears when the mouse reaches the top edge | [Window](#window-header-and-tabs) |
| Top, left | **CORV SYSTEMS** (opens corvsystems.com), the tabs | [Window](#window-header-and-tabs) |
| Top, right | System health (LINK, GNSS, BATT, EKF), the vehicle shown, the theme | [System health](#system-health) |
| Bottom right, beside the right column | The view buttons (FPV, satellite, 1P / 3P, horizon lock, trajectory) and the FPS | [View buttons](#view-buttons) |
| Centre | The Basic-T HUD over the 3D view | [The HUD](#the-hud) |
| Right | The right column: FLIGHT (2-column Speed/Altitude matrix), NAVIGATION, TRAFFIC, CELLULAR LINK | [Right column](#right-column) |
| Top left | Annunciators: red warnings (pulsing), amber cautions (3× onset pulse, then steady), PROXIMITY in yellow | [Annunciators](#annunciators) |
| Under the annunciators | Zone flags: NO-FLY, MAX n m, ALT LIMIT, when RESTRICTED ZONES is on | [Restricted zones](#restricted-zones) |
| Left edge | EKF STATUS tab; open, a bar with three charts of the estimator's last 20 s | [EKF status](#ekf-status) |
| Left edge, under it | SENSORS tab; open, the readings of the vehicle's own sensors | [Sensors](#sensors) |
| Left edge, under it | FFT tab; open, the IMU vibration spectrum now and over the last 60 s | [Vibration FFT](#vibration-fft) |
| Over the mini-map | Autopilot messages | [Messages and banners](#messages-and-banners) |
| Bottom centre | LIDAR and ROS strips, when those features are on (lifted above the replay bar) | [Strips](#lidar-and-ros-strips) |
| Bottom left | Mini-map (with touch-accessible + / − zoom buttons) | [Mini-map](#mini-map) |
| Bottom, right of the mini-map | Rotor load, flaps, or sail and rudder | [Rotor load](#rotor-load) |
| Beside them | CAMERA MARKS: the points located on the camera picture | [Locating points](#locating-points-on-the-picture) |
| Bottom | Command bar: arming state and commands | [Command bar](#command-bar) |
| Left edge, under FFT | GCS OPTIONS tab: the side panel (vehicle, actions, RTL, target, messages, log replay) | [Side panel](side-panel.md) |

## Window, header and tabs

- **Title bar**: the window has no system frame. Move the mouse to the very top edge and the
  minimise / maximise / close buttons slide in; the bar is also the drag handle to move the window.
- **CORV SYSTEMS** (top left) opens the CORV Systems website in the browser.
- **System health** (right of the header): LINK, GNSS, BATT and EKF, on every tab — see
  [System health](#system-health).
- **SYS ID selector** (next to it): the primary vehicle — the one this page shows — and how many
  are connected; open it to pick another. See
  [Several vehicles at once](getting-started.md#several-vehicles-at-once).
- **Tabs**: **FLIGHT DATA** (this page), **FLIGHT PLAN** ([mission planning](mission-planning.md)),
  **SETUP** ([vehicle setup](setup.md)), **SYS CONFIG** ([GCS settings](sys-config.md)). Leaving
  FLIGHT DATA does not stop anything: the link, logging, LiDAR and ROS keep running.

## View buttons

The column of buttons at the bottom right of the 3D view, beside the telemetry (the theme button is in
the header). A highlighted button is on. Under them, the frames per second the view is drawing: 60 is
the target (30 with *FRAME RATE: 30 FPS (ECO)* in [SYS CONFIG → 3D VIEW](sys-config.md#3d-view)). The keys work on the flight
screen only, never while typing in a field.

| Button | Key | Off → On |
|--------|-----|----------|
| **FPV camera** (camera icon) | | Cycles three states: **1st click** the video stream full screen instead of the 3D view; **2nd click** AR — the video with the isolines, the route, the trail, the predicted trajectory and the traffic over it, seen from where the camera is and looks, with its zoom; **3rd click** back to the 3D view. See [FPV video](#fpv-video). |
| **Satellite** (map icon) | **M** | On: satellite imagery draped on the terrain. Off: the **schematic chart** — black sky, contour lines, ridge lines ([below](#schematic-chart)). |
| **1P / 3P** | | **1P** first-person view from the aircraft's nose; **3P** chase camera behind and above it. The label shows the current view. |
| **Horizon lock** | **T** | In first person, the camera stops pitching with the aircraft: the horizon stays level and only heading and bank show. Useful on a rolling boat or a pitching plane. |
| **Trajectory** | **P** | The predicted path ahead: a corridor about 2 m wide at the aircraft widening to 12 m at the end of the prediction, with a cross-bar every 5 s of flight. Built from the current speed, bank (and the bank the autopilot is commanding) and vertical speed; nothing is drawn below 2 m/s. |
| **Theme** | | Dark (default) or light interface. In the light theme the schematic chart becomes green relief under a pale sky. |

**First person (1P)**: hold the **arrow keys** to look around, or drag with the mouse or a finger —
up/down pitch the view up to 90°, left/right turn it up to 110°; letting go returns the view to the
nose. The HUD stays fixed to the nose like a glass, so while you look aside it slides off.

**Chase view (3P)**: it starts behind the aircraft; drag with the mouse or a finger to orbit the aircraft, scroll or pinch to zoom (50 m to 2.5 km). The
camera stays at least 30 m above the terrain under it, except over water, where it can follow a ROV
under the surface. Far out, a ring marks the aircraft.

## The HUD

Speed, altitude, heading, vertical speed and G-load are drawn the way an airliner's head-up display
draws them, so the picture reads at a glance:

- **Pitch ladder** and **horizon line**, rolling with the aircraft; the **bank arc** with its pointer
  at the top.
- **Flight-path marker** (the small circle with wings): where the aircraft is actually moving through
  the air, with the wind estimate taken out — not just where the nose points. On a crabbing plane it
  sits off to the side; in a climb it sits above the horizon.
- **Speed tape** (left): airspeed on planes, with the ground speed under it; ground speed on every other
  vehicle. **Altitude tape** (right): m MSL, or relative, with the radar altimeter (*RA*) or the height
  above the terrain model (*AGL*) under it. The present value stands in the window; the white arrow on the
  scale is where it will be in **6 seconds**. The tan hatching on the altitude tape is the **ground**
  under the vehicle.
- **Targets** in cyan: an arrowhead on the inner side of each tape points at the target on the scale, its
  figure above the tape. The altitude's shows in AUTO, GUIDED and RTL.
- **Target speed**: that of the mission the vehicle holds, uploaded or read in this session, for the leg
  being flown: the last speed the mission asked for or SET on the bottom bar, else the vehicle's own
  (`WPNAV_SPEED`, `WP_SPEED`…). A plane in AUTO, GUIDED or RTL reports the airspeed it flies to, and the
  arrowhead points at that.
- **Height limit**: with [RESTRICTED ZONES](#restricted-zones) on, inside a zone with a ceiling the
  altitude tape is hatched in red from the highest altitude allowed upwards, *MAX n* in m MSL on its line:
  the lowest ceiling over the vehicle, added to the height of the ground under it. Amber when a zone that a
  permission opens sets it; hatched from the ground up in a no-fly zone. Outside the zones there is no
  hatching: the general limit (120 m / 400 ft) has its flag only.
- **VS**, the vertical speed (m/s), is a figure under the speed tape.
- **Mode line** (top centre): ARMED / DISARMED, the flight mode, and with a mission or a
  target the waypoint being flown and the cross-track error. A new mode stands in a white frame for 10 s.
- **Navigation compass** (top right, over the telemetry column; heading up): the **heading** in the box over it; **H** is home,
  the cyan diamond the waypoint, the red disc the
  [target](side-panel.md#target), the hollow diamond the ground track. The small white arrow inside the
  ring is the **wind**: it stands where the wind blows from and points at the aircraft. Beside the compass
  the wind speed, the distances to home and to the waypoint, and the time to the waypoint. Where the
  window has no room for it only the heading stays, at the top.

Colours have one meaning each: green for scales and engaged modes, white for present values, cyan for
what the autopilot flies to, tan for the ground; amber and red are left to alerts. Disarmed, the
symbols turn grey.

## Data cells

The six cells of the FLIGHT card, the first of the [right column](#right-column), arranged in an
aviation 2-column matrix (speeds and load on the left, altitudes and clearance on the right): the
top primary row shows **Airspeed** (left) and **Altitude** (m MSL, right) in larger framed figures;
under them sit **Ground Spd** and **Terr Alt** (height above the terrain model, m AGL), then
**G-Load** and **LiDAR** (the downward rangefinder, m; *NO CONTACT* when that of a DJI aircraft sees no ground). On **ArduRover** (rovers and boats) and
**ArduSub**, where aerodynamic airspeed / TAS does not apply, the primary speed cell switches
automatically to **Ground Spd** alone (collapsing the duplicate speed cell). The unit follows the figure.

Each cell can show any of: airspeed, ground speed, vertical speed, G-load, altitude MSL, height above
terrain, LiDAR/rangefinder, roll, pitch, heading, battery V / A / %, GPS satellites, HDOP, link
quality, vibration X / Y / Z, angle of attack, sideslip, RTK baseline and RTK accuracy — with a
multiplier (e.g. ×3.6 to show m/s as km/h) and your own unit label. Set them in
[SYS CONFIG → HUD DATA FIELDS](sys-config.md#hud-data-fields).

While the HUD tapes show speed and altitude, the two cells that would repeat them are hidden; they come
back in the chase view, in a narrow window, and with another unit or multiplier.

Altitude includes the **altitude offset** set in SYS CONFIG. For a sub the altitude is true MSL and
TERR ALT shows minus the depth (see [subs and ROVs](3D-NAVIGATION.md#4-subs-and-rovs)).

With [RESTRICTED ZONES](#restricted-zones) on, the **TERR ALT** figure flashes red while the vehicle
is above a height limit: a zone's ceiling, or 120 m in Europe / 400 ft in the US.

## Satellite detail

Around the aircraft the 3D view draws sharper imagery than on the rest of the terrain, up to the zoom
chosen in **SYS CONFIG → 3D VIEW → SATELLITE DETAIL**:

| Zoom | Ground pixel (mid latitudes) | |
|------|------------------------------|---|
| 16 | 1.6 m | Off: the terrain textures alone |
| 17 | 0.8 m | |
| 18 | 0.4 m | Default |
| 19 | 0.2 m | |
| 20 | 0.1 m | The sharpest the imagery has |

The sharper levels cover less ground (zoom 20: about 200 m around the aircraft) and are used only
when the camera is close enough to show them: at 1000 m above the ground zoom 17 and 18 are enough.
Each step up doubles the detail, and the tiles downloaded when flying low and fast — at zoom 20,
50 m above the ground at 26 m/s, about 0.5 MB/s. The tiles are kept for offline use like those of
the 2D map; where none is available the terrain texture shows. **RELOADING MAP…** in the middle of the
screen means the terrain around the aircraft is being rebuilt (a jump to a new area, a log loaded).

## Terrain range and haze

The 3D terrain is built out to **35 km** around the aircraft, and the haze thickens towards that
edge so that the end of the terrain never shows. Satellite imagery covers the nearer **10 km**;
beyond it the terrain is coloured by height. Both distances are set in **SYS CONFIG → SYSTEM
CONFIG**:

- **3D TERRAIN RADIUS** — 35, 50 or 70 km. The haze moves with the edge: at 70 km the ground 25 km
  away is about a third hazed instead of four fifths at 35 km. Each step loads more elevation tiles
  and draws more terrain.
- **3D SATELLITE RADIUS** — 5, 10, 15, 20 or 30 km. Imagery farther out is drawn at lower zooms:
  going from 10 to 30 km adds about 15 MB of video memory but about a thousand tiles to download
  the first time an area is seen.

## Schematic chart

![The drawn chart, dark theme](images/flight-synthetic.jpg)

![The drawn chart, light theme](images/flight-synthetic-light.jpg)

With the satellite imagery off (**M**) the terrain becomes a chart, in the style of the mission
simulations in *Top Gun: Maverick*: black sky, near-black ground with a fixed north-west hillshade,
contour lines every 10 m with brighter ones every 50 m and amber ones every 250 m (each level fades
out where its lines would crowd), a white line along every ridge that hides the ground behind it and
a brighter one along the horizon, a faint 1 km grid, out to 30 km. **MAP BRIGHTNESS** in SYS CONFIG
scales the whole drawing. With the light theme it is green relief under a pale blue sky.

The schematic chart is also where the GCS draws the height cue for flying low, water surfaces and
the relative navigation frame — see [3D view, water and ROVs](3D-NAVIGATION.md).

## What is drawn over the terrain

- **Mission route**, as the flight plan draws it: plain waypoints with number and height, surveys as
  dashed passes, circles as rings with the direction of turn, landing and return to launch as flown
  — details in [3D view, water and ROVs](3D-NAVIGATION.md#1-the-mission-in-3d).
- **Home**: a ring on the ground, a pole and the H symbol.
- **Trail**: the path already flown, a thick red line. **CLEAR TRAIL** in the
  [side panel](side-panel.md#actions) erases it; it also restarts by itself after a jump of more
  than 2 km (a new connection, a log loaded).
- **Target**: a red pole with a sphere and a ring, where you placed it from the
  [side panel](side-panel.md#target).
- **ADS-B traffic**: see [below](#ads-b-traffic).
- **Other vehicles** connected at the same time: a square in their colour with their trail, ΔH and
  distance — see [Several vehicles at once](getting-started.md#several-vehicles-at-once).
- **Restricted zones**, painted on the ground when RESTRICTED ZONES is on: see
  [below](#restricted-zones).
- **LiDAR point cloud** and **ROS surface**, when enabled ([LiDAR](LIDAR.md), [ROS](ROS.md)).
- Lines and symbols stay a readable size in pixels at any distance; where the terrain hides them
  they are drawn again, faint.

## ADS-B traffic

Manned aircraft around you, from two sources merged into one list:

| Source | How | Needs |
|--------|-----|-------|
| **OpenSky Network** | The GCS asks the [OpenSky](https://opensky-network.org/) public API every 30 s for the aircraft in a box of ±0.5° around the vehicle (about ±55 km north–south) | Internet on the GCS PC |
| **ADS-B receiver on the vehicle** | `ADSB_VEHICLE` messages from an onboard receiver (uAvionix pingRX and similar) through the autopilot, about once a second | The receiver set up on the vehicle — ArduPilot [ADS-B receiver](https://ardupilot.org/copter/docs/common-ads-b-receiver.html) |

Where it shows:

- **3D view**: each aircraft as a **red circle** (larger the closer it is), labelled with its callsign
  (or ICAO address) and its **height relative to yours**, rounded to 10 m (`+340 m`, `−120 m`), with
  **↑ / ↓** when it climbs or descends faster than 2 m/s. Behind it, a fading trail of the last 3
  minutes, curved through its reports; between reports the circle moves on along its last track for
  at most 30 s.
- **Mini-map**: red dots, the callsign on hover.
- **Traffic table** (bottom right): the **4 nearest** aircraft — CALLSIGN, ALT (m, its reported
  altitude) and DIST (km from the vehicle). Empty rows are dimmed.

An aircraft not heard for 60 s disappears. Traffic is hidden in the relative navigation mode (the
positions would not be on a real map).

**On / off**: **SHOW ADS-B TRAFFIC** in the [side panel](side-panel.md#gcs-options) and **ADS-B
TRAFFIC** in [SYS CONFIG → AIRSPACE](sys-config.md#airspace) are the same switch (ticking one
ticks the other), remembered between sessions. Off stops the OpenSky requests, clears the list and
hides the table; the HUD confirms *ADS-B traffic enabled / disabled*.

The GCS only shows traffic; avoiding it is the vehicle's job (ArduPilot's ADS-B avoidance,
`AVOID_ADSB` mode) and the pilot's.

## Annunciators

<p align="center"><img src="images/annunciators.png" width="204" alt="Annunciators"/></p>

At the top left, one pill per condition flags anything wrong: red
**warnings** first, amber **cautions** under them, then the [restricted zone](#restricted-zones) flags. They are the conditions Mission Planner checks, read from `SYS_STATUS` sensor health,
`HEARTBEAT`, `EKF_STATUS_REPORT`, `VIBRATION`, `GPS_RAW_INT`, `RADIO_STATUS` and the autopilot's text
messages (a text-triggered flag holds 10 s). Some carry a live value under the label (satellites,
HDOP, RSSI or link quality, battery charge and voltage, EKF variance).

The battery, EKF, GPS and link flags also have buttons: **RTL Now** (battery and EKF, while the vehicle
is armed and takes commands) sends it home at once, **Cells**, **Open EKF**, **GNSS** and **Link** open
the page with the detail.

**Warnings** (red):

| Flag | Lights when |
|------|-------------|
| **FAILSAFE** | the autopilot reports CRITICAL / EMERGENCY status, or a failsafe message |
| **RC** | RC receiver unhealthy, radio / throttle failsafe |
| **GPS GLITCH** | the EKF reports the GPS glitching |
| **GPS JAM** / **SPOOF** | the GNSS receiver reports jamming / spoofing |
| **GPS** | GPS unhealthy, no fix, or no more data from a receiver that was sending |
| **VIBE** | vibration above 60 m/s², or accelerometer clipping (held 10 s) |
| **IMU**, **COMPASS**, **BARO**, **AHRS**, **AIRSPD**, **MOTOR** | that sensor or subsystem reported unhealthy |
| **FENCE** | geofence breached |

**Cautions** (amber):

| Flag | Lights when |
|------|-------------|
| **EKF** | EKF variance above 0.5 |
| **VIBE** | vibration above 30 m/s² |
| **2D FIX** | GPS has only a 2D fix |
| **HDOP** | HDOP above 2.0 |
| **PREARM** | pre-arm checks failing (the autopilot's `PreArm:` message says which) |
| **MAG CAL**, **IMU CAL**, **BARO CAL** | a calibration is in progress |
| **BATT LOW** | battery below 20 %, or a low-battery message |
| **LINK** | link quality below 50 % or a weak RSSI |
| **TERRAIN** | the autopilot's terrain data unhealthy or missing |
| **LOG** | onboard logging failing |
| **LIDAR**, **OPT FLOW**, **PROX** | rangefinder, optical flow, proximity sensor unhealthy |

**PROXIMITY** (yellow) is not a fault: a rangefinder or a proximity sensor has something in reach. It
lists every direction where that is so (FORWARD, FORWARD RIGHT… BACK, UP, DOWN) with the distance as it
comes, the nearest one when several sensors look the same way, and goes when nothing is nearer than the
sensor's own maximum (`max_distance`) or the sensor has been silent for 3 s. `< 0.20 m` means closer than
the sensor can measure. It reads `DISTANCE_SENSOR` and `OBSTACLE_DISTANCE`, so a sensor with a long reach
shows it early and a downward rangefinder shows the ground itself, parked too. A click hides the
directions in reach now, each until it is out of reach.

A warning hides its own milder caution (EKF, VIBE, GPS → 2D FIX / HDOP, BATT → BATT LOW, LINK), so a
fault never shows twice. The ArduPilot pages on
[pre-arm checks](https://ardupilot.org/copter/docs/common-prearm-safety-checks.html),
[vibration](https://ardupilot.org/copter/docs/common-measuring-vibration.html) and the
[EKF](https://ardupilot.org/copter/docs/common-apm-navigation-extended-kalman-filter-overview.html)
explain each one.

**Click a flag to silence it**: it stays hidden until the next connection (PROXIMITY: see above). Silencing a warning also
hides its milder caution; silencing a caution still lets the warning through if the condition gets
worse. In the demo flight (no vehicle) a random flag lights now and then, to show where they appear.

## Restricted zones

**RESTRICTED ZONES** in the side panel's [GCS OPTIONS](side-panel.md#gcs-options) (or
[SYS CONFIG → UAS GEO ZONES](sys-config.md#uas-geo-zones)) shows the UAS geographical zones — where
a drone may not fly, may fly only up to a height, or only under conditions — on the mini-map, on the
[FLIGHT PLAN](mission-planning.md#map-layers) map and on the 3D terrain, and warns when the vehicle
breaks one. Off by default; remembered between sessions.

**Which zones.** Those within **50 km of the connected vehicle and of every point of the mission**:
nothing is downloaded for the demo flight or for places you are not flying. Only the sources of the
country in reach are asked (a flight in Italy never queries the FAA):

| Where | Source | What |
|-------|--------|------|
| United States | [FAA](https://www.faa.gov/uas/commercial_operators/uas_facility_maps) (no account) | UAS Facility Maps (the height LAANC can authorise near airports, 0–400 ft), national security UAS flight restrictions (full and part time), prohibited areas, restricted areas, national defense airspace TFR areas |
| Germany | [DFS DIPUL](https://maptool-dipul.dfs.de) | Airports, control zones, restricted areas, temporary restrictions, sensitive sites (military, prisons, power plants, substations, industry, police, authorities, embassies, hospitals), nature reserves and Natura 2000, outdoor pools. Not residential plots, roads, railways and waterways, where the rule is a lateral distance |
| France | [IGN / DGAC](https://www.geoportail.gouv.fr/donnees/restrictions-uas-categorie-ouverte-et-aeromodelisme) | *Vol interdit* and *Hauteur maximale de vol de N m* |
| Spain | [ENAIRE](https://drones.enaire.es) | Infrastructure, aeronautical and urban zones |
| Switzerland | [FOCA / BAZL](https://map.geo.admin.ch/?layers=ch.bazl.einschraenkungen-drohnen) | The whole country, one file |
| Italy, Austria, the other states | The national file, imported | **ED-269** or **ED-318** JSON, the EU format: SYS CONFIG → UAS GEO ZONES → **IMPORT FILE…**. Italy: log in to [D-Flight](https://www.d-flight.it), profile page → **Download UAS Zone Geo** |

There is no EASA service for the whole of Europe: each state publishes its own zones
([Regulation (EU) 2019/947](https://www.easa.europa.eu/en/domains/civil-drones/naa), article 15).
What is downloaded is kept on disk and asked again every 6 hours while the GCS runs; offline, the last
copy is used.

**Colours**, the same on the maps and on the terrain:

- **red with black bands** — no-fly, or authorisation required, from the ground up;
- **violet with black bands** — conditions apply (a notification, part time, by NOTAM, a nature
  reserve);
- **a solid colour** — the zone starts above the ground: the height that may be flown, red-orange at
  15 m, orange 30 m, amber 60 m, yellow 90 m, yellow-green 120 m. A floor given above sea level (a
  German control zone at 1569 ft MSL) is measured from the ground under each point on the terrain,
  from the ground at the zone's centre on the maps.

On the FLIGHT PLAN map a zone shows its name, limits and source with the mouse over it, and a legend
sits at the bottom left.

**Flags**, beside the altitude cells, for a copter or a plane with a position. Height is the
**TERR ALT** figure (above the terrain under the vehicle; above home when there is no terrain data):

| Flag | |
|------|---|
| **NO-FLY** (red) | In the air inside a no-fly zone; its name underneath |
| **MAX n m** (red) | Above the height a zone allows |
| **MAX 120 m** / **MAX 400 ft** — ALT LIMIT (red) | Above the general limit, zone or not: 120 m above the ground in Europe ([open category](https://www.easa.europa.eu/en/domains/civil-drones/drones-regulatory-framework-background/open-category-civil-drones)), 400 ft in the US ([Part 107](https://www.faa.gov/uas/commercial_operators)) |
| **ZONE** (amber) | Inside a zone where conditions apply |
| **MAX n m** (amber) | Under a zone's ceiling: how high you may go here |

Above a height limit the **TERR ALT** figure flashes red as well. Click a flag to silence it until the
next connection.

**Arming inside a zone** also writes a line in the HUD messages — red **ARMED IN A NO-FLY ZONE** with the zone's
name, amber **ARMED IN A RESTRICTED ZONE** where conditions apply, amber **ARMED UNDER A n m
CEILING** in a zone that allows less than the general limit. It is raised by the vehicle arming,
whether from the GCS or from the radio, not by connecting to a vehicle that is already armed.

The zones are advisory, as the authorities publish them (outlines simplified to about 3 m): the
state's official map and the NOTAMs are what applies, and temporary restrictions published only by
NOTAM (most US TFRs) are not included.

## EKF status

![EKF status](images/ekf-status.jpg)

The **EKF STATUS** tab on the left edge of the flight view (▶) slides a black bar out down the left
side, as the side panel's GCS OPTIONS tab does; its tab closes it again. The bar is
reopened at the next start if it was open. The 3D view, the HUD and the mini-map move right to make room. It
holds three charts of the **last 20 s** of ArduPilot's EKF3, and a header with the
solutions the filter itself flags as good (✓, green) or bad (✕, red). Under each chart the legend
gives the latest values; with the pointer on a chart, the values at that moment. The charts
start empty on every new connection.

**ArduPilot (EKF3).** While the bar is open the GCS asks for EKF_STATUS_REPORT, AHRS2 and
GPS_RAW_INT at 5 Hz (2 Hz otherwise) and puts the default rates back when it closes.

| Chart | What it shows | A sound estimate |
|-------|---------------|------------------|
| **EKF INNOVATIONS** | The test ratio of each measurement the EKF fuses — velocity, horizontal and vertical position, compass, airspeed (TAS, only with an airspeed sensor) — from EKF_STATUS_REPORT: how far the measurement lands from the prediction, scaled by its gate. Dashed lines at 0.5 and 0.8, the levels Mission Planner colours amber and red; at 1 the measurement is rejected. TERR is the terrain (rangefinder) ratio. | All lines under 0.5. A GPS glitch shows as POS H shooting up, with *GPS GLITCH* in the header. |
| **GPS ACCURACY** | The receiver's own horizontal and vertical accuracy in metres (and speed accuracy in m/s, when it reports one), from GPS_RAW_INT. Receivers that report no accuracy: HDOP instead. Nothing is drawn without a fix. FIX, SATS and HDOP above. | Flat and small (RTK: centimetres). The receiver does not know about a glitch: compare with POS H above. |
| **ATTITUDE EKF vs DCM** | Roll, pitch and yaw of the estimator flying the aircraft minus the backup one (AHRS2): the DCM while the EKF is active, the EKF after a fall back to DCM. VIBE (m/s² on x/y/z, amber over 30, red over 60) and CLIP (accelerometer clipping) above. | Within a degree or two. Several degrees in a sustained turn usually means the DCM is the one off; a step when the autopilot says *AHRS: DCM active*. |

A **DJI** aircraft sends no variances and no innovations, so the first and the last chart are others: see
[DJI](dji.md#ekf-sensors-and-vibration).

## Sensors

The **SENSORS** tab, under EKF STATUS, opens a bar in the same place: one at a time. It has a card per
kind of sensor, only those the vehicle sends, four times a second, and under each the last minute of one
figure, drawn between its own lowest and highest value:

| Card | Readings | From |
|------|----------|------|
| **INERTIAL UNITS** | Acceleration (m/s²), turn rate (°/s) and temperature of each unit | `RAW_IMU` or `SCALED_IMU`, `SCALED_IMU2`, `SCALED_IMU3`, `HIGHRES_IMU` |
| **COMPASS** | The field on the three axes and its strength, µT. The Earth's is 25 to 65 µT: a strength that changes as the motors speed up or near the ground is a disturbance | The same messages |
| **BAROMETER** | Pressure and temperature of each | `SCALED_PRESSURE`, `SCALED_PRESSURE2`, `SCALED_PRESSURE3`, `HIGHRES_IMU` |
| **AIRSPEED SENSOR** | Airspeed, differential pressure, temperature, calibration ratio | `AIRSPEED`, the pressure messages, `AIRSPEED_AUTOCAL` |
| **VIBRATION** | The three axes, m/s², and the clipping counts; amber over 30, red over 60 | `VIBRATION` |
| **SATELLITE RECEIVER** | Fix, satellites, HDOP (amber over 2), VDOP, the receiver's accuracies, jamming and spoofing; both receivers when there are two | `GPS_RAW_INT`, `GPS2_RAW`, `GNSS_INTEGRITY` |
| **DISTANCE AND FLOW** | Each rangefinder by the way it looks, the nearest obstacle and its direction from the nose, optical flow | `DISTANCE_SENSOR`, `RANGEFINDER`, `OBSTACLE_DISTANCE`, `OPTICAL_FLOW`, `OPTICAL_FLOW_RAD` |
| **AIR AND WATER** | Wind, humidity, water depth and temperature | `WIND`, `WIND_COV`, `HYGROMETER_SENSOR`, `WATER_DEPTH` |
| **POWER** | Batteries, board and servo rail voltage, generator | `BATTERY_STATUS`, `POWER_STATUS`, `HWSTATUS`, `GENERATOR_STATUS` |
| **MOTORS AND ENGINE** | RPM, voltage, current and temperature of each ESC, RPM sensors, fuel engine | `ESC_TELEMETRY_1_TO_4` to `29_TO_32`, `RPM`, `EFI_STATUS` |
| **FLIGHT COMPUTER** | Processor load, temperature and voltage, free memory, I²C errors | `SYS_STATUS`, `MCU_STATUS`, `MEMINFO`, `HWSTATUS` |
| **OTHER VALUES** | What scripts and custom firmware send, under their own names | `NAMED_VALUE_FLOAT`, `NAMED_VALUE_INT`, `DEBUG_VECT` |

A reading that has not come for 5 s is taken off. On an ArduPilot link the GCS asks at 2 Hz for the messages
that are not already coming, once the bar has been open for 4 s, and puts the default rates back when it
closes.

## Vibration FFT

![Vibration spectrum](images/fft.jpg)

The **FFT** tab, under SENSORS on the left edge, opens a bar in the same place: opening one
closes the others. It shows the vibration spectrum of the IMU, the three axes summed; **GYRO** or
**ACC** picks the gyros or the accelerometers for the chart and the waterfall.

- **Top**: the strongest lines of the last 2 s for the gyro and the accelerometer: frequency, level,
  and how far it stands over the local noise floor (the median of ±25 Hz around it, so the IMU
  filter's roll-off is not taken for a line). Lines below 5 Hz are left out.
- **SPECTRUM · NOW**: the newest spectrum, level in dB against frequency, with the highest level of
  the last 10 s as a thin amber line (**PEAK 10 s**). Beside the legend the peak, or the level under
  the pointer. The line over the chart says where the spectrum comes from and its resolution.
- **WATERFALL · LAST 60 s**: frequency down the plot from 0 Hz, time to the right, colour = level on
  a fixed −100 to 0 dB scale. With the pointer on it, the level at that frequency and time.

**From the vehicle.** The CORV firmware sends its spectrum with `HPF_FFT_ENABLE` = 1: 256
points at 800 Hz, 3.125 to 362.5 Hz in steps of 3.125 Hz, four times a second (the messages are
described in [FFT_SPECTRUM_PROTOCOL.md](FFT_SPECTRUM_PROTOCOL.md)). A `.tlog` replays the same.

**From a `.bin` log.** In [LOG REPLAY](side-panel.md#log-replay) the GCS computes the spectra itself
from the IMU samples in the log, with the FFT size, averaging and time step of
[SYS CONFIG → FFT FROM LOGS](sys-config.md#fft-from-logs), up to half the log's sample rate. A menu
over the chart picks the IMU and the stream (raw or filtered, batch, loop rate). The bar follows
the replay cursor: it stops with ❚❚, and after a jump it shows the 60 s before the new point.
Comparing a gyro's raw and filtered streams shows what the
[notch filters](https://ardupilot.org/copter/docs/common-imu-notch-filtering.html) take out; the
ArduPilot page on [measuring vibration](https://ardupilot.org/copter/docs/common-measuring-vibration.html)
says what levels to worry about.

## Messages and banners

- **Autopilot messages** (`STATUSTEXT`) appear over the mini-map and fade there after a few seconds;
  errors and critical messages in red, warnings in amber. GCS notices (connections, toggles, command
  results) appear there too. The whole history is in **MESSAGE LOG** in the
  [side panel](side-panel.md#message-log).
- **Mode banner**: on every mode change the new mode flashes large in the middle of the screen for
  2.5 s, in the colour of its kind (yellow manual, cyan assisted, green automatic, orange return /
  land).
- **Zone arming alarm**: with [RESTRICTED ZONES](#restricted-zones) on, arming inside a zone shows
  ARMED IN A NO-FLY ZONE (red), ARMED IN A RESTRICTED ZONE or ARMED UNDER A n m CEILING (amber)
  among the messages; the zone's flag is with the annunciators.
- **Command result toast**: every command the autopilot answers (`COMMAND_ACK`) shows briefly as
  `COMMAND: RESULT` — green ACCEPTED / IN_PROGRESS, red DENIED / FAILED / TEMPORARILY_REJECTED.

## LiDAR and ROS strips

Two thin strips at the bottom centre (lifted cleanly above the replay bar when a log is loaded), shown only while their feature is on:

- **SAR** — the search map: what the camera resolves on the ground now, the ground checked, **RESET MAP**
  ([SAR SURVEY](sys-config.md#sar-survey)).
- **LIDAR** — state LED, state (ACCUMULATING, LIVE ONLY · reason, PAUSED while a DJI aircraft turns fast, DEMO…), point count, and the triangles of the mesh on a DJI link, **CLEAR MAP**,
  **SAVE** (`.ply`). See [LiDAR point cloud](LIDAR.md).
- **ROS** — state LED, state, cells / coverage, **GRAY / DIST / ROUGH** colour, **VIEW ON / OFF**,
  **CLEAR**. See [ROS surface](ROS.md#3-on-the-flight-screen-the-ros-strip).

## Mini-map

![The map as the main view](images/flight-map.jpg)

Bottom left: the vehicle, its track, home, the mission, ADS-B traffic, the target and, when on, the
[restricted zones](#restricted-zones) on satellite imagery. It grows when the mouse is over it. **Click it** to swap it with the 3D view (the map
becomes the main view); **click the 3D view** (now small) to swap back. In the relative navigation
mode the map is empty (no real position to show).

**Zoom**: wheel, touchpad, a two-finger pinch, or the **+** and **−** buttons (inside the small map
under the mouse, beside the corner panel while the map is the main view). In the corner the map always
stays centred on the vehicle. As the main view a drag — mouse or one finger — moves it away; **◎**, a
double click or a double tap centres it on the vehicle again, and so does swapping back.

### LTE cells

With an LTEtelem cellular module (SETUP → COMMS → CELLULAR LINK) the module reports the LTE cell
it is camped on every 2 s (`CORV_CELL_INFO`). While these reports arrive the map shows:

- the **cell sites** within 10 km of the vehicle — white dots for the network of the serving cell,
  grey for the other operators when **ALL OPERATORS** is on; hover a dot for the operator, the eNB
  and its sectors. The serving site is shown however far it is;
- the **serving site** as a ring, joined to the vehicle by a **dashed line**: the mast that
  carries the link. Its colour is the link quality: **green** with RSRP from −100 dBm and SINR
  (averaged over the last readings) from 5 dB, **red** under −110 dBm or 0 dB or with no cell report
  for 5 s, **orange** in between;
- the cell figures (operator, frequency, signal, neighbours, cell changes, distance to the mast) are in
  the [CELLULAR LINK card](#right-column), not on the map.

The 3D view shows the same sites (the serving one and those within 10 km) as thin red poles 10 m tall on the terrain, and, in the
chase view, the same dashed line in the same colour from the vehicle to the top of the serving pole
(fainter where the terrain hides it). The first-person view has no line: it would start at the
camera; the mini-map always shows it.
A pole appears once the elevation tile under it is loaded.

Positions are estimates from crowd measurements, often a few hundred metres off, not surveyed
masts. Italy, San Marino and Vatican City come with the installer and work offline: about 580,000
LTE cells merged from [OpenCelliD](https://opencellid.org) (the export of the installer's date and
the June 2024 copy, CC BY-SA 4.0) and the final export of the Mozilla Location Service (March
2024, public domain), which holds many sites OpenCelliD never had. Elsewhere the cells within
100 km of the vehicle are downloaded on their own from the June 2024 OpenCelliD copy and kept on
disk. When the serving cell is in none of these:
- it is searched by its cell identity under the other networks of the country: a cell shared by two
  operators (Iliad and WindTre, TIM and Vodafone in small towns) is often listed under the
  partner's code. The CELLULAR LINK page then says *shared cell, listed under …*;
- if still missing it is looked up online in [beaconDB](https://beacondb.net) (and in the
  OpenCelliD API first, with a token), only that cell's identifiers being sent, and kept on disk.

The CELLULAR LINK page shows the serving cell and the neighbours in detail, where each position
comes from, the databases in use, and turns the overlay off with **SHOW CELL SITES ON THE MAP**;
there you can also add newer data: **DOWNLOAD FROM OPENCELLID** (today's file of a country, with a
free OpenCelliD token) or **IMPORT CSV** (any file in the OpenCelliD or MLS layout).

## Right column

The cards stand at the bottom of the view and grow upwards.

Glass cards over the 3D view, on the right, in the order a pilot scans them; click a card's title
to fold it. FLIGHT and NAVIGATION never fold by themselves; when every card open would not fit the window,
TRAFFIC and CELLULAR LINK fold to their titles by themselves (TRAFFIC still shows the number of
aircraft) and open with a click; the column then scrolls.

| Card | |
|------|---|
| **FLIGHT** | The six [data cells](#data-cells) in a 2-column Speed / Altitude matrix. In the third-person view, where the HUD is hidden, also ROLL, PITCH, HDG and V/S. |
| **NAVIGATION** | **MISSION**: active item / number of items and how far through the mission (`MISSION_CURRENT`), with a bar ticked at each waypoint (up to 24); *none* without a mission. In AUTO, GUIDED and the return modes, **TO WP** (distance to the active waypoint) and **CROSS-TRACK** (distance from the planned track, amber past 50 m), from `NAV_CONTROLLER_OUTPUT`. **HOME**: straight-line distance, with an arrow pointing home relative to the nose. **TARGET** when one is set (see [side panel → TARGET](side-panel.md#target)). Then compact side-by-side LAT and LON — in the relative navigation mode the **VN · NORTH, VE · EAST, VD · DOWN** velocities in m/s instead. |
| **TRAFFIC** | The 4 nearest ADS-B aircraft, their number in the title — see [ADS-B traffic](#ads-b-traffic); *No traffic reported* when there is none. Hidden when ADS-B is off. |
| **CELLULAR LINK** | On the cellular link, while the module reports its cell: **LTE CELL** (operator, eNB/sector), **FREQ · PCI** (downlink carrier frequency in MHz, from the EARFCN; the band, e.g. B20, if the frequency is not known), **RSSI** (the same value as the signal in the command bar), **RSRP · SINR**, **NEIGHBOURS** (cells the modem measures besides the serving one), **CELL CHANGES** since the module started, **MAST DIST** (to the serving site of the [mini-map](#lte-cells); NOT IN DB when the site is neither in the cell database nor found online). The rows turn amber for 5 s after a cell change; **LTE OVERLAY** in the side panel's GCS OPTIONS hides the card. |

## Rotor load

Bottom, right of the mini-map, with no card around it, when the vehicle's outputs are known
(**SHOW ROTOR LOAD**): the motors (or the sail and the rudder), and the flap indicator beside them
when the vehicle has flaps. It moves along with the map.

| | |
|---|---|
| **ROTOR LOAD** | Shown when the vehicle's outputs are known (**SHOW ROTOR LOAD**). For multirotors: a schematic of the frame with each motor coloured by its output — blue stopped, green, orange, red as the PWM rises past the thresholds. A motor that runs much harder than the others shows a weight imbalance, a failing motor or a bent arm. The motors are the ones the vehicle's outputs are assigned to (`SERVOn_FUNCTION`): a quadplane shows its four lift motors on the ring and the pusher in the middle, a twin its two engines side by side, a plane its throttle, a helicopter its rotor (RSC) output; until those parameters arrive, the vehicle type decides. A motor whose ESC reports its speed (DroneCAN, DShot, BLHeli: `ESC_TELEMETRY_x`) shows its **RPM** in place of its name; when the telemetry stops, the name comes back. |
| **ROTOR LOAD, helicopter** | The RSC output on the outer arc, and inside it the **rotor RPM** (an RPM sensor, or the ESC on the rotor's output) on an arc with its green band. Beside it the **collective** (COL), put together from the swashplate servos, and under it the **tail rotor** (TAIL), each a slider with its PWM. Source, scales and green bands in [SYS CONFIG → ROTOR LOAD](sys-config.md#rotor-load): green inside the band, amber outside. |
| **FLAPS** | Beside the rotor load, only when an output carries flaps or flaperons: the wing seen from the side with the flap at its deployment, read back from the outputs — 0 % flush with the wing, 100 % drawn at 30° down, reflex up to −10° — and the percentage underneath, blue retracted, green deployed. On/off with **SHOW ROTOR LOAD** in the side panel or in SYS CONFIG; frame and thresholds in [SYS CONFIG → ROTOR LOAD](sys-config.md#rotor-load). |
| **Gimbal** | Beside the rotor load, while the vehicle sends its camera gimbal's attitude (GIMBAL_DEVICE_ATTITUDE_STATUS, MOUNT_STATUS, or a [DJI link](dji.md)). The camera seen from the side on its mount, the nose to the right: the cone is what it sees and turns with the tilt, the ticks on the ring are the ends of its travel. **TILT** (from the horizon) and **PAN** (from the nose) in figures underneath. The drawing and the figures turn **red** at an end of the travel: the limits come from the vehicle (GIMBAL_MANAGER_INFORMATION: `MNT1_PITCH_MIN`… on ArduPilot). It only shows: the gimbal is not commanded from here. |
| **Power** | On a [DJI link](dji.md) while the aircraft does not send the speed of its motors, in their place: the electric power of the whole aircraft, battery voltage by current, on a 400 W scale. Blue under 25 W, green to 200, amber to 300, red above. An Air 3S hovers at about 90 W. |
| **SAIL · RUDDER** | For a sailboat (a Rover with `SAIL_ENABLE` or a MastRotation output; the GCS reads `SAIL_ENABLE`, `SAIL_ANGLE_MAX` and the `SERVOn_FUNCTION`, `_MIN`, `_TRIM`, `_MAX` it needs by itself when a Rover connects), in place of the rotor schematic: two dials seen from above, bow up, angles clockwise. The green foil, a NACA 0018 section turning about its stock at 30 % of the chord, is set at the angle commanded on the output — `SERVO_OUTPUT_RAW` as a fraction of the way from `SERVOn_TRIM` to `_MIN` / `_MAX`, the way ArduPilot spreads ±100 % over an output, times `SAIL_ANGLE_MAX` for the mast and **RUDDER MAX DEG** for the rudder. The wing's round leading edge points at that angle, into the wind; the rudder's trailing edge swings to the side it steers (+ = to starboard), as on a rudder angle indicator. The blue arc is where the trailing edge sweeps over the full travel (none when the mast turns all the way round). On the wing, the red stroke is the apparent wind coming in from the rim: `AppWndDir` from the wind vane, or `WIND` minus the heading. The measured position of a DroneCAN servo does not reach MAVLink (ArduPilot only logs it, `CSRV`), so the dials show the command. |

![The RPM of the ESCs on a quad](images/rotor-load-esc.png) ![Rotor RPM, collective and tail rotor of a helicopter](images/rotor-load-heli.png)

## System health

At the right of the header, on every tab. Each stays neutral while nominal and lights up only when it needs
attention: amber for a caution, red for a warning.

| | |
|---|---|
| **LINK** | no heartbeat for 3 s (shows the last RSSI / link quality) |
| **GNSS** | Fix type, satellites, HDOP. The better of the vehicle's two receivers (`GPS_RAW_INT` and `GPS2_RAW`): *GNSS 2* when it is the second, e.g. a receiver on the second GPS port while the first is set but empty. Red without a 3D fix (nothing from either receiver for 5 s shows *NO GPS*), amber with HDOP above 2.0. Click it to open **SETUP → RTK / GPS INJECT**. |
| **BATT** | battery unhealthy, critical or in failsafe |
| **EKF** | EKF variance above 0.8, or an EKF failsafe message |

In a narrow window the details (link rate, satellites, voltage) go first.

## Command bar

![Command bar](images/command-bar.png)

The commands, always in the same places: altitude reference and flight time on the left, mode and quick modes
in the middle, speed and the isolated ARM / DISARM on the right. Mode buttons stay neutral until their mode
is engaged. What the vehicle reports of itself is in the header: see [System health](#system-health).

| | |
|---|---|
| **MSL · GEOID** … | What the altitude is measured from. A click passes to the next, and the button carries the name of the one in use: see [altitude reference](#altitude-reference). Under it the **flight time**, which counts while armed, pauses when disarmed and adds up over the session. |
| **LINK** | The signal: radio RSSI and the remote end's (`RADIO_STATUS`, SiK-style radios, e.g. `RSSI 180/175`), or the link quality in %, or on a cellular link the LTE signal in dBm; five bars beside it. Then the link type and the data rate received (`TCP 75.8 kbps`, `SERIAL`, `UDP`, `LTE`). *OFFLINE* with no link; red *NO HEARTBEAT* when none has arrived for 3 s; amber at two bars, red at one. Click it to open **SETUP → CONNECTION** (or **CELLULAR LINK** on LTE). |
| **BATT** | Charge in %, pack voltage and current, and the cells (*BATT 3S*); the tooltip adds the voltage per cell and the thresholds. The percentage comes from the vehicle, or is computed from the cells and the voltage per cell of [SYS CONFIG → BATTERY GAUGE](sys-config.md#battery-gauge) when the vehicle reports none. Amber below the WARNING cell voltage, red below the CRITICAL one. Click it for the [battery menu](#battery-menu). |
| **EKF** | Health of the navigation filter: the largest variance of `EKF_STATUS_REPORT` (velocity, position, height, compass, terrain) — *OK*, amber *HIGH* above 0.5, red *BAD* above 0.8. On a DJI link, which has no variances, *LIVE* and how far the filter is from the GNSS. Click it to open [EKF STATUS](#ekf-status). |
| **Flight mode** | The current mode, its dot coloured by kind — yellow manual, blue assisted, green automatic, orange return / land — and the list to change it. Each quick mode button beside it wears a subtle class dot at rest and illuminates when its mode is engaged. See [Flight modes](flight-modes.md). |
| **TAKEOFF** | Enabled on the ground (dimmed in place once airborne so no adjacent control shifts). Opens the **slide-to-confirm** panel with the height above ground (default 10 m, the last one typed after that); drag the knob to the end of its track and it switches to [GUIDED](https://ardupilot.org/copter/docs/ac2_guidedmode.html), **arms the motors if they are not armed**, and sends `MAV_CMD_NAV_TAKEOFF` to that height, each step once the one before is confirmed by the vehicle. A plane goes to [TAKEOFF](https://ardupilot.org/plane/docs/takeoff-mode.html) instead, with `TKOFF_ALT` set to the height. Refused on a rover, a boat and a sub; a step that fails says which. |
| **AUTO** / **RESTART** | [AUTO](https://ardupilot.org/copter/docs/auto-mode.html): fly the mission loaded on the vehicle. While the vehicle is in AUTO the same button reads **RESTART**, in the same place and at the same width: it opens the **slide-to-confirm** panel to fly the mission again from an item you choose — typed, stepped with **−** / **+**, or **FIRST** and **CURRENT** (the item being flown) a click away — with what that item is (`WAYPOINT · 2 Area scan`, the segment numbered as its card in FLIGHT PLAN) when the mission on the vehicle is the one this GCS uploaded or read in the session, only its number otherwise. At the end of the slide [`MAV_CMD_DO_SET_MISSION_CURRENT`](https://mavlink.io/en/messages/common.html#MAV_CMD_DO_SET_MISSION_CURRENT) with the reset: the `DO_JUMP` counters rewind and a mission that had finished starts again (ArduPilot 4.4 and later); firmware without the command gets `MISSION_SET_CURRENT`. Not offered over MSP (INAV). |
| **FBWA** | Planes only: [Fly-By-Wire A](https://ardupilot.org/plane/docs/fbwa-mode.html), the stabilised manual mode to take over. |
| **POSHOLD** | Copters only: [PosHold](https://ardupilot.org/copter/docs/poshold-mode.html), stop and hold position. |
| **RTL** | [Return to launch](https://ardupilot.org/copter/docs/rtl-mode.html) mode, at once, no confirmation. |
| **LAND** | Opens the **slide-to-confirm** panel, which says what LAND does on this vehicle; at the end of the slide, [LAND](https://ardupilot.org/copter/docs/land-mode.html) mode — land where it is. A VTOL plane goes to QLAND, a sub to SURFACE; a fixed wing starts the landing sequence of its mission (`MAV_CMD_DO_LAND_START`), and says so when there is none. |
| **SPD … SET** | Target speed in m/s, sent as `MAV_CMD_DO_CHANGE_SPEED` with **SET** or Enter; the button reads *OK* when sent. Changes the speed of the mission being flown (or of GUIDED). |
| **Pre-arm** | *READY* (green): pre-arm checks pass (or armed); *CHECK* (red, blinking): the autopilot reported a pre-arm failure, which the tooltip quotes; *PRE-ARM* (grey): unknown yet. |
| **ARM / DISARM** | Asks for confirmation (`MAV_CMD_COMPONENT_ARM_DISARM`) and says whether the pre-arm checks pass. **FORCE ARM** skips the checks — only if you know which one fails and why. **DISARM** is refused by the autopilot while flying; **FORCE DISARM** cuts the motors at once, in flight too: the vehicle falls. |

In a narrow window the bar sheds the field labels first, then below about 1160 px the pre-arm text and the FBWA / POSHOLD shortcut (the mode list still has them). Home,
waypoint and target distances are in the [NAVIGATION card](#right-column).

<p align="center"><img src="images/dialog-arm.png" width="360" alt="ARM asks first"/> <img src="images/dialog-takeoff.png" width="360" alt="TAKEOFF: slide to confirm"/></p>

**Slide to confirm** (TAKEOFF, LAND, RESTART): the panel above the bar says what the command will do; drag the knob all the way right — with the mouse or a finger — to send it. Let go before the end and the knob springs back, nothing is sent. **✕**, **Esc**, 20 s without a touch or a lost link close it; the RESTART panel also closes when the vehicle leaves AUTO. RTL, AUTO and the modes go at once, without it.

<p align="center"><img src="images/dialog-restart.png" width="380" alt="RESTART in AUTO: the item to fly the mission again from"/></p>

The flight buttons are dimmed and do nothing with no vehicle connected. A mode the vehicle does not have says so instead of being sent.

### Battery menu

A click on **BATT** opens it under the header, on any tab; another click or the cross closes it. For every
battery the vehicle reports (BATTERY_STATUS) it shows:

- voltage, number of cells, current and charge;
- **each cell**: a bar between the empty and full voltages of
  [SYS CONFIG → BATTERY GAUGE](sys-config.md#battery-gauge) and the voltage to the millivolt, amber and red
  below the WARNING and CRITICAL ones. The number of the weakest cell turns amber once it is 30 mV under
  the strongest;
- the spread between cells, the charge used, and where the battery says so its capacity, temperature, time
  left and charge cycles.

Single cells need a battery monitor that measures them: a smart battery, or an ESC or board that reports
them. With only the pack voltage (the usual power module) the menu says so and gives the average.
**THRESHOLDS** opens the side panel at the voltages.

### Altitude reference

The button at the left of the command bar goes round four references. It changes the altitude tape, with
its ground, target and height limit, and the altitude cell of the FLIGHT card; missions, zones, the
terrain and everything sent to the vehicle stay as they were. The choice is remembered.

| Button | Measured from | How it is worked out |
|---|---|---|
| **MSL · GEOID** | Mean sea level | What the vehicle reports |
| **HAE · ELLIPSOID** | The WGS84 ellipsoid, what a GNSS receiver measures and RTK works with | MSL + the height of the geoid above the ellipsoid (47 m in northern Italy, −32 m in the central US) |
| **REL · HOME** | The home position | Altitude − altitude of home |
| **AGL · TERRAIN** | The terrain model under the vehicle | MSL − elevation |

A reference that is not known (no home yet, no elevation tile) is skipped.

**Who uses what.** MAVLink, ArduPilot and PX4 report MSL. The receiver makes it from its ellipsoid height
with a geoid of its own, EGM96 on most, in a coarse grid on u-blox: metres off in places. `GPS_RAW_INT`
carries both heights, so the GCS adds back the separation that receiver used; the tooltip of the button
gives it and says where it is from. When the receiver does not report it, or reports one more than 15 m
from the model, EGM96 (15-minute grid, built in) takes its place. The same model converts ADS-B altitudes
from GNSS, zone limits given above WGS84, and the position sent to network RTK casters. The elevation
model is Copernicus GLO-30, above EGM2008: the two geoids are mostly within a metre.

**ArduPilot on ellipsoid heights.** With bit 4 of `GPS_DRV_OPTIONS` (*Use ellipsoid height instead of
AMSL*) the vehicle's altitude is HAE. The GCS reads the parameter and the tape converts; a message warns
that the rest does not: the 3D view, the zones and missions with AMSL altitudes take the vehicle's
altitude for MSL, tens of metres off. Use missions relative to home, or clear the bit.

## FPV video

The FPV button shows an RTSP camera stream (SIYI HM30 / A8 and similar; address, port, path and frame
rate in [SETUP → CAMERA → FPV CAMERA STREAM](setup.md#fpv-camera-stream)), or the live stream of
[DJI Fly over the USB cable](dji.md#live-view), H.264 or H.265, decoded
in hardware when the PC can and by the program itself when it cannot. RTP comes over TCP, or over UDP
when the camera refuses that. A status line in the middle says when the stream is starting, cannot be
reached or has ended; a click while it is connecting gives up. The button is cyan with the
camera alone and amber in AR.

**AR** leaves the picture as it is and draws over it, in full, the lines of the 3D view **from where the
camera is and looks, with its zoom**: the isolines (10, 50 and, in orange, 250 m), the ridges and the
skyline, the route, the trail, the predicted trajectory, home, the target and the traffic. Where a slope is
too far for its isolines to keep apart they are left out.

- The gimbal's attitude and the angle of view come from the vehicle where it sends them (a DJI aircraft,
  a MAVLink gimbal and camera). A fixed camera takes them from
  [SETUP → CAMERA → CAMERA GEOLOCATION](setup.md#camera-geolocation): mount, FOV, **VIDEO DELAY**. Lines
  that slide ahead of the picture or lag behind it as the camera turns mean that delay is off. The lens
  distortion (K1) is not applied to the lines.
- Each frame is matched with the position and attitude of the moment it was taken. Without them (no
  position, the gimbal silent) the picture stays alone, and a line says what is missing.
- The predicted trajectory is switched on with AR and goes back as it was; **P** hides it.
- The pitch ladder and the flight path marker of the HUD stay those of the aircraft, not of the camera.

### People and vehicles {#people-and-vehicles}

**GCS OPTIONS → PEOPLE AND VEHICLES** looks for people and vehicles in the FPV stream and puts them **on the
ground** in the 3D view, satellite or schematic, first or third person: a yellow square for a person, a light
blue one for a vehicle, with

*PERSON 2 · ΔH −45 m · 93 m · 5 km/h*

the height of the ground it stands on against the aircraft, the distance in a straight line and, when it moves,
its **speed over the ground**; a line shows where it will be in 5 seconds. In AR the squares are on the
picture. The stream does not have to be on screen: while the option is on it runs behind any view.

- The foot of what is recognised is put on the elevation data, with the gimbal, the zoom and the position of the
  moment the picture was taken, as for a [point located on the picture](#locating-points-on-the-picture): the
  same settings and the same errors. What stands on a roof or a bridge is placed on the ground behind it.
- A contact is shown after three sights. A Kalman filter follows it from a picture to the next and gives the
  speed; faint sights keep it where the filter expects it and never make a new one. One that is in the picture and
  not seen again goes at once; out of the picture it turns darker, with the seconds since, and goes after two minutes.
- Seen from above, roofs are taken for lorries and sheds for cars: what would be too large or too small on the
  ground, for its distance and the zoom, is left out, and more is asked of lorries and buses. On a flight of
  December 2026 over a village, 55 of the 58 sights accepted were right, and 532 were left out for their size.
- When the picture is the screen of a DJI controller, figures and buttons near its edges are left out once the ground
  has gone by under them. The [live stream](dji.md#live-view) has none.
- Nothing closer than 2 m, cut by the bottom of the picture, or so near the horizon that its place is unsure by
  more than 150 m.
- **It is an aid, not a search.** It misses people who are small, lying down or under trees, and sometimes takes
  something else for one. Never conclude from an empty screen that nobody is there.

**The network is not part of the program.** Put one or more YOLO networks exported to ncnn
(`yolo export format=ncnn`: a folder with `model.ncnn.param`, `model.ncnn.bin` and `metadata.yaml`) in
`data/models/detect`. With two, the one with the smaller input sees the whole picture and the other its tiles:
640 × 480 and 896 × 896 do well. COCO and VisDrone class names are known. Mind the licence of the network you
choose: those of Ultralytics are AGPL-3.0. The one in use here is the standard **YOLO26n** (COCO).
A YOLO26s trained again on pictures from drones (VisDrone) counted more vehicles on one recorded flight but did much
worse in use, and was given up. Of a network with a class `vehicle` more
confidence is asked (0.5 for people, 0.6 for vehicles, 0.8 for those longer than 7.5 m). It runs on a graphics card of its own (Vulkan) or, beside an integrated GPU,
on the CPU at low priority, some three pictures a second: the video and the interface come first, and it goes
slower when they do not keep their pace. The squares move with the filter in between. The line under the option
says which network is in use and how many pictures a second it goes through.

### Locating points on the picture

![A click on the picture places a point on the ground](images/camera-geolocation.jpg)

With the stream on, the cursor over the picture is a crosshair: a **click** follows the ray through
that pixel down to the ground and places a numbered mark, **P1**, **P2**… The camera's mount, angle
of view and video delay are set in [SETUP → CAMERA → CAMERA GEOLOCATION](setup.md#camera-geolocation);
the frame on screen is matched with the vehicle's attitude and position when it was taken, and the
ground is the elevation data, Copernicus GLO-30 (or a flat ground at home). A message at the top gives the point,
its estimated error and its distance; a click on the sky or past the range places nothing.

Each mark shows up:

- **On the picture**, as a ring with its label, drawn again with the pose of every frame so it stays
  on what was clicked while the vehicle moves (a check of the settings: see SYS CONFIG).
- **On the mini-map** and the 2D map, as a yellow dot with its label, in the circle of its error when
  that is large enough to see.
- **In the 3D view**, as a pole on the terrain with its label and the ring of its error. In AR the
  3D view is the nose's, not the camera's, so there the picture's rings alone mark the points.
- **In the CAMERA MARKS list**, right of the mini-map, newest first: label, latitude, longitude and
  error (amber above 25 m; ▱ on the flat ground). The mouse on the coordinates gives the time, the
  distance from the camera and the ground's height. A click on a row picks the mark (cyan
  everywhere); the buttons on the right make it the [GCS target](side-panel.md#target) (distance and direction
  in the NAVIGATION card), copy its coordinates, or delete it. **CLEAR** deletes them all, after asking.

The marks are saved and come back at the next start.

![Marks in the 3D view](images/camera-marks-3d.jpg)

## Logs and replay

![Log replay](images/replay.jpg)

Every connection is recorded as a MAVLink `.tlog` from the moment the link comes up, in `data/logs`;
the [mission library](mission-planning.md#mission-library) lists them. In the
[side panel](side-panel.md#log-replay), **LOG REPLAY → OPEN LOG FILE…** replays a `.tlog` or an
ArduPilot DataFlash `.bin` on the same screen. A timeline appears at the bottom right: **▶ / ❚❚**
play and pause, the scrubber to jump anywhere, elapsed and total time, **×** to unload. Replay is
available while no vehicle is connected. ArduPilot's [logs](https://ardupilot.org/copter/docs/common-logs.html)
page explains the two kinds of log.
