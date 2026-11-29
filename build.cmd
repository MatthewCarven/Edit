@echo off
rem Build Edit with MSVC.
rem   build.cmd          release build of edit.exe
rem   build.cmd debug    debug build (no optimisation, PDBs)
rem   build.cmd test     build and run the unit tests
rem   build.cmd pty      build and run the pseudo-console end-to-end tests
rem   build.cmd all      edit.exe, unit tests and pty tests
rem Set EDIT_OUT=build\other.exe to build (and pty-test) another exe, e.g.
rem while build\edit.exe is running and can't be replaced.
setlocal enableextensions

rem Work from the project folder with relative paths: the folder name has a space.
pushd "%~dp0"
set "MODE=%~1"
if "%MODE%"=="" set "MODE=release"
if not defined EDIT_OUT set "EDIT_OUT=build\edit.exe"

where cl >nul 2>nul && goto :have_cl
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist "%VSWHERE%" goto :no_vs
for /f "usebackq tokens=*" %%i in (`"%VSWHERE%" -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR goto :no_vs
call "%VSDIR%\VC\Auxiliary\Build\vcvars64.bat" >nul 2>&1
where cl >nul 2>nul || goto :no_vs
:have_cl

if not exist build mkdir build

set "COMMON=/nologo /std:c++20 /utf-8 /EHsc /W4 /permissive- /DUNICODE /D_UNICODE /DNOMINMAX /DWIN32_LEAN_AND_MEAN /Isrc"
if /i "%MODE%"=="debug" (
  set "OPT=/Od /Zi /MTd /D_DEBUG"
) else (
  set "OPT=/O2 /MT /DNDEBUG"
)

set "CORE=src\util\utf.cpp src\util\wildcard.cpp src\editor\text_buffer.cpp src\editor\document.cpp src\editor\columns.cpp src\editor\search.cpp src\editor\syntax.cpp src\tv\layout.cpp src\tv\screen.cpp src\app\keymap.cpp src\util\ini.cpp src\app\config.cpp"
set "UI=src\tv\theme.cpp src\tv\dialogs.cpp src\tv\dialog.cpp src\tv\menu.cpp src\tv\file_dialog.cpp src\platform\console_win32.cpp src\editor\editor_view.cpp src\app\desktop.cpp src\app\edit_app.cpp src\app\search_cmds.cpp src\main.cpp"
set "LIBS=user32.lib"

if /i "%MODE%"=="test" goto :tests
if /i "%MODE%"=="pty" goto :pty

call :compile edit "%CORE% %UI%" %EDIT_OUT% || goto :fail
echo Built %EDIT_OUT%
if /i not "%MODE%"=="all" goto :done

:tests
call :compile tests "%CORE% tests\tests.cpp" build\edit_tests.exe || goto :fail
build\edit_tests.exe || goto :fail
if /i not "%MODE%"=="all" goto :done

:pty
if not exist %EDIT_OUT% call :compile edit "%CORE% %UI%" %EDIT_OUT% || goto :fail
call :compile ptydrive "src\util\utf.cpp tests\ptydrive.cpp" build\ptydrive.exe || goto :fail
build\ptydrive.exe %EDIT_OUT% build\pty || goto :fail

:done
popd
exit /b 0

:fail
popd
exit /b 1

rem :compile <name> "<sources>" <exe>
:compile
set "OBJ=build\obj\%~1"
if not exist "%OBJ%" mkdir "%OBJ%"
cl %COMMON% %OPT% /Fo%OBJ%\ /Fd%OBJ%\ %~2 /Fe%~3 /link %LIBS% >%OBJ%\build.log 2>&1
if errorlevel 1 (
  type %OBJ%\build.log
  echo BUILD FAILED: %~1
  exit /b 1
)
findstr /c:"warning" %OBJ%\build.log
exit /b 0

:no_vs
echo Couldn't find the Visual Studio C++ tools (cl.exe). Install "Desktop development with C++".
popd
exit /b 1
