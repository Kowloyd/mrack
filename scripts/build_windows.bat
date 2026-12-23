@echo off
rem Needs Visual Studio 2022 (Desktop development with C++), CMake and Git.
cd /d "%~dp0\.."
cmake -S . -B build -A x64 -DMFR_BUILD_TESTS=OFF || exit /b 1
cmake --build build --config Release --parallel || exit /b 1
echo.
echo VST3:       build\MFRack_artefacts\Release\VST3
echo Standalone: build\MFRack_artefacts\Release\Standalone
echo Copy the .vst3 folder to C:\Program Files\Common Files\VST3
