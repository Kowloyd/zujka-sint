# ZUJKA SINT

**fiftyONE³** — analogno obojen instrument šuma za VST3 i AU (Windows, macOS Apple Silicon/Intel, Linux).
Inspirisan mjernom laboratorijskom opremom i konceptom instrumenta Noises (AudioThing × Hainbach).
Svi zvukovi se **sintetizuju u realnom vremenu**, bez sampleova, pa je plugin mali i lagan za CPU i RAM.

![GUI](docs/gui.png)
![Sequencer](docs/gui_sequencer.png)

**Audio demo:** [docs/audio/ZujkaSint_demo.mp3](docs/audio/ZujkaSint_demo.mp3) (98 s: SCANNER · preseti · ARP · 16-step SEQUENCER · AUTOPILOT self-oscilacija · RANDOM). Renderovano kroz pravi kod plugina alatom `ZujkaDemo`.

## Kako radi

| Sekcija | Šta radi |
|---|---|
| **AUTOPILOT** | ON/OFF dugme lijevo + sekcija ispod diala: **DEPTH** (koliko dial šeta), **SPEED** (0.01-2 Hz), **FEEDBACK** (stvarna self-oscilacija: delay + band-pass + saturacija + AGC; iznad praga petlja zvuči sama, zaštićena od prebacivanja), **EVENTS** (generisane note). Lampica SELF-OSC svijetli kad petlja osciluje. Miš na dialu uvijek ima prednost; OFF gasi sve odmah (15-30 ms). |
| **RANDOM** | Jedan klik = jedna nova konfiguracija (ili slučajni factory preset) koja **ostaje** dok ponovo ne klikneš. Preset polje pokazuje `RANDOM *`; **SAVE** je snima kao korisnički preset. |
| **SEQUENCER** | 16-step sekvencer: STEP, VOLUME, PITCH (±24 st), LENGTH (5-400 %), RATE, STEPS, SWING, RND, CLEAR. Note idu i na MIDI OUT. |
| **SYNC / BPM** | SYNC ON prati tempo i poziciju DAW-a bez drifta. OFF: vlastiti tempo 30-300 BPM - prevlačenje/točkić, ili **dupli klik i upis broja** (ENTER potvrđuje, ESC otkazuje). |
| **SCANNER** | Veliki dial pretapa (equal-power) 8 zvukova banke. Imena u krugu sa lampicom: klik = mute, Shift+klik = solo, Alt+klik = dial na taj zvuk. |
| **BANKE** | LAB · ETHER · MAGNET · DUST (po 8 sintetizovanih šumova) |
| **SCAN SEQ** | Pomjera dial kroz nemutirane zvukove: FWD/BACK/PING/RAND, Rate ili sync, Glide, Fuzzy. |
| **PERFORMANCE** | Level, Pitch, Out Gain, TRIGGER (FREE / HOST). |
| **ENVELOPE** | **ADSR** (Attack, Decay, Sustain, Release) sa grafičkim prikazom. |
| **VOICE** | MONO/POLY (4 glasa), Glide, Bend, Velocity, Drift, M>PITCH, M>CUT. |
| **FILTER / TRIP / CRUSHER / COLOUR** | SVF LP/HP/BP/NOTCH + TONE, spora modulacija, bits/downsample/clip, warmth/width. |
| **ARPEGGIATOR** | ARP, RATE (1/1-1/32, triole, tačkaste), DIRECTION (UP, DOWN, UP/DOWN, RANDOM, AS PLAYED, ORDER), OCTAVES 1-4, LENGTH, GATE, SWING, VELOCITY (0 = odsvirana), HOLD, SYNC (DAW grid). Bez zaglavljenih nota. |

**MIDI IN**: note, velocity, pitch bend, sustain, aftertouch, CC; kanal OMNI ili 1-16.
**MIDI OUT**: note ARP-a, sekvencera i AUTOPILOT-a, izabrani kanal (u Logic-u AU instrumenti obično ne šalju MIDI - vidi NOT VERIFIED).
**MIDI LEARN**: dugme desno - uključi, klikni kontrolu (ili dial), pomjeri knob na kontroleru. Ili desni klik na kontrolu > *MIDI Learn*. Mapiranja se snimaju u projekat.
**Preseti**: factory + korisnički (SAVE), u `<AppData>/fiftyONE3/ZUJKA SINT/Presets/*.zujka`.
**Veličina GUI-ja**: 50-200 % (SIZE) ili povlačenje ugla; prvo otvaranje se prilagođava ekranu.

## Build

Potrebno: CMake ≥ 3.22, C++17 kompajler. JUCE 8 se automatski preuzima.

**Windows** (Visual Studio 2022):
```bash
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
```

**macOS** (Xcode 15+, Universal arm64 + x86_64, VST3 + AU + Standalone):
```bash
cmake -S . -B build -G Xcode
cmake --build build --config Release
```

**Linux** (Ubuntu 22.04+):
```bash
sudo apt install build-essential cmake ninja-build libasound2-dev libjack-jackd2-dev libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxext-dev libfreetype-dev libfontconfig1-dev libgl1-mesa-dev
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Rezultat: `build/ZujkaSint_artefacts/Release/`. Instalacija: VST3 u `C:\Program Files\Common Files\VST3\` · `/Library/Audio/Plug-ins/VST3/` · `~/.vst3/`; AU u `/Library/Audio/Plug-ins/Components/`.
GitHub Actions gradi sve tri platforme, pokreće validator i (Linux/Windows) pluginval na svaki push.

### Testovi
`-DZUJKA_BUILD_TOOLS=ON` gradi:
- `ZujkaRender <dir>` - renderuje presete i zvukove u WAV, provjerava NaN/klip, CPU, snima GUI.
- `ZujkaDemo <out.wav>` - renderuje audio demo (98 s) kroz pravi kod plugina.
- `ZujkaValidate <dir>` - testira svaki parametar (GUI, DSP, automatizacija, MIDI learn, state) + 51 funkcionalni test i piše `VALIDATION.md`. Na Linuxu: `xvfb-run -a build/ZujkaValidate_artefacts/Release/ZujkaValidate out`.

Izvještaji: [docs/VALIDATION.md](docs/VALIDATION.md) · [docs/AUDIT.md](docs/AUDIT.md)

### Logo
Logo (`Resources/logo.png`) i natpis fiftyONE³ su isti kao na pedali CHESTITKA!.

## Licence
- JUCE: AGPLv3 ili komercijalna JUCE licenca (za zatvoreni komercijalni plugin potrebna je JUCE licenca).
- VST3 SDK: MIT (od 3.8). VST je zaštićeni znak Steinberg Media Technologies GmbH.
- Montserrat font: SIL Open Font License 1.1 (`Resources/Fonts/OFL.txt`).
