$ErrorActionPreference = "Continue"
. "N:\SOFT\HL2VRU-verification\scripts\hl2vru-test.ps1"
$OutDir = "N:\GAME\Soft\hl2vru my new\final\HL2VRU-0.0.9-optimized-2026-12-06\evidence\phase4-diag"
Write-Host "=== menu cycles x3 ==="
for ($i = 1; $i -le 3; $i++) {
  Send-Hl2Command "hl2vru_menu"
  Start-Sleep -Seconds 2
  Save-VrScreenshot "phase4-menu-cycle$i" | Out-Null
  Copy-Item "N:\SOFT\HL2VRU-verification\shots\phase4-menu-cycle$i.png" $OutDir -Force
  Send-Hl2Command "hl2vru_menu_close"
  Start-Sleep -Seconds 1
  Write-Host "cycle $i done"
}
Write-Host "=== plugin unload ==="
Send-Hl2Command "plugin_unload"
Start-Sleep -Seconds 2
Select-String -Path "N:\SOFT\Steam\steamapps\common\Half-Life 2 VR\hlvr\console.log" -Pattern "unload|Unloaded|Remove" | Select-Object -Last 6
Select-String -Path "N:\SOFT\Steam\steamapps\common\Half-Life 2 VR\hlvr\console.log" -Pattern "grip-holster OK" | Select-Object -Last 4
Write-Host "stability checks done"