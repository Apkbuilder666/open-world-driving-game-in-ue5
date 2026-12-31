# Shared by build.ps1 and test.ps1: finds the project and the newest installed Unreal Engine 5.6 or later.
$Root = Split-Path $PSScriptRoot -Parent
$Project = Join-Path $Root 'Saltline.uproject'
function Find-Engine([string]$Wanted) {
    if ($Wanted) { if (Test-Path (Join-Path $Wanted 'Engine\Build\BatchFiles\Build.bat')) { return $Wanted }; throw "No Unreal Engine at $Wanted" }
    $found = @()
    $dat = Join-Path $env:ProgramData 'Epic\UnrealEngineLauncher\LauncherInstalled.dat'
    if (Test-Path $dat) { $found += (Get-Content $dat -Raw | ConvertFrom-Json).InstallationList | Where-Object { $_.AppName -match '^UE_5\.\d+$' } | ForEach-Object { $_.InstallLocation } }
    $found += Get-ItemProperty 'HKCU:\SOFTWARE\Epic Games\Unreal Engine\Builds' -ErrorAction SilentlyContinue | ForEach-Object { $_.PSObject.Properties | Where-Object { $_.Name -notlike 'PS*' } | ForEach-Object { $_.Value } }
    $best = $null; $bestMinor = 5
    foreach ($e in ($found | Select-Object -Unique)) {
        $v = Join-Path $e 'Engine\Build\Build.version'
        if (Test-Path $v) { $j = Get-Content $v -Raw | ConvertFrom-Json; if ($j.MajorVersion -eq 5 -and $j.MinorVersion -gt $bestMinor) { $best = $e; $bestMinor = $j.MinorVersion } }
    }
    if (-not $best) { throw 'Unreal Engine 5.6 or newer was not found. Install it from the Epic Games Launcher, or pass -Engine <path>.' }
    return $best
}
function Invoke-Step([string]$Name, [scriptblock]$Block) {
    Write-Host "== $Name" -ForegroundColor Cyan
    & $Block
    if ($LASTEXITCODE -ne 0) { throw "$Name failed with exit code $LASTEXITCODE" }
}
