<# Runs the milestone pass tests in the real game and prints the reports.
   .\Tools\test.ps1 -Test Handling                       M1
   .\Tools\test.ps1 -Test Drive                          M2
   .\Tools\test.ps1 -Test Shots -Size 1440 -Preset Ultra M3
   .\Tools\test.ps1 -Test Traffic                        M4
   .\Tools\test.ps1 -Test Soak                           M6 (30 minutes) #>
param([ValidateSet('Handling', 'Drive', 'Shots', 'Traffic', 'Soak')][string]$Test = 'Handling', [ValidateSet('1080', '1440')][string]$Size = '1080', [ValidateSet('High', 'Ultra')][string]$Preset = 'High', [string]$Engine, [switch]$Trace)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'common.ps1')
$Engine = Find-Engine $Engine
$ini = Join-Path $Root 'Saved\Config\WindowsEditor\GameUserSettings.ini'
New-Item -ItemType Directory -Force (Split-Path $ini) | Out-Null
@('[/Script/Saltline.SaltUserSettings]', "Preset=$Preset", "Size=$(if ($Size -eq '1440') { 'QuadHD' } else { 'FullHD' })", 'FullscreenMode=1') | Set-Content $ini
$dims = if ($Size -eq '1440') { 2560, 1440 } else { 1920, 1080 }
$list = @("`"$Project`"", '/Game/Maps/L_Island', '-game', "-SaltTest=$Test", "-ResX=$($dims[0])", "-ResY=$($dims[1])", '-log', '-unattended', '-nosplash')
if ($Trace) { $list += '-trace=default,gpu,task' }      # opens in Unreal Insights
$p = Start-Process (Join-Path $Engine 'Engine\Binaries\Win64\UnrealEditor.exe') -ArgumentList $list -Wait -PassThru
$report = Join-Path $Root "Saved\SaltTests\$Test.json"
if (-not (Test-Path $report)) { throw "No report was written. See Saved\Logs\Saltline.log" }
$r = Get-Content $report -Raw | ConvertFrom-Json
$r.rows | Format-Table -AutoSize
$r | Select-Object * -ExcludeProperty rows | Format-List
if ($r.pass) { Write-Host "$Test passed" -ForegroundColor Green } else { Write-Host "$Test FAILED" -ForegroundColor Red }
exit $p.ExitCode
