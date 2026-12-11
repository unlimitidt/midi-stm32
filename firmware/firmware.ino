#include <USBComposite.h>

USBMIDI midi;

// ==========================================
// 1. KONFIGURASI MIDI CHANNEL & INDIKATOR LED
// ==========================================
uint8_t midiChannel = 0; // 0 = MIDI Channel 1 (rentang 0 - 15 untuk Ch 1 - 16)
const uint8_t LED_PIN = PB9; // LED Indikator Status (Sustain & Kedipan Oktaf/Channel)

unsigned long ledBlinkTimer = 0;
uint8_t blinkRemaining = 0;
bool ledBlinkState = false;

// ==========================================
// 2. MATRIKS TUTS PIANO (8x5 = 37 Tuts)
// ==========================================
const uint8_t KEY_ROWS = 8;
const uint8_t KEY_COLS = 5;
const uint8_t TOTAL_KEYS = 37;
const uint8_t BASE_NOTE = 48; // C3

const uint8_t keyRowPins[KEY_ROWS] = {PC13, PC14, PA2, PA3, PA4, PA5, PA6, PA7};
const uint8_t keyColPins[KEY_COLS] = {PB0, PB1, PB10, PB11, PB12};

uint8_t keyState[KEY_ROWS][KEY_COLS] = {0};
uint8_t activeNote[KEY_ROWS][KEY_COLS] = {0};
int8_t octaveShift = 0;

// ==========================================
// 3. MATRIKS TOMBOL KONTROL (5x8 = 40 Tombol)
// ==========================================
const uint8_t CTRL_ROWS = 5;
const uint8_t CTRL_COLS = 8; // Pin PB9 dialokasikan untuk LED Indikator

const uint8_t ctrlRowPins[CTRL_ROWS] = {PB13, PB14, PB15, PA8, PA9};
const uint8_t ctrlColPins[CTRL_COLS] = {PA10, PA15, PB3, PB4, PB5, PB6, PB7, PB8};

uint8_t ctrlState[CTRL_ROWS][CTRL_COLS] = {0};

// Kode fungsi khusus di dalam tabel mapping CC
#define FN_OCT_DOWN  250
#define FN_OCT_UP    251
#define FN_CH_DOWN   252
#define FN_CH_UP     253

// Tabel Bebas Mapping CC (40 Tombol)
// Ubah angka CC (0 - 119) sesuai kebutuhan DAW / Synth Anda
const uint8_t ctrlCCMap[40] = {
  20, 21, 22, 23, 24, 25, 26, 27, // Tombol 1 - 8
  28, 29, 30, 31, 32, 33, 34, 35, // Tombol 9 - 16
  36, 37, 38, 39, 40, 41, 42, 43, // Tombol 17 - 24
  44, 45, 46, 47, 48, 49, 50, 51, // Tombol 25 - 32
  52, 53, 54, 55,                 // Tombol 33 - 36
  FN_CH_DOWN, FN_CH_UP,           // Tombol 37 & 38: MIDI Channel - / +
  FN_OCT_DOWN, FN_OCT_UP          // Tombol 39 & 40: Octave - / +
};

// ==========================================
// 4. JOYSTICK HW-504 (PITCH BEND & MODULATION)
// ==========================================
const uint8_t PITCH_PIN = PA0; // VRx Joystick
const uint8_t MOD_PIN = PA1;   // VRy Joystick
int16_t lastPitchValue = 8192;
int8_t lastModValue = -1;

// ==========================================
// 5. PEDAL SUSTAIN (PIN PC15 -> MIDI CC 64)
// ==========================================
const uint8_t SUSTAIN_PIN = PC15;
uint8_t sustainNormalState = HIGH;
uint8_t lastSustainState = 0;

void setup() {
  disableDebugPorts(); // Bebaskan pin PA15, PB3, dan PB4

  USBComposite.setProductString("STM32 37-Key MIDI Pro");
  midi.begin();

  pinMode(LED_PIN, OUTPUT);
  digitalWrite(LED_PIN, LOW);

  // Setup Matriks Tuts
  for (uint8_t r = 0; r < KEY_ROWS; r++) {
    pinMode(keyRowPins[r], OUTPUT);
    digitalWrite(keyRowPins[r], HIGH);
  }
  for (uint8_t c = 0; c < KEY_COLS; c++) {
    pinMode(keyColPins[c], INPUT_PULLUP);
  }

  // Setup Matriks Kontrol
  for (uint8_t r = 0; r < CTRL_ROWS; r++) {
    pinMode(ctrlRowPins[r], OUTPUT);
    digitalWrite(ctrlRowPins[r], HIGH);
  }
  for (uint8_t c = 0; c < CTRL_COLS; c++) {
    pinMode(ctrlColPins[c], INPUT_PULLUP);
  }

  // Setup Joystick Analog & Pedal Sustain
  pinMode(PITCH_PIN, INPUT_ANALOG);
  pinMode(MOD_PIN, INPUT_ANALOG);

  pinMode(SUSTAIN_PIN, INPUT_PULLUP);
  delay(100);
  sustainNormalState = digitalRead(SUSTAIN_PIN); // Deteksi otomatis pedal NO / NC
  delay(900);
}

void loop() {
  scanPianoKeys();
  scanControlButtons();
  readJoystick();
  readSustainPedal();
  updateStatusLED();
  delay(2);
}

// --- Memicu Kedipan LED (Oktaf / MIDI Channel) ---
void triggerBlink(uint8_t count) {
  blinkRemaining = count * 2;
  ledBlinkState = true;
  ledBlinkTimer = millis();
  digitalWrite(LED_PIN, HIGH);
}

// --- Pembaruan Status LED (Kedipan Oktaf/Channel + Indikator Sustain) ---
void updateStatusLED() {
  if (blinkRemaining > 0) {
    if (millis() - ledBlinkTimer >= 120) {
      ledBlinkTimer = millis();
      ledBlinkState = !ledBlinkState;
      digitalWrite(LED_PIN, ledBlinkState ? HIGH : LOW);
      blinkRemaining--;
    }
  } else {
    // Menyala solid saat Sustain aktif
    digitalWrite(LED_PIN, lastSustainState ? HIGH : LOW);
  }
}

// --- Pemindai Tuts Piano ---
void scanPianoKeys() {
  uint8_t noteIndex = 0;
  for (uint8_t r = 0; r < KEY_ROWS; r++) {
    digitalWrite(keyRowPins[r], LOW);
    delayMicroseconds(10);

    for (uint8_t c = 0; c < KEY_COLS; c++) {
      if (noteIndex < TOTAL_KEYS) {
        uint8_t currentState = (digitalRead(keyColPins[c]) == LOW) ? 1 : 0;

        if (currentState != keyState[r][c]) {
          keyState[r][c] = currentState;

          if (currentState == 1) {
            int16_t calcNote = BASE_NOTE + noteIndex + (octaveShift * 12);
            if (calcNote >= 0 && calcNote <= 127) {
              activeNote[r][c] = (uint8_t)calcNote;
              midi.sendNoteOn(midiChannel, activeNote[r][c], 127);
            }
          } else {
            midi.sendNoteOff(midiChannel, activeNote[r][c], 0);
          }
        }
        noteIndex++;
      }
    }
    digitalWrite(keyRowPins[r], HIGH);
  }
}

// --- Pemindai Tombol Kontrol, Oktaf, Channel, & Mapping CC ---
void scanControlButtons() {
  uint8_t btnIndex = 0;
  for (uint8_t r = 0; r < CTRL_ROWS; r++) {
    digitalWrite(ctrlRowPins[r], LOW);
    delayMicroseconds(10);

    for (uint8_t c = 0; c < CTRL_COLS; c++) {
      uint8_t currentState = (digitalRead(ctrlColPins[c]) == LOW) ? 1 : 0;

      if (currentState != ctrlState[r][c]) {
        ctrlState[r][c] = currentState;
        uint8_t mappedAction = ctrlCCMap[btnIndex];

        if (mappedAction == FN_OCT_DOWN) {
          if (currentState == 1 && octaveShift > -3) {
            octaveShift--;
            triggerBlink(abs(octaveShift) == 0 ? 1 : abs(octaveShift));
          }
        } else if (mappedAction == FN_OCT_UP) {
          if (currentState == 1 && octaveShift < 3) {
            octaveShift++;
            triggerBlink(abs(octaveShift) == 0 ? 1 : abs(octaveShift));
          }
        } else if (mappedAction == FN_CH_DOWN) {
          if (currentState == 1 && midiChannel > 0) {
            midiChannel--;
            triggerBlink(midiChannel + 1);
          }
        } else if (mappedAction == FN_CH_UP) {
          if (currentState == 1 && midiChannel < 15) {
            midiChannel++;
            triggerBlink(midiChannel + 1);
          }
        } else {
          midi.sendControlChange(midiChannel, mappedAction, currentState ? 127 : 0);
        }
      }
      btnIndex++;
    }
    digitalWrite(ctrlRowPins[r], HIGH);
  }
}

// --- Pembaca Joystick HW-504 (Pitch Bend & Modulation) ---
void readJoystick() {
  // 1. SUMBU X (VRx -> PA0) : PITCH BEND (Kiri = Turun, Tengah = 8192, Kanan = Naik)
  int16_t rawPitch = analogRead(PITCH_PIN) * 4;
  if (abs(rawPitch - 8192) < 450) {
    rawPitch = 8192; // Deadzone tengah untuk pegas joystick
  }
  if (abs(rawPitch - lastPitchValue) > 64) {
    lastPitchValue = rawPitch;
    midi.sendPitchChange(midiChannel, rawPitch);
  }

  // 2. SUMBU Y (VRy -> PA1) : MODULATION CC 1 (Tengah = 0, Dorong ke Atas = 127)
  int16_t adcY = analogRead(MOD_PIN);
  int8_t rawMod = 0;

  if (adcY > 2200) {
    rawMod = map(adcY, 2200, 4095, 0, 127);
  } else {
    rawMod = 0;
  }

  rawMod = constrain(rawMod, 0, 127);

  if (rawMod != lastModValue) {
    lastModValue = rawMod;
    midi.sendControlChange(midiChannel, 1, (uint8_t)rawMod);
  }
}

// --- Pembaca Pedal Sustain (CC 64) ---
void readSustainPedal() {
  uint8_t currentReading = digitalRead(SUSTAIN_PIN);
  uint8_t isPressed = (currentReading != sustainNormalState) ? 1 : 0;

  if (isPressed != lastSustainState) {
    lastSustainState = isPressed;
    midi.sendControlChange(midiChannel, 64, isPressed ? 127 : 0);
  }
}
