<# Builds Saltline on Windows.
   .\Tools\build.ps1                 compile, then build all content and the map
   .\Tools\build.ps1 -Package        also cook and package to .\Packaged
   .\Tools\build.ps1 -Force          rebuild content that already exists
   .\Tools\build.ps1 -Stream         stream buildings and trees through World Partition, with HLODs #>
param([string]$Engine, [switch]$Package, [switch]$Force, [switch]$Stream, [switch]$SkipContent)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'common.ps1')
$Engine = Find-Engine $Engine
$version = Get-Content (Join-Path $Engine 'Engine\Build\Build.version') -Raw | ConvertFrom-Json
Write-Host "Unreal Engine $($version.MajorVersion).$($version.MinorVersion) at $Engine"
$text = Get-Content $Project -Raw
[IO.File]::WriteAllText($Project, ($text -replace '"EngineAssociation": "[^"]*"', "`"EngineAssociation`": `"$($version.MajorVersion).$($version.MinorVersion)`""))

Invoke-Step 'Compile editor' { & (Join-Path $Engine 'Engine\Build\BatchFiles\Build.bat') SaltlineEditor Win64 Development "-Project=$Project" -WaitMutex }
if (-not $SkipContent) {
    $env:SALT_FORCE = [int]$Force.IsPresent; $env:SALT_STREAM = [int]$Stream.IsPresent
    $report = Join-Path $Root 'Saved\content_build.json'
    if (Test-Path $report) { Remove-Item $report }
    # The full editor runs the script and closes itself; the first run also compiles shaders and can take a while.
    $script = Join-Path $Root 'Tools\unreal\build_content.py'
    Write-Host '== Build content' -ForegroundColor Cyan
    Start-Process (Join-Path $Engine 'Engine\Binaries\Win64\UnrealEditor.exe') -ArgumentList "`"$Project`"", "-ExecutePythonScript=`"$script`"", '-unattended', '-nosplash', '-log' -Wait
    if (-not (Test-Path $report)) { throw 'The content build did not finish. See Saved\Logs\Saltline.log' }
    $r = Get-Content $report -Raw | ConvertFrom-Json
    if (-not $r.ok) { $r.problems | ForEach-Object { Write-Host "  $_" -ForegroundColor Red }; throw "$($r.problems.Count) content problems" }
    Write-Host "Content ready in $($r.seconds) s"
    if ($Stream) { Invoke-Step 'Build HLODs' { & (Join-Path $Engine 'Engine\Binaries\Win64\UnrealEditor-Cmd.exe') $Project '/Game/Maps/L_Island' -run=WorldPartitionBuilderCommandlet -Builder=WorldPartitionHLODsBuilder -AllowCommandletRendering -unattended } }
}
if ($Package) {
    Invoke-Step 'Package' { & (Join-Path $Engine 'Engine\Build\BatchFiles\RunUAT.bat') BuildCookRun "-project=$Project" -noP4 -platform=Win64 -clientconfig=Shipping -build -cook -stage -pak -iostore -compressed -archive "-archivedirectory=$(Join-Path $Root 'Packaged')" }
}
Write-Host 'Done. Open Saltline.uproject and press Play, or run Tools\test.ps1.' -ForegroundColor Green
