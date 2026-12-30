# Sequenced Multi-FX 0.1.0

16-koračni sekvencirani multi-efekt: 16 DSP modula, 113 algoritama, VST3 / AU / Standalone.

Projekat ima dva sloja:

- **`core/`** je čist C++20, bez ijedne spoljne biblioteke. Sadrži sav DSP, sekvencer, rutiranje, modulaciju, randomizaciju, presete i zapis stanja. Može se ugraditi u bilo koji host, okvir ili uređaj.
- **`plugin/`** je tanak JUCE 8 omotač: audio ulazi i izlazi, automatizacija, MIDI, stanje DAW projekta i grafički interfejs.

## Kompajliranje

Potrebni su CMake 3.22+ i internet pri prvom pokretanju, jer CMake sam preuzima JUCE 8.0.15. Ako JUCE već imaš, dodaj `-DSMFX_JUCE_PATH=/putanja/do/JUCE`.

### macOS (Xcode 15+), Apple Silicon i Intel u jednom fajlu

```sh
cmake -S . -B build -G Xcode -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET=10.15
cmake --build build --config Release --parallel
```

### Windows 10/11 x64 (Visual Studio 2022, "Desktop development with C++")

```bat
cmake -S . -B build -A x64
cmake --build build --config Release --parallel
```

### Linux

```sh
sudo apt install build-essential cmake libasound2-dev libfreetype-dev libfontconfig1-dev libx11-dev libxext-dev libxrandr-dev libxinerama-dev libxcursor-dev
cmake -S . -B build && cmake --build build --parallel
```

Rezultat je u `build/plugin/SequencedMultiFX_artefacts/Release/`. Za Debug zamijeni `Release` sa `Debug`.

### Samo jezgro, bez JUCE-a i interneta

```sh
cmake -S . -B build -DSMFX_BUILD_PLUGIN=OFF
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

### Bez sopstvenog Mac-a ili Windows-a

Na GitHub-u otvori *Actions > build > Run workflow*. Build se pokreće samo ručno, nikad na push. `.github/workflows/build.yml` kompajlira i testira obje platforme, provjerava AU alatom `auval` i ostavlja gotove pakete pod *Actions > Artifacts*.

## Instalacija

| Format | macOS | Windows |
|---|---|---|
| VST3 | `~/Library/Audio/Plug-Ins/VST3` | `C:\Program Files\Common Files\VST3` |
| AU | `~/Library/Audio/Plug-Ins/Components` | nema |

U Logic Pro-u plugin je **MIDI-controlled Effect** (tip `aumf`), jer prima MIDI. Fajlovi nisu potpisani: za tuđe Mac računare potrebni su Apple Developer ID i notarizacija.

## Upotreba jezgra u svom kodu

```cpp
#include "smfx/Engine.h"
#include "smfx/Presets.h"

smfx::Project project;                                       // ~120 kB: globalno ili na heap
project.patterns[0] = smfx::factoryPatterns()[1].pattern;
smfx::assignEffect(project.patterns[0].steps[4], 0, smfx::Delay, 2); // korak 5, Tape Echo

smfx::Engine engine;                                         // na heap
engine.prepare(48000);                                       // alocira memoriju
engine.publish(project);                                     // bilo kada, sa jedne ne-audio niti

// audio nit: bez alokacije, bez zaključavanja
engine.process(inL, inR, nullptr, nullptr, outL, outR, n, globals, { true, playing, bpm, ppq }, nullptr, 0);
```

Alat `smfx_render` obrađuje WAV bez DAW-a:

```sh
smfx_render ulaz.wav izlaz.wav --pattern 1 --bpm 120
smfx_render ulaz.wav izlaz.wav --random 42
smfx_render --list
```

## Dokumentacija

- [Uputstvo za korišćenje](docs/UPUTSTVO.md)
- [Arhitektura i DSP](docs/ARHITEKTURA.md)
- [Status po zahtjevima](docs/STATUS.md)

## Licence

JUCE je pod dvostrukom licencom: AGPLv3 ili komercijalna JUCE licenca. Zatvoren ili komercijalan plugin traži da ispuniš uslove JUCE licence. `core/` ne zavisi od JUCE-a. Prije objavljivanja zamijeni `COMPANY_NAME`, `BUNDLE_ID` i `PLUGIN_MANUFACTURER_CODE` u `plugin/CMakeLists.txt` svojim podacima.
