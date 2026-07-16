/*
  CNC Pendant Firmware - Teensy USB Keyboard
  Target software: FlashCut CNC (v1.21)
  Board:  Teensy 4.0 / 4.1 (any Teensy with USB HID Keyboard support)

  SETUP IN ARDUINO IDE:
    1. Install Teensyduino.
    2. Tools > USB Type:
         - "Keyboard"                          <- normal/production use
         - "Serial + Keyboard + Mouse + Joystick" <- if you want the Serial
                                                     Monitor for debugging
    3. Install the Bounce2 library:
         Tools > Manage Libraries > search "Bounce2" > Install.

  ==========================================================================
  HOW TO EDIT THE KEY MAP  (this is the only section you normally touch)
  ==========================================================================
  Every physical button is one row in the BUTTON MAP table below:

     { pin, type, modifier, { key sequence }, "label" }

   - pin       : Teensy pin the button connects to. Other side of the
                 button goes to GND. No resistor needed (internal pull-up).
   - type      : TAP  = fire the sequence once per press   (menu commands)
                 HOLD = keep the key held while you hold the button (jogging)
   - modifier  : key held down for the whole action:
                 MODIFIERKEY_ALT, MODIFIERKEY_SHIFT, MODIFIERKEY_CTRL,
                 MODIFIERKEY_GUI, or 0 for none.
   - { keys }  : keys to send. For TAP they are tapped in order with a delay
                 between each (e.g. Alt held, then C, O, Y, A). For HOLD only
                 the first key is used. ALWAYS end the list with 0. Max 5.
   - "label"   : human-readable name (printed to Serial Monitor when pressed).

  To change a keystroke later: edit only that button's row.
  To add a button: add a row (the button count updates automatically).
  Timing (delay between letters, etc.) is in the TIMING section below.
  ==========================================================================
*/

#include <Bounce2.h>

// ----------------- TIMING (tweak if FlashCut misses keystrokes) -----------
const unsigned long MOD_SETTLE_MS   = 30;  // pause after pressing modifier (Alt) before first letter
const unsigned long TAP_HOLD_MS     = 30;  // how long each letter is held
const unsigned long BETWEEN_KEYS_MS = 40;  // gap between letters in a sequence
const unsigned long DEBOUNCE_MS     = 10;  // button debounce time

// ----------------- BUTTON TYPES -------------------------------------------
enum BtnType { TAP, HOLD };

struct ButtonMap {
  uint8_t     pin;
  BtnType     type;
  uint16_t    modifier;   // held modifier, or 0
  uint16_t    keys[5];    // key sequence, 0-terminated
  const char* label;
};

// ==========================================================================
//                            BUTTON MAP  (master table)
//   ACTIVE buttons (7) are wired now. The 8 FUTURE buttons are commented out
//   below - uncomment a row and give it a pin number when you wire it.
//   Pin 13 is the onboard LED (press indicator), so don't use it for a button.
// ==========================================================================
ButtonMap buttons[] = {
  // pin   type   modifier            keys                                  label
  // ---- ACTIVE (wired) ---------------------------------------------------
  {  10,   HOLD,  MODIFIERKEY_SHIFT, { KEY_RIGHT,     0, 0, 0, 0 },         "Jog +X" },
  { 0,   HOLD,  MODIFIERKEY_SHIFT, { KEY_LEFT,      0, 0, 0, 0 },         "Jog -X" },
  {  2,   HOLD,  MODIFIERKEY_SHIFT, { KEY_UP,        0, 0, 0, 0 },         "Jog +Y" },
  {  1,   HOLD,  MODIFIERKEY_SHIFT, { KEY_DOWN,      0, 0, 0, 0 },         "Jog -Y" },
  { 27,   HOLD,  MODIFIERKEY_SHIFT, { KEY_PAGE_UP,   0, 0, 0, 0 },         "Jog +Z" },
  { 30,   HOLD,  MODIFIERKEY_SHIFT, { KEY_PAGE_DOWN, 0, 0, 0, 0 },         "Jog -Z" },


  { 11,   TAP,   0,                 { KEY_SPACE,     0, 0, 0, 0 },         "Stop / Feed Hold (VERIFY KEY)" },

  { 21,   TAP,   MODIFIERKEY_ALT,   { KEY_C, KEY_O, KEY_Y, KEY_A, 0 },    "Offline -> Online" },
  { 20,   TAP,   MODIFIERKEY_ALT,   { KEY_C, KEY_F,  0,     0,     0 },    "Online -> Offline" },
  { 40,   TAP,   MODIFIERKEY_ALT,   { KEY_J, KEY_A,  0,     0,     0 },    "Fast speed" },
  { 41,   TAP,   MODIFIERKEY_ALT,   { KEY_J, KEY_W,  0,     0,     0 },    "Slow speed" },
  { 14,   TAP,   MODIFIERKEY_ALT,   { KEY_J, KEY_N,  0,     0,     0 },    "Step speed" },
  { 23,   TAP,   MODIFIERKEY_ALT,   { KEY_G, KEY_A,  0,     0,     0 },    "Run G-code" },
  { 22,   TAP,   MODIFIERKEY_ALT,   { KEY_G, KEY_R,  0,     0,     0 },    "Reset G-code" },
  { 19,   TAP,   MODIFIERKEY_ALT,   { 0,     0,      0,     0,     0 },    "Home (FILL IN KEYSTROKE)" },
  { 18,   TAP,   MODIFIERKEY_ALT,   { KEY_E, KEY_Y, KEY_O,     0,     0 },    "Zero Y" },
  { 17,   TAP,   MODIFIERKEY_ALT,   { KEY_E, KEY_X, KEY_O,     0,     0 },    "Zero X" },
  { 16,   TAP,   MODIFIERKEY_ALT,   { KEY_E, KEY_Z, KEY_O,     0,     0 },    "Zero Z" },
};

const uint8_t NUM_BUTTONS = sizeof(buttons) / sizeof(buttons[0]);

// --------------------------------------------------------------------------
Bounce debouncers[ sizeof(buttons) / sizeof(buttons[0]) ];

// Count of HOLD buttons currently holding the shared modifier (Shift).
// NOTE: assumes every HOLD button uses the SAME modifier. All jog buttons use
// Shift here, so this is fine. If you give a HOLD button a different modifier,
// this logic would need to track each modifier separately.
int heldModCount = 0;

void setup() {
  Keyboard.releaseAll();          // start from a clean state

  for (uint8_t i = 0; i < NUM_BUTTONS; i++) {
    debouncers[i].attach(buttons[i].pin, INPUT_PULLUP);
    debouncers[i].interval(DEBOUNCE_MS);
  }

  pinMode(LED_BUILTIN, OUTPUT);
  Serial.begin(9600);             // only does anything if USB Type includes Serial
}

void loop() {
  for (uint8_t i = 0; i < NUM_BUTTONS; i++) {
    debouncers[i].update();

    if (debouncers[i].fell()) {            // pressed (pin pulled to GND)
      flash();
      Serial.println(buttons[i].label);
      if (buttons[i].type == TAP) runSequence(buttons[i]);
      else                        startHold(buttons[i]);
    }

    if (debouncers[i].rose()) {            // released
      if (buttons[i].type == HOLD) endHold(buttons[i]);
    }
  }
}

// TAP: hold modifier, tap each key in order with a delay, release modifier.
void runSequence(const ButtonMap& b) {
  if (b.modifier) { Keyboard.press(b.modifier); delay(MOD_SETTLE_MS); }
  for (uint8_t i = 0; i < 5 && b.keys[i] != 0; i++) {
    Keyboard.press(b.keys[i]);
    delay(TAP_HOLD_MS);
    Keyboard.release(b.keys[i]);
    delay(BETWEEN_KEYS_MS);
  }
  if (b.modifier) Keyboard.release(b.modifier);
}

// HOLD start: press shared modifier once, then this button's key.
void startHold(const ButtonMap& b) {
  if (b.modifier) {
    if (heldModCount == 0) Keyboard.press(b.modifier);
    heldModCount++;
  }
  Keyboard.press(b.keys[0]);
}

// HOLD end: release this button's key; drop modifier when the last one lifts.
void endHold(const ButtonMap& b) {
  Keyboard.release(b.keys[0]);
  if (b.modifier) {
    heldModCount--;
    if (heldModCount <= 0) { heldModCount = 0; Keyboard.release(b.modifier); }
  }
}

// Brief onboard-LED blink so you can confirm a press registered.
void flash() {
  digitalWrite(LED_BUILTIN, HIGH);
  delay(2);
  digitalWrite(LED_BUILTIN, LOW);
}
