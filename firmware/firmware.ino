#include <USBComposite.h>

USBMIDI midi;

// ==========================================
// 1. MATRIKS TUTS PIANO (8x5 = 37 Tuts)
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
// 2. MATRIKS TOMBOL KONTROL (5x9 = 45 Tombol)
// ==========================================
const uint8_t CTRL_ROWS = 5;
const uint8_t CTRL_COLS = 9;
const uint8_t START_CC = 20;

const uint8_t ctrlRowPins[CTRL_ROWS] = {PB13, PB14, PB15, PA8, PA9};
const uint8_t ctrlColPins[CTRL_COLS] = {PA10, PA15, PB3, PB4, PB5, PB6, PB7, PB8, PB9};

uint8_t ctrlState[CTRL_ROWS][CTRL_COLS] = {0};

// ==========================================
// 3. POTENSIOMETER PITCH BEND & MODULATION
// ==========================================
const uint8_t PITCH_PIN = PA0;
const uint8_t MOD_PIN   = PA1;

int16_t lastPitchValue = 8192;
int8_t  lastModValue   = -1;

// ==========================================
// 4. PEDAL SUSTAIN (PIN PC15 - MIDI CC 64)
// ==========================================
const uint8_t SUSTAIN_PIN = PC15;
uint8_t sustainNormalState = HIGH; // Menyimpan kondisi awal pedal saat dinyalakan
uint8_t lastSustainState   = 0;

void setup() {
  disableDebugPorts(); // Bebaskan pin PA15, PB3, dan PB4

  USBComposite.setProductString("STM32 37-Key MIDI Pro");
  midi.begin();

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

  // Setup Potensiometer
  pinMode(PITCH_PIN, INPUT_ANALOG);
  pinMode(MOD_PIN, INPUT_ANALOG);

  // Setup Pedal Sustain & Deteksi Polaritas Otomatis
  pinMode(SUSTAIN_PIN, INPUT_PULLUP);
  delay(100);
  sustainNormalState = digitalRead(SUSTAIN_PIN); // Baca posisi lepas pedal (NO atau NC)

  delay(900);
}

void loop() {
  scanPianoKeys();
  scanControlButtons();
  readPotentiometers();
  readSustainPedal();
  delay(2);
}

// Pemindai Tuts Piano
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
              midi.sendNoteOn(0, activeNote[r][c], 127);
            }
          } else {
            midi.sendNoteOff(0, activeNote[r][c], 0);
          }
        }
      }
      noteIndex++;
    }
    digitalWrite(keyRowPins[r], HIGH);
  }
}

// Pemindai Tombol Kontrol + Octave Up/Down
void scanControlButtons() {
  uint8_t btnIndex = 0;

  for (uint8_t r = 0; r < CTRL_ROWS; r++) {
    digitalWrite(ctrlRowPins[r], LOW);
    delayMicroseconds(10);

    for (uint8_t c = 0; c < CTRL_COLS; c++) {
      uint8_t currentState = (digitalRead(ctrlColPins[c]) == LOW) ? 1 : 0;

      if (currentState != ctrlState[r][c]) {
        ctrlState[r][c] = currentState;

        if (btnIndex == 43) { 
          // Tombol ke-44: OCTAVE DOWN
          if (currentState == 1 && octaveShift > -3) octaveShift--;
        } else if (btnIndex == 44) { 
          // Tombol ke-45: OCTAVE UP
          if (currentState == 1 && octaveShift < 3) octaveShift++;
        } else {
          // Tombol ke-1 s/d ke-43: MIDI CC 20 - CC 62
          uint8_t ccNumber = START_CC + btnIndex;
          midi.sendControlChange(0, ccNumber, currentState ? 127 : 0);
        }
      }
      btnIndex++;
    }
    digitalWrite(ctrlRowPins[r], HIGH);
  }
}

// Pembaca Potensiometer Pitch Bend & Modulation
void readPotentiometers() {
  // Pitch Bend
  int16_t rawPitch = analogRead(PITCH_PIN) * 4;
  if (abs(rawPitch - 8192) < 350) rawPitch = 8192;
  if (abs(rawPitch - lastPitchValue) > 64) {
    lastPitchValue = rawPitch;
    midi.sendPitchChange(0, rawPitch);
  }

  // Modulation Wheel (CC 1)
  int8_t rawMod = analogRead(MOD_PIN) >> 5;
  if (rawMod < 2) rawMod = 0;
  if (rawMod > 125) rawMod = 127;
  if (rawMod != lastModValue) {
    lastModValue = rawMod;
    midi.sendControlChange(0, 1, (uint8_t)rawMod);
  }
}

// Pembaca Pedal Sustain (CC 64)
void readSustainPedal() {
  uint8_t currentReading = digitalRead(SUSTAIN_PIN);
  // Pedal dianggap diinjak jika kondisinya berlawanan dengan kondisi saat pertama dinyalakan
  uint8_t isPressed = (currentReading != sustainNormalState) ? 1 : 0;

  if (isPressed != lastSustainState) {
    lastSustainState = isPressed;
    midi.sendControlChange(0, 64, isPressed ? 127 : 0); // CC 64 = Sustain Pedal
  }
}

