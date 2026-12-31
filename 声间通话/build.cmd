@echo off
setlocal
if not defined QT_MSVC_ROOT set "QT_MSVC_ROOT=D:\Qt\6.12.1\msvc2022_64"
if not exist "%QT_MSVC_ROOT%\bin\qmake.exe" (
    echo Set QT_MSVC_ROOT to your Qt 6 MSVC x64 kit directory.
    exit /b 1
)
pushd "%ProgramFiles(x86)%\Microsoft Visual Studio\Installer" || exit /b 1
for /f "tokens=*" %%V in ('vswhere.exe -latest -version "[17.0,18.0)" -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath') do set "VS_BUILD_ROOT=%%V"
popd
if not defined VS_BUILD_ROOT exit /b 1
set "CMAKE_BIN=%VS_BUILD_ROOT%\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0video-sdk.ps1" || exit /b 1
set "ShengjianFFmpeg=%~dp0video-sdk\ffmpeg-7.1.1-full_build-shared"
pushd "%~dp0..\pjproject-2.18" || exit /b 1
"%VS_BUILD_ROOT%\MSBuild\Current\Bin\amd64\MSBuild.exe" pjproject-vs14.sln /t:libpjproject /p:ShengjianVideoBuild=true /p:Configuration=Release-Dynamic /p:Platform=x64 /m:4 /nologo /nr:false /clp:ErrorsOnly || exit /b 1
popd
pushd "%~dp0" || exit /b 1
set "BUILD_DRIVER=OFF"
if /I "%~1"=="test" set "BUILD_DRIVER=ON"
"%CMAKE_BIN%" --fresh -S . -B out-vs -G "Visual Studio 17 2022" -A x64 "-DCMAKE_PREFIX_PATH=%QT_MSVC_ROOT%" -DPHONE_BUILD_TEST_DRIVER=%BUILD_DRIVER% || exit /b 1
"%CMAKE_BIN%" --build out-vs --config Release --parallel 4 || exit /b 1
popd

