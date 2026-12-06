$ErrorActionPreference = "Continue"
. "N:\SOFT\HL2VRU-verification\scripts\hl2vru-test.ps1"
Send-Hl2Command "hl2vru_recoil_kick_debug 1"
Send-Hl2Command "hl2vru_tracer_debug 1"
# ensure 357 still in right hand
Send-Hl2Command "hl2vru_test_equip 357"
Start-Sleep -Seconds 1
Set-AsvrHandButton -Hand right -Name grip -Action press
Start-Sleep -Seconds 2
Write-Host "=== shot ==="
Invoke-Shot
Save-VrScreenshot "phase4-recoil-shot1" | Out-Null
Start-Sleep -Seconds 2
Invoke-Shot
Save-VrScreenshot "phase4-recoil-shot2" | Out-Null
Start-Sleep -Seconds 2
Write-Host "=== tracer/kick lines ==="
Select-String -Path "N:\SOFT\Steam\steamapps\common\Half-Life 2 VR\hlvr\console.log" -Pattern "tracer:|recoil kick" | Select-Object -Last 12
Copy-Item "N:\SOFT\HL2VRU-verification\shots\phase4-recoil-shot1.png" "N:\GAME\Soft\hl2vru my new\final\HL2VRU-0.0.9-optimized-2026-12-06\evidence\phase4-diag\" -Force
Copy-Item "N:\SOFT\HL2VRU-verification\shots\phase4-recoil-shot2.png" "N:\GAME\Soft\hl2vru my new\final\HL2VRU-0.0.9-optimized-2026-12-06\evidence\phase4-diag\" -Force
Write-Host "recoil shot done"
