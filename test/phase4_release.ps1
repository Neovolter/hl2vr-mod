$ErrorActionPreference = "Stop"
. "N:\SOFT\HL2VRU-verification\scripts\hl2vru-test.ps1"
$OutDir = "N:\GAME\Soft\hl2vru my new\final\HL2VRU-0.0.9-optimized-2026-12-06\evidence\phase4-release"
New-Item -ItemType Directory -Force $OutDir | Out-Null
Write-Host "=== reset hands, screenshot baseline ==="
Reset-AsvrHands
Save-VrScreenshot "phase4-baseline" | Out-Null
Copy-Item "N:\SOFT\HL2VRU-verification\shots\phase4-baseline.png" $OutDir -Force
Write-Host "saved phase4-baseline"
Write-Host "=== enable debug, move hands, wait for pose logs ==="
Send-Hl2Command "hl2vru_debug 1"
Set-AsvrHandPose -Hand right -X 0.3 -Y -0.2 -Z -0.5
Set-AsvrHandPose -Hand left -X -0.3 -Y -0.2 -Z -0.5
Start-Sleep -Seconds 4
Reset-AsvrHands
Save-VrScreenshot "phase4-moved" | Out-Null
Copy-Item "N:\SOFT\HL2VRU-verification\shots\phase4-moved.png" $OutDir -Force
Write-Host "=== pose log lines ==="
Get-Hl2Log -Pattern "pose:" -Last 12
Write-Host "=== menu open test ==="
Send-Hl2Command "hl2vru_menu"
Start-Sleep -Seconds 3
Save-VrScreenshot "phase4-menu" | Out-Null
Copy-Item "N:\SOFT\HL2VRU-verification\shots\phase4-menu.png" $OutDir -Force
Write-Host "=== menu log lines ==="
Get-Hl2Log -Pattern "menu" -Last 12
Write-Host "=== toggle menu closed ==="
Send-Hl2Command "hl2vru_menu"
Start-Sleep -Seconds 2
Write-Host "phase4 release done"
