/*
 * FPV Transmitter -- ESP-NOW Stick Broadcaster
 * ============================================
 * Uses ESP-NOW (see earlier note on why BleGamepad can't link two
 * ESP32s directly). Stick smoothing/deadzone logic is unchanged from
 * the original sketch.
 *
 * ARM SWITCH / AUX CHANNELS:
 * Serial Monitor commands:
 *  - "arm" / "disarm"
 *  - "calibrate" 
 *  - "aux1" through "aux14" (typing toggles the channel state ON/OFF)
 * 
 * AUX channels are sent as int16_t full-scale values (-32767 or 32767)
 * to perfectly mimic physical 2-position switches in Betaflight.
 *
 * AXIS RANGE: confirmed the ADC hits the true 0-4095 range at both
 * stick extremes, so mapping is fixed against those bounds rather
 * than calibrated. The earlier gap (throttle % capping below 100% at
 * full stick) was the smoothing filter's asymptotic lag -- it chases
 * the raw value but never mathematically reaches it, so a stick held
 * at its mechanical stop could still read a few counts short at any
 * given instant. ENDPOINT_SNAP_MARGIN below snaps anything within a
 * few raw counts of 0 or 4095 to a clean -32767/32767 to cover that.
 *
 * THROTTLE (right stick Y): spring-centered. Center = 0%, only the
 * upward half of travel adds throttle, downward half stays at 0%.
 * THROTTLE_MULT is flipped relative to the other axes to make "up"
 * actually mean "more throttle."
 */

#include <Arduino.h>
#include <esp_now.h>
#include <WiFi.h>
#include <esp_mac.h>
#include <Preferences.h>
#include <BleGamepad.h>

// ================= MODE SWITCH (added) =================
// Serial Monitor: "sim" = Bluetooth gamepad (your original sim code),
// "web" = Bluetooth gamepad laid out for PROPWASH / browser sims,
// "drone" = ESP-NOW (your original transmitter code). Remembered after power-off.
// LED GPIO2: solid = drone, slow blink = sim, fast blink = web.
Preferences prefs;
int mode = 0;   // 0 = drone, 1 = sim, 2 = web (PROPWASH / browser sims)
#define LED_PIN 2

// ================= SIM MODE: Bluetooth gamepad =================
// Bluetooth setup from your sim sketch; stick routing in the SIM LOOP patch panel below.
BleGamepad* bleGamepad;

// Smoothing state, one per pin (rest readings from your original code)
float simSmooth32 = 1856;
float simSmooth33 = 1872;
float simSmooth34 = 1898;
float simSmooth35 = 1859;

const float SIM_SMOOTHING = 0.2; 
const int SIM_DEADZONE = 3200;   // raise for bigger, lower for smaller

int simProcessAxis(int raw, int center) {
  int val;
  if (raw < center) {
    val = map(raw, 0, center, -32767, 0);
  } else {
    val = map(raw, center, 4095, 0, 32767);
  }
  
  // Deadzone (same as drone mode's STICK_DEADZONE, ~10% of travel)
  if (val > -SIM_DEADZONE && val < SIM_DEADZONE) {
    return 0;
  }
  
  return constrain(val, -32767, 32767);
}

void simSetup() {
  BleGamepadConfiguration config;
  config.setAxesMin(-32767);
  config.setAxesMax(32767);
  
  config.setIncludeXAxis(true);  // Axis 0
  config.setIncludeYAxis(true);  // Axis 1
  config.setIncludeZAxis(true);  // Axis 2
  config.setIncludeRxAxis(true); // Axis 3 (Throttle)
  
  config.setIncludeRyAxis(false); 
  config.setIncludeRzAxis(false); 
  config.setIncludeSlider1(false);
  config.setIncludeSlider2(false);
  
  config.setButtonCount(1); 
  config.setHatSwitchCount(0);
  
  bleGamepad = new BleGamepad("FPV_Controller", "Daniel", 100);
  bleGamepad->begin(&config);
}

void switchMode(int want) {
  prefs.putInt("mode", want);
  if (want == 0) Serial.println(">> DRONE mode, restarting");
  else if (want == 1) Serial.println(">> SIM mode, restarting");
  else Serial.println(">> WEB mode, restarting");
  delay(200);
  ESP.restart();
}

void updateLed() {
  if (mode == 0) digitalWrite(LED_PIN, HIGH);              // drone = solid
  else if (mode == 1) digitalWrite(LED_PIN, (millis() / 500) % 2);   // sim = slow blink
  else digitalWrite(LED_PIN, (millis() / 125) % 2);        // web = fast blink
}
// ================= DRONE MODE: your original V3 code below =================


// ---- PEER MAC ADDRESS ----
uint8_t FC_MAC[] = {0x70, 0x4B, 0xCA, 0x4E, 0x36, 0x34};

typedef struct __attribute__((packed)) {
  int16_t roll;
  int16_t pitch;
  int16_t yaw;
  int16_t throttle;
  int16_t aux[14];           // Added: 14 AUX channels, populated with -32767/32767
  uint32_t seq;
} StickPacket;
// Must match the receiver's StickPacket exactly: it drops any packet that isn't 40 bytes.
static_assert(sizeof(StickPacket) == 40, "StickPacket must match the receiver (40 bytes)");

StickPacket packet;
uint32_t seqCounter = 0;

bool calibrateFlag = false;
unsigned long calibrateFlagSetAt = 0;
#define CALIBRATE_HOLD_MS 1000  // long enough for the receiver to catch the edge
                                  // even through a dropped packet or two

// --- Per-axis config: which physical pin, its rest-position ADC
//     reading. Order kept consistent with the original sketch's pin
//     assignment (smooth32 reads pin 35, smooth33 reads pin 34, etc.).
struct AxisCal {
  uint8_t pin;
  int center;
};

AxisCal axisYaw       = {35, 1856};  // -> smooth32 -> p32 -> yaw
AxisCal axisThrottle  = {34, 1872};  // -> smooth33 -> p33 -> throttle
AxisCal axisRoll      = {33, 1898};  // -> smooth34 -> p34 -> roll
AxisCal axisPitch     = {32, 1859};  // -> smooth35 -> p35 -> pitch

float smooth32 = 1856, smooth33 = 1872, smooth34 = 1898, smooth35 = 1859;
const float SMOOTHING = 0.2;

const int ROLL_MULT = -1;
const int PITCH_MULT = 1;
const int YAW_MULT = -1;
const int THROTTLE_MULT = 1;  // flipped relative to the others: stick up = more throttle

// Confirmed ADC range is the full 0-4095. ENDPOINT_SNAP_MARGIN guards
// against the smoothing filter's asymptotic lag -- it approaches the
// true raw value but never mathematically reaches it, so a stick held
// right at its mechanical stop could still read a few counts under
// 4095 (or over 0) at any given instant. Anything within this margin
// of the true extreme snaps to full-scale output instead of falling
// a little short.
#define ADC_MIN 0
#define ADC_MAX 4095
#define ENDPOINT_SNAP_MARGIN 40

#define STICK_DEADZONE 3200  // widened from 1800 -- ~9.8% of full range instead of ~5.5%

int processAxis(int raw, const AxisCal &cal) {
  if (raw <= ADC_MIN + ENDPOINT_SNAP_MARGIN) return -32767;
  if (raw >= ADC_MAX - ENDPOINT_SNAP_MARGIN) return 32767;

  int val;
  if (raw < cal.center) {
    val = map(raw, ADC_MIN, cal.center, -32767, 0);
  } else {
    val = map(raw, cal.center, ADC_MAX, 0, 32767);
  }
  if (val > -STICK_DEADZONE && val < STICK_DEADZONE) return 0;  // deadzone
  return constrain(val, -32767, 32767);
}

// ================= SIM LOOP =================
// PATCH PANEL: which pin feeds which sim axis, and its direction (1 or -1).
// If an axis moves backwards, flip its _DIR. If two axes are swapped, swap the pin numbers.
// Confirmed in sim: matches drone mode exactly (same pins, same directions).
#define SIM_THROTTLE_PIN 34   // confirmed
#define SIM_YAW_PIN      33   // confirmed
#define SIM_ROLL_PIN     32   // swapped with pitch
#define SIM_PITCH_PIN    35   // swapped with roll
const int SIM_THROTTLE_DIR = 1;   // stick up = more throttle
const int SIM_YAW_DIR      = -1;
const int SIM_ROLL_DIR     = -1;  // direction moved with pin 32
const int SIM_PITCH_DIR    = 1;   // direction moved with pin 35

// WEB MODE (PROPWASH): extra direction flips on top of the ones above.
// Browsers count "stick up" as negative, so if an axis is backwards there, flip it here.
const int WEB_THROTTLE_DIR = 1;
const int WEB_YAW_DIR      = 1;
const int WEB_ROLL_DIR     = 1;
const int WEB_PITCH_DIR    = 1;

int simCenter(int pin) {   // rest readings from your original code
  if (pin == 32) return 1856;
  if (pin == 33) return 1872;
  if (pin == 34) return 1898;
  return 1859;             // pin 35
}

void simLoop() {
  if (bleGamepad->isConnected()) {
    int raw32 = analogRead(32), raw33 = analogRead(33), raw34 = analogRead(34), raw35 = analogRead(35);
    simSmooth32 = (simSmooth32 * (1.0 - SIM_SMOOTHING)) + (raw32 * SIM_SMOOTHING);
    simSmooth33 = (simSmooth33 * (1.0 - SIM_SMOOTHING)) + (raw33 * SIM_SMOOTHING);
    simSmooth34 = (simSmooth34 * (1.0 - SIM_SMOOTHING)) + (raw34 * SIM_SMOOTHING);
    simSmooth35 = (simSmooth35 * (1.0 - SIM_SMOOTHING)) + (raw35 * SIM_SMOOTHING);

    float sm[4] = {simSmooth32, simSmooth33, simSmooth34, simSmooth35};   // index = pin - 32
    int roll     = simProcessAxis((int)sm[SIM_ROLL_PIN - 32],     simCenter(SIM_ROLL_PIN))     * SIM_ROLL_DIR;
    int pitch    = simProcessAxis((int)sm[SIM_PITCH_PIN - 32],    simCenter(SIM_PITCH_PIN))    * SIM_PITCH_DIR;
    int yaw      = simProcessAxis((int)sm[SIM_YAW_PIN - 32],      simCenter(SIM_YAW_PIN))      * SIM_YAW_DIR;
    int thrStick = simProcessAxis((int)sm[SIM_THROTTLE_PIN - 32], simCenter(SIM_THROTTLE_PIN)) * SIM_THROTTLE_DIR;

    int throttle;
    if (mode == 2) {
      // WEB: plain centred throttle. PROPWASH Angle mode: centre = hover, up = climb, down = descend.
      throttle = thrStick * WEB_THROTTLE_DIR;
      yaw   *= WEB_YAW_DIR;
      roll  *= WEB_ROLL_DIR;
      pitch *= WEB_PITCH_DIR;
      // PROPWASH tested: X slot = yaw, Y slot = roll, Z slot = pitch, Rx slot = throttle
      // setHIDAxes order is x, y, z, rZ, rX, ...
      bleGamepad->setHIDAxes(yaw, roll, pitch, 0, throttle, 0, 0, 0);
    } else {
      // Spring-centered throttle, same idea as drone mode: stick center = 0% throttle,
      // only the upward half adds throttle. Sim expects -32767 = 0%, 32767 = 100%.
      int upHalf = constrain(thrStick, 0, 32767);
      throttle = (int)((long)upHalf * 2 - 32767);

      // Gamepad axes: X = yaw, Y = throttle (throttle stick), Z = roll, Rx = pitch (other stick)
      // setHIDAxes order is x, y, z, rZ, rX, ...
      bleGamepad->setHIDAxes(yaw, throttle, roll, 0, pitch, 0, 0, 0);
    }

    static unsigned long lastSimPrint = 0;
    if (millis() - lastSimPrint > 300) {
      lastSimPrint = millis();
      Serial.printf(mode == 2 ? "WEB yaw=%d thr=%d roll=%d pitch=%d | raw 32=%d 33=%d 34=%d 35=%d\n"
                              : "SIM yaw(X)=%d thr(Y)=%d roll(Z)=%d pitch(Rx)=%d | raw 32=%d 33=%d 34=%d 35=%d\n",
                    yaw, throttle, roll, pitch, raw32, raw33, raw34, raw35);
    }
  } else {
    static unsigned long lastWaitPrint = 0;
    if (millis() - lastWaitPrint > 1000) {
      lastWaitPrint = millis();
      Serial.println("SIM waiting for Bluetooth connection...");
    }
  }
  delay(5);
}

// --- Serial-command arm state and AUX switches ---
bool armState = false;
bool auxState[14] = {false}; // Track logical ON/OFF state of each AUX channel
String serialLine = "";

void handleSerialCommand(String cmd) {
  cmd.trim();
  cmd.toLowerCase(); // Makes commands case-insensitive
  
  if (cmd == "arm") {
    armState = true;
    Serial.println(">> ARM requested. (FC still needs throttle at idle to actually arm.)");
  } else if (cmd == "disarm") {
    armState = false;
    Serial.println(">> DISARM requested.");
  } else if (cmd == "sim" || cmd == "drone" || cmd == "web") {   // added
    int want = (cmd == "sim") ? 1 : (cmd == "web") ? 2 : 0;
    if (want == mode) {
      Serial.println(">> Already in that mode.");
    } else if (armState || auxState[0]) {
      Serial.println(">> Disarm first (type 'disarm' and turn AUX1 off).");
    } else {
      switchMode(want);
    }
  } else if (cmd == "calibrate") {
    calibrateFlag = true;
    calibrateFlagSetAt = millis();
    Serial.println(">> Calibrate request queued, sending to FC for the next ~1s. Frame must be flat and disarmed on the FC end.");
  } else if (cmd.startsWith("aux")) {
    int auxNum = cmd.substring(3).toInt();
    if (auxNum >= 1 && auxNum <= 14) {
      int idx = auxNum - 1;
      auxState[idx] = !auxState[idx]; // Toggle boolean state
      Serial.printf(">> AUX%d switch flipped %s\n", auxNum, auxState[idx] ? "ON (High)" : "OFF (Low)");
    } else {
      Serial.println(">> Invalid AUX channel. Use 'aux1' through 'aux14'.");
    }
  } else if (cmd.length() > 0) {
    Serial.println(">> Unknown command. Try 'arm', 'disarm', 'calibrate', or 'aux1'...'aux14'.");
  }
}

void onDataSent(const uint8_t *mac, esp_now_send_status_t status) {
  // Optional: LED for link health. Not required for control logic.
}

void setup() {
  Serial.begin(115200);
  delay(500);

  // --- added: mode select ---
  prefs.begin("ctrl", false);
  mode = prefs.getInt("mode", 0);
  pinMode(LED_PIN, OUTPUT);
  if (mode == 1 || mode == 2) {
    simSetup();
    Serial.println(mode == 1 ? "SIM mode. Type 'drone' or 'web' to switch."
                             : "WEB mode (PROPWASH). Type 'drone' or 'sim' to switch.");
    return;
  }

  // Heat reduction: the WiFi radio (used by ESP-NOW) running at default
  // max TX power is typically the single biggest heat source on an
  // ESP32 -- full power isn't needed for a transmitter this close to
  // its receiver. Lowering CPU clock speed also cuts power draw, since
  // this loop doesn't need 240MHz for a simple 100Hz read-and-send.
  // If it's still uncomfortably hot after this (not just "noticeably
  // warm," which is normal for continuous WiFi use), that likely points
  // to a hardware issue -- a marginal regulator or partial short --
  // that no software change will fix.
  setCpuFrequencyMhz(80);

  WiFi.mode(WIFI_STA);
  delay(100);  // let the WiFi driver settle -- WiFi.macAddress() called too soon
               // after WiFi.mode() can return 00:00:00:00:00:00
  WiFi.setTxPower(WIFI_POWER_7dBm);  // down from default ~19.5dBm max -- plenty
                                       // for a handheld transmitter at close range.
                                       // Raise this (see WIFI_POWER_* options) if
                                       // you need more range and heat isn't the
                                       // bigger concern.
  uint8_t mac[6];
  esp_read_mac(mac, ESP_MAC_WIFI_STA);  // reads the eFuse-burned MAC directly, reliable regardless of driver init timing
  Serial.printf("Transmitter MAC (for reference): %02X:%02X:%02X:%02X:%02X:%02X\n",
                mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);

  if (esp_now_init() != ESP_OK) {
    Serial.println("ESP-NOW init failed");
    while (1) delay(1000);
  }
  // esp_now_register_send_cb(onDataSent);  // off: callback is empty, newer ESP32 cores reject this format

  esp_now_peer_info_t peerInfo = {};
  memcpy(peerInfo.peer_addr, FC_MAC, 6);
  peerInfo.channel = 0;
  peerInfo.encrypt = false;
  if (esp_now_add_peer(&peerInfo) != ESP_OK) {
    Serial.println("Failed to add FC as ESP-NOW peer -- check FC_MAC");
    while (1) delay(1000);
  }

  Serial.println("Transmitter ready. Commands: 'arm', 'disarm', 'calibrate', 'aux1'...'aux14'.");
}

void loop() {
  // --- added: mode select ---
  updateLed();
  if (mode == 1 || mode == 2) {
    while (Serial.available() > 0) {
      char c = Serial.read();
      if (c == '\n' || c == '\r') {
        if (serialLine.length() > 0) {
          handleSerialCommand(serialLine);
          serialLine = "";
        }
      } else {
        serialLine += c;
      }
    }
    simLoop();
    return;
  }
  while (Serial.available() > 0) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (serialLine.length() > 0) {
        handleSerialCommand(serialLine);
        serialLine = "";
      }
    } else {
      serialLine += c;
    }
  }

  smooth32 = (smooth32 * (1.0 - SMOOTHING)) + (analogRead(axisYaw.pin) * SMOOTHING);
  smooth33 = (smooth33 * (1.0 - SMOOTHING)) + (analogRead(axisThrottle.pin) * SMOOTHING);
  smooth34 = (smooth34 * (1.0 - SMOOTHING)) + (analogRead(axisRoll.pin) * SMOOTHING);
  smooth35 = (smooth35 * (1.0 - SMOOTHING)) + (analogRead(axisPitch.pin) * SMOOTHING);

  int p32 = processAxis((int)smooth32, axisYaw);
  int p33 = processAxis((int)smooth33, axisThrottle);
  int p34 = processAxis((int)smooth34, axisRoll);
  int p35 = processAxis((int)smooth35, axisPitch);

  if (calibrateFlag && millis() - calibrateFlagSetAt > CALIBRATE_HOLD_MS) {
    calibrateFlag = false;
  }

  // --- AXIS ASSIGNMENT (unchanged patch panel) ---
  // Reassigned based on empirical stick testing (comments previously
  // assumed a physical layout that didn't match reality):
  // Multipliers applied HERE, at final assignment, not at the raw pin
  // stage above -- this is what makes each *_MULT constant's name
  // permanently match what it actually affects, regardless of which
  // physical pin feeds which axis. If wiring changes again later, only
  // the p34/p33/p35/p32 routing below needs to change, never the mults.
  packet.yaw = p34 * YAW_MULT;             // Left stick X
  packet.throttle = p33 * THROTTLE_MULT;   // Left stick Y (confirmed correct)
  packet.roll = p35 * ROLL_MULT;           // Right stick X
  packet.pitch = p32 * PITCH_MULT;         // Right stick Y
  
  // Map logical boolean state to Betaflight endpoints (-32767 = Min/OFF, 32767 = Max/ON)
  for (int i = 0; i < 14; i++) {
    packet.aux[i] = auxState[i] ? 32767 : -32767;
  }

  packet.seq = seqCounter++;

  esp_now_send(FC_MAC, (uint8_t *)&packet, sizeof(packet));

  static unsigned long lastPrint = 0;
  if (millis() - lastPrint > 200) {
    lastPrint = millis();
    // Spring-centered stick: center (0) = zero throttle, only the upward
    // half of travel (0..32767) adds throttle. Roll/pitch/yaw are
    // symmetric around center, shown as -100..100% of full deflection.
    float throttlePercent = (constrain(packet.throttle, (int16_t)0, (int16_t)32767) / 32767.0f) * 100.0f;
    float rollPercent = (packet.roll / 32767.0f) * 100.0f;
    float pitchPercent = (packet.pitch / 32767.0f) * 100.0f;
    float yawPercent = (packet.yaw / 32767.0f) * 100.0f;
    
    Serial.printf("arm=%d  roll=%.1f%%  pitch=%.1f%%  yaw=%.1f%%  throttle=%.1f%% | AUX ON:[ ",
                  armState, rollPercent, pitchPercent, yawPercent, throttlePercent);
    
    // Print active switches dynamically
    bool anyAuxOn = false;
    for (int i = 0; i < 14; i++) {
        if (auxState[i]) {
            Serial.printf("%d ", i + 1);
            anyAuxOn = true;
        }
    }
    if (!anyAuxOn) Serial.print("none ");
    Serial.println("] (raw stick %, not ESC-limited)");
  }

  delay(10);  // 100Hz send rate
}