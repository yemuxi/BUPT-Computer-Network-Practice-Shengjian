param([string]$QtKit = $env:QT_MSVC_ROOT)
$ErrorActionPreference = 'Stop'
if (-not $QtKit) { $QtKit = 'D:\Qt\6.12.1\msvc2022_64' }
$package = Join-Path $PSScriptRoot 'dist'
New-Item -ItemType Directory -Path $package -Force | Out-Null
$executable = Join-Path $package 'Shengjian.exe'
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'out-vs\Release\Shengjian.exe') -Destination $executable
foreach ($file in 'SDL2.dll','avcodec-61.dll','avutil-59.dll','avformat-61.dll','swresample-5.dll','swscale-8.dll') {
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot "out-vs\Release\$file") -Destination $package
}
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'video-sdk\SDL2-2.32.10\LICENSE.txt') -Destination (Join-Path $package 'SDL-LICENSE.txt')
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'video-sdk\ffmpeg-7.1.1-full_build-shared\LICENSE') -Destination (Join-Path $package 'FFmpeg-LICENSE.txt')
& (Join-Path $QtKit 'bin\windeployqt.exe') --release --no-translations --no-compiler-runtime --no-opengl-sw --no-system-d3d-compiler --no-system-dxc-compiler $executable
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
Set-Content -LiteralPath (Join-Path $package 'qt.conf') -Encoding ascii -Value @('[Paths]', 'Prefix=.', 'Plugins=.')
$qtDirectory = (Get-Item -LiteralPath $QtKit).Parent.Parent.FullName
$redistributable = Get-ChildItem -LiteralPath (Join-Path $qtDirectory 'vcredist') -Filter '*redist.x64.exe' | Sort-Object LastWriteTime -Descending | Select-Object -First 1
if (-not $redistributable) { throw 'Qt x64 Visual C++ Redistributable not found in vcredist.' }
Copy-Item -LiteralPath $redistributable.FullName -Destination (Join-Path $package 'VC_redist.x64.exe')
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'README.md') -Destination $package
Copy-Item -LiteralPath (Join-Path $PSScriptRoot '..\pjproject-2.18\COPYING') -Destination (Join-Path $package 'PJPROJECT-COPYING.txt')
Compress-Archive -Path (Join-Path $package '*') -DestinationPath (Join-Path $PSScriptRoot 'Shengjian-Windows-x64.zip') -Force

