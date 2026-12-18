@echo off
setlocal
cd /d "%~dp0"
for /f "usebackq delims=" %%V in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSROOT=%%V"
call "%VSROOT%\VC\Auxiliary\Build\vcvars32.bat" || exit /b 1

cl /nologo /utf-8 /W4 /O1 /GS- /GR- /DUNICODE /D_UNICODE main.cpp user32.lib kernel32.lib gdi32.lib /link /nodefaultlib /entry:start /subsystem:windows /opt:ref,icf /out:converter.exe
