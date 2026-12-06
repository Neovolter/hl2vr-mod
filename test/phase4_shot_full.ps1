$ErrorActionPreference = "Continue"
. "N:\SOFT\HL2VRU-verification\scripts\hl2vru-test.ps1"
Send-Hl2Command "sv_cheats 1"
Send-Hl2Command "hl2vru_debug 1"
Send-Hl2Command "give weapon_357"
Send-Hl2Command "give item_ammo_357_large"
Send-Hl2Command "hl2vru_recoil_kick_debug 1"
Send-Hl2Command "hl2vru_tracer_debug 1"
Equip-TestWeapon "357"
Start-Sleep -Seconds 2
Write-Host "=== shooting ==="
Invoke-Shot
Start-Sleep -Seconds 2
Invoke-Shot
Start-Sleep -Seconds 2
Write-Host "=== tracer/kick last ==="
Select-String -Path "N:\SOFT\Steam\steamapps\common\Half-Life 2 VR\hlvr\console.log" -Pattern "tracer:|recoil kick" | Select-Object -Last 12
Write-Host "=== muzzle last ==="
Select-String -Path "N:\SOFT\Steam\steamapps\common\Half-Life 2 VR\hlvr\console.log" -Pattern "muzzle weapon" | Select-Object -Last 6
Save-VrScreenshot "phase4-shot-full" | Out-Null
Write-Host "shot full done"
