@echo off
rem Build StudentGrades.exe and tests.exe from the command line (Visual Studio 2022/2026, MSVC)
setlocal
set VSWHERE="%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq tokens=*" %%i in (`%VSWHERE% -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set VSDIR=%%i
if not defined VSDIR (
  echo Visual Studio with C++ workload was not found.
  exit /b 1
)
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0"
if not exist bin mkdir bin
if not exist obj\app mkdir obj\app
if not exist obj\tests mkdir obj\tests
cl /nologo /std:c++17 /utf-8 /O2 /EHsc /W3 /DUNICODE /D_UNICODE /Foobj\app\ src\main.cpp src\model.cpp src\ui.cpp src\views.cpp src\print.cpp /Fe:bin\StudentGrades.exe /link /SUBSYSTEM:WINDOWS /MANIFEST:EMBED user32.lib gdi32.lib
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /utf-8 /O2 /EHsc /W3 /DUNICODE /D_UNICODE /Foobj\tests\ tests\tests.cpp src\model.cpp src\print.cpp /Fe:bin\tests.exe /link /SUBSYSTEM:CONSOLE user32.lib gdi32.lib comdlg32.lib
if errorlevel 1 exit /b 1
echo.
echo Done: bin\StudentGrades.exe, bin\tests.exe