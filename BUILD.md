# Kompajliranje

JUCE **9.0.7** nije u paketu; CMake ga sam preuzima pri prvom pokretanju (treba internet i Git).
Ako već imaš JUCE: `-DMFR_JUCE_DIR=/putanja/do/JUCE`.

## Bez instaliranja alata: GitHub Actions
Build se ne pokreće sam kada se kod promijeni, nego samo ručno:
1. Na GitHubu otvori **Actions** → **build** → **Run workflow** i izaberi platformu.
2. Sačekaj da se završi i otvori završeni build.
3. Sa dna stranice preuzmi `MFModularRack-Windows-x64` ili `MFModularRack-macOS-Universal`.

## Windows (Visual Studio 2022 sa "Desktop development with C++", CMake, Git)
Pokreni `scripts\build_windows.bat`, pa kopiraj `MF Modular Rack.vst3` u `C:\Program Files\Common Files\VST3`.
Za rad u Visual Studiju: `cmake -S . -B build -A x64` i otvori `build\MFModularRack.sln`.

## macOS 12+ (Xcode, CMake, Git)
Pokreni `scripts/build_mac.sh`; pravi Intel + Apple Silicon verziju i instalira VST3 i AU.
Za rad u Xcode-u: `cmake -S . -B build -G Xcode` i otvori `build/MFModularRack.xcodeproj`.
Ako macOS blokira preuzetu verziju: `xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/"MF Modular Rack.vst3"`.

## Linux
Paketi su navedeni u `.github/workflows/build.yml`; zatim `scripts/build_linux.sh`.

## Testovi
```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```
Samo DSP jezgro, bez JUCE: dodaj `-DMFR_BUILD_PLUGIN=OFF`.

## Promjena imena ili kapaciteta
Ime: `MFR_NAME` u `CMakeLists.txt`. Broj komada po tipu: `kInstances` u `Core/Params.h`.
