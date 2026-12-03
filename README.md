<!-- RADARIS dashboard showcase -->
<p align="center">
  <img src="assets/dashboard-screenshot.png" alt="RADARIS live desktop dashboard showing radar sweep, distance readings, and history graph" width="100%">
</p>

# RADARIS
### Motion-Aware Ultrasonic Radar & Monitoring System

<p align="center">
  <img src="assets/prototype-photo.webp" alt="RADARIS physical prototype" width="62%">
</p>

RADARIS is an Arduino-based 180° ultrasonic scanning demonstrator with an OLED interface, configurable proximity alerts, motion-aware response, and a USB-connected Python desktop dashboard.

> **Project status:** Prototype / educational demonstrator. The included source is based on the supplied V4 firmware and desktop application. Range accuracy, continuous serial stability, angle repeatability, and alert transitions should be validated under controlled conditions before being described as measured performance.

## Highlights
- Servo-driven sweep across 0°–180° and back
- HC-SR04 ultrasonic sensing with a 2–200 cm acceptance window
- Three echo samples per scan update; at least two valid samples required
- RED / ORANGE / GREEN proximity zones (default boundaries: 10 cm and 30 cm)
- SSD1306 128×64 OLED radar UI and menu
- MPU6050-compatible accelerometer/gyroscope shake detection
- LEDs and buzzer for local feedback
- LIVE, PERSIST and MAX HOLD display modes (RAM-based history)
- Four-button OLED menu, settings, diagnostics and Pong mini-game
- Python Tkinter dashboard with serial-port selection, radar view, distance history, event log, and optional offline speech

## System overview
The Arduino handles servo movement, ultrasonic sampling, filtering, zone classification, OLED drawing, buttons, local LEDs/buzzer, IMU reads and JSON serial output. The laptop dashboard parses the USB serial stream and visualizes the measurements. Optional speech runs on the laptop.

## Repository structure
```text
RADARIS/
├── firmware/
│   └── RADARIS.ino
├── desktop/
│   └── radaris_dashboard.py
├── docs/
│   ├── WIRING.md
│   ├── VALIDATION.md
│   └── BOM.md
├── assets/
│   ├── dashboard-screenshot.png
│   ├── arduino-uno-wiring-map.png
│   └── prototype-photo.webp
├── requirements.txt
├── LICENSE
└── README.md
```

## Hardware
The pin map is documented in [`docs/WIRING.md`](docs/WIRING.md) and shown in the image below.

![Arduino Uno wiring map](assets/arduino-uno-wiring-map.png)

## Run the desktop app (Windows)
Use Python 3.10+ recommended.

```powershell
cd C:\Users\pc\OneDrive\Desktop
py -m pip install pyserial pyttsx3
py desktop\radaris_dashboard.py
```

If the dashboard file is copied directly to the Desktop as `radar_dashboard.py`, the original launch command is:
```powershell
py radar_dashboard.py
```

1. Connect the Arduino Uno to USB.
2. Close Arduino IDE Serial Monitor / Serial Plotter (they may occupy the COM port).
3. Launch the dashboard.
4. Select the Arduino COM port, press **Refresh** if needed, then **Connect**.
5. Enable voice feedback in the dashboard if desired. `pyttsx3` is optional; serial visualization only needs `pyserial`.

## Arduino firmware setup
1. Install Arduino IDE.
2. Install the **U8g2** library and the built-in **Servo** library.
3. Open `firmware/RADARIS.ino`.
4. Select Arduino Uno (or compatible board) and its port.
5. Upload the sketch.
6. Confirm OLED and IMU status on the device, then connect the desktop dashboard.

## Default behavior
| Feature | Current firmware behavior |
|---|---|
| Sweep | 0°–180° sweep, 2° command increments |
| Distance gate | 2–200 cm |
| Sampling | Three attempts; at least two valid samples accepted |
| RED | Distance ≤ 10 cm |
| ORANGE | 10 cm < distance ≤ 30 cm |
| GREEN | Distance > 30 cm |
| Serial | Newline-delimited JSON at 115200 baud |
| I²C | OLED + MPU6050-compatible module on A4/A5 |
| Retained radar dots | RAM only; reset/power loss clears them |

## Controls
Four buttons are wired to D2–D5 and use `INPUT_PULLUP`: UP, DOWN, SELECT, BACK. Button-to-ground wiring is shown in the wiring guide. Exact actions depend on the active OLED screen; on RADAR, SELECT cycles display modes and UP clears retained dots.

## Bill of materials
See [`docs/BOM.md`](docs/BOM.md). The supplied component list totals **৳1,310**. This is a sum of the prices provided, not a complete project cost estimate; components not present in that list are not assumed to be included.

## Validation and limitations
See [`docs/VALIDATION.md`](docs/VALIDATION.md). The prototype photo shows an OLED reading near 25.5 cm at 170° and MPU:OK; this is a visual observation, not a calibrated accuracy result. Do not claim verified measurement accuracy or uninterrupted live streaming without tests.

- A single ultrasonic sensor measures one direction at a time; this is not simultaneous multi-target tracking.
- PERSIST / MAX HOLD retain bearing-bin values in volatile RAM.
- The desktop application monitors serial data; it does not command servo position in the current implementation.
- Speech depends on host OS voices and speech engine availability.
- This is not a certified safety instrument.

## License
MIT. See [`LICENSE`](LICENSE).
