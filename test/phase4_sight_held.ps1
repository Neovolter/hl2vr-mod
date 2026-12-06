$ErrorActionPreference = "Continue"
. "N:\SOFT\HL2VRU-verification\scripts\hl2vru-test.ps1"
$OutDir = "N:\GAME\Soft\hl2vru my new\final\HL2VRU-0.0.9-optimized-2026-12-06\evidence\phase4-diag"
Send-Hl2Command "sv_cheats 1"
Send-Hl2Command "give weapon_357"
Send-Hl2Command "give item_ammo_357_large"
Equip-TestWeapon "357"
Send-Hl2Command "hl2vru_sight_enable_1 1"
Send-Hl2Command "hl2vru_sight_right_1 0.5"
Start-Sleep -Seconds 2
Save-VrScreenshot "phase4-sight-held-offset" | Out-Null
Copy-Item "N:\SOFT\HL2VRU-verification\shots\phase4-sight-held-offset.png" $OutDir -Force
Send-Hl2Command "hl2vru_sight_right_1 0"
Send-Hl2Command "hl2vru_sight_enable_1 0"
Start-Sleep -Seconds 2
Save-VrScreenshot "phase4-sight-held-zero" | Out-Null
Copy-Item "N:\SOFT\HL2VRU-verification\shots\phase4-sight-held-zero.png" $OutDir -Force
Select-String -Path "N:\SOFT\Steam\steamapps\common\Half-Life 2 VR\hlvr\console.log" -Pattern "deliberate laser|test_equip.*ok=1" | Select-Object -Last 6
Write-Host "sight held done"