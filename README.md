# VELI

VELI is a side-scrolling motorcycle game in development where you explore
underground caves and race back to the entrance.

![VELI start screen showing keyboard controls and the Enter prompt](docs/images/start-screen.png)

## Install build dependencies

On Debian or Ubuntu, install the build tools and libraries for VELI:

```sh
sudo apt update
sudo apt install build-essential git cmake pkg-config \
    libsdl2-dev libsdl2-image-dev libsdl2-mixer-dev libsdl2-ttf-dev \
    libcjson-dev libsidplayfp-dev
```

The demo requires the build tools, SDL2, cJSON (`libcjson-dev`) and Box2D.
From the repository root, fetch the pinned Box2D 3.x source with Git:

```sh
git submodule update --init --recursive
```

The default build compiles Box2D with CMake 3.22 or later.

## Build and test

From a POSIX shell, run:

```sh
./build.sh
ctest --test-dir build/Release -C Release --output-on-failure
```

On Linux the executable is `build/Release/veli`. Use `./build.sh --debug`
for a separate build in `build/Debug`.

You can also run CMake directly, including from Windows:

```sh
cmake -S . -B build/Release -DCMAKE_BUILD_TYPE=Release
cmake --build build/Release --config Release --parallel
```

To use installed Box2D 3.x, skip the submodule step and pass
`-DUSE_SYSTEM_BOX2D=ON` to the script or CMake configuration command.
CMake remembers this setting per build directory. Use
`-DUSE_SYSTEM_BOX2D=OFF` to switch back.

Use `-DVELI_WERROR=OFF` to allow compiler warnings. For AddressSanitizer
and UndefinedBehaviorSanitizer with GCC or Clang, use a separate build:

```sh
cmake -S . -B build/Sanitize -DCMAKE_BUILD_TYPE=Debug -DVELI_SANITIZERS=ON
cmake --build build/Sanitize --parallel
ctest --test-dir build/Sanitize --output-on-failure
```

## Game assets

Keep courses in `assets/maps/`, sprite images in `assets/sprites/` and music
in `assets/music/`. CMake installs the asset tree under `share/veli/assets/`.

## Editing the map

The game reads [assets/maps/demo.json](assets/maps/demo.json) at startup. Edit it and
restart the game to test changes without rebuilding. To try another file,
run `build/Release/veli --map assets/maps/my-course.json`.

Set `"version": 1` in new maps. Older maps without a version use the same
layout. Other versions are rejected.

Coordinates are `[x, y]` pairs in metres, with positive Y pointing up.
List 2–256 `ground` points from left to right, at least 1 cm apart. The
`roof` is a single segment between two points. Set `spawn` for the start
and R reset, `jump_spawn` for J, and `turnaround_x` for the EVIL transition.
Crossing the start line from right to left during the return trip triggers
LIVE. The optional
`fuel_stations` array holds up to 32 [x, y] points at ground level.

Set `tank_seconds` as a top-level JSON number or a Tiled float map property
to override the physics configuration for that course. Values from 0.01 to
86400 specify seconds of full throttle per tank.

To smooth the ground with a centripetal Catmull–Rom spline, set
`ground_samples` (1–64 points per segment, default 1) and list the indices of
points that stay sharp in `ground_corners`. Try
`build/Release/veli --map assets/maps/spline-demo.json`.

### Tiled maps

`--map` also reads Tiled JSON (`.tmj`) files. Scale comes from the map
property `pixels_per_metre` (default 32), the bottom of the map is y = 0 and
infinite maps are rejected. Objects on any object layer are read by their
class:

| Class | Shape | Meaning |
| --- | --- | --- |
| `floor` | polyline | Rock below, drawn in either direction |
| `ceiling` | polyline | Rock above; touching it counts as a roof hit |
| `wall` | polyline | Rock on the right of the drawing direction, or the `solid` property (`left`/`right`) |
| `rock` | polygon | Solid inside. Helmet hits on the underside cost health. |
| `hollow` | polygon | Solid outside, for chambers. Helmet hits on the ceiling cost health. |
| `spawn`, `jump_spawn`, `turnaround`, `fuel_station` | point | Start, J start, EVIL line (x only) and pumps |

[assets/maps/test-cave.tmj](assets/maps/test-cave.tmj) is an editable
example with a 12-second tank. Take the first 11 m gap at speed to reach
the upper road. Tap the brake before the second 11 m gap to stay under
the low ceiling on landing. Press J to practice the second jump.
For the lower route, slow down before the first gap and follow the ramp to
the tunnel pump at 81 m. Both routes lead to the chamber and its pump at
150 m. Return through the tunnel and climb the ramp.
Run it with `build/Release/veli --map assets/maps/test-cave.tmj`.

A map needs one `spawn`, one `turnaround` and at least one floor, wall or
rock. Optional contour properties: `samples` (1–64, default 8), `corners`
(string such as `"0,3"` or `"all"`) for points that stay sharp, and `roof`
(bool). Polygon and polyline contours may not cross themselves or have
points closer than 1 cm.

## Running the demo

Run `build/Release/veli` and press Enter on the controls screen to start.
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

On flat ground, use the rotation keys to lean while accelerating or braking.
When facing right, hold **Up + Left** (W + A) from a slow start for a
wheelie. For a stoppie, build up speed, release the throttle and hold
**Down + Right** (S + D). Swap Left and Right when facing left.
Release both keys to set the lifted wheel down. Balance assistance fades
as the bike slows during a stoppie.

Press R to reset and Esc to quit.
Riding upside down in the air lets you glide. After two seconds upside down
on the ground, the bike automatically flips upright in place when there is enough clearance.

The title bar starts at VELI, changes to EVIL at 300 m and spells LIVE
when you return to 0 m. R and J both reset it to VELI.

The upper-right score counts 10 points per new metre explored in either
direction and 500 per full airborne frontflip or backflip. Retracing ground
earns no distance points. R and J both start a fresh score.

The bottom panel shows fuel, speed in km/h and three motorcycles for lives.
Fuel use follows throttle input. Coasting, braking and waiting cost nothing.
By default, a full tank gives 29 seconds of full throttle. An empty bike can still coast
and brake.

**Refueling** — Stop with both wheels down on an amber strip and
release the throttle. The demo has pumps at 138 m and 280 m. The bar turns green while filling. An empty
tank takes three seconds to fill. Ride away whenever you're ready. On the demo, a single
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

`veli --config FILE` overrides physics parameters with `key = value`
lines (see `VELI_PARAM_LIST` in `src/params.h` for keys, defaults and allowed ranges).
Use at most 255 bytes per line and an integer for `substeps`. The lower
suspension limit cannot exceed the upper limit.

For a repeatable jump test, hold W through a reset with R. The first rise
starts at 4 m. Watch the window title for the airborne indicator as you
leave the ramp near 34 m. Try A or D in flight to change the landing angle.
A longer hill follows, then three rollers from 100 to 124 m.

**Big jump** — Hold W and tap J to restart at the rollers (100 m). Keep
accelerating up the 11 m ramp. At full speed with default settings, the bike
leaves the lip at 178 m and spends about 2.7 seconds airborne before landing
on the downslope near 232 m. Brake on the straight before the wall at 320 m.

The simulation in `src/sim.c` does not depend on SDL and is covered by the
`sim` test; the `smoke` test runs the game loop headless using SDL's dummy
video driver.
