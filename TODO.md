# VELI – Terrain and Tiled integration

- [x] Reject zero-area polygons in the Tiled loader and add a regression test for collinear vertices.
- [ ] Manually playtest both routes in `assets/maps/test-cave.tmj`, including the return journey from the turnaround to the start. Check for repeated inverted landing damage near x = 25 m on the return trip.
- [x] Widen the gap and smooth the lower descent. Verify both routes and the return climb in simulation.
- [ ] Playtest the revised entrance at several speeds and check for forward flips or impacts with the slab.
- [x] Update the README map section.

Stop when the demo and cave maps are playable and all tests pass. Keep the existing motorcycle physics and simple debug graphics. Leave new graphics, music and the rival rider for later.
