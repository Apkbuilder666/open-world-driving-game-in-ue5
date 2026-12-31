# Performance budget

Target: 60 fps (16.6 ms) at native 1920x1080 and 2560x1440, at night, in rain, with full traffic. **Nothing here has been measured.** The numbers are planning estimates for `-Test Shots` to confirm or correct.

| GPU work at 1440p High | Planned ms |
|---|---|
| Nanite and base pass | 2.5 |
| Virtual shadow maps | 2.0 |
| Lumen GI | 3.5 |
| Lumen reflections | 1.8 |
| Lights, volumetric fog | 1.5 |
| Clouds, sky | 1.0 |
| TSR at 100%, motion blur, bloom, grade | 2.2 |
| Glass, rain, UI | 0.8 |
| **Total** | **15.3** |

Native rendering without upscaling is demanding. A planning guess is an RTX 4070 Ti Super class card for High at 1440p, and RTX 4080 or 4090 class for Ultra.

## How to profile

- `.\Tools\test.ps1 -Test Shots -Size 1440 -Preset Ultra -Trace`, then open the trace in Unreal Insights.
- In game, open the console with `~` and use `stat unit`, `stat gpu`, `ProfileGPU`.

## If it does not fit

Show the cost and ask before cutting anything. Likely candidates, dearest first: Lumen reflection resolution, volumetric cloud mode, shadow ray count, volumetric fog grid, lamp pool size (`ASaltSky::LampPool`).

The native-resolution lock is in `USaltUserSettings::LockNativeRendering`. No upscaler plugin is enabled.
