# VELI – Project plan

Explore a branching cave on a scrambler, wake the Ghost Rider at the far
end and race back to daylight. The outward trip teaches the player which
jumps need speed, where to refuel and which detours might save time on
the way home.

Use Wheelie as inspiration for route planning, Days Gone for the feel and
sound of the bike, and Elasto Mania for balance and precision. Design the
junctions, landmarks, hazards, signs, sprites, music and courses for VELI.
Use the [start screen](docs/images/start-screen.png) as the visual reference.

## Current baseline

The C17 demo uses SDL2, Box2D and cJSON. All maps use Tiled JSON
(`.tmj`), including the jump and spline demos. The test cave is the default.
The bike travels both ways, jumps, flips and glides upside down.
Distance records, flips and an empty-tank finish earn points. Bonuses share
one award path and one popup (hopping red number with a few short rays). Roof
hits and inverted landings
cost health. The bike rights itself after two seconds. Air drag and rolling resistance slow the bike
when coasting on level ground. Throttle consumes fuel and stopping at a pump refills the tank. Game over shows the score.
Bike settings (fork, shock, brakes, engine) load from `assets/bikes/zedexaki.json`.

Each map ends in a narrow tunnel of about 4 m height. An optional `evil_start`
point at its entrance starts EVIL. At the far end (the `turnaround` point)
the sleeping Ghost Rider wakes and the bike turns toward the exit. After
3, 2, 1, THE RACE IS ON appears with LIVE. Crossing the start
again shows THE RACE IS WON and the VICTORY title. A basic Ghost Rider (debug
graphics, acceleration to cruising speed along a straight line, no shortcut) now races the
player and can win. Per-cave tuning is still open. Maps without `evil_start` keep the older flow, with EVIL
at the turnaround and LIVE at the start line. The rest of the race
sequence below is still to do.

## How to work through the plan

Implement one numbered row at a time. Each check should run on its own
after the preceding steps are complete. Keep a small test map, input
recording or sample asset with each feature so testing it never requires
playing through a whole cave. Use fixed physics steps and seeds for
repeatable runs. Keep simulation tests independent of graphics and audio.

Build as described in [README.md](README.md). For example, run the Tiled
tests alone, then run the full suite before moving on.

```sh
./build.sh --debug
ctest --test-dir build/Debug -C Debug -R '^tiled$' --output-on-failure
ctest --test-dir build/Debug -C Debug --output-on-failure
build/Debug/veli
```

Existing test names include `spline`, `sim`, `coasting`, `tiled`, `smoke`,
`smoke_spline` and `smoke_cave`. Add individually selectable CTest cases
for new automated checks. Record manual checks with the map, starting
position, input and observed result. Keep an unmodified baseline run for
comparison. Steps marked **trial** can be dropped after playtesting.

## Development phases

Follow the phases in order. Step IDs stay with their original topics so
earlier notes and test results still refer to the same work.

- **MVP** covers one polished handcrafted cave, from the first ride to the
  Ghost Rider chase, with both win and loss outcomes. Follow these rows
  through phases 1–4 for the smallest complete game.
- **Optional** work can be skipped. Check the core game with it disabled.
- **Release** covers distribution of the tested MVP. Phase 6 can wait
  until after release. Phase 7 collects longer-term ideas for later releases.

## Phase 1. Playable prototype

### Finish terrain and Tiled integration

**Current stopping point.** Complete [TODO.md](TODO.md) and stop here when
the demo and cave are playable and all tests pass. Keep the existing bike
physics and debug graphics throughout terrain integration. Review fixes still
need verification against the real Box2D build.

| Step | Scope | Work | Separate check |
| --- | --- | --- | --- |
| 1.1 | **MVP** | Validate sampled contours before creating chains and handle failed chain creation. | Reject edges of 5 mm or less, including the closing edge, crossings, overlaps and zero-area polygons. Sample ground x values 0, 1, 1.02, 10 at y = 0 with 64 samples per span. Loading must fail without an assertion. |
| 1.2 | **MVP** | Detect actual bike contacts along the entire roof. | Hit a 320-segment roof at 10 m and 90 m. Expect 75 HP in both cases. Ride over the slab safely and check helmet contact underneath. |
| 1.3 | **MVP** | Use the map's start and turnaround in both headless and interactive runs. | Start at the jump checkpoint. Cross both lines and compare the phase changes with a normal start. |
| 1.4 | **MVP** | Reject unsupported Tiled groups and object layer offsets with clear errors. | Test each nonzero offset separately, a group, and an ordinary layer with zero offsets. |
| 1.4a | **MVP** | Accept Tiled parallax origins and decorative tile and image layers without loading their artwork. Leave rendering to optional step 5.10. | Load a map with nonzero origins, layer offsets and different parallax factors. Verify unchanged terrain and marker coordinates. |
| 1.5 | **MVP** | Verify the revised entrance. | Approach slowly, at cruising speed and at full throttle. Record forward flips, slab impacts and whether the intended route is reachable. |
| 1.6 | **MVP** | Replay each route to the turnaround and back, then ride each manually. | Log phase, stops, lives, HP, fuel and each damage event. Confirm the demo and spline map still run. |

Earlier automated runs reached LIVE on both routes with one fuel stop,
three lives, 50 HP and 18.5% fuel. Treat these as observations. Investigate
the two inverted landing hits near x = 25 m on the way back. Determine
whether the bike landed twice or a single crash was counted twice.

### Controls and handling

Use a flat lane, a measured slope and a short jump. Keep the original
settings available for comparison. Add one surface or effect per change.

| Step | Scope | Work | Separate check |
| --- | --- | --- | --- |
| 2.2 | **MVP** | Verify baseline coasting with air drag and rolling resistance set to zero. Give each effect an independent setting with a modest default. | Match the original coast-down and jump runs with both settings at zero. Roll downhill with no fuel use, then apply throttle and measure consumption. |
| 2.2a | **MVP** | Apply air drag opposite the bike's velocity, proportional to speed squared, on the ground and in flight. | With rolling resistance off, check that doubling speed quadruples drag. Compare flat-ground coasting and jump range with drag on and off in both directions. |
| 2.2b | **MVP** | Apply rolling resistance along the surface against the direction of travel only while a wheel supports the bike. | With air drag off, coast to rest on flat ground in both directions without reversing. Verify that rolling resistance has no effect between takeoff and landing. |
| 2.3 | **MVP** | Tune suspension and weight transfer. | Measure front compression under braking, rear compression under acceleration and settling after a drop. Compare with the baseline. |
| 2.6 | **MVP** | Give the rider a separate Box2D body. | Check seating, leaning, inversion, recovery and checkpoint resets with damage disabled. |
| 2.7 | **MVP** | Make impact damage configurable. | Test below, at and above each threshold, including a fatal ceiling strike. Sustained contact must not drain HP repeatedly. |

#### Crash and recovery rules for 2.7

Measure closing speed perpendicular to the surface at the contact point
just before impact. Sliding along a wall at speed should be safe. Tune
the three speed thresholds on the test jump and low ceiling. A clean
wheels-first landing from the intended jump should cost no HP.

| Strongest impact in one crash | Initial damage | Rider response |
| --- | --- | --- |
| Below minor | 0 HP | Stay seated. |
| Minor | 25 HP | Stay seated unless HP reaches zero. |
| Severe | 50 HP | Recover at the last safe checkpoint. |
| Fatal | All remaining HP | Lose one life. |

The MVP keeps the rider seated during recovery. Optional step 2.8 adds
ejection for severe and fatal impacts with the same damage and timing.

At each threshold use the higher tier. Group simultaneous contacts across
the bike and rider and apply only the strongest hit. Sustained contact
cannot repeat damage. A minor hit that exhausts HP costs one life and
triggers checkpoint recovery without activating the ragdoll.

- **Checkpoint.** Start with the map spawn. Update only after half a
  second of continuous upright riding with both wheels supported, the
  rider seated and the chassis clear of terrain. Save facing direction
  with the pose. Never save during a crash.
- **Crash.** Resolve damage before awarding points or checking route
  triggers. On severe impact or life loss, disable controls and refueling,
  clear partial flips and stop counting distance, flips and line crossings
  for the rider and bike. Ignore further damage and out-of-bounds penalties
  during recovery. A loose bike cannot win the race.
- **Recovery.** After two seconds of simulation, restore the seated rider
  and stationary bike at the checkpoint. Keep remaining HP after a
  survivable crash. At zero HP, deduct one life and restore 100 HP only
  if another life remains. With no lives left, end the run. Preserve fuel,
  score, distance records, collected items and race progress. A reset
  cannot trigger a crossing or award points for covering the same ground.
- **Check.** Repeat a severe crash at 100 HP, 50 HP and on the last life
  at 50 HP. Expect 50 HP, a single life lost with full HP, and game over
  respectively. Send the loose bike across a finish line and out of bounds.
  Verify unchanged score, checkpoint, fuel and race phase, with no second
  life lost. Repeat with a minor hit at 25 HP and verify no ragdoll.

## Phase 2. Complete gameplay

### Handcrafted routes and hazards

| Step | Scope | Work | Separate check |
| --- | --- | --- | --- |
| 3.1 | **MVP** | Build a fork where leaning back keeps the rider high and neutral riding leads downhill. | Enter at the same speed with each input. Check the reconnecting path in both directions. |
| 3.2 | **MVP** | Add a marked dead end. | Turn around inside it and ride back out without resetting. |
| 3.4 | **MVP** | Place a stationary mine cart under a low ceiling. | Find a repeatable speed range that clears the cart. Verify that too little speed hits the cart and too much hits the roof. |
| 3.5 | **MVP** | Add a boulder that bounces between the floor and ceiling in a predictable rhythm. Leave enough time to ride underneath. | Approach from both directions at the same speed. Vary only the start time to demonstrate a safe pass and a collision on each approach. |
| 3.7 | **MVP** | Place a low, visible rock on a flat stretch of the Tiled cave. A front tyre strike causes one crash. A wheelie should let the rear tyre roll over safely. | Approach at the same cruising speed from both directions. Ride level to trigger one crash, then lift the front wheel without a ramp and clear the rock without losing HP. Check that dropping the front wheel too early still triggers a crash. |

### The race, using debug graphics

**Status.** The tunnels exist in all three maps. `evil_start` is currently a
point (x only). The banner, simultaneous start, straight-line rival and
race loss are implemented. The shortcut and loss scene remain open. Steps 4.1 to 4.4 are partly done as
described in each row.

Draw the final tunnel separately for each cave. Its length, slope and
shape can vary. In Tiled, place one unrotated rectangle of class
`evil_start` across the entrance, spanning only that passage. Tiled saves
it in the exported `.tmj` JSON object layer. For example, in pixels,

```json
{"id": 42, "class": "evil_start", "x": 3200, "y": 192, "width": 32, "height": 128}
```

Convert the rectangle to world coordinates using the map scale and inverted
Y axis. Keep the existing `turnaround` point at the far end for the sleeping
rider, retaining both coordinates for race maps. The exit is at the start.
Maps without `evil_start` keep their existing line triggers. Test each
transition from just before its trigger. Drive titles and music from game
events so the race also works in silence.

| Step | Scope | Work | Separate check |
| --- | --- | --- | --- |
| 4.1 | **MVP** | *Partly done:* an `evil_start` point loads, is validated and is documented. Replace it with the rectangle described above. Document it in the Tiled map guide. | Verify bounds at two map scales. Reject duplicates, rotation and nonpositive dimensions. Load an existing unmarked map unchanged. |
| 4.2 | **MVP** | *Partly done:* EVIL follows the point marker (unit test `test_tunnel_flow`). Show **VELI** until the chassis first enters `evil_start` on the outward trip. Test the full movement segment each step so a fast bike cannot skip the trigger. | Move the marker between two maps and verify EVIL follows it. Pass through a parallel tunnel at the same x without triggering it. Cross at speed, retreat and re-enter. The rival stays asleep and the cue fires once per run. |
| 4.3 | **MVP** | Show the sleeping rival at the turnaround. Reaching him wakes him, turns the bike and starts the countdown. | Stop just short, then touch and remain in contact. Expect one awakening. |
| 4.4 | **MVP** | Freeze both riders during **3, 2, 1**. Show **LIVE** and **THE RACE IS ON** together when the countdown ends. | Verify both riders start from rest at the turnaround, even with throttle held and audio disabled. |
| 4.5 | **MVP** | Give the Ghost Rider a shortcut through solid rock on the way back to the entrance. | Place a rock wall and a moving obstacle across the shortcut. Verify that the player must take the passage around the wall while the Ghost Rider passes through both without slowing down, taking damage or using fuel. |
| 4.6 | **MVP** | Resolve the race at the entrance. The player's win already shows THE RACE IS WON and the **VICTORY** title, with a bonus for an empty tank. *Partly done:* the rival finishing first ends the run (RACE LOST) and ties go to the player; `test_rival` covers both crossing orders. Still open: pending-respawn cancellation and the loss scene. | Force each rider to finish first in separate runs. Check final score, loss, restart and cleared race state. |

#### Chase rules

Start both riders together at LIVE with the Ghost Rider 2.5 m to the
right of the player on the tunnel floor. Contact during the race costs
25 HP once. Require 100 ms of continuous separation before another hit.
The player must follow the cave
passages, while the Ghost Rider can take shortcuts through solid rock.

The Ghost Rider accelerates from rest to a constant cruising speed.
He passes through rock and obstacles without collisions, is immune to
damage and needs no fuel. He leaves a trail of ghostly blue flames.

Tune his cruising speed for each cave so that, even with shortcuts,
he finishes about 10% later than a player on a clean, repeatable run
including necessary fuel stops. Keep his pace independent of the
player's position and crashes.

During the two-second recovery the race clock, rival and hazards keep
moving. A rival finish ends the race immediately and cancels any pending
respawn. Compare finish crossings within the physics step by interpolating
crossing times. Award an exact tie to the player. Test both crossing orders
and a tie in a single step.

## Phase 3. Presentation

### Pixel art and readability

Use SDL2 directly. Start with a 320 × 180 logical canvas and integer
nearest-neighbor scaling. Keep several passages visible at once. Use
24-bit BMP sprites loaded with SDL_LoadBMP, a reserved transparency color
and a bitmap font.
Keep source art separate from exported files in `assets/sprites/`.

| Step | Scope | Work | Separate check |
| --- | --- | --- | --- |
| 5.1 | **MVP** | Scale the canvas and letterbox unused space. | Inspect a pixel grid at several window sizes for blur, uneven pixels and clipping. |
| 5.2 | **MVP** | Load BMP sprites with a magenta color key. | Draw a test sprite over light and dark tiles. Check holes and edges. |
| 5.3 | **MVP** | Draw the bitmap font and compact top HUD. | Check score, lives, HP, fuel, speed and race messages at the smallest size. Keep the road visible. |
| 5.4 | **MVP** | Fill solid rock with seamless 16 × 16 or 32 × 32 blue-grey pixel tiles against a near-black background. Anchor the texture in world coordinates and clip it to the same sampled spline contours Box2D uses. | Overlay collision lines on slopes, ceilings, slabs and hollow chambers. Pan both ways and check for seams, texture drift and rock spilling into open passages. |
| 5.4a | **MVP** | Trace a narrow pixel-art rim on the solid side of each contour. Highlight riding surfaces and shade ceilings more darkly. | Reshape a slope in Tiled and reload without repainting tiles. Check that the fill and rim follow the new curve and that tyre contact is clear at 320 × 180. |
| 5.5 | **MVP** | Draw an orange scrambler, initially about 24 × 16 pixels, with separate wheels and rider. | Freeze the bike on a slope, in flight and upside down. Check wheel alignment and rider posture. |
| 5.6 | **MVP** | Draw an icy blue spectral rider on a low, long-fork chopper trailing ghostly blue flames. Try a fluttering cloak. | Compare both silhouettes in monochrome. Check that the flame trail leaves the player and hazards visible when the riders overlap. |
| 5.7 | **MVP** | Add yellow pump signs and route symbols. | Identify each landmark at speed from both directions without relying on color alone. |
| 5.9 | **MVP** | Show a clear damage cue when HP drops. | Trigger a single hit and sustained contact. Verify one cue per damage event and keep the road visible. |

### Sound and music

Compose in Logic Pro. SID-inspired synths are an artistic choice in the
session. Export finished MP3 tracks to `assets/music/` and retain lossless
masters for editing. Use SDL2_mixer for WAV effects and MP3 music.
Keep SDL2 and SDL2_mixer as the only SDL dependencies.

| Step | Scope | Work | Separate check |
| --- | --- | --- | --- |
| 6.1 | **MVP** | Add SDL2_mixer to CMake and CI and initialize audio. | Verify MP3 support and start with and without an audio device. |
| 6.2 | **MVP** | Mix WAV effects with independent effects and music volume. | Overlap two sounds, mute each channel separately and check for clipping. |
| 6.3 | **MVP** | Synthesize engine pitch and load, then add engine braking, exhaust pops, chain, tires, suspension and cave echo individually. | Replay acceleration, coasting and landing. Listen to each layer alone and compare with the combined mix. |
| 6.4 | **MVP** | Give the chopper a slow, deep engine pulse. | With the screen hidden, distinguish an approaching rival from one falling behind. |
| 6.5 | **MVP** | Stream a single MP3. Keep file access and decoding outside the audio callback. | Test stereo, mono, different sample rates, end of track and a damaged file. Verify smooth play and responsive controls. |
| 6.6 | **MVP** | Loop and fade between bundled tracks. | Listen across ten loop boundaries and interrupt a fade with restart. Trim encoder padding if needed. Consider Ogg Vorbis for bundled loops only if MP3 cannot meet the listening test. |
| 6.7 | **MVP** | Connect the cues below to game events one at a time. | Trigger each event from a saved test state. Verify one cue per event and identical game timing with a missing track. |

| Event | Bundled track | Playback |
| --- | --- | --- |
| Start screen | `title.mp3` | Loop until the run starts. |
| VELI | `explore.mp3` | Background music during exploration. |
| EVIL | `evil.mp3` | Fade to a sparse, ominous tunnel theme. |
| First contact | `awakening.mp3` | Play once at the start of the countdown. |
| LIVE | `live.mp3` | Start the chase theme with THE RACE IS ON. |
| Escape | `escaped.mp3` | Play the victory cue once. |
| Defeat | `gameover.mp3` | Play the loss cue once. |

## Phase 4. Polish

### Balance and final playtest

| Step | Scope | Work | Separate check |
| --- | --- | --- | --- |
| 4.8 | **MVP** | Tune the Ghost Rider against a recorded clean return run on each cave. | Verify that a clean run wins and a sufficiently long stop loses. Crash with the rival near the exit and check that a rival victory during recovery ends the race. |
| 4.9 | **MVP** | Play the entire cave with optional features off. | Complete each route using only the keyboard. Check fuel stops, recovery, a win, a loss and a clean restart. Record the runs and fix blockers before release. |

### Optional handling and crash effects

| Step | Scope | Work | Separate check |
| --- | --- | --- | --- |
| 2.4 | **Optional** | Read surface properties from Tiled. Start with firm rock and gravel. | Repeat one braking run on both. Gravel should allow more slip. Missing properties must preserve existing handling. |
| 2.5 | **Optional** | Try wet rock and mud individually. | Compare stopping distances on wet and dry rock. Test mud's rolling resistance with a coast-down run. |
| 2.5a | **Optional** | Mark icy patches in Tiled and make them visible from both approaches. Coast across safely. Applying throttle or brakes while either tyre touches ice causes one crash. | Cross in both directions. Check coasting, entering with either control held and pressing each control midway. Holding an input must not repeat damage. Resume throttle safely once both tyres clear the ice. |
| 2.8 | **Optional** | Add ragdoll physics on severe impacts. Keep the seated rider from 2.6 during normal riding. Activate the ragdoll only when an impact reaches the configured threshold. Release the rider with their existing momentum. Limit each joint to its natural range of motion. | Replay a ceiling strike just below, at and above the threshold. Expect the rider to stay seated with ragdoll physics off below it and detach once at or above it. Check that elbows and knees flex without bending backward, limbs collide with terrain, secondary hits cause no extra damage and checkpoint recovery disables the ragdoll and restores the seated rider. |
| 5.8 | **Optional** | Add rider movement over bumps and gravel spray one at a time. | Trigger each effect in isolation. Smoke and sparks must leave the road visible and handling unchanged. |
| 5.12 | **Optional** | Light up a small red tail lamp on the scrambler while the brake is held. | Brake and release in both directions. Switch direction while braking and verify that the light stays at the rear. Check that coasting leaves it off. |

### Optional route features

| Step | Scope | Work | Separate check |
| --- | --- | --- | --- |
| 3.3 | **Optional** | Add visible fuel cans collected on contact alongside pumps that require a stop. | Pass a pump at speed, collect a can once, return past it and stop at the pump. Never exceed a full tank. |
| 3.6 | **Optional** | **Trial** falling stalactites. | Approach from either side. Check warning time, escape space and reset behavior. |
| 3.8 | **Optional** | Suspend a swinging mining hook from the ceiling using a Box2D pendulum. | Ride through as the hook swings clear, then repeat at the bottom of its arc to check for a collision. Verify that restarting restores the initial swing. |
| 3.9 | **Optional** | Send a runaway mine cart downhill along a track. Give the rider room to jump over it or take a detour. | Replay the same cart release. Check a successful jump, a mistimed collision and a safe detour. |
| 3.10 | **Optional** | Add a steam vent that gives a visible warning before each burst. Leave a safe place to wait on either side. | Cross during a quiet interval and again during a burst. Verify that only the burst causes damage and a single burst cannot hit twice. |
| 4.7 | **Optional** | **Trial** paired switches and return gates. Give each pair a distinct symbol. | Activate a switch on the way out. Arm its gate at EVIL and allow passage only on the LIVE return. Repeat without activating it. |

### Optional navigation

| Step | Scope | Work | Separate check |
| --- | --- | --- | --- |
| 3.11 | **Optional** | Name chambers in Tiled. Briefly display the name when the rider enters a chamber on either journey. | Enter from both directions. Check that the name appears once per entry, fades while the rider stays inside and leaves the HUD and route visible. |

Repeat the balance and final playtest with any optional features selected for release.

## Phase 5. Release

### Distribution

For now, ship the pinned Box2D 3.x source and license in the release
`.tgz` under `external/box2d`. Populate the submodule before packaging
and include its files explicitly. A plain `git archive` of VELI omits them.
Build the extracted source with `./build.sh` (bundled Box2D by default).

When Debian provides a compatible Box2D 3.x development package, add it
to Debian's build dependencies and configure with `-DUSE_SYSTEM_BOX2D=ON`.
Verify this mode with `external/box2d` absent before switching over.

| Step | Scope | Work | Separate check |
| --- | --- | --- | --- |
| 9.1 | **Release** | Store settings, saves and cache in the appropriate XDG directories. | Override each directory in a temporary profile. Restart, clear the cache and confirm saves survive. |
| 9.2 | **Release** | Record licenses and attribution for every shipped asset and bundled library. | Compare the installed file list with the license inventory. Exclude personal music and Logic projects. |
| 9.3 | **Release** | Prepare Debian packaging and update macOS build instructions. | Install on a clean system, run from outside the source tree, load all three Tiled maps and verify audio fallback. |
| 9.4 | **Release** | Verify the source archive independently of the Git checkout. | Extract the .tgz in a clean directory with build prerequisites installed and no system Box2D. Build and run CTest offline without Git metadata. |

## Phase 6. Extras

### Controller support

| Step | Scope | Work | Separate check |
| --- | --- | --- | --- |
| 2.1 | **Optional** | Map R2 or RT to analog throttle in both directions. | Check zero, half and full input before and after turning. Disconnect the pad and finish with the keyboard. |

### Decorative cave sprites

| Step | Scope | Work | Separate check |
| --- | --- | --- | --- |
| 5.11 | **Optional** | Add cracks, mineral clusters, roots and timber supports. Place distinctive details in Tiled and scatter smaller sprites with a repeatable seed. | Load the same cave twice and compare placement. Change the seed and verify that only scattered details move. Keep hazards visible and collision geometry unchanged. |

Use optional Tiled contour properties for visual variation. The strings
`material` and `texture` select a rock style and tile pattern. The integer
`decoration_seed` controls placement. Maps without these properties keep
the default blue-grey rock and a fixed seed. Keep these settings separate
from tyre grip and other physics properties.

### Tiled parallax backgrounds

| Step | Scope | Work | Separate check |
| --- | --- | --- | --- |
| 5.10 | **Optional** | Give the caves a C64/Amiga look with decorative image and tile layers in the existing Tiled `.tmj` map. Use reusable pixel-art tilesets to vary the scenery by chamber. | Ride both ways and reverse at a fork. Check for smooth scrolling, seamless layers and clear hazards. Replay the same inputs with parallax on and off and verify that only the background changes. Load a map without decorative layers. |

Read `parallaxx` and `parallaxy` for each decorative layer, defaulting
to 1 on each axis. Scale camera movement relative to the map's parallax
origin and round the final layer position to whole logical pixels.
Draw the layers behind the playable terrain. Keep terrain, hazards and
markers on object layers at normal speed. Ignore scenery in the simulation.

| Example background | Tiled layer | Horizontal factor |
| --- | --- | --- |
| Distant cavern silhouettes and lights | Image | 0.15 |
| Rock pillars or mine scaffolding | Tile | 0.35 |
| Stalactites or ice crystals | Tile | 0.65 |

### Supernatural encounters

The Ghost Rider casts no shadow and has no reflection. He passes through
rock without touching it, yet the cave reacts to his presence. Try each
effect separately and keep the route readable at speed.

| Step | Scope | Work | Separate check |
| --- | --- | --- | --- |
| 4.10 | **Optional** | Foreshadow the rider with a distant engine that echoes when the player's bike falls silent. Place abandoned motorcycles beside faint blue tyre tracks that lead into solid rock. Near his chamber, lamps flicker and the player's breath turns to mist. | Approach slowly and at speed. Check that the tracks look distinct from route markers and the sounds never trigger the chase. |
| 4.11 | **Optional** | At awakening, briefly hush the music and engine. Two blue eyes light up, the chopper roars to life and flames spread along the ground as **THE RACE IS ON** appears. | Trigger the sequence with sound on and off. Verify one awakening and identical timing for **LIVE** and the start of the chase music. |
| 4.12 | **Optional** | During the chase, leave fading afterimages, wash nearby rock in blue light and briefly extinguish lamps. Let dust fall and loose stones tremble. Warn of an approach from behind with rattling chains and a blue glow at the screen edge. | Let the rider approach, overtake and recede. Check that the warning fades, lamps recover and the scenery never affects collisions. |
| 4.13 | **Optional** | On victory, daylight stops the Ghost Rider at the entrance. He dissolves into blue sparks as his engine fades. On defeat, he stops at the exit and turns to look at the player before the screen fades to black. | Play both endings. Verify that the result is settled before the scene begins and restarting clears every effect. |

### The Lost Shift

Deep in a side passage, an abandoned mining station looks ready for the
next shift. Each time the player enters, the calendar shows a different
date. Exactly one thing in the room is wrong. Each anomaly reveals a
symbol with a distinct silhouette. Let players discover the connection
without quest instructions or objective markers.

| Calendar year | Anomaly |
| --- | --- |
| 1847 | A motorcycle stands among the mining tools. |
| 1893 | A miner casts a shadow, but the miner is missing. |
| 1912 | Water drips upwards. |
| 1936 | A clock runs backwards. |
| 1958 | The rider's reflection wears different clothes. |
| 1983 | An arcade cabinet displays a miniature version of the cave. |
| 2026 | A missing-person poster shows the player. |
| 2084 | The player's motorcycle stands rusted and abandoned. |

| Step | Scope | Work | Separate check |
| --- | --- | --- | --- |
| 3.12 | **Optional** | Mark the station in Tiled. Cycle through all eight dates in a shuffled order before repeating any. Keep each date, anomaly and symbol together across playthroughs. Use sprite swaps and short animation loops. | With a fixed seed, enter eight times from either side. Check for eight distinct dates, one anomaly per visit and no changes while inside. Repeat with another seed and compare the clues for each date. |
| 3.13 | **Optional** | Place a sealed stone door elsewhere in the cave. Let the player select its eight carved symbols in order from earliest date to latest. A wrong sequence resets the door without costing HP or a life. | Try the visit order, then retry in chronological order. Verify that only the correct sequence opens the door and that holding an input cannot select a carving twice. |
| 3.14 | **Optional** | Reveal an underground garage filled with motorcycles from different eras. At the far end, one space stands empty beneath the player's name. | Complete the cave with and without solving the puzzle. Verify that the garage contains no required items or shortcuts and leaves the awakening and race unchanged. |

Try extra atmospheric touches outside the clue room, such as a ringing
disconnected telephone, a reversed engine sound or markings visible only
in the headlight. Keep the Ghost Rider outside the station and preserve
the one-anomaly rule. A calendar showing tomorrow's real date can appear
in the garage after the puzzle is solved.

### Generated caves

| Step | Scope | Work | Separate check |
| --- | --- | --- | --- |
| 7.1 | **Optional** | Join handcrafted Tiled sections by compatible entrances and exits. Translate the final section’s `evil_start` and `turnaround` with its terrain. | Repeat a seed and compare layouts. Ride every seam both ways. |
| 7.2 | **Optional** | Check fuel range in both directions with the stock bike. Include switch state and shortcut access. | Reject an unreachable pump and a course that requires two stops. Require a reachable station and a complete route possible with one stop. |
| 7.3 | **Optional** | Replay a set of known seeds. | Log failing seeds, route choices and fuel use. Verify that the rival can finish and that optional pickups never become mandatory. |

### Optional experiments

Try each independently on a fixed course with a stock bike for comparison.
Keep only changes that improve route choices or the feel of riding.

| Step | Scope | Work | Separate check |
| --- | --- | --- | --- |
| 8.1 | **Optional** | Limited nitro for a jump, climb or escape. | Test depletion, extra range and the risk of hitting a low ceiling. Keep the standard route possible without it. |
| 8.2 | **Optional** | Repair points in side tunnels. | Compare repair time and detour cost with riding on. Avoid a cycle where damage makes further crashes unavoidable. |
| 8.3 | **Optional** | Spend points between caves on a tank, suspension, engine, tires, headlight or nitro. | Introduce one upgrade at a time. Measure its effect, verify its cost and reset to stock before testing the next. |

### Optional bikes

Fork, shock, brake and engine settings are already separate physics
parameters. A bike is a named set of them. Keep the scrambler as the default
and the reference for every balance test.

| Step | Scope | Work | Separate check |
| --- | --- | --- | --- |
| 2.9 | **Optional** | Load bike profiles from files in `assets/bikes/` and select one with a command-line option. Start with the scrambler and one clearly different bike, such as a heavier cruiser or a light trials bike. Vary only fork, shock, brake, engine and tank values. | Start each bike on the flat lane, slope and short jump. Check that the scrambler profile matches the built-in defaults exactly and that an unknown bike name fails with a clear error. |
| 2.10 | **Optional** | Draw each bike with its own proportions and colours. Scale the fork and shock drawing with the profile travel. | Freeze each bike under load and in flight. Check that compression is visible and the wheels stay aligned. |
| 2.11 | **Optional** | Verify that both cave routes stay completable on every bike. Keep the rival tuning for the scrambler. | Replay `route_upper` and `route_lower` for each bike and log fuel stops, HP and lives. Treat a bike that cannot finish as a balance bug. |

### Optional crash replays and effects

Replays depend on ragdoll ejection in 2.8. Keep playback independent of crash recovery. The game must work with replay
recording disabled. Enable recording only when the player opts in.

| Step | Scope | Work | Separate check |
| --- | --- | --- | --- |
| 10.1 | **Optional** | Buffer one second of bike and rider poses before ejection and record the tumble until recovery or race end. Follow the rider at quarter speed, trimming the clip to six seconds of playback around impact. Allow immediate skip. | Check a severe impact, a fatal hit and a minor scrape. Only ejections should trigger playback. Clear the recording on restart. |
| 10.2 | **Optional** | Pause the entire simulation during playback. Show recorded poses for the rider, bike, rival and moving hazards. Resume at the already determined outcome. | Watch, skip and disable the same replay. Compare race time, rival and hazard positions, HP, lives, fuel, score and outcome. Verify no input carries over from skipping. |
| 10.3 | **Optional** | Add articulated crash sprites and slow-motion crash audio. | Check joint limits in both directions. Skip midway and verify normal audio resumes without repeating impact sounds. |

### Optional user playlist

Let players drop MP3 files into a writable music folder without editing
a configuration file. Proposed default on Linux and macOS is
`$XDG_DATA_HOME/veli/music/`, falling back to `~/.local/share/veli/music/`.
Show the resolved folder in the music settings. Keep personal files
separate from bundled tracks and never modify or package them.

| Step | Scope | Work | Separate check |
| --- | --- | --- | --- |
| 11.1 | **Optional** | Scan only the top level of the folder at the start of a run. Accept .mp3 regardless of case. | Use a temporary folder with two MP3s, a text file and a subfolder containing an MP3 to ignore. Verify discovery, ordering and fallback to bundled music for missing or empty folders. |
| 11.2 | **Optional** | Play files in filename order, wrapping at the end. Use numbered filenames for a custom order. | Play three short clips through two cycles. Skip unreadable or corrupt tracks and fall back after one failed pass through the list. |
| 11.3 | **Optional** | Offer one setting to use the user playlist during exploration. Keep bundled music as the default. Fade out at EVIL and preserve the awakening, chase and result cues. | Enable custom music, enter the tunnel mid-song and check the cues. Restart and verify the setting persists. Disable it and confirm bundled exploration music returns. |

## Phase 7. Single-player daily challenges

Wait until the base game is finished and the initial Debian release has
shipped. Start with the offline features below. None requires an account,
a server or an anti-cheat system.

### Offline daily challenges and personal records

At midnight UTC, both the local and online leaderboards start empty for
the new daily cave. A run belongs to the day it started. Finishing or
submitting it after midnight cannot put yesterday's score on today's wall.

| Step | Scope | Work | Separate check |
| --- | --- | --- | --- |
| 12.1 | **Optional** | Build on 7.1–7.3. Use the UTC date and a shared rules version to locally generate the same cave, hazards, fuel stops and starting bike for everyone. Keep the challenge fixed for the duration of a run. | Compare the same day's cave on two platforms in different time zones. Start before midnight UTC and finish after it. Only a new run should load the next challenge. |
| 12.2 | **Optional** | **Trial** a roguelike mode with one life per attempt. Offer a choice of temporary upgrades at forks. Everyone sees the same choices at the same locations. A failed attempt loses its upgrades and restarts in the same daily cave. | Take different upgrades on two runs. Check that later offers remain identical and that no upgrades carry over from earlier attempts or the campaign. |
| 12.3 | **Optional** | Carve the local daily leaderboard into a rock wall at the cave entrance. Show the date, rider initials and highest final scores in recessed pixel lettering. Highlight the player's best score by lighting the carving with the bike's headlamp. | Check ordering, ties and readability at 320 × 180. Keep different dates, rules versions and modes separate. Restart offline on the same day and verify that records persist. Cross midnight UTC and check that the new board is empty. |
| 12.4 | **Optional** | Save the player's best successful ride locally. Let them race a translucent personal ghost from the wall on the same course and rules version. Keep the recorded rider visually distinct from the Ghost Rider. | Verify that the recording follows the original route and finish time without triggering hazards, collecting items or colliding with the player. |

### Optional online scores for the solo daily challenge

The entire run takes place locally in single-player mode. After the run
ends, let the player choose whether to post their final score. Keep inputs,
ghost recordings and intermediate scores on the device. Score-only entries
are unverified. Server-side replay verification would require a separate
decision to accept additional data.

| Step | Scope | Work | Separate check |
| --- | --- | --- | --- |
| 12.6 | **Optional** | Show the day's online standings on the carved wall alongside local records. Submit only the final score, rider initials and challenge identifier, including the rules version. Keep each rider's best score for the day. | Finish a run offline and verify that the local record survives. Check that declining sends nothing, retries do not duplicate results and a late submission leaves the new day's board empty. |
