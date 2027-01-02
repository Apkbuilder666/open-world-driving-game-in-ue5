# Saltline

An original open-world driving game for Unreal Engine 5.6 or newer: a 2 x 2 km island with a city, a coast road and a hill pass, ten cars, traffic, races, time trials and deliveries. Every car, name, mesh, texture and sound here was made for this project.

## Status, honestly

This was written in a cloud container with **no GPU and no Unreal Engine**. What has and has not been checked is listed in [Docs/STATUS.md](Docs/STATUS.md). In short: the gameplay core, the world geometry and the art are built and tested. The Unreal module and content builder are written and checked against Epic's published API, but **have never been compiled by Unreal, run, or profiled**. Expect to fix some things on the first build.

## First run on Windows

You need Unreal Engine 5.6 or newer, Visual Studio 2022 with the C++ game workload, and Git LFS.

Get the project with Git, not GitHub's "Download ZIP" button, which can leave small text pointers in place of the meshes and textures:

```powershell
git lfs install
git clone https://github.com/Apkbuilder666/open-world-driving-game-in-ue5.git
cd open-world-driving-game-in-ue5
```

```powershell
.\Tools\check_machine.ps1     # compares this PC with the budget
.\Tools\build.ps1             # compiles, then builds all assets and the map
```

Then open `Saltline.uproject` and press Play. The map is `/Game/Maps/L_Island`.

## Linux

Download the Linux build of Unreal Engine 5.6 or newer from unrealengine.com/linux, unzip it, then:

```bash
UE=~/UnrealEngine ./Tools/build.sh
UE=~/UnrealEngine ./Tools/build.sh play
```

`build.sh package` makes a standalone game and `build.sh test Handling` runs a pass test. This script has not been run against a real engine yet.

## Pass tests

| Milestone | Command | What it checks |
|---|---|---|
| 1 Handling | `.\Tools\test.ps1 -Test Handling` | Every car: 0-100 km/h, 100-0, top speed |
| 2 District | `.\Tools\test.ps1 -Test Drive` | Drives every road; counts falls and frames over 33 ms |
| 3 Visuals | `.\Tools\test.ps1 -Test Shots -Size 1440 -Preset Ultra` | Noon, sunset, night, rain: screenshots and GPU time |
| 4 Traffic | `.\Tools\test.ps1 -Test Traffic` | 50 cars, ten minutes: red lights, overlaps, jams |
| 5 Missions | play it; logic is covered by `Tests/test_game.cpp` | Events, garage, saves, menus, HUD |
| 6 Package | `.\Tools\build.ps1 -Package`, then `-Test Soak` | 30-minute run |

If Handling misses a target, run `Tools/unreal/apply_calibration.py` in the editor and test again.

The engine-free tests run anywhere with CMake and a C++17 compiler: `Tools/test_core.sh`.

## Controls

| Action | Keyboard | Gamepad |
|---|---|---|
| Accelerate, brake | W, S | RT, LT |
| Steer | A, D | Left stick |
| Handbrake | Space | A |
| Shift up, down | E, Q | RB, LB |
| Camera | C | Y |
| Back to road | R | View |
| Photo mode, replay | P, V | D-pad up, down |
| Pause | Esc | Menu |

## Where things are

| Path | Contents |
|---|---|
| `Source/DriveCore` | Plain C++: cars, roads, traffic, races, career, weather, engine sound. No Unreal dependency |
| `Source/Saltline` | Unreal module: Chaos car, sky, Mass traffic, events, UI, in-engine tests |
| `Content/Data` | Car specs, road network, prop placement (JSON) |
| `SourceArt` | Generated meshes and textures, imported by `Tools/unreal/build_content.py` |
| `Tools` | Build and test scripts, and the generators for all art |
| `Docs` | Architecture, status, performance budget, licences |

## Previews

`Docs/Previews` holds Blender renders of the files Unreal imports. They are not screenshots of the game.
