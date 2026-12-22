# VELI – Phase 1 playtest checklist

This checklist tracks the terrain-integration checks for [Phase 1 in PLAN.md](PLAN.md#phase-1-playable-prototype).
Automated checks for the completed implementation pass in Debug and Release.

- [x] **1.1** Validate sampled terrain contours and failed chain creation. Automated regression tests cover short edges, self-crossings, overlaps, zero-area polygons and the closing edge.
- [x] **1.2** Check contacts along the roof. Automated tests cover distant segments and helmet contact beneath a slab.
- [x] **1.3 (automated)** The `phases` test rides across every phase line of all three maps with the real simulation, from the normal spawn and from the jump marker, in the tunnel flow and in the older line-trigger flow. It checks the entrance, the turnaround, the immediate turn and three-second countdown before LIVE, the start-line win, and that the jump start keeps the original start line.
- [x] **1.3 (manual)** Start from the jump marker in an interactive run and compare the VELI, EVIL, LIVE and VICTORY transitions with a normal start.
- [x] **1.4** Confirm groups and nonzero object-layer offsets produce clear errors. Zero-offset object layers load.
- [x] **1.4a** Load decorative tile and image layers with nonzero offsets and parallax settings. Automated checks confirm terrain and marker coordinates are unchanged.
- [x] **1.5** Play the revised cave entrance slowly, at cruising speed and at full throttle. Record forward flips, slab impacts and whether the intended route is reachable.
- [x] **1.6 (crash accounting)** Fix repeat damage during one inverted crash. With the new default drag and rolling resistance, headless runs lose 25 HP twice near x = 27 m on the return trip, just 33–42 ms apart. The bike remains inverted while brief contact loss resets `inverted_steps`. Track damage already charged for the crash separately from the continuous-contact recovery timer. Clear the damage latch after a safe upright landing, successful recovery or respawn. Keep minor wall and roof damage behavior unchanged. Add regression tests: a brief bounce must cost only 25 HP, a genuinely new crash must still cause damage, and automatic recovery must retain its two-second contact requirement.
- [x] **1.6 (automated replay)** Separately selectable headless tests (`route_upper`, `route_lower`) ride both complete routes in `assets/maps/test-cave.tmj`, using the actual map initialization and default physics settings. Ride through the tunnel, wait frozen at the turnaround until LIVE and win at the start. Require VELI → EVIL → LIVE, one fuel stop, all three lives and fuel remaining. Log HP and each damage event; compare runs without imposing an exact finish time or fuel percentage.
- [x] **1.6 (manual playtest)** Ride both routes through the tunnel to the turnaround and back to a VICTORY. Log phase, fuel stops, lives, HP, fuel and damage events. Check the return crest near x = 27 m and the upper route landing into the chamber.

- [x] Run the complete Debug and Release test suites and repeat with ASan/UBSan. Check that the demo, spline demo and default cave still start.

Manual playtesting confirmed that one refuelling stop still allows a win. Leave new rider physics, hazards, graphics, audio and further rival work for later milestones.
