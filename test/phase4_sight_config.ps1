$ErrorActionPreference = "Continue"
. "N:\SOFT\HL2VRU-verification\scripts\hl2vru-test.ps1"
$OutDir = "N:\GAME\Soft\hl2vru my new\final\HL2VRU-0.0.9-optimized-2026-12-06\evidence\phase4-diag"
Write-Host "=== sight offset warning (optimized) ==="
Send-Hl2Command "sv_cheats 1"
Send-Hl2Command "give weapon_357"
Send-Hl2Command "give item_ammo_357_large"
Equip-TestWeapon "357"
Send-Hl2Command "hl2vru_sight_enable_1 1"
Send-Hl2Command "hl2vru_sight_right_1 0.5"
Start-Sleep -Seconds 3
Save-VrScreenshot "phase4-sight-offset" | Out-Null
Copy-Item "N:\SOFT\HL2VRU-verification\shots\phase4-sight-offset.png" $OutDir -Force
Select-String -Path "N:\SOFT\Steam\steamapps\common\Half-Life 2 VR\hlvr\console.log" -Pattern "deliberate laser|sight correction" | Select-Object -Last 8
Write-Host "=== zero and restore ==="
Send-Hl2Command "hl2vru_sight_right_1 0"
Send-Hl2Command "hl2vru_sight_enable_1 0"
Start-Sleep -Seconds 2
Save-VrScreenshot "phase4-sight-zero" | Out-Null
Copy-Item "N:\SOFT\HL2VRU-verification\shots\phase4-sight-zero.png" $OutDir -Force
Write-Host "=== config persistence: set kick pitch 7.5 ==="
Send-Hl2Command "hl2vru_recoil_kick_pitch 7.5"
Send-Hl2Command "cvarlist hl2vru_recoil_kick_pitch"
Start-Sleep -Seconds 1
Select-String -Path "N:\SOFT\Steam\steamapps\common\Half-Life 2 VR\hlvr\console.log" -Pattern "hl2vru_recoil_kick_pitch" | Select-Object -Last 4
Write-Host "sight+config done (restart check follows separately)"
