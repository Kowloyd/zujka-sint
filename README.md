# ZUJKA SINT

**fiftyONE³** — analogno obojen instrument šuma za VST3 i AU (Windows, macOS Apple Silicon/Intel, Linux).
Inspirisan mjernom laboratorijskom opremom i konceptom instrumenta Noises (AudioThing × Hainbach).
Svi zvukovi se **sintetizuju u realnom vremenu**, bez sampleova, pa je plugin mali i lagan za CPU i RAM.

![GUI](docs/gui.png)
![Sequencer](docs/gui_sequencer.png)

## Kako radi

| Sekcija | Šta radi |
|---|---|
| **AUTOPILOT** | Dugme lijevo ispod logoa (ON/OFF). Instrument svira sam, bez MIDI-ja: stalna podloga šuma + generisani događaji u tempu DAW-a (osmine; 100 BPM kad DAW ne svira), dial sam šeta kroz nemutirane zvukove, filter polako diše. Radi sa svim ostalim kontrolama i može se automatizovati/MIDI learn. |
| **RANDOM** | Dugme ispod AUTOPILOT-a (ON/OFF). Svaka 4 takta (u tempu DAW-a) nasumično učita drugi preset ili izmiješa podešavanja: banku, dial, mute, sekvencer, Trip, filter, Crusher, Clip, Warmth, Width. Level, Out Gain, AUTOPILOT i RANDOM ostaju netaknuti; TONE ostaje 0 (uvijek šum). Kombinuj sa AUTOPILOT-om za beskonačne teksture. |
| **SEQUENCER** | Dugme ispod RANDOM-a. Uključuje 16-step sekvencer i otvara njegov panel (X zatvara panel, sekvencer i dalje svira; EDIT ga ponovo otvara). Po koraku: STEP (gate), VOLUME (jačina), PITCH (±24 st), LENGTH (5–400 % koraka) – vrijednosti se crtaju mišem, dupli klik vraća korak na default. RATE 1/4–1/32 + triole, STEPS 1–16, SWING, RND, CLEAR. Sinhronizovan sa DAW-om; dok svira, AUTOPILOT ne pravi svoje note, a RANDOM mijenja i pattern. Pattern se ne briše promjenom preseta. |
| **SYNC / BPM** | Dugme SYNC ispod SEQUENCER-a. ON: SEQUENCER, AUTOPILOT, RANDOM i SCAN SEQ prate tempo i poziciju DAW-a (polje pokazuje DAW tempo). OFF: koristi se vlastiti tempo 30–300 BPM (prevlačenje gore/dolje ili točkić, dupli klik = 120). |
| **SCANNER** | Veliki dial pretapa (equal-power) 8 zvukova odabrane banke. Klik na ime = mute, Shift+klik = solo, Alt+klik = dial na taj zvuk. Bakarna tačka pokazuje stvarnu poziciju (sekvencer/fuzzy). |
| **BANKE** | LAB (white, pink, brown, blue, violet, velvet, digital, hum) · ETHER (shortwave, modem, wind, feedback, hetero, numbers, antenna, static) · MAGNET (mains, motor, coil, geiger, tape, relay, clip, rumble) · DUST (vinyl, clicks, hiss, fire, sparks, glitch, rain, surf) |
| **SCAN SEQ** | Pomjera dial kroz zvukove koji nisu mutirani: FWD/BACK/PING/RAND, Rate (Hz) ili sync na DAW (1/1 do 1/32, triole), Glide, Fuzzy (nervozno drhtanje diala), RND = nasumičan pattern. |
| **PERFORMANCE** | Level (prije efekata), Pitch ±24 st, Attack, Release, Out Gain (poslije efekata). TRIGGER: dron bez klavijature (FREE), ili HOST = svira dok DAW svira. |
| **VOICE** | MONO (legato + glide) / POLY do 4 glasa, Glide, Bend range, Velocity, Drift (analogno lutanje pitcha i filtera po glasu), M>PITCH (note mijenjaju pitch/brzinu izvora), M>CUT (key-tracking filtera). |
| **FILTER** | LP / HP / BP / NOTCH, nelinearni (topli) SVF, Cutoff, Resonance, Drive, **TONE** (rezonator naštiman na notu, pravi sviriv ton od šuma). |
| **TRIP** | Spora modulacija: PENDULUM ili RANDOM, Speed, Fuzzy, > Cutoff, > Reso (bipolarno). |
| **CRUSHER** | Bits, Downsample, Mix, Clip (tvrdo digitalno klipovanje). |
| **COLOUR** | Warmth (traka/transformator: head bump, asimetrična saturacija, mekši vrh), Width (mono-kompatibilno proširenje). |

**MIDI**: note, velocity, pitch bend, sustain pedala, aftertouch (> cutoff).
**MIDI learn**: desni klik na bilo koju kontrolu > *MIDI Learn*, pa pomjeri knob na kontroleru. Mapiranja se snimaju u projekat.
Podrazumijevano: CC1 (mod wheel) > Scan, CC74 > Cutoff, CC71 > Resonance.
**Veličina GUI-ja**: 50 / 75 / 100 / 125 / 150 / 200 % (meni SIZE) ili povlačenje donjeg desnog ugla. Proporcija je 19" rack 4U.

## Build

Potrebno: CMake ≥ 3.22, C++17 kompajler (Visual Studio 2022 / Xcode 15+ / GCC ili Clang). JUCE se automatski preuzima.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Rezultat: `build/ZujkaSint_artefacts/Release/` (VST3, AU na macOS-u, Standalone).
Na macOS-u build je automatski **Universal** (arm64 + x86_64), minimalno macOS 10.13.
GitHub Actions (`.github/workflows/build.yml`) gradi sve tri platforme na svaki push.

Instalacija: VST3 u `C:\Program Files\Common Files\VST3\` · `/Library/Audio/Plug-ins/VST3/` · `~/.vst3/`;
AU u `/Library/Audio/Plug-ins/Components/`.

### Logo
Logo (`Resources/logo.png`) i natpis fiftyONE³ (Syne font) su isti kao na pedali CHESTITKA!.

### Test alat
`-DZUJKA_BUILD_TOOLS=ON` gradi `ZujkaRender`: renderuje sve presete i svih 32 zvuka u WAV, provjerava NaN/klip,
mjeri CPU i snima GUI na 50 % i 100 %.

## Licence
- JUCE: AGPLv3 ili komercijalna JUCE licenca (za zatvoreni komercijalni plugin potrebna je JUCE licenca).
- VST3 SDK: MIT (od 3.8). VST je zaštićeni znak Steinberg Media Technologies GmbH.
- Montserrat font: SIL Open Font License 1.1 (`Resources/Fonts/OFL.txt`).
