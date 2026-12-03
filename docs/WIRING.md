# Wiring & Pin Assignment

This table follows the supplied V4 Arduino source. Confirm board labels, breakout voltage tolerance, and your physical assembly before applying power.

## Arduino Uno pin map

| Uno pin | Connection | Notes |
|---|---|---|
| D2 | UP push button | Button other terminal to GND; `INPUT_PULLUP` |
| D3 | DOWN push button | Button other terminal to GND; `INPUT_PULLUP` |
| D4 | SELECT push button | Button other terminal to GND; `INPUT_PULLUP` |
| D5 | BACK push button | Button other terminal to GND; `INPUT_PULLUP` |
| D6 | Passive buzzer signal | Tone output |
| D7 | Servo signal | Servo power from separate regulated supply recommended |
| D8 | HC-SR04 ECHO | Echo input |
| D9 | HC-SR04 TRIG | Trigger output |
| A0 | Green LED | Active-low output |
| A1 | Orange LED | Active-low output |
| A2 | Red LED | Active-low output |
| A4 | OLED + MPU6050 SDA | Shared I²C bus |
| A5 | OLED + MPU6050 SCL | Shared I²C bus |
| USB / D0–D1 | Laptop serial | 115200 baud |

## Button wiring
Each 2-pin button connects between its assigned digital pin and **GND**. The firmware enables the internal pull-up resistor, so an idle button reads HIGH and a pressed button reads LOW. Do not connect a button to 5V using this configuration.

## I²C modules
The OLED and MPU6050-compatible module share A4 (SDA) and A5 (SCL). Confirm the voltage supported by each breakout; the module's VCC requirement can vary.

## Servo power
A servo can draw current spikes that destabilize the Uno. Use a separate regulated supply appropriate for the servo. Connect the external supply ground to Arduino GND to establish a common reference. Do not assume the Uno's onboard regulator can safely supply the servo load.

## LEDs
Firmware drives the LED outputs active-low. Use an appropriate current-limiting resistor in series with each discrete LED. Verify polarity and resistor values on the assembled circuit.

## Visual pin map
![Arduino Uno wiring map](../assets/arduino-uno-wiring-map.png)

## Connections summary (peripherals)
- HC-SR04: TRIG D9, ECHO D8
- Servo: signal D7
- Buzzer: D6
- Buttons: UP D2, DOWN D3, SELECT D4, BACK D5; each switch to GND
- LEDs: Green A0, Orange A1, Red A2 (active-low)
- OLED + MPU6050: SDA A4, SCL A5
