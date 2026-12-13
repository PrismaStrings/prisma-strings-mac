@echo off
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
cd /d "%~dp0libs\NeuralAmpModelerCore"
if not exist build_tools mkdir build_tools
cl /nologo /c /O2 /EHsc /std:c++20 /W0 /DNOMINMAX Dependencies\AudioDSPTools\dsp\wav.cpp /Fobuild_tools\dspwav.obj || exit /b 1
cl /nologo /O2 /EHsc /std:c++20 /bigobj /W0 /DNOMINMAX /I. /IDependencies\eigen /IDependencies\nlohmann /IDependencies\AudioDSPTools\dsp tools\render.cpp NAM\*.cpp NAM\wavenet\*.cpp build_tools\dspwav.obj /Fobuild_tools\ /Febuild_tools\render.exe || exit /b 1
echo NAM TOOL OK
