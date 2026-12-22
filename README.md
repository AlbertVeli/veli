# VELI

VELI is a C17 side-scrolling motorcycle game for SDL2. Ride a scrambler
through a cave, choose a route, manage fuel and make it back to the entrance.

The playable prototype uses keyboard controls and debug graphics. You can
ride both ways, perform flips, glide upside down and refuel. The first
release aims to deliver one handcrafted Tiled cave with a Ghost Rider
chase and a Debian package. The rival's shortcut, pixel art and audio are still
planned. Controller support is a post-MVP extra. See the [development phases](PLAN.md#development-phases)
for the MVP and optional features.

![VELI start screen showing keyboard controls and the Enter prompt](docs/images/start-screen.png)

## Install build dependencies

On Debian or Ubuntu, install the build tools and libraries for VELI:

```sh
sudo apt update
sudo apt install build-essential cmake pkg-config libsdl2-dev libcjson-dev
```

Install Git too (`sudo apt install git`) if building from a Git checkout.
Use CMake 3.22 or later, a C17 compiler and cJSON 1.7.13 or later.
CMake looks for SDL2 and cJSON through pkg-config first and falls back
to their CMake packages. The bundled Box2D build also configures a C++
compiler. VELI itself is C17.

Game sprites will use 24-bit BMP files loaded directly by SDL2 with
`SDL_LoadBMP`. SDL2_mixer is planned for audio and is not required yet.

### Box2D

The default build compiles the pinned Box2D 3.x source in `external/box2d`
from the source tree. VELI uses the 3.x C API. Box2D 2.4 is incompatible.

- **Release archive (.tgz)** — VELI release archives will include the
  Box2D source and license. Once the build dependencies are installed,
  you can build offline from the extracted directory without fetching
  the submodule.
- **Git checkout** — Fetch the pinned source from the repository root
  before building with the default settings.

```sh
git submodule update --init --recursive
```

## Build and test

GitHub Actions runs the [build and test workflow](.github/workflows/ci.yml)
on pushes to `main` and pull requests. It builds Release and runs CTest on
Linux (GCC and Clang), macOS (Apple Clang) and Windows (MSVC). You can also
run it manually from the Actions tab.

From a POSIX shell, run:

```sh
./build.sh
ctest --test-dir build/Release -C Release --output-on-failure
```

On Linux the executable is `build/Release/veli`. Use `./build.sh --debug`
for a separate build in `build/Debug`.

You can also run CMake directly.

```sh
cmake -S . -B build/Release -DCMAKE_BUILD_TYPE=Release
cmake --build build/Release --config Release --parallel
```

When Debian provides a compatible Box2D 3.x development package, the
Debian build will switch to that dependency. If you already have Box2D
3.x development files installed, skip the submodule step and run

```sh
./build.sh -DUSE_SYSTEM_BOX2D=ON
```

You can pass the same option directly to CMake. It remembers the setting
per build directory. Use
`-DUSE_SYSTEM_BOX2D=OFF` to switch back.

Use `-DVELI_WERROR=OFF` to allow compiler warnings. For AddressSanitizer
and UndefinedBehaviorSanitizer with GCC or Clang, use a separate build:

```sh
cmake -S . -B build/Sanitize -DCMAKE_BUILD_TYPE=Debug -DVELI_SANITIZERS=ON
cmake --build build/Sanitize --parallel
ctest --test-dir build/Sanitize --output-on-failure
```

### BSD and Windows

These are build instructions for native testing. BSD and Windows builds
have yet to be verified on those systems.

**FreeBSD, OpenBSD and NetBSD** — Install CMake, a C/C++ toolchain, SDL2,
cJSON and pkg-config or pkgconf. Use the POSIX commands above. If your
packages use a separate prefix, pass it to CMake, for example
`./build.sh -DCMAKE_PREFIX_PATH=/usr/pkg`. When SDL cannot locate the
executable, VELI checks the data directory under the configured install
prefix, then the source tree. Set `-DCMAKE_INSTALL_PREFIX` at configure
time for such installs. You can always select a map with `--map FILE`.

**Windows** — Use a C17-capable toolchain and SDL2 and cJSON packages
built for the same architecture and runtime. From a developer shell,
use CMake directly. For a Visual Studio generator with dependencies
installed under a common prefix, adjust the example path below.

```powershell
cmake -S . -B build/win -DCMAKE_PREFIX_PATH=C:/deps
cmake --build build/win --config Release --parallel
ctest --test-dir build/win -C Release --output-on-failure
.\build\win\Release\veli.exe
```

With shared libraries, put required DLLs on `PATH` or beside the executable
before running CTest. A package manager's CMake toolchain file can replace
the example prefix.

## Play

Run one of these commands from the project root after a Release build.

```sh
build/Release/veli
build/Release/veli --map assets/maps/demo.tmj
build/Release/veli --map assets/maps/spline-demo.tmj
```

The default [test cave](assets/maps/test-cave.tmj) has two routes and a
12-second tank. [Demo](assets/maps/demo.tmj) has rollers and a long jump.
The [spline demo](assets/maps/spline-demo.tmj) shows smoothed terrain.

Press Enter on the controls screen to start.
Press Space to switch direction while preserving
momentum. The raised handlebar marks the front.

You can hold the throttle while switching sides. Rotation stays the same
on screen whichever way the rider faces.

| Action | Keys |
| --- | --- |
| Throttle | Up arrow / W |
| Brake | Down arrow / S |
| Rotate counterclockwise | Left arrow / A |
| Rotate clockwise | Right arrow / D |
| Switch direction | Space |
| Restart at the map start | R |
| Restart at the jump run-up | J |
| Quit | Esc |

On flat ground, use the rotation keys to lean while accelerating or braking.
When facing right, hold **Up + Left** (W + A) from a slow start for a
wheelie. For a stoppie, build up speed, release the throttle and hold
**Down + Right** (S + D). Swap Left and Right when facing left.
Release both keys to set the lifted wheel down. Balance assistance fades
as the bike slows during a stoppie.

Riding upside down in the air lets you glide. After two seconds upside down
on the ground, the bike automatically flips upright in place when there is enough clearance.

### Turnaround and scoring

**VELI** changes to **EVIL** when you enter the tunnel at the end of the map
(the `evil_start` marker). The Ghost Rider sleeps at the far end.
Reaching him wakes him and turns your bike toward the exit immediately.
Both riders stay still during **3, 2, 1**, one second per number. Controls
are locked and fuel stays unchanged. When **THE RACE IS ON** appears, the
title changes to **LIVE** and both riders start from rest. The Ghost Rider
starts on the tunnel floor 2.5 m to your right. Touching him during the
race costs 25 HP once. You must stay clear of him for at least 100 ms
before another collision can cost health.
The Ghost Rider, a blue chopper
trailing flames, accelerates to 8.2 m/s (map property `rival_speed`, 1 to 100) and ignores the terrain. If he crosses the start line before you, the race is lost (RACE LOST screen). A tie in one step goes to you. Crossing the original start line first in LIVE shows THE RACE IS WON (with an empty tank it adds 1000 bonus points, like a stunt) and the title changes to **VICTORY**; R or J starts over at VELI. Maps
without an `evil_start` marker keep the older flow: EVIL at the turnaround and
LIVE at the start line. Press Space to turn the bike yourself. R and J both reset the run
to VELI. Starting with J leaves the return line at the original start.

| Map | Start and return line | J start | Tunnel entrance | Turnaround | Pumps |
| --- | --- | --- | --- | --- | --- |
| Jump demo | 0 m | 100 m | 325 m | 390 m | 138 m, 280 m |
| Test cave (default) | 6 m | 74 m | 175 m | 250 m | 81 m, 150 m |
| Spline demo | 0 m | 60 m | 225 m | 290 m | 90 m |

Each map ends in a narrow tunnel (about 4 m high, 70 to 80 m long) that leads to the turnaround. The bike brakes automatically near the tunnel wall.
The green flag at the entrance switches to a checkered flag at **LIVE**. You
can hold full throttle through the flag. Automatic braking begins on the
next physics step and ramps up to 85% over 0.6 seconds. All three courses leave 50 m beyond the finish for
stopping. Custom maps with less space retain the earlier braking assist.

The upper-right score counts 10 points per new metre explored in either
direction and 500 per full airborne frontflip or backflip. Retracing ground
earns no distance points. Minor bumps still allow flip bonuses. A severe wall hit,
roof strike or inverted landing cancels the current rotation and blocks
flip bonuses until an upright landing on both wheels or a respawn.
The cutoff is 12 m/s perpendicular to the surface by default. Adjust
`severe_impact_speed` in the physics configuration to tune it independently
of HP loss.
R and J both start a fresh score.

### Fuel, damage and recovery

The bottom panel shows fuel, speed in km/h and three motorcycles for lives.
Fuel use follows throttle input. Coasting, braking and waiting cost nothing.
A full tank lasts 12 seconds at full throttle in the cave and 29 seconds
on the two practice maps. An empty bike can still coast
and brake.

**Refueling** — Stop with both wheels down on an amber strip and
release the throttle. The bar turns green while filling. An empty
tank takes three seconds to fill. Ride away whenever you're ready. On the jump demo, a single
outbound stop can cover the return trip. Adjust `tank_seconds` and
`refuel_time` in the physics configuration to tune the timing.

The HP segments beneath the motorcycles show hits remaining on the current
life. Each life starts with 100 health. Landing upside down, hitting the roof or crashing
into a wall costs 25 health per impact. Wall hits count when the wheels or
chassis strike a steep face at over 4 m/s perpendicular to the surface.
Wall contacts within 0.25 seconds of the first hit count as one crash.
Emptying the health bar costs one life. If any
remain, health refills in place. Losing the last life ends the run.
Press R or J to restart with all three lives.

Falling out of bounds costs one life. The bike returns to its last upright
position with both wheels on the ground, or to the starting position if it
hasn't landed yet. You keep your fuel, score, facing direction and race
phase. Respawning at the finish line doesn't count as crossing it.

### Coasting

Release the throttle and brake to coast without using fuel. The bike
slows on level ground, picks up speed downhill and can roll back downhill
if it runs out of speed on a climb.

Air drag acts against motion on the ground and in flight. Its strength
increases with speed squared. Rolling resistance acts through tyre contact.
The defaults are `air_drag = 0.001` (inverse metres) and
`rolling_resistance = 0.008` (dimensionless). Set either to zero to
disable it, or both to zero to compare with the original handling.

### Physics settings

`veli --config FILE` overrides physics parameters with `key = value`
lines (see `VELI_PARAM_LIST` in `src/params.h` for keys, defaults and allowed ranges).
Use at most 255 bytes per line and an integer for `substeps`. The lower
suspension limit cannot exceed the upper limit.

The default bike, Zedexaki, is read at startup from `assets/bikes/zedexaki.json`
before `--config`, so a config file can still override it. Its `fork`, `shock`,
`balance`, `brakes` and `engine` sections map to these parameters:
`fork_*` (front) and `shock_*` (rear) each take `hertz`, `damping`, `lower`
(extension) and `upper` (compression) values, `brake_torque_front` and
`brake_torque_rear` set the brakes, and `motor_speed`, `motor_torque` and
`tank_seconds` describe the engine. The `balance` section controls the wheelie
and stoppie catch with `angle` (radians), `stiffness`, `damping` and `max_torque`
(the corresponding config keys start with `catch_`). Larger travel and softer springs make
wheelies and stoppies harder, so retest the jumps and the cave routes after
changing them.

The Zedexaki uses 5.5 Hz springs with a damping ratio of 0.7 and 60 cm of
total travel (40 cm extension, 20 cm compression). Watch the blue fork
under braking and the orange rear spring during acceleration. To compare
with the previous suspension, save these settings and pass the file to
`--config`.

```ini
fork_hertz = 9
shock_hertz = 9
fork_damping = 0.5
shock_damping = 0.5
fork_lower = -0.3
shock_lower = -0.3
fork_upper = 0.15
shock_upper = 0.15
```

### Practice jumps on demo.tmj

For a repeatable jump test, hold W through a reset with R. The first rise
starts at 4 m. Watch the window title for the airborne indicator as you
leave the ramp near 34 m. Try A or D in flight to change the landing angle.
A longer hill follows, then three rollers from 100 to 124 m.

**Big jump** — Hold W and tap J to restart at the rollers (100 m). Keep
accelerating up the 11 m ramp. At full speed with default settings, the bike
leaves the lip at 178 m and spends about 2.7 seconds airborne before landing
on the downslope near 232 m. Brake on the straight before the tunnel at 325 m.

## Game assets

Keep courses in `assets/maps/`, sprite images in `assets/sprites/` and music
in `assets/music/`. CMake installs the asset tree under `share/veli/assets/`.

## Editing maps

All courses use Tiled JSON (`.tmj`). Edit the map in Tiled and restart
the game to load changes without rebuilding. Use `--map FILE` to select
a different course.

Set the float map property `tank_seconds` to override the physics
configuration (0.01 to 86400 seconds of full throttle per tank).

Scale comes from the map
property `pixels_per_metre` (default 32), the bottom of the map is y = 0 and
infinite maps are rejected. Use unrotated objects on top-level object layers.
Group layers and nonzero object layer offsets are unsupported.

For future backgrounds, add top-level image or tile layers before the
gameplay objects. Use Tiled's built-in layer fields `parallaxx` and
`parallaxy` (default 1) and map fields `parallaxoriginx` and
`parallaxoriginy` (default 0 pixels). The prototype ignores these layers,
including their offsets. Rendering them is planned for Phase 6. Keep
gameplay object layers at normal speed with zero offsets.

Set each gameplay object's class as follows.

| Class | Shape | Meaning |
| --- | --- | --- |
| `floor` | polyline | Rock below, drawn in either direction |
| `ceiling` | polyline | Rock above; touching it counts as a roof hit |
| `wall` | polyline | Rock on the right of the drawing direction, or the `solid` property (`left`/`right`) |
| `rock` | polygon | Solid inside. Helmet hits on the underside cost health. |
| `hollow` | polygon | Solid outside, for chambers. Helmet hits on the ceiling cost health. |
| `spawn`, `jump_spawn`, `turnaround`, `evil_start`, `fuel_station` | point | Start, J start, player turnaround at floor level, optional EVIL line at the tunnel entrance (x only) and pumps |

[assets/maps/test-cave.tmj](assets/maps/test-cave.tmj) is an editable
example with a 12-second tank. Take the first 11 m gap at speed to reach
the upper road. Tap the brake before the second 11 m gap to stay under
the low ceiling on landing. Press J to practice the second jump.
For the lower route, slow down before the first gap and follow the ramp to
the tunnel pump at 81 m. Both routes lead to the chamber and its pump at
150 m. Return through the tunnel and climb the ramp.
Run it with `build/Release/veli`.

A map needs one `spawn`, one `turnaround` and at least one floor, wall or
rock. If `jump_spawn` is absent, J uses `spawn`. Keep all markers within
the course's horizontal bounds.

VELI draws a centripetal Catmull–Rom spline through each contour's points.
Set the integer property `samples` to 1 for straight segments. For a smooth
floor with sharp bends, see `spline-demo.tmj`. Its floor uses 12 samples
per segment and the string `"1,9,20"` for `corners` (zero-based indices).

Optional contour properties include `samples` (1–64, default 8), `corners`
(string such as `"0,3"` or `"all"`) for points that stay sharp, and `roof`
(bool). Polygon and polyline contours may not cross themselves or have
points closer than 1 cm. After smoothing, every edge must be longer than
5 mm, including the closing edge of a polygon. If a tight bend fails to
load, try fewer samples or mark the bend as a corner.

## Headless checks

Run the Tiled loader test alone or exercise the cave for 120 frames
without opening a window.

```sh
ctest --test-dir build/Release -C Release -R '^tiled$' --output-on-failure
SDL_VIDEODRIVER=dummy build/Release/veli --frames 120 --map assets/maps/test-cave.tmj
```

`--frames N` skips the start screen, advances at a fixed 60 frames per
second and exits. The smoke tests cover startup and the game loop on all
three maps. See [TODO.md](TODO.md) for the remaining manual route checks.

The `sim` test exercises the physics in [src/sim.c](src/sim.c) without SDL.
