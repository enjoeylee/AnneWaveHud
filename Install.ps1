[CmdletBinding()]
param(
    [ValidateSet('Install', 'Uninstall')]
    [string]$Action = 'Install',
    [string]$GameRoot = ''
)

$ErrorActionPreference = 'Stop'

function Find-L4D2Roots {
    $found = New-Object System.Collections.Generic.List[string]
    $candidates = @(
        'C:\Program Files (x86)\Steam\steamapps\common\Left 4 Dead 2',
        'D:\Steam\steamapps\common\Left 4 Dead 2',
        'D:\SteamLibrary\steamapps\common\Left 4 Dead 2',
        'E:\SteamLibrary\steamapps\common\Left 4 Dead 2',
        'F:\SteamLibrary\steamapps\common\Left 4 Dead 2'
    )

    try {
        $regSteam = (Get-ItemProperty -Path 'HKCU:\Software\Valve\Steam' -Name SteamPath -ErrorAction SilentlyContinue).SteamPath
        if ($regSteam) {
            $steamDir = $regSteam -replace '/', '\'
            $candidates = @((Join-Path $steamDir 'steamapps\common\Left 4 Dead 2')) + $candidates
            $vdf = Join-Path $steamDir 'steamapps\libraryfolders.vdf'
            if (Test-Path $vdf) {
                $text = Get-Content -Raw -Path $vdf -ErrorAction SilentlyContinue
                foreach ($m in [regex]::Matches($text, '"path"\s+"([^"]+)"')) {
                    $lib = $m.Groups[1].Value -replace '\\\\', '\'
                    $candidates += (Join-Path $lib 'steamapps\common\Left 4 Dead 2')
                }
            }
        }
    } catch {}

    $seen = @{}
    foreach ($c in $candidates) {
        if (-not $c) { continue }
        $norm = $c.TrimEnd('\')
        $key = $norm.ToLowerInvariant()
        if ($seen.ContainsKey($key)) { continue }
        $seen[$key] = $true
        if ((Test-Path (Join-Path $norm 'left4dead2.exe')) -and (Test-Path (Join-Path $norm 'left4dead2'))) {
            $found.Add($norm)
        }
    }
    return $found
}

if (-not $GameRoot) {
    $roots = Find-L4D2Roots
    if ($roots.Count -eq 1) {
        $GameRoot = $roots[0]
        Write-Host "Auto-detected Left 4 Dead 2: $GameRoot"
    } elseif ($roots.Count -gt 1) {
        Write-Host "Multiple Left 4 Dead 2 directories found:"
        for ($i = 0; $i -lt $roots.Count; $i++) {
            Write-Host "  [$($i+1)] $($roots[$i])"
        }
        $pick = Read-Host "Enter number or full game root path"
        if ($pick -match '^\d+$' -and [int]$pick -ge 1 -and [int]$pick -le $roots.Count) {
            $GameRoot = $roots[[int]$pick - 1]
        } else {
            $GameRoot = $pick.Trim('"')
        }
    } else {
        $GameRoot = (Read-Host "Enter Left 4 Dead 2 root directory (containing left4dead2.exe)").Trim('"')
    }
}

$GameRoot = $GameRoot.TrimEnd('\')
if (-not (Test-Path (Join-Path $GameRoot 'left4dead2.exe'))) {
    throw "left4dead2.exe not found in: $GameRoot"
}

$pluginsDir = Join-Path $GameRoot 'bin\neko\plugins'
$targetDll  = Join-Path $pluginsDir 'AnneWaveHud.dll'
$l4nDll     = Join-Path $GameRoot 'bin\left4neko.dll'

if ($Action -eq 'Install') {
    $srcDll = Join-Path $PSScriptRoot 'bin\neko\plugins\AnneWaveHud.dll'
    if (-not (Test-Path $srcDll)) {
        $srcDll = Join-Path $PSScriptRoot 'build\bin\neko\plugins\AnneWaveHud.dll'
    }
    if (-not (Test-Path $srcDll)) {
        throw "AnneWaveHud.dll not found next to Install.ps1"
    }

    if (-not (Test-Path $l4nDll)) {
        Write-Warning "bin\left4neko.dll not found under $GameRoot. Make sure l4n 2.50.0 is installed there."
    }

    if (-not (Test-Path $pluginsDir)) {
        New-Item -ItemType Directory -Force -Path $pluginsDir | Out-Null
    }

    if (Test-Path $targetDll) {
        $stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
        $bakDir = Join-Path $GameRoot '.l4n-annewave-backups'
        New-Item -ItemType Directory -Force -Path $bakDir | Out-Null
        Copy-Item -Force $targetDll (Join-Path $bakDir "AnneWaveHud.$stamp.dll")
        Write-Host "Backed up previous AnneWaveHud.dll to $bakDir"
    }

    Copy-Item -Force $srcDll $targetDll
    $hash = (Get-FileHash -Algorithm SHA256 $targetDll).Hash
    Write-Host "Installed: $targetDll"
    Write-Host "SHA-256:   $hash"
    Write-Host "Done. Launch L4D2 via l4n 2.50.0 and configure under l4n menu -> Plugins -> Anne下一波特感HUD."
} else {
    if (Test-Path $targetDll) {
        Remove-Item -Force $targetDll
        Write-Host "Removed: $targetDll (personal AnneWaveHud.ini preserved)."
    } else {
        Write-Host "AnneWaveHud.dll is not installed at $targetDll."
    }
}
