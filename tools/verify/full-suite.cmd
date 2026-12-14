@echo off
REM Incremental full build + full CTest in a pinned verify tree, under vcvars64.
REM Usage: full-suite.cmd <build-dir> <log-file> [ctest-parallel]
call "C:\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "C:\Users\mysti.LAPTOP.000\Desktop\Project Poko"
set BUILD=%1
set LOG=%2
set PAR=%3
if "%PAR%"=="" set PAR=6
echo head_start= > %LOG%
git rev-parse HEAD >> %LOG%
echo start=%DATE% %TIME% >> %LOG%
git status --short -- server client engine studio mute tools/version CMakeLists.txt >> %LOG%
cmake --build %BUILD% --config Debug --parallel 6 >> %LOG% 2>&1
set BUILD_EXIT=%ERRORLEVEL%
echo BUILD_EXIT=%BUILD_EXIT% >> %LOG%
if not "%BUILD_EXIT%"=="0" goto done
ctest --test-dir %BUILD% -C Debug --output-on-failure -j %PAR% >> %LOG% 2>&1
echo CTEST_EXIT=%ERRORLEVEL% >> %LOG%
:done
echo head_end= >> %LOG%
git rev-parse HEAD >> %LOG%
echo end=%DATE% %TIME% >> %LOG%
echo FULL_SUITE_DONE >> %LOG%
