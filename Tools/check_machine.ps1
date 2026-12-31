# Compares this PC with what the game's budget needs: native 1080p and 1440p, 60 fps, no upscaling.
$cpu = Get-CimInstance Win32_Processor | Select-Object -First 1
$ram = [math]::Round((Get-CimInstance Win32_ComputerSystem).TotalPhysicalMemory / 1GB)
$disk = [math]::Round((Get-PSDrive -Name (Get-Location).Drive.Name).Free / 1GB)
$gpu = $null; $vram = 0
if (Get-Command nvidia-smi -ErrorAction SilentlyContinue) {
    $q = (& nvidia-smi --query-gpu=name,memory.total --format=csv,noheader,nounits | Select-Object -First 1) -split ','
    $gpu = $q[0].Trim(); $vram = [math]::Round([int]$q[1] / 1024)
} else {
    $a = Get-CimInstance Win32_VideoController | Sort-Object AdapterRAM -Descending | Select-Object -First 1
    $gpu = $a.Name
    $key = 'HKLM:\SYSTEM\CurrentControlSet\Control\Class\{4d36e968-e325-11ce-bfc1-08002be10318}\0*'
    $mem = (Get-ItemProperty $key -ErrorAction SilentlyContinue | ForEach-Object { $_.'HardwareInformation.qwMemorySize' } | Measure-Object -Maximum).Maximum
    if ($mem) { $vram = [math]::Round($mem / 1GB) }
}
$rows = @(
    [pscustomobject]@{ Item = 'CPU cores';  Found = $cpu.NumberOfCores; Needed = 8;   Name = $cpu.Name }
    [pscustomobject]@{ Item = 'RAM (GB)';   Found = $ram;               Needed = 32;  Name = '' }
    [pscustomobject]@{ Item = 'VRAM (GB)';  Found = $vram;              Needed = 12;  Name = $gpu }
    [pscustomobject]@{ Item = 'Free disk (GB)'; Found = $disk;          Needed = 120; Name = 'engine about 60, project and caches about 60' }
)
$rows | ForEach-Object { $_ | Add-Member Result $(if ($_.Found -ge $_.Needed) { 'ok' } else { 'LOW' }) -PassThru } | Format-Table Item, Found, Needed, Result, Name -AutoSize
Write-Host 'These minimums are estimates until Tools\test.ps1 -Test Shots has measured the real cost on this GPU.'
if ($rows | Where-Object { $_.Found -lt $_.Needed }) { exit 1 }
