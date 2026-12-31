# Status

Written on Linux without a GPU or Unreal Engine. "Proven" means a test ran and passed there.

| Milestone | Proven | Not proven: needs your PC |
|---|---|---|
| 1 Handling | Reference model: all 10 cars within 10% on 0-100, 100-0, top speed and lateral grip | The same figures in Chaos Vehicles |
| 2 District | 20 km of road, 98 roads: no holes in 2.6 million ray samples, largest bump 2.5 cm; three cars drive all 196 directions inside the edges | Streaming hitches; driving on it in Unreal |
| 3 Visuals | Meshes and textures reviewed in Blender renders; all 34 material shader nodes compile | How it looks in Unreal; every frame-time figure |
| 4 Traffic | 50 cars for 10 simulated minutes, four seeds, plus 150 cars twice: no red lights run, no overlaps, no wrong-way driving | Mass rendering and its cost |
| 5 Missions, garage, saves, menus, HUD | Race rules, rivals, deliveries, economy, saves (every corrupted save rejected), weather, audio pitch and clicks | Menus, HUD, input, photo mode and replay have never been seen running |
| 6 Packaged build | Nothing | All of it |

## How the Unreal code was checked

- **C++:** compiled with clang against stub headers generated from Epic's 5.9 API reference, for 145 engine classes. Deliberate mistakes were planted to confirm the check catches them. It cannot catch header-tool, linker or behaviour problems.
- **Python content build:** run end to end against a strict imitation of the 5.6 editor API, with no unknown names or bad arguments. It has never created a real asset.

## Most likely to need attention first

1. **Chaos with a box as the root body.** Cars have no skeleton: the chassis is a box and wheels are placed by offsets. Epic's template uses a skeletal mesh.
2. **MetaSound node registration.** The mechanism changed between engine versions; both paths are handled, neither has been run.
3. **Mesh import.** Imported asset paths can differ between versions; the script looks one folder deeper if needed.
4. **Exposure and light balance.** Set by calculation, not by eye.
5. **Handling calibration.** Expect two or three rounds.

## Known gaps against the brief

- Damage affects power, grip, drag and scratches. Bodywork does not deform.
- Pedestrians walk round their own block and never cross the road. They are not solid.
- Traffic cars keep their lane; they do not overtake.
- Rivals can touch each other in tight corners.
- Rain is drawn around the camera; there are no splashes or windscreen drops.
- Trees and lamps stop a car but do not break.
- Settings and menus are drawn in Slate from C++. Blueprint tuning is limited to the car pawn, sky and traffic actors.
