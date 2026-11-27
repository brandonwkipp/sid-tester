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
