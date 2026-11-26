// energy_logic.h - the "brain" of SolarWatch.
//
// This file has NO Arduino code in it (no pins, no Wire, no WiFi).
// That is on purpose: the same logic runs on the ESP32 AND in unit tests on a PC.
#pragma once

// ---------------------------------------------------------------------------
// 1. Energy meter: power = volts x amps, energy = power x time
// ---------------------------------------------------------------------------
struct EnergyMeter {
  double energy_wh = 0;   // total energy used, in watt-hours
  double peak_w = 0;      // highest power seen

  // Call once per reading. dt_s = seconds since the previous reading.
  void add(double volts, double amps, double dt_s) {
    if (amps < 0) amps = 0;                 // ignore tiny negative noise
    double watts = volts * amps;
    energy_wh += watts * dt_s / 3600.0;     // 3600 seconds in an hour
    if (watts > peak_w) peak_w = watts;
  }

  // Cost in rupees for a given price per kWh (1 kWh = 1000 Wh = 1 "unit").
  double cost(double rupees_per_kwh) const { return energy_wh / 1000.0 * rupees_per_kwh; }
};

// ---------------------------------------------------------------------------
// 2. Battery percentage from voltage (12 V lead-acid battery, at rest)
// ---------------------------------------------------------------------------
// We know a few (voltage, %) points from battery charts and draw straight
// lines between them ("linear interpolation").
inline int batteryPercent(double volts) {
  const double V[] = {11.90, 12.06, 12.24, 12.42, 12.70};
  const int    P[] = {0,     25,    50,    75,    100};
  const int N = 5;

  if (volts <= V[0]) return 0;
  if (volts >= V[N - 1]) return 100;
  for (int i = 0; i < N - 1; i++) {
    if (volts < V[i + 1]) {
      double fraction = (volts - V[i]) / (V[i + 1] - V[i]);   // 0.0 .. 1.0 between two points
      return (int)(P[i] + fraction * (P[i + 1] - P[i]) + 0.5); // +0.5 = round to nearest
    }
  }
  return 100;
}

// ---------------------------------------------------------------------------
// 3. Load protection: decides if the relay should keep the load connected
// ---------------------------------------------------------------------------
enum class LoadState {
  ON,                    // all good, load powered
  OFF_LOW_BATTERY,       // battery too low: load cut to protect the battery
  TRIPPED_OVERCURRENT    // too much current: load cut until a person presses RESET
};

struct LoadProtector {
  // Settings (can be changed)
  double cut_volts = 11.5;        // cut the load below this voltage
  double reconnect_volts = 12.2;  // reconnect only above this voltage (hysteresis)
  double max_amps = 2.0;          // overcurrent limit
  int    over_samples = 3;        // must be over the limit this many readings in a row

  LoadState state = LoadState::ON;
  int over_count = 0;

  LoadState update(double volts, double amps) {
    switch (state) {
      case LoadState::ON:
        // Overcurrent: a motor draws a big current for a moment when it starts
        // ("inrush"). Waiting for 3 readings in a row avoids false trips.
        if (amps > max_amps) over_count++;
        else over_count = 0;

        if (over_count >= over_samples) {
          state = LoadState::TRIPPED_OVERCURRENT;
          over_count = 0;
        } else if (volts < cut_volts) {
          state = LoadState::OFF_LOW_BATTERY;
        }
        break;

      case LoadState::OFF_LOW_BATTERY:
        // When the load is removed, battery voltage "bounces back up" a little.
        // If we reconnected at 11.5 V we would switch ON/OFF/ON/OFF (chatter).
        // So we wait for a clearly higher voltage: 12.2 V.
        if (volts > reconnect_volts) state = LoadState::ON;
        break;

      case LoadState::TRIPPED_OVERCURRENT:
        // Stays off until reset() - a short circuit must be checked by a human.
        break;
    }
    return state;
  }

  void reset() {
    if (state == LoadState::TRIPPED_OVERCURRENT) state = LoadState::ON;
  }

  bool relayOn() const { return state == LoadState::ON; }
};

inline const char* loadStateName(LoadState s) {
  switch (s) {
    case LoadState::ON: return "ON";
    case LoadState::OFF_LOW_BATTERY: return "OFF - LOW BATTERY";
    case LoadState::TRIPPED_OVERCURRENT: return "TRIPPED - OVERCURRENT";
  }
  return "?";
}
