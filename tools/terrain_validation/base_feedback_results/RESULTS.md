# Base-map feedback validation

Release x64, production depth shader, 64-row strips, 1024x1024 owned samples
plus a border row/column. GPU timestamps include the small diagnostic frame
clear, depth dispatch and, on the final strip, the 4,202,500-byte readback copy.
The diagnostic waits between samples for attribution; production does not.

| Source / local chunk | Median strip GPU ms | Maximum strip GPU ms |
|---|---:|---:|
| Compact archipelago, 3,0 | 0.024576 | 0.177984 |
| Compact archipelago, 4,0 | 0.019456 | 0.177472 |
| Compact archipelago, -1,-1 | 0.019456 | 0.176288 |
| Large-island sandbox settings, -42,20 | 0.025600 | 0.178688 |

Seed 12345; feedback excludes microdetail and material height stamps. Raw
per-strip values are in `timings.csv`. These are short per-job GPU measurements;
full-game frame pacing and CPU publication time were not benchmarked here.

Reproduce after building Release, in an x64 VS developer terminal:

```powershell
cl /nologo /O2 /std:c++20 /EHsc /MD /I. tools\terrain_feedback_check.cpp /Fo"$env:TEMP\terrain_feedback_check.obj" /Fex64\Release\terrain_feedback_check.exe /link /LTCG x64\Release\VoxelSpace64.lib x64\Release\ezD3D12.lib d3d12.lib dxgi.lib dxguid.lib d3dcompiler.lib user32.lib
& .\x64\Release\terrain_feedback_check.exe --timing
```

The same diagnostic passed in Release and Debug with the D3D12 debug layer:
base-map equivalence, bare-ground interpolation, shared borders, bounded cache,
revision/version invalidation, abandoned readback lifetime, walking/flying,
slope limits, live GPU-exported ground queries and zero GPU validation errors.
Original generation, splat/column rendering, terrain/mesh depth, precision,
mode switching and spawn compatibility checks also passed.
