# Procedural cache movement timing

Release x64, hidden 1920x1080 window, VSync off, 20km cap, seed 12345,
landCoverage 0.1, 16px splats and 8px cooperative columns. Camera starts at
(1900, 220, -250), pitch 0.12, yaw 0.95. Each phase has eight warm-up frames
and 180 measured frames. Movement advances X by 0.25m and Z by 0.125m per frame;
rotation advances yaw by 0.0005 radians. Each movement run refreshed 90 levels
in total, with up to eight levels refreshing on the same frame.

CPU time measures Renderer::Render including encoding and Present. A diagnostic
fence wait follows each measured call, outside the CPU interval. This provides
an isolated GPU timestamp for that frame, covering generation and rendering but
excluding clears/Present. The wait prevents normal CPU/GPU frame overlap in the
harness. These are short diagnostic frame-time samples, not sustained gameplay
1% or 0.1% low FPS measurements. Startup/initial generation is excluded.

| Moving view | CPU p99 before | CPU p99 after | GPU p99 before | GPU p99 after |
| --- | ---: | ---: | ---: | ---: |
| splats | 7.126 ms | 0.744 ms | 2.254 ms | 1.460 ms |
| columns | 9.555 ms | 0.392 ms | 1.605 ms | 0.915 ms |

The final movement runs each evaluated 5,989,200 working samples, including
stencil halos. Regenerating the same 90 full regions with those halos would
have evaluated 39,680,640 samples: 84.9% less work. The old full-region path,
which used smaller and incomplete edge stencils, evaluated 38,966,760 samples.
Static/rotation-only phases do no generation. Full raw samples are retained
in before/frames.csv and after-final/frames.csv; after/ is an earlier check.

The change copies retained overlap, regenerates exposed strips, and reuses
textures, GPU working buffers and frame-owned constant pages. Native checks
require incremental height/color/length outputs to be bit-identical to fresh
regions. Both rendered overview captures also matched their prior images.

Reproduce after building Release x64 in a Visual Studio developer terminal:

```powershell
cl /nologo /O2 /std:c++20 /EHsc /MD /I. tools\terrain_validation\procedural_benchmark.cpp /Fo"$env:TEMP\procedural_benchmark.obj" /Fex64\Release\procedural_benchmark.exe /link /LTCG x64\Release\VoxelSpace64.lib x64\Release\ezD3D12.lib d3d12.lib dxgi.lib dxguid.lib d3dcompiler.lib user32.lib
& .\x64\Release\procedural_benchmark.exe tools/terrain_validation/procedural_timings/current
```

Run the benchmark alone to avoid GPU contention. It creates a hidden window
and leaves the sandbox's source/settings unchanged. Large jumps, initial load,
and live generator changes still require full-region work; background generation
and bounded scheduling are not implemented in this change.
