@echo off
REM Builds tools/verify/live_session_probe.cpp against the pinned 509b2feb build tree.
call "C:\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "C:\Users\mysti.LAPTOP.000\Desktop\Project Poko"
if not exist artifacts\live-509b2feb mkdir artifacts\live-509b2feb
cl /nologo /std:c++20 /EHsc /MDd /Od /Zi /W3 /D_ITERATOR_DEBUG_LEVEL=0 ^
  /I client\windows\net\control\include ^
  /I server\net\include ^
  /I server\host\include ^
  /I server\authority\include ^
  /I server\identity\include ^
  /I server\matchmaker\include ^
  /I engine\foundation\include ^
  tools\verify\live_session_probe.cpp ^
  build-verify-509b2feb\poko_client_control.lib ws2_32.lib ^
  /Fe:artifacts\live-509b2feb\live_session_probe.exe ^
  /Fo:artifacts\live-509b2feb\ > artifacts\live-509b2feb\build.log 2>&1
echo BUILD_EXIT=%ERRORLEVEL%
