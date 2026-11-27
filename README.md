# SID chip tester

Goal: figure out which of ~a dozen SID chips are actually bad. The filters seem
off on all of them, which may or may not be a fault.

## Before blaming the chips

- **6581 filters vary a lot from chip to chip.** The cutoff curve differs between
  individual chips and batches: some are dark, some barely close, some only work in
  a narrow part of the range. This is normal. 8580s are much more consistent.
- **Filter caps must match the chip type.** 6581 = 2× 470pF, 8580 = 2× 22nF. The
  wrong caps shift the whole cutoff range, so a filter can seem broken when it
  isn't. If chips have been swapped in one host without changing caps, this alone
  can explain it.
- **Supply voltage.** 6581 = 12V VDD, 8580/6582 = 9V. An 8580 that spent time at
  12V may be damaged. A 6581 at 9V sounds weak and distorted.
- **Fakes and remarks are common**, especially 8580s relabeled as 6581s and dead
  pulls.

What an actually dead chip tends to look like:

- One voice silent, or one waveform missing on one voice
- Filter fully bypassed, or stuck so cutoff changes do nothing
- Resonance does nothing
- Constant hum or buzz, or a large drifting DC offset
- Current draw well off from other chips of the same type

## Hardware

Breadboard, driven by an Arduino Uno.

### Power

- **Uno**: powered over USB from the computer. Its 5V pin feeds the SID's VCC
  (pin 25).
- **Bench supply**: VDD only (pin 28). 12V for 6581, 9V for 8580. Current limit
  ~100mA.
- **Grounds tied together**: bench supply (−), Uno GND, SID pin 14.

Rules:

1. **Set the voltage before inserting a chip.** Leaving it at 12V and inserting an
   8580 is how 8580s die. Keep a sticky note on the supply: "6581 = 12 / 8580 = 9".
2. **Power order**: USB first, then the bench supply. To swap chips, turn the bench
   supply off, then unplug USB.
3. **Log each chip's current draw.** Healthy chips of the same type draw about the
   same; an outlier usually means internal damage even if it still makes sound.

If there's hum: the Uno and audio interface share the computer's ground. Most bench
supplies float, so it's usually fine. A laptop on battery or a USB isolator fixes
it. It's the same for every chip, so it doesn't affect comparisons.

### Wiring

The SID is a **0.6" wide DIP**, so on a breadboard its pins go in **columns d and
h**, not e/f like an op-amp. Use a turned-pin socket, not a ZIF (ZIF pins are too
short for a breadboard and the lever covers nearby holes).

| SID pin | Function | Connects to |
|---|---|---|
| 1–2 | CAP1A/B | One filter cap across them: 470pF (6581) / 22nF (8580), film or C0G |
| 3–4 | CAP2A/B | Second filter cap, same value |
| 5 | /RES | Uno D12 |
| 6 | φ2 | Uno D9 (1MHz from Timer1) |
| 7 | R/W | GND (writes only) |
| 8 | /CS | Uno D11 |
| 9–13 | A0–A4 | Uno A0–A4 |
| 14 | GND | GND rail |
| 15–22 | D0–D7 | Uno D2, D3, D4, D5, D6, D7, D8, D10 |
| 23–24 | POT Y/X | Unconnected |
| 25 | VCC | +5V rail (from Uno 5V) |
| 26 | EXT IN | 1µF film cap to GND |
| 27 | AUDIO OUT | Output network below |
| 28 | VDD | VDD rail (bench supply +) |

Also:

- Trigger button from Uno A5 to GND (internal pull-up)
- 100nF decoupling from +5V to GND and from VDD to GND, close to the chip

**Audio out.** No transistor buffer is needed: the SID's output is already a
follower stage, so a 1k pull-down is enough to drive a line input.

```
pin 27 ──┬── 1k ── GND
         └──(+)10µF(−)──┬── 100k ── GND
                        └── line in (tip)
```

Start with the interface gain low; the output can be a few volts peak to peak.

**EXT IN.** Don't use the "330k to ground" seen online. That's the 8580 digi-boost
mod, and it adds a DC offset. For testing, just AC-ground the pin with a cap.

### Breadboard layout

The layout was checked net-for-net against a hand-written netlist (29 nets, 69
pins) before drawing.

- SID in rows 20–33, pin 1 at 20h. Control and address wires come in on the j
  side, data wires on the a side.
- Filter caps C1/C2 in column i, rows 20–21 and 22–23.
- Audio out and EXT IN are jumpered down to rows 37–44 (21b → 37j, 22b → 44j) so
  their parts reach GND without crossing the chip.
- Button across the channel at rows 50/52.
- Uno 5V at 10c (jumper 10a → +5V), Uno GND at 12h (jumper 12j → GND).

## Test sequence

The sketch (full listing at the end) runs one fixed sequence per trigger, so every
chip gets an identical run. Trigger it with the button or by sending any key over
serial at 115200 baud. Each run takes about 90 seconds. Every section is logged
over serial with its time offset from the sync beep.

1. **Sync beep**: 440Hz triangle, for lining up recordings
2. **SIDBench 1**: Plogue's one-page BASIC benchmark, ported line by line
3. **Extra tests**:
   - Noise floor at volume 15 and 0
   - Level of each voice × triangle/saw/pulse at 440Hz
   - Stepped filter curves (noise, 17 cutoff steps of 400ms): LP, BP and HP at
     resonance 0, LP at resonance 15. These are what cutoff-curve plots get built
     from.
   - Resonance 0–15 at a fixed cutoff
   - PWM sweep
   - Ring mod
   - Hard sync
   - Envelope
   - Volume steps
   - Volume-register clicks

**Spotting remarked chips.** With no voices playing, a real 6581 makes loud DC
clicks on every volume change, while a real 8580 is nearly silent. A "6581" that
stays quiet in the volume-click test is probably a remarked 8580.

## SIDBench 1

Source: <https://ploguechipsounds.blogspot.com/2010/05/one-page-basic-sid-benchmark.html>

It works outside a C64 because the program is only a sequence of register writes.
It sweeps every waveform, including the combined ones, on all three voices, then
sweeps noise through LP, BP and HP with each voice routed to the filter in turn.
That catches dead voices, missing waveforms and broken filter routing.

Its main value is the author's reference recordings of known-good and known-bad
chips. Those include two remarked "6581s" with quiet LP and near pass-through
BP/HP, which sounds a lot like the problem here.

Limits:

- **No resonance test** (it runs at resonance 0). Resonance is often where a failing
  filter shows up. The extra tests cover it.
- **Sweeps are hard to measure.** They're fine by ear, but the stepped tests are
  better for plotting curves.
- **Timing won't line up exactly** with the reference recordings. Sweep speed came
  from C64 BASIC and is estimated in the sketch's `BENCH_*_MS` constants; tune those
  if lining up with the references matters. The references are also NTSC, so pitch
  differs slightly from the 1MHz clock. Filter cutoff is analog and doesn't depend
  on the clock, so filter comparisons still hold.
- **6581 combined waveforms vary a lot even on good chips**, so crackling there
  isn't necessarily a fault.

## Recording procedure

For each chip:

1. Bench supply off. Set the voltage for the chip type and swap the filter caps if
   needed.
2. Insert the chip, then turn the bench supply on.
3. Arm a mono 24-bit WAV at 48kHz, with the same input gain every time.
4. Trigger the test and let it run to "done".
5. Name the file after the chip's markings, e.g. `6581R4AR_3684.wav`.
6. Note the current draw shown on the bench supply.

Save the serial log once. Section timestamps are the same for every chip.

Analysis plan: plot each chip's cutoff curve from the stepped filter tests,
compare resonance peaks, check voice and waveform levels, DC offset and noise
floor, and compare everything side by side.

## Files

```
~/www/sid-tester/
  SID.md                     this file
  sid_tester/sid_tester.ino  the Uno sketch (also listed below); the folder
                             name matches so the Arduino IDE opens it as-is
  breadboard.svg             the drawing
  breadboard.png             the drawing, rendered
  breadboard.txt             the build list, hole by hole
```

The sketch compiles for the Uno (`arduino-cli compile --fqbn arduino:avr:uno`, 26%
flash) but hasn't been run on hardware yet.

## Sketch: sid_tester.ino

```cpp
// SID chip tester for Arduino Uno.
//
// Runs one fixed test sequence per trigger so every chip gets an identical run:
//   1. Sync beep (alignment marker for the recording)
//   2. Plogue's "one page BASIC SID benchmark" (SIDBench 1), ported line for line
//   3. Extra tests SIDBench 1 leaves out: noise floor, per-voice levels, stepped
//      filter curves, resonance, PWM, ring mod, hard sync, envelope, volume, and
//      the 6581 volume-register DC click
//
// Trigger: press the button on A5, or send any character over serial (115200 baud).
// Each section is logged over serial with its time offset from the sync beep.
//
// Wiring (SID pin -> Uno):
//   1, 2   CAP1A/CAP1B   one filter cap between them (470pF for 6581, 22nF for 8580)
//   3, 4   CAP2A/CAP2B   second filter cap, same value
//   5      /RES          D12
//   6      phi2          D9  (1MHz from Timer1)
//   7      R/W           GND (write only)
//   8      /CS           D11
//   9-13   A0-A4         A0-A4
//   14     GND           GND, also bench supply (-)
//   15-22  D0-D7         D2, D3, D4, D5, D6, D7, D8, D10
//   23, 24 POT Y/X       unconnected
//   25     VCC           Uno 5V
//   26     EXT IN        1uF cap to GND
//   27     AUDIO OUT     1k to GND, then 10uF (+ side to SID) -> 100k to GND -> line in
//   28     VDD           bench supply (+): 12V for 6581, 9V for 8580/6582
// Button: A5 to GND (internal pullup).

const uint8_t DATA_PINS[8] = {2, 3, 4, 5, 6, 7, 8, 10};
const uint8_t ADDR_PINS[5] = {A0, A1, A2, A3, A4};
const uint8_t PIN_CLK = 9;
const uint8_t PIN_CS = 11;
const uint8_t PIN_RES = 12;
const uint8_t PIN_LED = 13;
const uint8_t PIN_BUTTON = A5;

// Per-voice register offsets
const uint8_t FREQ_LO = 0, FREQ_HI = 1, PW_LO = 2, PW_HI = 3, CTRL = 4, AD = 5, SR = 6;
const uint8_t V[3] = {0, 7, 14};

// Global registers
const uint8_t FC_LO = 0x15, FC_HI = 0x16, RES_FILT = 0x17, MODE_VOL = 0x18;

// Control register bits
const uint8_t GATE = 0x01, SYNC = 0x02, RING = 0x04, TEST = 0x08;
const uint8_t TRI = 0x10, SAW = 0x20, PULSE = 0x40, NOISE = 0x80;

// Filter mode bits in MODE_VOL
const uint8_t LP = 0x10, BP = 0x20, HP = 0x40, VOICE3_OFF = 0x80;

// SIDBench 1 timing, approximating C64 BASIC speed. Only matters if you want
// recordings to line up with Plogue's reference MP3s; comparing your own chips
// against each other works at any setting.
const uint16_t BENCH_STEP_MS = 3;         // one pass of line 190's loop
const uint16_t BENCH_FILTER_STEP_MS = 2;  // one pass of line 260's loop
const uint16_t BENCH_PAUSE_MS = 200;      // line 200's empty FOR loop

// 440Hz at a 1MHz clock: 440 * 2^24 / 1000000
const uint16_t FREQ_440 = 7382;
const uint16_t FREQ_220 = 3691;

unsigned long startMs;

void startClock() {
  pinMode(PIN_CLK, OUTPUT);
  TCCR1A = _BV(COM1A0);             // toggle OC1A (D9) on compare match
  TCCR1B = _BV(WGM12) | _BV(CS10);  // CTC mode, no prescaler
  OCR1A = 7;                        // 16MHz / (2 * (7 + 1)) = 1MHz
}

// The SID latches on the falling edge of phi2 while /CS is low. Holding /CS low
// for a few microseconds spans several clock cycles, which just rewrites the
// same value.
void sidWrite(uint8_t reg, uint8_t val) {
  for (uint8_t i = 0; i < 5; i++) digitalWrite(ADDR_PINS[i], (reg >> i) & 1);
  for (uint8_t i = 0; i < 8; i++) digitalWrite(DATA_PINS[i], (val >> i) & 1);
  digitalWrite(PIN_CS, LOW);
  delayMicroseconds(4);
  digitalWrite(PIN_CS, HIGH);
}

void setFreq(uint8_t voice, uint16_t f) {
  sidWrite(V[voice] + FREQ_LO, f & 0xFF);
  sidWrite(V[voice] + FREQ_HI, f >> 8);
}

void setPulseWidth(uint8_t voice, uint16_t pw) {
  sidWrite(V[voice] + PW_LO, pw & 0xFF);
  sidWrite(V[voice] + PW_HI, (pw >> 8) & 0x0F);
}

void sidReset() {
  digitalWrite(PIN_RES, LOW);
  delay(10);
  digitalWrite(PIN_RES, HIGH);
  delay(10);
  for (uint8_t r = 0; r <= MODE_VOL; r++) sidWrite(r, 0);
}

void section(const char *name) {
  Serial.print((millis() - startMs) / 1000.0, 2);
  Serial.print("s  ");
  Serial.println(name);
}

void silence(uint16_t ms) {
  for (uint8_t i = 0; i < 3; i++) sidWrite(V[i] + CTRL, 0);
  delay(ms);
}

// ---- 1. Sync beep ----

void syncBeep() {
  sidReset();
  startMs = millis();
  section("sync beep");
  sidWrite(MODE_VOL, 15);
  sidWrite(V[0] + SR, 0xF0);
  setFreq(0, FREQ_440);
  sidWrite(V[0] + CTRL, TRI | GATE);
  delay(500);
  silence(1000);
}

// ---- 2. SIDBench 1 ----

const char *const BENCH_WAVE_NAMES[8] = {
  "tri", "saw", "tri+saw", "pulse", "tri+pulse", "saw+pulse", "tri+saw+pulse", "noise"
};

void sidbench1() {
  sidReset();
  sidWrite(RES_FILT, 0);                     // line 125
  sidWrite(MODE_VOL, 15);                    // line 130
  for (uint8_t i = 0; i < 3; i++) {          // lines 130-150
    sidWrite(V[i] + PW_HI, 8);
    sidWrite(V[i] + FREQ_HI, 0);
    sidWrite(V[i] + AD, 8);
    sidWrite(V[i] + SR, 198);
  }

  for (uint16_t a = 16; a <= 128; a += 16) { // line 160
    char label[48];
    snprintf(label, sizeof(label), "SIDBench 1: %s, voices 1-3", BENCH_WAVE_NAMES[a / 16 - 1]);
    section(label);
    for (uint8_t i = 0; i < 3; i++) {
      if (a > 64) sidWrite(V[i] + PW_HI, 0); // line 170
      sidWrite(V[i] + CTRL, a + 1);          // line 180
      for (uint16_t f = 0; f <= 254; f += 2) {  // line 190
        sidWrite(V[i] + FREQ_HI, f);
        delay(BENCH_STEP_MS);
      }
      sidWrite(V[i] + CTRL, a);              // line 200
      delay(BENCH_PAUSE_MS);
      sidWrite(V[i] + CTRL, TEST);           // line 210
      sidWrite(V[i] + FREQ_HI, 0);
    }
  }

  const char *const modeNames[3] = {"LP", "BP", "HP"};
  for (uint8_t a = 1, m = 0; a < 8; a *= 2, m++) {  // lines 220, 280
    char label[48];
    snprintf(label, sizeof(label), "SIDBench 1: noise %s sweep, voices 1-3", modeNames[m]);
    section(label);
    for (uint8_t i = 0; i < 3; i++) {
      sidWrite(V[i] + FREQ_HI, 255);         // line 230
      sidWrite(MODE_VOL, a * 16 + 15);       // line 240
      sidWrite(RES_FILT, 1 << i);
      sidWrite(V[i] + CTRL, NOISE | GATE);   // line 250
      for (uint16_t f = 0; f <= 255; f++) {  // line 260
        sidWrite(FC_HI, f);
        delay(BENCH_FILTER_STEP_MS);
      }
      sidWrite(V[i] + CTRL, NOISE | TEST);   // line 270
    }
  }
  sidWrite(RES_FILT, 0);                     // line 310
  silence(1000);
}

// ---- 3. Extra tests ----

void noiseFloor() {
  sidReset();
  section("noise floor, volume 15");
  sidWrite(MODE_VOL, 15);
  delay(2000);
  section("noise floor, volume 0");
  sidWrite(MODE_VOL, 0);
  delay(2000);
}

void voiceLevels() {
  sidReset();
  sidWrite(MODE_VOL, 15);
  for (uint8_t i = 0; i < 3; i++) {
    sidWrite(V[i] + SR, 0xF0);
    setFreq(i, FREQ_440);
    setPulseWidth(i, 0x800);
  }
  const uint8_t waves[3] = {TRI, SAW, PULSE};
  const char *const names[3] = {"tri", "saw", "pulse"};
  for (uint8_t w = 0; w < 3; w++) {
    for (uint8_t i = 0; i < 3; i++) {
      char label[48];
      snprintf(label, sizeof(label), "voice level: voice %d %s 440Hz", i + 1, names[w]);
      section(label);
      sidWrite(V[i] + CTRL, waves[w] | GATE);
      delay(1000);
      sidWrite(V[i] + CTRL, 0);
      delay(250);
    }
  }
}

// Noise through the filter, holding each cutoff long enough to measure a clean
// spectrum. This is what the cutoff-curve plots get built from.
void filterSteps(uint8_t mode, const char *modeName, uint8_t resonance) {
  sidReset();
  char label[48];
  snprintf(label, sizeof(label), "filter steps: %s, resonance %d", modeName, resonance);
  section(label);
  sidWrite(MODE_VOL, mode | 15);
  sidWrite(RES_FILT, (resonance << 4) | 0x01);
  sidWrite(V[0] + SR, 0xF0);
  setFreq(0, 0xFFFF);
  sidWrite(V[0] + CTRL, NOISE | GATE);
  for (uint16_t fc = 0; fc <= 256; fc += 16) {
    sidWrite(FC_HI, fc > 255 ? 255 : fc);
    delay(400);
  }
  silence(500);
}

void resonanceSweep() {
  sidReset();
  section("resonance 0-15: noise LP, cutoff 0x40");
  sidWrite(MODE_VOL, LP | 15);
  sidWrite(FC_HI, 0x40);
  sidWrite(V[0] + SR, 0xF0);
  setFreq(0, 0xFFFF);
  sidWrite(V[0] + CTRL, NOISE | GATE);
  for (uint8_t r = 0; r < 16; r++) {
    sidWrite(RES_FILT, (r << 4) | 0x01);
    delay(300);
  }
  silence(500);
}

void pwmSweep() {
  sidReset();
  section("PWM sweep: voice 1 pulse 220Hz");
  sidWrite(MODE_VOL, 15);
  sidWrite(V[0] + SR, 0xF0);
  setFreq(0, FREQ_220);
  setPulseWidth(0, 0);
  sidWrite(V[0] + CTRL, PULSE | GATE);
  for (uint16_t pw = 0; pw < 4096; pw += 32) {
    setPulseWidth(0, pw);
    delay(12);
  }
  silence(500);
}

void ringMod() {
  sidReset();
  section("ring mod: voice 1 tri, voice 3 sweeping");
  sidWrite(MODE_VOL, VOICE3_OFF | 15);
  sidWrite(V[0] + SR, 0xF0);
  setFreq(0, FREQ_440);
  sidWrite(V[0] + CTRL, TRI | RING | GATE);
  for (uint8_t f = 0; f <= 60; f++) {
    sidWrite(V[2] + FREQ_HI, f);
    delay(35);
  }
  silence(500);
}

void hardSync() {
  sidReset();
  section("hard sync: voice 1 saw sweeping, voice 3 at 220Hz");
  sidWrite(MODE_VOL, VOICE3_OFF | 15);
  setFreq(2, FREQ_220);
  sidWrite(V[0] + SR, 0xF0);
  sidWrite(V[0] + CTRL, SAW | SYNC | GATE);
  for (uint8_t f = 10; f <= 120; f++) {
    sidWrite(V[0] + FREQ_HI, f);
    delay(20);
  }
  silence(500);
}

void envelope() {
  sidReset();
  section("envelope: A9 D9 S8 R9, 1.5s gate");
  sidWrite(MODE_VOL, 15);
  setFreq(0, FREQ_220);
  sidWrite(V[0] + AD, 0x99);
  sidWrite(V[0] + SR, 0x89);
  sidWrite(V[0] + CTRL, SAW | GATE);
  delay(1500);
  sidWrite(V[0] + CTRL, SAW);
  delay(1500);
}

void volumeSteps() {
  sidReset();
  section("volume 15 to 0: voice 1 tri 440Hz");
  sidWrite(V[0] + SR, 0xF0);
  setFreq(0, FREQ_440);
  sidWrite(V[0] + CTRL, TRI | GATE);
  for (int8_t vol = 15; vol >= 0; vol--) {
    sidWrite(MODE_VOL, vol);
    delay(250);
  }
  silence(500);
}

// With no voices playing, the 6581 outputs a DC step on each volume change, so
// this is a row of loud clicks. A real 8580 is close to silent. Useful for
// spotting remarked chips.
void volumeClicks() {
  sidReset();
  section("volume register clicks, no voices");
  for (uint8_t rep = 0; rep < 4; rep++) {
    sidWrite(MODE_VOL, 15);
    delay(250);
    sidWrite(MODE_VOL, 0);
    delay(250);
  }
}

void runAll() {
  digitalWrite(PIN_LED, HIGH);
  syncBeep();
  sidbench1();
  noiseFloor();
  voiceLevels();
  filterSteps(LP, "LP", 0);
  filterSteps(BP, "BP", 0);
  filterSteps(HP, "HP", 0);
  filterSteps(LP, "LP", 15);
  resonanceSweep();
  pwmSweep();
  ringMod();
  hardSync();
  envelope();
  volumeSteps();
  volumeClicks();
  sidReset();
  section("done");
  digitalWrite(PIN_LED, LOW);
}

void setup() {
  Serial.begin(115200);
  for (uint8_t i = 0; i < 8; i++) pinMode(DATA_PINS[i], OUTPUT);
  for (uint8_t i = 0; i < 5; i++) pinMode(ADDR_PINS[i], OUTPUT);
  pinMode(PIN_CS, OUTPUT);
  digitalWrite(PIN_CS, HIGH);
  pinMode(PIN_RES, OUTPUT);
  pinMode(PIN_LED, OUTPUT);
  pinMode(PIN_BUTTON, INPUT_PULLUP);
  startClock();
  sidReset();
  Serial.println("SID tester ready. Press the button or send any key to run.");
}

void loop() {
  bool trigger = digitalRead(PIN_BUTTON) == LOW;
  if (Serial.available()) {
    while (Serial.available()) Serial.read();
    trigger = true;
  }
  if (trigger) {
    runAll();
    Serial.println("Swap chips (bench supply off first), then trigger again.");
    delay(500);
  }
}
```
