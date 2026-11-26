// SolarWatch - ESP32 solar / battery energy monitor with load protection
//
// Measures battery voltage and load current with an INA219 sensor, calculates
// power, energy (Wh), battery %, and cost, protects the battery with a relay,
// and shows everything on an LCD and on a phone web page (ESP32 Wi-Fi hotspot).
//
// Board: ESP32 Dev Module.  Libraries: LiquidCrystal I2C (built-in: WiFi, WebServer, Wire)

#include <WiFi.h>
#include <WebServer.h>
#include <Wire.h>
#include <LiquidCrystal_I2C.h>
#include "energy_logic.h"

// ---------------- Pins & settings ----------------
const int PIN_RELAY  = 26;   // relay module IN pin (switches the load)
const int PIN_BUZZER = 27;   // active buzzer
const int PIN_RESET  = 14;   // push button to GND (resets an overcurrent trip)
const bool RELAY_ACTIVE_LOW = true;  // most cheap relay modules switch ON with LOW

const uint8_t INA219_ADDR = 0x40;    // I2C address of the INA219 module
const float   SHUNT_OHMS  = 0.1;     // the R100 resistor on the INA219 module
const float   PRICE_PER_KWH = 8.0;   // electricity price in rupees per unit

const char* AP_NAME = "SolarWatch";  // Wi-Fi hotspot name
const char* AP_PASS = "solar1234";   // at least 8 characters

LiquidCrystal_I2C lcd(0x27, 16, 2);
WebServer server(80);
EnergyMeter meter;
LoadProtector protector;

float volts = 0, amps = 0;
unsigned long lastReadMs = 0;

// ---------------- INA219: read a 16-bit register over I2C ----------------
// Datasheet: register 0x01 = shunt voltage (LSB 10 uV), 0x02 = bus voltage (LSB 4 mV, shifted by 3)
int16_t inaRead(uint8_t reg) {
  Wire.beginTransmission(INA219_ADDR);
  Wire.write(reg);                     // tell the chip which register we want
  Wire.endTransmission();
  Wire.requestFrom(INA219_ADDR, (uint8_t)2);
  int16_t value = (Wire.read() << 8) | Wire.read();   // high byte first
  return value;
}

float readBusVolts()  { return ((uint16_t)inaRead(0x02) >> 3) * 0.004f; }
float readShuntVolts() { return inaRead(0x01) * 0.00001f; }
float readAmps()      { return readShuntVolts() / SHUNT_OHMS; }   // Ohm's law: I = V / R

void setRelay(bool on) {
  digitalWrite(PIN_RELAY, (on ^ RELAY_ACTIVE_LOW) ? HIGH : LOW);
}

void beep(int times) {
  for (int i = 0; i < times; i++) {
    digitalWrite(PIN_BUZZER, HIGH); delay(120);
    digitalWrite(PIN_BUZZER, LOW);  delay(120);
  }
}

// ---------------- Web page (phone dashboard) ----------------
const char PAGE[] PROGMEM = R"HTML(
<!doctype html><html><head><meta name="viewport" content="width=device-width,initial-scale=1">
<title>SolarWatch</title><style>
body{font-family:system-ui;margin:0;background:#0f172a;color:#e2e8f0}
h1{font-size:20px;padding:14px 16px;margin:0;background:#1e293b}
.grid{display:grid;grid-template-columns:1fr 1fr;gap:10px;padding:12px}
.card{background:#1e293b;border-radius:10px;padding:12px}
.k{color:#94a3b8;font-size:12px}.v{font-size:26px;font-weight:600}
#state{grid-column:1/-1;font-size:18px;font-weight:600}
button{grid-column:1/-1;padding:12px;font-size:16px;border:0;border-radius:8px;background:#f59e0b}
</style></head><body><h1>SolarWatch</h1><div class="grid">
<div class="card"><div class="k">Voltage</div><div class="v" id="v">-</div></div>
<div class="card"><div class="k">Current</div><div class="v" id="a">-</div></div>
<div class="card"><div class="k">Power</div><div class="v" id="w">-</div></div>
<div class="card"><div class="k">Battery</div><div class="v" id="b">-</div></div>
<div class="card"><div class="k">Energy used</div><div class="v" id="e">-</div></div>
<div class="card"><div class="k">Cost</div><div class="v" id="c">-</div></div>
<div class="card" id="state">-</div>
<button onclick="fetch('/reset',{method:'POST'})">Reset overcurrent trip</button>
</div><script>
async function tick(){try{const d=await (await fetch('/api')).json();
v.textContent=d.volts.toFixed(2)+' V';a.textContent=d.amps.toFixed(2)+' A';
w.textContent=d.watts.toFixed(1)+' W';b.textContent=d.battery+' %';
e.textContent=d.wh.toFixed(2)+' Wh';c.textContent='Rs '+d.cost.toFixed(3);
state.textContent='Load: '+d.state;state.style.color=d.state=='ON'?'#4ade80':'#f87171';}catch(e){}}
setInterval(tick,1000);tick();
</script></body></html>)HTML";

void handleApi() {
  char json[256];
  snprintf(json, sizeof json,
           "{\"volts\":%.3f,\"amps\":%.3f,\"watts\":%.2f,\"battery\":%d,\"wh\":%.4f,"
           "\"peak_w\":%.2f,\"cost\":%.4f,\"state\":\"%s\"}",
           volts, amps, volts * amps, batteryPercent(volts), meter.energy_wh,
           meter.peak_w, meter.cost(PRICE_PER_KWH), loadStateName(protector.state));
  server.send(200, "application/json", json);
}

void handleReset() {
  protector.reset();
  server.send(200, "text/plain", "ok");
}

// ---------------- setup / loop ----------------
void setup() {
  Serial.begin(115200);
  pinMode(PIN_RELAY, OUTPUT);
  pinMode(PIN_BUZZER, OUTPUT);
  pinMode(PIN_RESET, INPUT_PULLUP);
  setRelay(true);

  Wire.begin(21, 22);           // SDA, SCL
  lcd.init();
  lcd.backlight();
  lcd.print("SolarWatch");

  WiFi.softAP(AP_NAME, AP_PASS);   // ESP32 creates its own Wi-Fi network
  server.on("/", []() { server.send_P(200, "text/html", PAGE); });
  server.on("/api", handleApi);
  server.on("/reset", HTTP_POST, handleReset);
  server.begin();
  Serial.print("Open http://");
  Serial.println(WiFi.softAPIP());   // usually 192.168.4.1
  lastReadMs = millis();
}

void loop() {
  server.handleClient();   // answer phone requests (never blocks)

  if (digitalRead(PIN_RESET) == LOW) protector.reset();

  unsigned long now = millis();
  if (now - lastReadMs >= 1000) {          // once per second, without delay()
    double dt = (now - lastReadMs) / 1000.0;
    lastReadMs = now;

    volts = readBusVolts() + readShuntVolts();
    amps = readAmps();
    meter.add(volts, amps, dt);

    LoadState before = protector.state;
    LoadState after = protector.update(volts, amps);
    setRelay(protector.relayOn());
    if (after != before && after != LoadState::ON) beep(3);   // warn when the load is cut

    lcd.setCursor(0, 0);
    lcd.printf("%5.2fV %5.2fA   ", volts, amps);
    lcd.setCursor(0, 1);
    lcd.printf("%3d%% %6.2fWh  ", batteryPercent(volts), meter.energy_wh);

    Serial.printf("V=%.2f I=%.3f P=%.2fW E=%.3fWh bat=%d%% load=%s\n", volts, amps,
                  volts * amps, meter.energy_wh, batteryPercent(volts), loadStateName(after));
  }
}
