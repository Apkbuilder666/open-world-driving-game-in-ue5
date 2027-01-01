# Architecture

## Two modules

**DriveCore** holds every rule that does not need an engine. It compiles with `-Wall -Wextra -Wshadow -Werror`, no exceptions, no RTTI, and is tested headless. Units are SI; axes match Unreal (X forward, Y right, Z up).

| File | Job |
|---|---|
| `DcVehicle` | Reference car: tyres with combined slip, load transfer, gearbox, ABS, traction and stability control, damage, upgrades |
| `DcRoad` | Road graph, nearest-road and surface queries, routing, race and GPS paths |
| `DcTraffic` | Lanes, signals, junction reservations, car following |
| `DcRace` | Racing line, rival drivers, gates, laps, order, medals |
| `DcCareer` | Money, garage, upgrades, deliveries, versioned save with checksum |
| `DcSky`, `DcAudio` | Clock and weather; engine, tyre and wind synthesis |

**Saltline** puts those rules on screen.

| Class | Job |
|---|---|
| `ASaltCarPawn` | Chaos Wheeled Vehicle set up from a `CarSpec`; surfaces, cameras, lights, damage |
| `USaltEngineAudio` | MetaSound built at runtime around a custom node that wraps `dc::EngineSynth` |
| `ASaltTraffic` | Mass entities for 50 cars and 120 pedestrians, drawn as instances |
| `ASaltSky` | Sun, moon, atmosphere, clouds, fog, exposure, grade, rain, street-lamp pool |
| `ASaltEvents` | Races, time trials, deliveries, rivals |
| `ASaltPlayerController`, `SSaltScreen` | Enhanced Input, photo mode, replay, menus, HUD |
| `USaltGameInstance`, `USaltUserSettings` | Career and saves; presets and the native-resolution lock |
| `ASaltTestDirector` | The milestone pass tests |

## Decisions worth knowing

- **One set of car numbers.** `Content/Data/Cars/*.json` feeds the headless tests and Chaos. Data Assets add meshes and calibration.
- **Chaos drives the game; the reference model tunes it.** Chaos will not match exactly. The Handling test measures the gap and suggests corrections.
- **The road is one mesh.** Roads, kerbs, pavements and verges come from a single constrained triangulation, so junctions cannot have holes. World meshes collide with their full detail.
- **Traffic logic is central, Mass is storage and movement.** Junction rules need a global view, so `dc::TrafficSim` decides at 30 Hz and Mass updates poses in parallel.
- **World Partition.** Terrain, roads, buildings and trees are always loaded, because the island is small and that rules out streaming hitches. Street furniture streams. `build.ps1 -Stream` streams buildings and trees too, with HLODs.
- **Light scale.** The noon sun is 9 lux on this project's scale. Scale any new light to match: street lamps give about 0.4 lux at the kerb.

## Milestones

1. Handling. 2. District. 3. Visuals. 4. Traffic. 5. Missions, garage, saves, menus, HUD. 6. Packaged build. All six are written; [STATUS.md](STATUS.md) says what has been proven.
