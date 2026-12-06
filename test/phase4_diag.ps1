$ErrorActionPreference = "Continue"
. "N:\SOFT\HL2VRU-verification\scripts\hl2vru-test.ps1"
$OutDir = "N:\GAME\Soft\hl2vru my new\final\HL2VRU-0.0.9-optimized-2026-12-06\evidence\phase4-diag"
New-Item -ItemType Directory -Force $OutDir | Out-Null

Write-Host "=== sv_cheats, give 357, equip, debug ==="
Send-Hl2Command "sv_cheats 1"
Send-Hl2Command "hl2vru_debug 1"
Send-Hl2Command "give weapon_357"
Send-Hl2Command "give item_ammo_357_large"
Equip-TestWeapon "357"
Start-Sleep -Seconds 2
Save-VrScreenshot "phase4-diag-357" | Out-Null
Copy-Item "N:\SOFT\HL2VRU-verification\shots\phase4-diag-357.png" $OutDir -Force

Write-Host "=== pose logs (move hands) ==="
Set-AsvrHandPose -Hand right -X 0.3 -Y -0.2 -Z -0.55
Start-Sleep -Seconds 4
Reset-AsvrHands
Write-Host "pose lines:"
Get-Hl2Log -Pattern "pose:" -Last 12

Write-Host "=== grip info ==="
Send-Hl2Command "hl2vru_test_grip_info"
Start-Sleep -Seconds 2
Get-Hl2Log -Pattern "grip info:" -Last 12

Write-Host "=== melee test ==="
Send-Hl2Command "hl2vru_test_npc_front 40"
Start-Sleep -Seconds 3
Send-Hl2Command "hl2vru_test_melee 40"
Start-Sleep -Seconds 2
Save-VrScreenshot "phase4-diag-melee" | Out-Null
Copy-Item "N:\SOFT\HL2VRU-verification\shots\phase4-diag-melee.png" $OutDir -Force
Write-Host "melee lines:"
Get-Hl2Log -Pattern "melee:" -Last 12

Write-Host "=== recoil info + kick ==="
Send-Hl2Command "hl2vru_test_recoil_info"
Start-Sleep -Seconds 1
Send-Hl2Command "hl2vru_test_recoil_kick"
Start-Sleep -Seconds 1
Write-Host "recoil lines:"
Get-Hl2Log -Pattern "recoil" -Last 14

Write-Host "=== sight values ==="
Send-Hl2Command "hl2vru_sight_values 1"
Start-Sleep -Seconds 1
Get-Hl2Log -Pattern "sight" -Last 12

Write-Host "=== grip holster cycle (release grip, re-grip) ==="
Set-AsvrHandButton -Hand right -Name grip -Action release
Start-Sleep -Seconds 1
Set-AsvrHandButton -Hand right -Name grip -Action press
Start-Sleep -Seconds 2
Save-VrScreenshot "phase4-diag-grip" | Out-Null
Copy-Item "N:\SOFT\HL2VRU-verification\shots\phase4-diag-grip.png" $OutDir -Force
Get-Hl2Log -Pattern "grip-holster" -Last 12

Write-Host "phase4 diag done"
