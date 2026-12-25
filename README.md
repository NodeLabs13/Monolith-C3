# MONOLITH-C3 v2.6 — Nether Edition

Open source desk gadget firmware for **ESP32-C3 + SSD1306 128x64 OLED + 4 buttons**: flip clock, virtual pet, live weather, countdown, stopwatch, Wi-Fi radar, animated wallpapers and a captive setup portal.

![Boot](docs/screenshots/00-boot.png)

> The OLED screenshots are rendered in a computer simulator using this firmware's own drawing code, with sample data (time, Wi-Fi, weather). They are not photos of a physical device.

## Hardware

| Component | ESP32-C3 pin |
|---|---|
| OLED SDA | GPIO1 |
| OLED SCL | GPIO0 |
| UP button (U) | GPIO5 |
| DOWN button (D) | GPIO6 |
| LEFT button (L) | GPIO21 |
| RIGHT button (R) | GPIO20 |

Wire each button between its GPIO and **GND** (internal pull-ups are used). The OLED address can be `0x3C` or `0x3D`.

## Installation

1. Install the **Arduino IDE** and add this board URL in *Preferences*:
   `https://raw.githubusercontent.com/espressif/arduino-esp32/gh-pages/package_esp32_index.json`
2. In *Boards Manager*, install **esp32 by Espressif**, version **2.0.9** (the version this firmware was compiled with).
3. In *Library Manager*, install **Adafruit GFX Library**, **Adafruit SSD1306** and **Adafruit BusIO**.
4. Open `MONOLITH-C3/MONOLITH-C3.ino`.
5. Select **ESP32C3 Dev Module** and set **USB CDC On Boot: Enabled**.
6. Upload.

## Wi-Fi and weather setup

1. Open menu **08 // PORTAL SETUP**.
2. Connect your phone to the `MONOLITH-C3` Wi-Fi using the password shown on the OLED.
3. Browse to `http://192.168.4.1`.
4. Sync the time, enter your Wi-Fi details and pick a city.

<img src="docs/screenshots/13-portal-web.png" width="320" alt="Setup portal web page">

## Menus and controls

**Everywhere:** L goes back to the menu. Holding L for 5 seconds performs a factory reset.

### Main menu
U/D to move, R to open.

![Menu](docs/screenshots/01-menu.png)
![Menu, bottom](docs/screenshots/02-menu-bottom.png)

### 01 — Flip Chrono
U/D change time zone · R toggle 12/24 h · hold R to set the time manually.

![Clock](docs/screenshots/03-flip-chrono.png)
![Time editor](docs/screenshots/04-set-time.png)

In the time editor: U/D adjust, R next field, L save.

### 02 — Mochi Pet
U/D change expression · R interact · hold R to toggle AUTO/LOCK.

![Mochi](docs/screenshots/05-mochi-pet.png)

18 expressions:

![Expressions](docs/screenshots/mochi-18-expressions.png)

### 03 — Weather Live
R refresh · U/D preview weather animations. Data from [Open-Meteo](https://open-meteo.com/) (CC BY 4.0, free API for non-commercial use).

![Weather](docs/screenshots/06-weather.png)

### 04 — Countdown
R start/pause · hold R reset · U/D adjust · hold U+D for 2 s to switch minutes/seconds.

![Countdown](docs/screenshots/07-countdown.png)

### 05 — Stopwatch
R start/pause · hold R reset · U records a lap (running) or shows laps (stopped) · D reset (stopped).

![Stopwatch](docs/screenshots/08-stopwatch.png)
![Laps](docs/screenshots/09-stopwatch-laps.png)

### 06 — 2.4G RF Radar
Access point list and load on channels 1–13. R rescans. Dot positions on the radar are decorative, not real directions.

![Radar](docs/screenshots/10-rf-radar.png)

### 07 — Wallpapers
U/D switch · hold R show/hide clock · R extra effect.

![Wallpapers](docs/screenshots/wallpaper-7-modes.png)

### 08 — Portal Setup
![Portal](docs/screenshots/11-portal-setup.png)

### Factory reset
![Reset](docs/screenshots/12-factory-reset.png)

## Security

- The `MONOLITH-C3` access point uses a random 8-digit password shown on the OLED, regenerated every time the portal opens.
- The portal only serves devices connected to that access point.
- The portal uses plain HTTP, and the Wi-Fi password is stored unencrypted in NVS.

## Contributing

Pull requests are welcome. See [CONTRIBUTING.md](CONTRIBUTING.md).

## License

[MIT](LICENSE). The Adafruit libraries and the ESP32 core keep their own licenses.
