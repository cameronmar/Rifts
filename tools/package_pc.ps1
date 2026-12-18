# Packages the PC build into a folder and a zip that a friend can unzip and play.
# Usage (from the repo root):  powershell -ExecutionPolicy Bypass -File tools\package_pc.ps1
# Result: dist\Rifts_Playtest\ and dist\Rifts_Playtest_<date>.zip
# The game finds assets\ beside the exe (pc_main.cpp findAssets) and plays sound from res\raw\.
$ErrorActionPreference = "Stop"
$root  = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root "build-pc"
$dist  = Join-Path $root "dist"
$out   = Join-Path $dist "Rifts_Playtest"
$stamp = Get-Date -Format "yyyy-MM-dd"
$zip   = Join-Path $dist "Rifts_Playtest_$stamp.zip"

if (-not (Test-Path "$build\rifts_pc.exe")) { throw "Build the PC game first (build-pc\rifts_pc.exe is missing)." }
if (Test-Path $out) { Remove-Item $out -Recurse -Force }
New-Item -ItemType Directory -Force $out | Out-Null

# The game and the libraries beside it (SDL, and ANGLE for PCs without good OpenGL).
Copy-Item "$build\rifts_pc.exe" "$out\Rifts.exe"
foreach ($d in "SDL3.dll", "libEGL.dll", "libGLESv2.dll", "d3dcompiler_47.dll") { Copy-Item "$build\$d" $out }

# The Visual C++ runtime, app-local, so nobody has to install anything.
$crt = Get-ChildItem "C:\Program Files\Microsoft Visual Studio\2022\*\VC\Redist\MSVC\*\x64\Microsoft.VC143.CRT" -Directory |
       Sort-Object FullName -Descending | Select-Object -First 1
if (-not $crt) { throw "Visual C++ redistributable files not found." }
foreach ($d in "msvcp140.dll", "vcruntime140.dll", "vcruntime140_1.dll") { Copy-Item (Join-Path $crt.FullName $d) $out }

# Assets and sound.
robocopy "$root\app\src\main\assets" "$out\assets" /E /NFL /NDL /NJH /NJS /NP | Out-Null
New-Item -ItemType Directory -Force "$out\res" | Out-Null
robocopy "$root\app\src\main\res\raw" "$out\res\raw" /E /NFL /NDL /NJH /NJS /NP | Out-Null
if (-not (Test-Path "$out\assets\models")) { throw "Assets did not copy." }

@"
RIFTS - playtest build ($stamp)

How to play
1. Unzip this whole folder somewhere you can write to (Desktop or Documents, not Program Files).
2. Double-click Rifts.exe.
3. Windows may say "Windows protected your PC" because the game isn't signed.
   Click "More info", then "Run anyway". You only need to do this once.

Needs Windows 10 or 11 (64-bit). Any graphics card from the last few years should do.
Saves and settings are kept in %APPDATA%\Rifts. If the game has a problem, please send
rifts_log.txt from this folder along with what you were doing.

While you play, note anywhere you got stuck, lost or bored. That's the most useful thing you can tell us.
"@ | Set-Content "$out\READ ME FIRST.txt" -Encoding UTF8

# Zip it (tar's zip writer is much faster than Compress-Archive on large folders).
if (Test-Path $zip) { Remove-Item $zip -Force }
Push-Location $dist
tar.exe -a -c -f $zip "Rifts_Playtest"
Pop-Location
$mb = [math]::Round((Get-Item $zip).Length / 1MB)
"PACKAGED $zip ($mb MB)"
