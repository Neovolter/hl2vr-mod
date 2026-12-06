param([switch]$Uninstall, [string]$GamePath)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$packageDll = Join-Path $here 'files\addons\hl2vru.dll'
if (-not (Test-Path $packageDll -PathType Leaf)) {
    Write-Host 'Package file files\addons\hl2vru.dll is missing. Build the project first or restore the release DLL in files\addons\.' -ForegroundColor Red
    exit 1
}

function Find-Game {
    $steam = (Get-ItemProperty 'HKCU:\Software\Valve\Steam' -ErrorAction SilentlyContinue).SteamPath
    $libs = @()
    if ($steam) {
        $libs += $steam
        $vdf = Join-Path $steam 'steamapps\libraryfolders.vdf'
        if (Test-Path $vdf) {
            $libs += (Select-String -Path $vdf -Pattern '"path"\s+"([^"]+)"' |
                ForEach-Object { $_.Matches[0].Groups[1].Value -replace '\\\\', '\' })
        }
    }
    foreach ($l in $libs | Select-Object -Unique) {
        $p = Join-Path $l 'steamapps\common\Half-Life 2 VR'
        if (Test-Path (Join-Path $p 'hlvr\gameinfo.txt')) { return $p }
    }
    return $null
}

$game = if ($GamePath) { $GamePath } else { Find-Game }
if (-not $game) {
    Write-Host 'Could not find "Half-Life 2 VR" in your Steam libraries.' -ForegroundColor Red
    Read-Host 'Press Enter'
    exit 1
}
if (-not (Test-Path (Join-Path $game 'hlvr\gameinfo.txt') -PathType Leaf)) {
    Write-Host 'The selected folder is not a Half-Life 2 VR installation.' -ForegroundColor Red
    Read-Host 'Press Enter'
    exit 1
}
Write-Host "Game folder: $game"

if (Get-Process -Name hl2, hl2vr -ErrorAction SilentlyContinue) {
    Write-Host 'Please close the game first.' -ForegroundColor Yellow
    Read-Host 'Press Enter'
    exit 1
}

$mods = @('hlvr', 'episodicvr', 'ep2vr') | Where-Object { Test-Path (Join-Path $game "$_\gameinfo.txt") }
$legacyPdbHash = '52F59AF801EEA7E2DF28495310B6308D4439757B901B323E017059B089E1CB99'
if ($Uninstall) {
    $packageHash = (Get-FileHash $packageDll).Hash
    foreach ($m in $mods) {
        $dll = Join-Path $game "$m\addons\hl2vru.dll"
        if (Test-Path $dll) {
            if ((Get-FileHash $dll).Hash -ne $packageHash) {
                Write-Host "kept $m\addons\hl2vru.dll (not this build)" -ForegroundColor Yellow
                continue
            }
        }
        $legacyPdb = Join-Path $game "$m\addons\hl2vru.pdb"
        if ((Test-Path $legacyPdb) -and (Get-FileHash $legacyPdb).Hash -eq $legacyPdbHash) {
            Remove-Item $legacyPdb -Force
            Write-Host "removed $m\addons\hl2vru.pdb (known HL2VRU 0.0.9 symbols)"
        }
        foreach ($f in 'addons\hl2vru.dll', 'addons\hl2vru.vdf', 'custom\hl2vru\resource\gamemenu.res') {
            $t = Join-Path $game "$m\$f"
            $source = Join-Path $here "files\$f"
            if ((Test-Path $t) -and (Test-Path $source) -and (Get-FileHash $t).Hash -eq (Get-FileHash $source).Hash) {
                Remove-Item $t -Force
                Write-Host "removed $m\$f"
            }
        }
    }
    Write-Host 'HL2VRU add-on files removed. Your hl2vru_wofs.cfg and hl2vru_settings.cfg were kept.' -ForegroundColor Green
}
else {
    $backup = Join-Path $env:TEMP ("HL2VRU-backup-" + (Get-Date -Format 'yyyyMMdd-HHmmss') + "-" + [guid]::NewGuid().ToString('N'))
    New-Item -ItemType Directory $backup | Out-Null
    $installs = @()
    foreach ($m in $mods) {
        foreach ($f in 'addons\hl2vru.dll', 'addons\hl2vru.vdf', 'custom\hl2vru\resource\gamemenu.res') {
            $source = Join-Path $here "files\$f"
            if (Test-Path $source) { $installs += [pscustomobject]@{ Source = $source; Target = Join-Path $game "$m\$f" } }
        }
        foreach ($n in 'hl2vru_wofs.cfg', 'hl2vru_settings.cfg') {
            $source = Join-Path $here "files\cfg\$n"
            $target = Join-Path $game "$m\cfg\$n"
            if ((Test-Path $source) -and -not (Test-Path $target)) {
                $installs += [pscustomobject]@{ Source = $source; Target = $target }
            }
        }
    }
    $settings = Join-Path $game 'hlvr\cfg\hl2vru_settings.cfg'

    $backedUp = @()
    $created = @()
    try {
        foreach ($i in $installs) {
            if (Test-Path $i.Target) {
                $rel = $i.Target.Substring($game.Length).TrimStart('\')
                $saved = Join-Path $backup $rel
                New-Item -ItemType Directory -Force (Split-Path -Parent $saved) | Out-Null
                Copy-Item $i.Target $saved -Force
                $backedUp += [pscustomobject]@{ Saved = $saved; Target = $i.Target }
            }
        }
        foreach ($i in $installs) {
            $existed = Test-Path $i.Target
            if (-not $existed) { $created += $i.Target }
            New-Item -ItemType Directory -Force (Split-Path -Parent $i.Target) | Out-Null
            Copy-Item $i.Source $i.Target -Force
        }
    }
    catch {
        foreach ($b in $backedUp) {
            New-Item -ItemType Directory -Force (Split-Path -Parent $b.Target) | Out-Null
            Copy-Item $b.Saved $b.Target -Force
        }
        foreach ($t in $created) {
            if (Test-Path $t) { Remove-Item $t -Force }
        }
        Write-Host "Installation failed; previous files were restored. Backup: $backup" -ForegroundColor Red
        Read-Host 'Press Enter'
        exit 1
    }
    foreach ($m in $mods) {
        $legacyPdb = Join-Path $game "$m\addons\hl2vru.pdb"
        if ((Test-Path $legacyPdb) -and (Get-FileHash $legacyPdb).Hash -eq $legacyPdbHash) {
            Remove-Item $legacyPdb -Force
            Write-Host "removed $m\addons\hl2vru.pdb (known HL2VRU 0.0.9 symbols)"
        }
    }
    Write-Host 'HL2VRU add-on installed for HL2VR, Episode One and Episode Two.' -ForegroundColor Green
    Write-Host "Settings file: $settings"
    Write-Host "Previous-file backup: $backup"
}
Read-Host 'Press Enter to close'
