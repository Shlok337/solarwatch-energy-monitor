// Unit tests for energy_logic.h - run on a PC:  g++ -std=c++17 -I../firmware/solarwatch test_energy_logic.cpp
#include <cmath>
#include <cstdio>
#include "energy_logic.h"

static int passed = 0, failed = 0;
#define CHECK(cond) do { if (cond) passed++; else { failed++; printf("FAIL line %d: %s\n", __LINE__, #cond); } } while (0)
#define NEAR(a, b, tol) CHECK(std::fabs((a) - (b)) <= (tol))

void test_energy_10_watts_for_one_hour() {
  EnergyMeter m;
  for (int s = 0; s < 3600; s++) m.add(12.0, 10.0 / 12.0, 1.0);   // 12 V x 0.833 A = 10 W, 1 s steps
  NEAR(m.energy_wh, 10.0, 0.001);
  NEAR(m.peak_w, 10.0, 0.001);
  NEAR(m.cost(8.0), 0.08, 0.0001);   // 10 Wh = 0.01 kWh x Rs 8 = Rs 0.08
}

void test_negative_current_ignored() {
  EnergyMeter m;
  m.add(12.0, -0.01, 1.0);
  NEAR(m.energy_wh, 0.0, 1e-12);
}

void test_battery_percent() {
  CHECK(batteryPercent(11.0) == 0);
  CHECK(batteryPercent(11.90) == 0);
  CHECK(batteryPercent(12.24) == 50);
  CHECK(batteryPercent(12.35) == 65);   // 61% of the way from 50% (12.24 V) to 75% (12.42 V) = 65.3 -> 65
  CHECK(batteryPercent(12.70) == 100);
  CHECK(batteryPercent(13.5) == 100);   // while charging the voltage is higher
}

void test_low_battery_cut_and_hysteresis() {
  LoadProtector p;
  CHECK(p.update(12.4, 1.0) == LoadState::ON);
  CHECK(p.update(11.4, 1.0) == LoadState::OFF_LOW_BATTERY);   // below 11.5 V -> cut
  CHECK(!p.relayOn());
  // Load removed, voltage bounces back to 11.8 V: must STAY off (no chatter)
  CHECK(p.update(11.8, 0.0) == LoadState::OFF_LOW_BATTERY);
  CHECK(p.update(12.1, 0.0) == LoadState::OFF_LOW_BATTERY);
  CHECK(p.update(12.3, 0.0) == LoadState::ON);                // charged by the sun -> back on
  CHECK(p.relayOn());
}

void test_overcurrent_needs_3_readings() {
  LoadProtector p;
  CHECK(p.update(12.4, 3.0) == LoadState::ON);   // motor start-up spike: 1 reading
  CHECK(p.update(12.4, 3.0) == LoadState::ON);   // 2 readings
  CHECK(p.update(12.4, 1.0) == LoadState::ON);   // back to normal -> counter resets
  CHECK(p.update(12.4, 3.0) == LoadState::ON);
  CHECK(p.update(12.4, 3.0) == LoadState::ON);
  CHECK(p.update(12.4, 3.0) == LoadState::TRIPPED_OVERCURRENT);   // 3 in a row -> trip
}

void test_trip_latches_until_reset() {
  LoadProtector p;
  for (int i = 0; i < 3; i++) p.update(12.4, 5.0);
  CHECK(p.state == LoadState::TRIPPED_OVERCURRENT);
  CHECK(p.update(12.6, 0.0) == LoadState::TRIPPED_OVERCURRENT);   // fault gone, still tripped
  p.reset();
  CHECK(p.state == LoadState::ON);
  CHECK(p.relayOn());
}

void test_reset_does_not_override_low_battery() {
  LoadProtector p;
  p.update(11.0, 0.5);
  p.reset();   // pressing reset must not reconnect a flat battery
  CHECK(p.state == LoadState::OFF_LOW_BATTERY);
}

int main() {
  test_energy_10_watts_for_one_hour();
  test_negative_current_ignored();
  test_battery_percent();
  test_low_battery_cut_and_hysteresis();
  test_overcurrent_needs_3_readings();
  test_trip_latches_until_reset();
  test_reset_does_not_override_low_battery();
  printf("%d checks passed, %d failed\n", passed, failed);
  return failed ? 1 : 0;
}
