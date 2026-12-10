@echo off
rem ==========================================================================
rem  build.bat - builds Ember Studio (bin\EmberStudio.exe, the app) and the
rem  command-line Ember compiler (bin\emberc.exe) on Windows.
rem
rem    build.bat             build both and run a quick self-test
rem    build.bat examples    ...then compile every example to examples\*.exe
rem    build.bat test        ...then run the full test suite (needs Python 3)
rem    build.bat shortcut    ...then put an Ember Studio shortcut on the desktop
rem    build.bat clean       delete everything the build produced
rem
rem  Requirements: MinGW-w64 GCC 10 or newer on PATH (g++ and gcc), e.g.
rem    * WinLibs:  https://winlibs.com  (unzip, add its mingw64\bin to PATH), or
rem    * MSYS2:    pacman -S mingw-w64-ucrt-x86_64-gcc  (add ucrt64\bin to PATH)
rem  emberc.exe uses the same gcc later to turn Ember programs into .exe files.
rem
rem  Set CXX / CC to use a specific compiler, e.g.  set CXX=C:\mingw64\bin\g++.exe
rem ==========================================================================
setlocal EnableExtensions
cd /d "%~dp0"

rem Keep the window open at the end when started by double-clicking.
set "SELF=%~f0"
call :detect_double_click

set "MODE=%~1"
if "%MODE%"=="" goto :build
if /i "%MODE%"=="test" goto :build
if /i "%MODE%"=="examples" goto :build
if /i "%MODE%"=="shortcut" goto :build
if /i "%MODE%"=="clean" goto :clean
if /i "%MODE%"=="help" goto :usage
if /i "%MODE%"=="-h" goto :usage
if "%MODE%"=="/?" goto :usage
echo error: unknown command "%MODE%"
goto :usage_fail

:build

if not defined CXX set "CXX=g++"
rem emberc.exe finds its assembler/linker through CC (default: gcc).
if not defined CC set "CC=%CXX:g++=gcc%"
if not defined WINDRES set "WINDRES=%CXX:g++=windres%"

"%CXX%" --version >nul 2>nul
if errorlevel 1 (
    echo error: cannot run the C++ compiler "%CXX%".
    echo.
    echo Ember needs MinGW-w64 GCC 10 or newer. Install it, for example from
    echo   https://winlibs.com            ^(unzip, then add mingw64\bin to PATH^)
    echo   https://www.msys2.org          ^(pacman -S mingw-w64-ucrt-x86_64-gcc^)
    echo then open a new command prompt and run build.bat again.
    goto :fail
)

for /f "delims=" %%V in ('"%CXX%" -dumpversion') do set "GCC_VERSION=%%V"
echo Using %CXX% (GCC %GCC_VERSION%)

if not exist bin mkdir bin
echo Building bin\emberc.exe ...
"%CXX%" -std=c++20 -O2 -Wall -Wextra -static -s -o bin/emberc.exe ^
    src/main.cpp src/source.cpp src/lexer.cpp src/ast.cpp src/parser.cpp ^
    src/sema.cpp src/optimize.cpp src/codegen.cpp src/runtime.cpp src/platform.cpp
if errorlevel 1 (
    echo.
    echo error: building emberc.exe failed. Ember needs GCC 10 or newer with C++20 support.
    goto :fail
)
if not exist bin\emberc.exe (
    echo error: the compiler did not produce bin\emberc.exe
    goto :fail
)

echo Building bin\EmberStudio.exe ...
"%WINDRES%" -I studio studio/resources.rc -O coff -o bin/EmberStudio-res.o
if errorlevel 1 (
    echo error: compiling the app's resources with "%WINDRES%" failed.
    goto :fail
)
"%CXX%" -std=c++20 -O2 -Wall -Wextra -municode -mwindows -static -s -DEMBER_EMBEDDED -o bin/EmberStudio.exe ^
    studio/main.cpp studio/editor.cpp studio/profiles.cpp studio/runner.cpp studio/theme.cpp ^
    src/main.cpp src/source.cpp src/lexer.cpp src/ast.cpp src/parser.cpp ^
    src/sema.cpp src/optimize.cpp src/codegen.cpp src/runtime.cpp src/platform.cpp ^
    bin/EmberStudio-res.o -lcomctl32 -lcomdlg32 -lshell32 -lole32 -luuid -lgdi32 -lgdiplus -ldwmapi -luxtheme
if errorlevel 1 (
    echo.
    echo error: building EmberStudio.exe failed.
    goto :fail
)
del /q bin\EmberStudio-res.o 2>nul

echo Self-test: compiling and running examples\hello.em ...
bin\emberc.exe --run examples\hello.em
if errorlevel 1 (
    echo.
    echo error: emberc.exe was built, but could not compile a program with "%CC%".
    echo Make sure MinGW-w64 gcc is on PATH, or set CC to its full path.
    goto :fail
)

if /i not "%MODE%"=="examples" goto :after_examples
call :examples
if errorlevel 1 goto :fail
:after_examples
if /i not "%MODE%"=="test" goto :after_tests
call :test
if errorlevel 1 goto :fail
:after_tests
if /i not "%MODE%"=="shortcut" goto :after_shortcut
call :shortcut
if errorlevel 1 goto :fail
:after_shortcut

echo.
echo Build succeeded:
echo   %CD%\bin\EmberStudio.exe   the app: edit, compile and run code in any language
echo   %CD%\bin\emberc.exe        the Ember compiler for the command line
echo.
echo Start Ember Studio by double-clicking bin\EmberStudio.exe.
echo Run "build.bat shortcut" to put a shortcut to it on your desktop.
goto :done

:shortcut
echo.
echo Creating a desktop shortcut ...
powershell -NoProfile -ExecutionPolicy Bypass -Command ^
  "$d=[Environment]::GetFolderPath('Desktop'); $s=(New-Object -ComObject WScript.Shell).CreateShortcut((Join-Path $d 'Ember Studio.lnk')); $s.TargetPath=(Resolve-Path 'bin\EmberStudio.exe').Path; $s.WorkingDirectory=(Get-Location).Path; $s.Description='Ember Studio'; $s.Save(); Write-Host ('  ' + (Join-Path $d 'Ember Studio.lnk'))"
if errorlevel 1 (
    echo error: could not create the shortcut.
    exit /b 1
)
exit /b 0

:examples
echo.
echo Compiling examples ...
set "EX_FAILED="
for %%F in (examples\*.em) do (
    bin\emberc.exe "%%F" -o "examples\%%~nF.exe"
    if errorlevel 1 (
        echo   FAILED  %%F
        set "EX_FAILED=1"
    ) else (
        echo   ok      examples\%%~nF.exe
    )
)
if defined EX_FAILED exit /b 1
exit /b 0

:test
set "PYTHON="
where py >nul 2>nul && set "PYTHON=py -3"
if not defined PYTHON where python >nul 2>nul && set "PYTHON=python"
if not defined PYTHON (
    echo error: the test suite needs Python 3 ^(https://www.python.org^)
    exit /b 1
)
echo.
echo Running the test suite ...
%PYTHON% tests\run_tests.py bin\emberc.exe
exit /b %ERRORLEVEL%

:detect_double_click
rem Explorer runs a double-clicked script as  cmd.exe /c ""C:\path\build.bat" "  so
rem the full path of this script appears in CMDCMDLINE; from a prompt it does not.
rem Never pause in CI, where nobody could press a key.
set "PAUSE_AT_END="
if defined CI exit /b 0
set "CL=%CMDCMDLINE%"
if not defined CL exit /b 0
setlocal EnableDelayedExpansion
set "RESULT="
if /i not "!CL:%SELF%=!"=="!CL!" set "RESULT=1"
endlocal & set "PAUSE_AT_END=%RESULT%"
exit /b 0

:clean
if exist bin rmdir /s /q bin
del /q examples\*.exe 2>nul
del /q *.s 2>nul
echo Cleaned.
goto :done

:usage
echo Usage: build.bat [examples ^| test ^| shortcut ^| clean]
echo.
echo   build.bat             build bin\EmberStudio.exe and bin\emberc.exe
echo   build.bat examples    also compile every example to examples\*.exe
echo   build.bat test        also run the full test suite ^(needs Python 3^)
echo   build.bat shortcut    also put an Ember Studio shortcut on the desktop
echo   build.bat clean       delete build outputs
goto :done

:usage_fail
echo Usage: build.bat [examples ^| test ^| shortcut ^| clean]
goto :fail

:fail
if defined PAUSE_AT_END pause
endlocal
exit /b 1

:done
if defined PAUSE_AT_END pause
endlocal
exit /b 0
