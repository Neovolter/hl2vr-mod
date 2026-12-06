$ErrorActionPreference = "Stop"
. "N:SOFTHL2VRU-verificationscriptshl2vru-test.ps1"
Write-Host "=== Stop old runtime ==="
Stop-VrRuntime
Write-Host "=== Start VR runtime ==="
Start-VrRuntime
Write-Host "=== VR up, start game ==="
Start-Hl2Game
$log = "N:\SOFT\Steam\steamapps\common\Half-Life 2 VR\hlvr\console.log"
Write-Host "=== console.log exists: $(Test-Path $log) ==="
if (Test-Path $log) {
  Write-Host "=== HL2VRU lines ==="
  Select-String -Path $log -Pattern "HL2VRU" | Select-Object -Last 40 | ForEach-Object { $_.Line }
  Write-Host "=== fingerprint / steam.inf lines ==="
  Select-String -Path $log -Pattern "client\.dll:|server\.dll:|steam\.inf" | Select-Object -Last 10 | ForEach-Object { $_.Line }
} else {
  Write-Host "NO console.log"
}
Write-Host "=== game processes ==="
Get-Process hl2,hl2vr -ErrorAction SilentlyContinue | Select-Object Name,Id
