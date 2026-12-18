param(
    [Parameter(Mandatory=$true)][string]$OutputDirectory,
    [string]$DxcPath
)
$ErrorActionPreference='Stop'
if (-not $DxcPath) {
    $DxcPath=(Get-ChildItem -Path "${env:ProgramFiles(x86)}\Windows Kits\10\bin\*\x64\dxc.exe" |
        Sort-Object FullName -Descending | Select-Object -First 1).FullName
}
if (-not $DxcPath) { throw 'Windows SDK x64 dxc.exe was not found' }
$repoRoot=[IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..\..'))
$shaderRoot=Join-Path $repoRoot 'VoxelSpace64'
$outputRoot=[IO.Path]::GetFullPath($OutputDirectory)
New-Item -ItemType Directory -Path $outputRoot -Force | Out-Null
$variants=[ordered]@{
    'baseline'=@{}
    'lod-bits'=@{VS64_COLUMN_LOD_BITS='1'}
    'fast-angles'=@{VS64_COLUMN_FAST_ANGLES='1'}
    'column-major'=@{VS64_COLUMN_MAJOR='1'}
    'step2'=@{VS64_COLUMN_STEP_MULTIPLIER='2.0'}
    'step4'=@{VS64_COLUMN_STEP_MULTIPLIER='4.0'}
    'combined1'=@{VS64_COLUMN_LOD_BITS='1';VS64_COLUMN_MAJOR='1'}
    'combined2'=@{VS64_COLUMN_LOD_BITS='1';VS64_COLUMN_MAJOR='1';VS64_COLUMN_STEP_MULTIPLIER='2.0'}
    'combined4'=@{VS64_COLUMN_LOD_BITS='1';VS64_COLUMN_MAJOR='1';VS64_COLUMN_STEP_MULTIPLIER='4.0'}
    'combined8'=@{VS64_COLUMN_LOD_BITS='1';VS64_COLUMN_MAJOR='1';VS64_COLUMN_STEP_MULTIPLIER='8.0'}
    'combined2-fill'=@{VS64_COLUMN_LOD_BITS='1';VS64_COLUMN_MAJOR='1';VS64_COLUMN_STEP_MULTIPLIER='2.0';VS64_COLUMN_COOPERATIVE_FILL='1'}
    'combined4-fill'=@{VS64_COLUMN_LOD_BITS='1';VS64_COLUMN_MAJOR='1';VS64_COLUMN_STEP_MULTIPLIER='4.0';VS64_COLUMN_COOPERATIVE_FILL='1'}
    'combined8-fill'=@{VS64_COLUMN_LOD_BITS='1';VS64_COLUMN_MAJOR='1';VS64_COLUMN_STEP_MULTIPLIER='8.0';VS64_COLUMN_COOPERATIVE_FILL='1'}
}
foreach ($variant in $variants.GetEnumerator()) {
    $defines=[ordered]@{VS64_COLUMN_LOD_BITS='0';VS64_COLUMN_FAST_ANGLES='0';VS64_COLUMN_MAJOR='0';VS64_COLUMN_STEP_MULTIPLIER='1.0';VS64_COLUMN_COOPERATIVE_FILL='0'}
    foreach ($key in $variant.Value.Keys) { $defines[$key]=$variant.Value[$key] }
    $arguments=@('-O3','-I',$shaderRoot)
    foreach ($key in $defines.Keys) { $arguments+=@('-D',"$key=$($defines[$key])") }
    & $DxcPath @arguments -T cs_6_0 -E CSMain -Fo (Join-Path $outputRoot "$($variant.Key).cs.cso") (Join-Path $shaderRoot 'TerrainColumnCooperativeCS.hlsl')
    if ($LASTEXITCODE -ne 0) { throw "Compute compile failed: $($variant.Key)" }
    & $DxcPath @arguments -T ps_6_0 -E PSMain -Fo (Join-Path $outputRoot "$($variant.Key).ps.cso") (Join-Path $shaderRoot 'TerrainColumnResolve.hlsl')
    if ($LASTEXITCODE -ne 0) { throw "Resolve compile failed: $($variant.Key)" }
    Write-Output "Compiled $($variant.Key)"
}
