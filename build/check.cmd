@echo off
setlocal
cd /d "%~dp0.."
if not defined VCToolsInstallDir (
    for /f "usebackq tokens=*" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "DIVA_SKIN_VS=%%V"
    if not defined DIVA_SKIN_VS exit /b 1
)
if defined DIVA_SKIN_VS call "%DIVA_SKIN_VS%\VC\Auxiliary\Build\vcvars64.bat"
if errorlevel 1 exit /b 1
if not exist build mkdir build
cl /nologo /W4 /WX /O2 /EHsc /MT /std:c++20 /Fo:build\check-setup.obj build\check-setup.cpp /link User32.lib /OUT:build\check-setup.exe || exit /b 1
build\check-setup.exe || exit /b 1
cl /nologo /EHsc /std:c++20 /Fo:build\check-cycle.obj build\check-cycle.cpp /link /OUT:build\check-cycle.exe || exit /b 1
build\check-cycle.exe
