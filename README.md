# Current-Sensor Based No-Load and Overload/Stall Protection for Induction Motor

**Author:** Sudipto Podder

**Course:** EEE 206 project

An Arduino-based protection system for a 3-phase induction motor. It uses one ACS712 current sensor to detect three abnormal conditions and automatically disconnects the motor's supply through a relay and a contactor:

- **No-load (idle):** current stays very low for a long time
- **Overload:** current stays above full-load value for a sustained period
- **Stall (locked rotor):** current stays at a very high value for a few seconds

The motor is started manually. The system only handles automatic shutoff.

> **Safety warning:** This project connects to 440 V three-phase mains. Mistakes can cause electric shock, fire or motor damage. Do all high-voltage wiring with the supply off, use properly rated cable and terminals, and have it checked by a supervisor before powering on.

## Motor used

| Parameter | Value |
|---|---|
| Type | 3-phase squirrel cage induction motor |
| Power | 0.5 HP |
| Voltage | 440 V |
| Speed | 1400 rpm |

## Components

| Component | Specification | Function |
|---|---|---|
| Arduino Uno | - | Reads the sensor and runs the protection logic |
| ACS712 current sensor | 20 A version (100 mV/A) | Measures motor phase current |
| Relay module | 5 V, single channel, 10 A / 250 V AC | Switches the contactor coil |
| 3-phase contactor | 9-12 A, 220 V AC coil | Connects and disconnects the motor supply |
| MCB | 3-pole, 6 A, C-curve | Circuit protection and manual on/off |
| MOV or RC snubber | 14D471K, or 100 ohm + 0.1 uF (X2) | Absorbs the voltage spike from the contactor coil |

## How it works

1. The ACS712 is wired in series with one motor phase. Its output goes to analog pin A0.
2. The Arduino takes 400 samples, removes the DC offset and calculates the RMS current.
3. The relay is engaged by default, so the contactor stays closed and the motor runs when the MCB is closed.
4. The code checks three conditions:

| Protection | Trigger | Response time |
|---|---|---|
| Anti-idling | Current below idle threshold | Long (set by `IDLE_TIMEOUT_MS`) |
| Overload | Current above overload threshold | Medium (set by `OVERLOAD_CONFIRM_MS`) |
| Anti-stall | Current above stall threshold | Short (set by `STALL_CONFIRM_MS`) |

5. Overload and stall checks are ignored during a short startup grace period, because starting current is naturally high.
6. When a condition is confirmed, the Arduino turns the relay off. The relay de-energizes the contactor coil, and the contactor's spring opens all three phases.

If the Arduino loses power, the relay also opens, so the motor stays off. The system fails to a safe state.

## Wiring

### Low-voltage side

| From | To |
|---|---|
| Arduino 5V | ACS712 VCC, Relay VCC |
| Arduino GND | ACS712 GND, Relay GND |
| ACS712 OUT | Arduino A0 |
| Relay IN | Arduino D8 |

### High-voltage side

| From | To |
|---|---|
| 3-phase mains L1, L2, L3 | MCB inputs |
| MCB outputs | Contactor 1L1, 3L2, 5L3 |
| Contactor 2T1, 4T2, 6T3 | Motor U1, V1, W1 |
| One motor phase wire | Through ACS712 IP+ / IP- (in series) |
| Relay COM | One phase of the 220 V control supply |
| Relay NO | Contactor coil A1 |
| Contactor coil A2 | Neutral |
| MOV / snubber | Across coil terminals A1 and A2 |

The ACS712 must be in series with the motor phase wire. It cannot be connected in parallel like a voltmeter.

## Code

The sketch is in `code/anti_idling_overload_stall_final/`.

Values to tune for your own motor:

| Constant | Meaning |
|---|---|
| `IDLE_CURRENT_THRESHOLD_A` | Slightly above the motor's measured no-load current |
| `OVERLOAD_CURRENT_THRESHOLD_A` | Above normal loaded running current, below stall level |
| `STALL_CURRENT_THRESHOLD_A` | Estimated from rated current x 4 to 7 |
| `IDLE_TIMEOUT_MS`, `OVERLOAD_CONFIRM_MS`, `STALL_CONFIRM_MS` | How long each condition must last before tripping |
| `STARTUP_GRACE_MS` | Must be longer than the motor's starting transient |
| `RELAY_ACTIVE_LOW` | Set to `false` if your relay module works the opposite way |

## Setup and testing

1. Upload the sketch with the Arduino IDE (board: Arduino Uno).
2. Test the control side first: power only the Arduino and relay, with no mains connected. Watch the Serial Monitor and the relay LED.
3. Power the Arduino first, then the mains side, and close the MCB last.
4. Start the motor with no load. Read the no-load current in the Serial Monitor and set the idle threshold.
5. Apply a load with a simple friction (Prony) brake and read the loaded current. Set the overload threshold above it.
6. Do not lock the rotor on purpose to test the stall threshold. Calculate it from the motor's rated current instead.
7. Always start the motor unloaded, then add load gradually.

## Limitations

- Protection depends on software. If the Arduino freezes or loses power, there is no software protection.
- Thresholds must be calibrated for each motor.
- ACS712 readings are noisy at low current.
- This is an academic prototype and is not certified like a commercial motor protection relay.

## Repository structure

```
code/    Arduino sketch
docs/    Project report and presentation
images/  Wiring diagram and photos
```

