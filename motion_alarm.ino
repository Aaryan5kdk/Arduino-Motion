/*
  Motion alarm for the Elegoo Uno R3 kit. No libraries needed.

  POWER button on the IR remote arms and disarms the alarm.
  Green light = off, blinking red = arming (leave the room), red = armed.

  Wiring
    IR receiver signal  -> pin 2   (must be pin 2)
    PIR sensor OUT      -> pin 7
    Active buzzer +     -> pin 8
    Red LED             -> pin 5, through a 220 ohm resistor
    Green LED           -> pin 6, through a 220 ohm resistor
    IR receiver power -> 3.3V, PIR power -> 5V, and all grounds -> GND
*/

// ----- Settings you can change -----
const byte POWER_BUTTON = 0x45;               // Code of the button that arms/disarms
const unsigned long WARMUP_MS     = 60000;    // PIR needs about a minute after power-on
const unsigned long EXIT_DELAY_MS = 10000;    // Time to leave the room after arming
const unsigned long ALARM_MS      = 30000;    // How long the alarm sounds

// ----- Pins -----
const byte IR_PIN = 2;
const byte RED_PIN = 5;
const byte GREEN_PIN = 6;
const byte PIR_PIN = 7;
const byte BUZZER_PIN = 8;

enum State { WARMUP, DISARMED, ARMING, ARMED, ALARM };
State state = WARMUP;
unsigned long stateStart = 0;
bool pirWasQuiet = false;   // Motion only counts after the PIR has gone quiet

// ----- Remote control: reads the NEC signal by timing the gaps between pulses -----
volatile unsigned long irBits = 0;
volatile byte irCount = 255;                  // 255 = waiting for a start pulse
volatile unsigned long irCode = 0;
volatile bool irReady = false;
volatile unsigned long irLastEdge = 0;

void irPulse() {
  unsigned long now = micros();
  unsigned long gap = now - irLastEdge;
  irLastEdge = now;

  if (gap > 12000 && gap < 15000) {           // Start of a button press
    irBits = 0;
    irCount = 0;
  } else if (irCount < 32) {
    if (gap > 800 && gap < 1500) {            // Short gap = 0
      irBits >>= 1;
    } else if (gap > 1800 && gap < 2800) {    // Long gap = 1
      irBits = (irBits >> 1) | 0x80000000UL;
    } else {                                  // Noise, so start over
      irCount = 255;
      return;
    }
    if (++irCount == 32) {
      irCode = irBits;
      irReady = true;
      irCount = 255;
    }
  }
}

// Returns the code of the button just pressed, or -1 if there was none.
int readRemote() {
  if (!irReady) return -1;
  noInterrupts();
  unsigned long code = irCode;
  irReady = false;
  interrupts();

  byte command = code >> 16;
  byte check = code >> 24;
  if ((byte)~command != check) return -1;     // Garbled signal
  return command;
}

// ----- Alarm -----
void setState(State next) {
  state = next;
  stateStart = millis();
  pirWasQuiet = false;
  switch (state) {
    case WARMUP:   Serial.println(F("Warming up the motion sensor...")); break;
    case DISARMED: Serial.println(F("Disarmed")); break;
    case ARMING:   Serial.println(F("Arming, leave the room")); break;
    case ARMED:    Serial.println(F("Armed")); break;
    case ALARM:    Serial.println(F("MOTION! Alarm on")); break;
  }
}

void setup() {
  pinMode(IR_PIN, INPUT_PULLUP);
  pinMode(PIR_PIN, INPUT);
  pinMode(BUZZER_PIN, OUTPUT);
  pinMode(RED_PIN, OUTPUT);
  pinMode(GREEN_PIN, OUTPUT);
  Serial.begin(9600);
  attachInterrupt(digitalPinToInterrupt(IR_PIN), irPulse, FALLING);
  setState(WARMUP);
}

void loop() {
  int button = readRemote();
  if (button >= 0) {
    Serial.print(F("Button code: 0x"));
    Serial.println(button, HEX);
  }
  if (button == POWER_BUTTON && state != WARMUP) {
    setState(state == DISARMED ? ARMING : DISARMED);
  }

  unsigned long elapsed = millis() - stateStart;
  bool motion = digitalRead(PIR_PIN) == HIGH;

  switch (state) {
    case WARMUP:
      if (elapsed >= WARMUP_MS) setState(DISARMED);
      break;
    case ARMING:
      if (elapsed >= EXIT_DELAY_MS) setState(ARMED);
      break;
    case ARMED:
      if (!motion) pirWasQuiet = true;
      else if (pirWasQuiet) setState(ALARM);
      break;
    case ALARM:
      if (elapsed >= ALARM_MS) setState(ARMED);   // Goes back on guard
      break;
    case DISARMED:
      break;
  }

  // Lights and buzzer
  elapsed = millis() - stateStart;
  bool slowBlink = (elapsed / 500) % 2 == 0;
  bool fastBlink = (elapsed / 125) % 2 == 0;

  digitalWrite(GREEN_PIN, state == DISARMED || (state == WARMUP && slowBlink));
  digitalWrite(RED_PIN, state == ARMED || (state == ARMING && slowBlink)
                                       || (state == ALARM && fastBlink));
  digitalWrite(BUZZER_PIN, (state == ALARM && fastBlink)
                           || (state == ARMING && elapsed < 100));  // Short beep on arming
}
