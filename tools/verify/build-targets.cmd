@echo off
REM Incremental rebuild of named targets in the pinned verify tree, under vcvars64.
REM Usage: build-targets.cmd <build-dir> <log-file> <target> [target...]
call "C:\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "C:\Users\mysti.LAPTOP.000\Desktop\Project Poko"
set BUILD=%1
set LOG=%2
shift
shift
set TARGETS=
:loop
if "%1"=="" goto run
set TARGETS=%TARGETS% %1
shift
goto loop
:run
cmake --build %BUILD% --config Debug --parallel 6 --target %TARGETS% > %LOG% 2>&1
echo BUILD_EXIT=%ERRORLEVEL%
