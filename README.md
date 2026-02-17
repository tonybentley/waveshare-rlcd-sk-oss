# SignalK Marine Display for Waveshare ESP32-S3-RLCD-4.2

A configurable marine instrument display that shows real-time data from a [SignalK](https://signalk.org/) server on the Waveshare ESP32-S3-RLCD-4.2 reflective LCD (400x300 pixels).

Uses DSEG7 seven-segment fonts for numeric values and a 2x2 zone layout. All vessel-specific configuration (WiFi, SignalK server, display zones) is stored in a JSON file on the device filesystem — no code changes required.

## Hardware

- **Board:** [Waveshare ESP32-S3-RLCD-4.2](https://docs.waveshare.com/ESP32-S3-RLCD-4.2)
- ESP32-S3 with 8MB PSRAM, 16MB Flash
- 400x300 reflective LCD (no backlight — requires ambient light)
- 18650 battery holder with charging circuit

## Prerequisites

- [PlatformIO](https://platformio.org/) (CLI or VS Code extension)
- A running [SignalK server](https://github.com/SignalK/signalk-server) on your local network
- 2.4GHz WiFi network

## Setup

### 1. Clone the repository

```bash
git clone https://github.com/tonybentley/waveshare-rlcd-sk-oss.git
cd waveshare-rlcd-sk-oss
```

### 2. Create your configuration

```bash
cp data/config.json.example data/config.json
```

### 3. Edit `data/config.json`

Set your WiFi credentials and SignalK server address:

```json
{
  "wifi": {
    "ssid": "MyBoatWiFi",
    "password": "my-password"
  },
  "signalk": {
    "host": "192.168.1.100",
    "port": 3000
  }
}
```

Configure the four display zones with SignalK paths from your server (see [Configuration Reference](#configuration-reference) below).

### 4. Upload the filesystem

This uploads `config.json` to the device's LittleFS partition:

```bash
pio run -e signalk-7seg --target uploadfs --upload-port /dev/cu.usbmodem101
```

### 5. Upload firmware

```bash
pio run -e signalk-7seg --target upload --upload-port /dev/cu.usbmodem101
```

> **Note:** The USB port varies. Check `ls /dev/cu.usbmodem*` for the current port.

## Configuration Reference

All configuration lives in `data/config.json`. The file is never committed to git.

### WiFi

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `wifi.ssid` | string | *required* | WiFi network name (2.4GHz) |
| `wifi.password` | string | *required* | WiFi password |
| `wifi.connectTimeoutMs` | int | 10000 | Connection timeout (ms) |
| `wifi.retryIntervalMs` | int | 30000 | Retry interval after failure (ms) |

### SignalK Server

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `signalk.host` | string | *required* | Server IP address or hostname |
| `signalk.port` | int | 3000 | WebSocket port |

### Display

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `display.updateIntervalMs` | int | 1000 | Screen refresh interval (ms) |
| `display.staleThresholdMs` | int | 60000 | Data staleness threshold (ms) |

### OTA

| Field | Type | Default | Description |
|-------|------|---------|-------------|
| `ota.hostname` | string | `waveshare-rlcd` | mDNS hostname for OTA updates |

### Zones

The display is divided into a 2x2 grid. Each zone is configured in the `zones` array:

| Field | Type | Description |
|-------|------|-------------|
| `position` | string | `top-left`, `top-right`, `bottom-left`, `bottom-right` |
| `title` | string | Label shown above the value (max 15 chars) |
| `template` | string | `single-value` or `dual-value` |
| `paths` | array | 1-2 SignalK paths to display |

Each path object:

| Field | Type | Description |
|-------|------|-------------|
| `signalkPath` | string | Full SignalK path (e.g., `navigation.headingMagnetic`) |
| `unit` | string | Unit label (e.g., `DEG`, `KTS`, `M`, `A`) |
| `conversion` | string | `none`, `ms_to_knots`, or `rad_to_deg` |

## OTA Updates

After the initial USB flash, you can update firmware wirelessly:

```bash
pio run -e signalk-7seg-ota
```

The OTA environment uses `upload_port = waveshare-rlcd.local` by default. If you change `ota.hostname` in `config.json`, update `upload_port` in `platformio.ini` to match:

```ini
; Example: if config.json has "hostname": "my-boat-display"
upload_port = my-boat-display.local
```

> **Important:** After changing `ota.hostname`, you must re-upload the filesystem (`--target uploadfs`) and reboot the device for the new hostname to take effect. The next OTA upload should use the new hostname.

## Finding SignalK Paths

Open your SignalK server's web UI (usually `http://<server-ip>:3000`) and navigate to **Data Browser** to see all available paths and their current values.

### Common SignalK Paths

| Data | SignalK Path | Unit | Conversion |
|------|-------------|------|------------|
| Apparent wind speed | `environment.wind.speedApparent` | KTS | `ms_to_knots` |
| Apparent wind angle | `environment.wind.angleApparent` | DEG | `rad_to_deg` |
| True wind speed | `environment.wind.speedTrue` | KTS | `ms_to_knots` |
| Magnetic heading | `navigation.headingMagnetic` | DEG | `rad_to_deg` |
| Speed over ground | `navigation.speedOverGround` | KTS | `ms_to_knots` |
| Depth below transducer | `environment.depth.belowTransducer` | M | `none` |
| Water temperature | `environment.water.temperature` | K | `none` |
| Battery voltage | `electrical.batteries.0.voltage` | V | `none` |
| Battery current | `electrical.batteries.0.current` | A | `none` |
| Latitude | `navigation.position.latitude` | - | `none` |
| Longitude | `navigation.position.longitude` | - | `none` |

> **Note:** SignalK uses SI units internally. Wind speeds are in m/s (use `ms_to_knots`), angles are in radians (use `rad_to_deg`), and temperatures are in Kelvin.

## Build Notes

### Memory type must be `qio_opi`

The Waveshare board requires `board_build.arduino.memory_type = qio_opi`. Other settings will fail silently or crash. This is already set in `platformio.ini`.

### `ARDUINO_RUNNING_CORE=0` is required

Without this flag, WiFi operations on Core 0 disable the flash cache while display code on Core 1 reads font data from flash, causing a "Cache disabled but cached memory region accessed" panic and boot loop.

### DSEG7 font limitations

The seven-segment font only supports digits `0-9` and delimiters (`. : -`). Characters like `+` will render as garbage. Format strings in zone paths should use numeric-only formats.

### Reflective LCD

The display has no backlight and requires ambient light to be readable. It will appear blank in dark environments.

## Pin Configuration

| Pin | Function |
|-----|----------|
| GPIO 12 | SPI MOSI |
| GPIO 11 | SPI Clock |
| GPIO 5 | Data/Command |
| GPIO 40 | Chip Select |
| GPIO 41 | Reset |
| GPIO 4 | Battery ADC |
| GPIO 18 | KEY button (deep sleep wake) |

## License

[MIT](LICENSE)
