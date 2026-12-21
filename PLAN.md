# VELI – Project plan

## Current status

The playable C17 demo uses SDL2 and Box2D. The rider can travel in both
directions, jump, flip and glide upside down. New distance and completed
flips earn points. Roof hits and inverted landings cost health. The bike
rights itself after two seconds, and the game-over screen shows the final
score. The title animates from VELI to EVIL at 300 m and to LIVE on return.
Throttle consumes fuel. Stopping at a marked pump refills the tank.
See [README.md](README.md) for builds, tests and controls.

## Remaining work

- **Controller support** — Use the right trigger (R2 / RT) for throttle
  in both directions.
- **Original design** — Build cave layouts, landmarks, signs, artwork and
  audio specifically for VELI. Use Wheelie as a reference for the challenge
  of route planning. Design junctions and their order from scratch.
- **Cave levels** — Load Tiled JSON maps with cJSON. Add hazards
  and terrain with different friction values.
- **Generated caves** — Assemble handcrafted Tiled sections from a seed.
  Check fuel range in both directions, including unlocked shortcuts.
  Require at least one reachable station and a route that can be finished
  with a single stop.
- **Forks** — Lean back to stay high or ride normally to descend. Some
  tunnels reconnect. Dead ends require turning around and riding back out.
- **Return shortcuts** — Try placing switches in optional side tunnels.
  Hit a switch on the outward trip to open a return-only gate when EVIL
  begins. Match each switch and gate with a distinct symbol so players
  can decide whether a detour is worth the fuel.
- **Return race** — Let the player explore to the far end of each cave,
  awaken the Ghost Rider and race him back to the entrance.
- **Rider physics** — Give the rider a separate Box2D body. Use configurable
  impact thresholds for damage so a severe ceiling strike can be fatal.
- **Art and audio** — Draw the player's scrambler and the Ghost Rider's
  long-fork chopper. Tie title changes to awakening and escape. Add textures, fonts and sound with SDL2_image, SDL2_ttf and
  SDL2_mixer, plus SID music through a small libsidplayfp wrapper.
- **Distribution** — Use XDG directories for settings, saves and cache.
  Verify free asset licenses and prepare Debian packaging.
