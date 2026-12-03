# Validation Plan & Evidence Notes

## What is presently evidenced
- The supplied physical prototype photo shows the ultrasonic module mounted on a servo assembly, OLED radar display, buzzer, and indicator LEDs.
- The OLED photograph visibly shows angle around 170°, distance around 25.5 cm, and `MPU:OK`.
- These are photo observations only; they do not establish calibrated range accuracy, repeatability, alert behavior across boundaries, or continuous serial streaming.

## Recommended controlled tests
| Test | Procedure | Record |
|---|---|---|
| Range accuracy | Put a flat target at 5, 10, 20, 30, 50, 100, 150 cm; repeat each measurement at least 10 times against a ruler | Reference, readings, mean error, spread |
| Angular repeatability | Check positions 0°, 45°, 90°, 135°, 180° with a protractor or marked fixture | commanded and measured angle |
| Zone transitions | Slowly cross 10 cm and 30 cm boundaries | LED, buzzer, and speech transition |
| Motion response | Compare gentle movement, intentional shake, and rotation | triggers, misses, false alarms |
| Serial stability | Run the desktop app for at least 5 minutes | packet gaps, disconnects, stale readings |
| Persistence | Observe a target, remove it, test PERSIST/MAX HOLD, clear, and power-cycle | dot retention and clearing behavior |
| Desktop voice | Trigger zone events with optional speech enabled | spoken phrase, delay, host voice availability |

Leave the test table blank until actual measurements are taken. Do not present planned tests as completed results.

## Scope / limitations
- The ultrasonic module measures one bearing at a time; it is not simultaneous multi-target tracking.
- Retained scan points are stored in RAM and disappear after reset/power loss.
- The dashboard is a visualization and event monitor, not a servo-control interface in this version.
- The device is an educational prototype, not a certified safety system.
