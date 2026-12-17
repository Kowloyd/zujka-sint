# ZUJKA SINT - audit i promjene (faza 1-12)

## 1. Audit postojećeg projekta (prije izmjena)

| Oblast | Zatečeno stanje | Problem |
|---|---|---|
| Envelope | AR (attack/release) | Nema decay/sustain, nema prikaza. |
| MIDI IN | note, velocity, bend, sustain, aftertouch, CC learn | Nema izbora kanala. |
| MIDI OUT | ne postoji | Plugin nije prijavljivao MIDI izlaz. |
| Arpeđator | ne postoji | - |
| AUTOPILOT | nasumične note + šetanje diala | Nema stvarne self-oscilacije, nema kontrole intenziteta, miš i AUTOPILOT su se "otimali" za dial. |
| RANDOM | toggle, mijenja zvuk svaka 4 takta | Rezultat se ne može zadržati ni snimiti. |
| BPM polje | drag / točkić, dupli klik = 120 | Nema upisa broja. |
| Preseti | factory lista | Ponovni izbor istog preseta nije radio (ComboBox ne javlja isti item), nema korisničkih preseta. |
| **BUG (pre-existing)** | `noteOn` je postavljao `keyDown` i za generisane note | Note-off sekvencera/AUTOPILOT-a nikad nije stizao do sinta -> **LENGTH koraka nikad nije radio**, note su visile do sljedeće. Popravljeno: `keyDown` se postavlja samo za note sa klavijature. |

## 2. Arhitektura

```
MIDI IN --kanal filter--> handleMidi --+--> ARP (arpKeyOn/Off) --+
                                       |                         |
                                       +--> noteOn/noteOff <-----+-- genOn/genOff <-- STEP SEQ / AUTOPILOT events
                                                                 |
                                                                 +--> MIDI OUT (kanal, flush na bypass/stop/off)
Voices (4, ADSR) -> SCANNER (8 zvukova, crossfade) -> FILTER -> TRIP -> SELF-OSC (AUTOPILOT) -> LEVEL -> CRUSHER -> COLOUR -> OUT
```

- Kontrolni blokovi od 32 uzorka, dijele se na MIDI događajima; ARP koraci su sample-tačni unutar bloka.
- `genOn/genOff` vode evidenciju koje generisane note sviraju (sint + MIDI OUT) -> nema zaglavljenih nota pri
  promjeni kanala, gašenju MIDI OUT-a, bypass-u, zaustavljanju transporta ili gašenju ARP/SEQ.
- SELF-OSC: delay -> band-pass SVF -> soft clip -> AGC. AGC nikad ne spušta pojačanje petlje ispod 1 kad je
  FEEDBACK iznad praga, pa petlja zaista osciluje sama (bez ulaza); saturacija + AGC drže maksimum ispod 0 dBFS.
- AUTOPILOT pokreće dial: glatki nasumični ciljevi + brži sloj; pozicija = scan + offset. Prioritet:
  **miš > MIDI/automatizacija > AUTOPILOT** (dok se dial drži mišem offset pada na 0 za 60 ms; OFF gasi pokret
  za 30 ms i petlju za 15 ms).

## 3. Nove funkcije

| Faza | Funkcija |
|---|---|
| 2 | GUI 1900x700 (bazno), dial prečnika 310 px, imena zvukova u krugu (ime + lampica), MIDI LEARN dugme desno. |
| 3 | MIDI IN kanal (OMNI/1-16), MIDI OUT on/off + kanal, lampice aktivnosti IN/OUT. |
| 4 | ARP: ON, RATE (1/1-1/32 + T + D), OCTAVES 1-4, GATE, SWING, DIRECTION (UP, DOWN, UP/DOWN, RANDOM, AS PLAYED, ORDER), LENGTH 1-4 koraka, VELOCITY (0 = odsvirana), HOLD, SYNC. |
| 5 | AUTOPILOT: DEPTH, SPEED, FEEDBACK (self-oscilacija), EVENTS, lampica SELF-OSC. |
| 6 | RANDOM = jedan klik, jedna konfiguracija, ostaje dok se ponovo ne pritisne; SAVE snima kao korisnički preset. |
| 7 | BPM: dupli klik -> upis, ENTER potvrđuje, ESC otkazuje, 30-300, nevažeći unos = crveni okvir. |
| 8 | ADSR + grafički prikaz, u presetima i automatizaciji. |
| 9 | Preseti i modovi rade iz prvog klika; ponovni izbor istog preseta ga ponovo učitava ("ime *" kad je izmijenjen). |
| 10 | `tools/Validate.cpp` -> `docs/VALIDATION.md` (138 parametara + 51 funkcionalni test). |

## 4. Bugovi nađeni validacijom i popravljeni

1. Generisane note nisu gasile sint (vidi gore) - pre-existing.
2. ARP je brisao držane tipke u prvom bloku nakon uključivanja.
3. SELF-OSC AGC je "pumpao" i petlja je bila preslaba (FEEDBACK 0.8 = -44 dB) -> nova kriva pojačanja i minimalni AGC.
4. MIDI learn na MIDI IN kanal je filtrirao sopstvene CC poruke -> MIDI routing parametri se ne mogu learn-ovati.

## 5. Neriješeno / nije provjereno

Vidi kraj `docs/VALIDATION.md` (sekcija NOT VERIFIED).
