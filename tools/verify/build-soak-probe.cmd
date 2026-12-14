@echo off
REM Builds tools/verify/soak_probe.cpp against the pinned verification build tree.
call "C:\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "C:\Users\mysti.LAPTOP.000\Desktop\Project Poko"
if not exist artifacts\soak-0f34ae74 mkdir artifacts\soak-0f34ae74
cl /nologo /std:c++20 /EHsc /MDd /Od /Zi /W3 /D_ITERATOR_DEBUG_LEVEL=0 ^
  /I client\windows\net\control\include ^
  /I server\net\include ^
  /I server\host\include ^
  /I server\authority\include ^
  /I server\identity\include ^
  /I server\matchmaker\include ^
  /I engine\foundation\include ^
  tools\verify\soak_probe.cpp ^
  build-verify-509b2feb\poko_client_control.lib ws2_32.lib ^
  /Fe:artifacts\soak-0f34ae74\soak_probe.exe ^
  /Fo:artifacts\soak-0f34ae74\ > artifacts\soak-0f34ae74\build.log 2>&1
echo BUILD_EXIT=%ERRORLEVEL%
