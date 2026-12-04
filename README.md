# Motorcycle Blackbox live test

Bench prototype for Arduino Nano ESP32 + Adafruit LSM6DSOX + SPI SD reader.
Includes an offline browser dashboard embedded in the sketch. No laptop software,
router, cloud service, or internet connection is required during the demo.

## Wiring (disconnect USB before changing connections)

Keep the SD reader wiring that passed the read/write test:

| SD reader | Nano ESP32 |
|---|---|
| VCC | VBUS (USB 5 V, as tested with your module) |
| GND | GND |
| CS | D10 |
| MOSI / DI | D11 |
| MISO / DO | D12 |
| SCK / CLK | D13 |

Rewire the Adafruit LSM6DSOX from SPI to I2C:

| Sensor | Nano ESP32 |
|---|---|
| VIN | 3V3 |
| GND | GND |
| SDA | A4 |
| SCL | A5 |
| CS | Leave disconnected (Adafruit breakout has a pull-up) |
| SDO, INT1, INT2 | Leave disconnected |

Remove the sensor's old SPI wires. Both modules share GND. Use short wires.
These instructions assume the Adafruit breakout, not a bare sensor chip.
Nano GPIO signals are 3.3 V only. The reader's tested 5 V supply does not make
the Nano's signal pins 5 V tolerant; verify a replacement reader's logic levels.
VBUS supplies 5 V while USB is connected. For this test use USB power or a USB
power bank. A later vehicle supply needs a suitable regulated power circuit.

## Install and upload

1. In Arduino IDE select Arduino Nano ESP32 and its USB port.
2. In Library Manager install **Adafruit LSM6DS** and accept its dependencies
   (Adafruit BusIO and Adafruit Unified Sensor).
3. Install **WebSockets by Markus Sattler (Links2004)**. This supplies
   WebSocketsServer.h; do not select ArduinoWebsockets instead.
4. WiFi, WebServer, Wire, SPI, and SD come from the ESP32 board package.
5. Put a FAT32 card in the reader. Open BlackboxLive.ino from this folder and upload.
6. Open Serial Monitor at 115200 baud and press reset. Expect a new CSV filename
   and the Wi-Fi network/address. Failures also appear here.

## Laptop demonstration

1. Connect laptop Wi-Fi to **Motorcycle-Blackbox**.
2. Password: **Blackbox123** (change AP_PASSWORD before wider use).
3. Accept staying connected even if Windows says "No internet".
4. Open **http://192.168.4.1** directly in a browser address bar.
5. Move the sensor by hand. The two graphs show acceleration (m/s²) and angular
   velocity (degrees/second). Checkboxes hide/show X/Y/Z.
6. Pause display freezes graphs only. SD logging continues. Clear graphs only
   clears browser history. The browser automatically reconnects after a link drop.
7. Click **Stop recording**, confirm, and wait for "Log closed". Then power off
   before removing the SD card. Reset starts a new log with a new filename.

The dashboard uses WebSockets on port 81 and HTTP on port 80. All graph code is
embedded, with no CDN dependencies. Start with one browser tab/client.

## Data and limitations

- New file each boot: LOG0001.csv, LOG0002.csv, etc.; existing logs are preserved.
- Columns: time_ms, ax_m_s2, ay_m_s2, az_m_s2, gx_deg_s, gy_deg_s, gz_deg_s.
- time_ms is milliseconds since Nano boot, not a calendar timestamp.
- Sensor output rate is 104 Hz; software reads target 50 Hz and streams the
  latest reading at 10 Hz. The display shows a 30-second window, not every SD row.
- SD writes are buffered, flushed about once per second, and closed on Stop.
  Power loss can lose recent data or damage a file; flush is not a power-fail guarantee.
- Network and SD calls can block. This is best-effort timing, not a validated crash
  recorder. Actual timestamps and a missed-slot counter expose timing gaps.
- A lost laptop connection does not intentionally stop recording. Slow network
  clients or SD cards can still affect sample timing.
- SD initialization/write failures leave live display available; there is no
  automatic SD restart. Fix the problem and reset.
- At rest, acceleration magnitude should be roughly 9.81 m/s² and gyro readings
  near zero (with bias/noise). Acceleration includes gravity. No calibration,
  sensor fusion, lean angle, speed, GPS, or crash detection is implemented.
- Configured ranges: ±8 g and ±1000 degrees/s. Larger inputs clip.
- Nothing has been hardware-tested as a combined system yet. Validate on a bench
  before integrating with the motorcycle. Reset after fixing a missing sensor.

## Quick verification

Move each axis and check both graphs. Stop recording, power off, and confirm the
CSV has plausible readings and increasing timestamps. On the next run, disconnect
laptop Wi-Fi for 10 seconds, reconnect, and check that the CSV kept recording.

## API references

- https://docs.arduino.cc/tutorials/nano-esp32/cheat-sheet/
- https://learn.adafruit.com/lsm6dsox-and-ism330dhc-6-dof-imu/arduino
- https://learn.adafruit.com/lsm6dsox-and-ism330dhc-6-dof-imu/pinouts
- https://github.com/Links2004/arduinoWebSockets
- https://docs.espressif.com/projects/arduino-esp32/en/latest/api/wifi.html
