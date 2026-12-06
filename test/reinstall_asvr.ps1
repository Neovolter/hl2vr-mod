$ErrorActionPreference = "Stop"
$ConfigDir = "N:\SOFT\Steam\config"
$VrSettings = Join-Path $ConfigDir "steamvr.vrsettings"
$VrPath = Join-Path $ConfigDir "openvrpaths.vrpath"
$Backup = "$VrSettings.driver_asvr.bak"
if (-not (Test-Path $Backup)) { Copy-Item $VrSettings $Backup -Force; Write-Host "backed up vrsettings -> $Backup" }

# 1. Register external driver
$paths = Get-Content -Raw $VrPath | ConvertFrom-Json
$DriverPath = "N:\SOFT\HL2VRU-ASVR-v1.1.0-test\release\driver_asvr\asvr"
if (-not $paths.external_drivers) { $paths.external_drivers = @() }
$norm = $DriverPath.ToLowerInvariant()
$already = $false
foreach ($d in $paths.external_drivers) { if ($d.ToLowerInvariant() -eq $norm) { $already = $true } }
if (-not $already) { $paths.external_drivers += $DriverPath; Write-Host "registered $DriverPath" } else { Write-Host "already registered" }
$paths | ConvertTo-Json -Depth 10 | Set-Content -Encoding utf8 $VrPath -Force

# 2. Enable driver + recommended settings
function Set-Key($obj, $name, $value) {
  if ($obj.PSObject.Properties[$name]) { $obj.$name = $value }
  else { $obj | Add-Member -NotePropertyName $name -NotePropertyValue $value -Force }
}
$s = Get-Content -Raw $VrSettings | ConvertFrom-Json
if (-not $s.driver_asvr) { $s | Add-Member -NotePropertyName driver_asvr -NotePropertyValue ([pscustomobject]@{}) }
Set-Key $s.driver_asvr "enable" $true
Set-Key $s.steamvr "activateMultipleDrivers" $true
Set-Key $s.steamvr "allowDisplayLockedMode" $true
Set-Key $s.steamvr "disableAsync" $true
Set-Key $s.steamvr "doNotFadeToGrid" $true
if (-not $s.power) { $s | Add-Member -NotePropertyName power -NotePropertyValue ([pscustomobject]@{}) }
Set-Key $s.power "pauseCompositorOnStandby" $false
Set-Key $s.power "turnOffScreensTimeout" 500000
# keep forcedDriver asvr (already set by prior install)
Write-Host "forcedDriver=$($s.steamvr.forcedDriver)"
$s | ConvertTo-Json -Depth 20 | Set-Content -Encoding utf8 $VrSettings -Force
Write-Host "vrsettings updated: driver_asvr enable=true"
