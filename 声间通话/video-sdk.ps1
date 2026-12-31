$ErrorActionPreference = 'Stop'
$root = Join-Path $PSScriptRoot 'video-sdk'
$cache = Join-Path ([IO.Path]::GetTempPath()) 'shengjian-video-sdk'
New-Item -ItemType Directory -Force -Path $root,$cache | Out-Null
function Install-Sdk($name, $url, $hash, $marker, $members) {
    if (Test-Path -LiteralPath (Join-Path $root $marker)) { return }
    $archive = Join-Path $cache $name
    if (!(Test-Path -LiteralPath $archive) -or (Get-FileHash $archive).Hash -ne $hash) {
        & curl.exe --fail --location --retry 2 --silent --show-error $url -o $archive
        if ($LASTEXITCODE) { throw "Download failed: $name" }
    }
    if ((Get-FileHash $archive).Hash -ne $hash) { throw "Checksum mismatch: $name" }
    & tar.exe -xf $archive -C $root @members
    if ($LASTEXITCODE) { throw "Extraction failed: $name" }
    New-Item -ItemType File -Force -Path (Join-Path $root $marker) | Out-Null
}
$ff = 'ffmpeg-7.1.1-full_build-shared'
Install-Sdk 'ffmpeg.7z' "https://github.com/GyanD/codexffmpeg/releases/download/7.1.1/$ff.7z" 'B73E7ED754D7AAE42783BB3D768C33F0C8DBE53ED9859B7CF910A23D442780B3' "$ff/.complete" @("$ff/include","$ff/lib","$ff/LICENSE","$ff/bin/avcodec-61.dll","$ff/bin/avutil-59.dll","$ff/bin/swscale-8.dll","$ff/bin/swresample-5.dll","$ff/bin/avformat-61.dll")
$sdl = 'SDL2-2.32.10'
Install-Sdk 'sdl.zip' 'https://www.libsdl.org/release/SDL2-devel-2.32.10-VC.zip' 'AF347939395A58B365846AAEA27391E69F9EC9D4DD650D6AC40802159B418A6E' "$sdl/.complete" @("$sdl/include","$sdl/lib/x64","$sdl/LICENSE.txt")
