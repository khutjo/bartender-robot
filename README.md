# Bartender robot

Snapshot taken 2026-12-01, after the first live demo with real ingredients (the "demo version").

| Folder | What it is |
| --- | --- |
| `firmware/BartenderSystem` | Main firmware, Arduino Mega 2560 + RAMPS 1.4 (gantry, 2 gravity dispensers with 3 taps each, 4 servo optics, LEDs, fan, front button). Board: Arduino Mega 2560. |
| `firmware/BartenderSystem/BartenderBridge` | ESP32-C3 BLE bridge (Nordic UART "Bartender", I2C slave 0x42 to the Mega). |
| `firmware/BartenderSystem/setup_tests` | Wiring test sketches (endstops, steppers, taps, LEDs, BLE). |
| `android/Bartender` | Android control app (Jetpack Compose, landscape). |
| `menu/drinks.json` | Drink menu and slot load-out. |
| `docs/tap-flow-log.html` | Tap flow calibration log. |

Live demo run report and next steps: https://claude.ai/artifact/UmG2pV7mLyQVeX8TbycB3W
