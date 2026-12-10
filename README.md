# esp-backend

An ingest and history API for ESP microcontroller temperature and humidity sensors. Devices POST readings, and the API buffers them in Redis and writes them to PostgreSQL in batches. A dashboard can read the history back through `GET /api/history`.

## Hardware

The sensor is an outdoor ESP32 with a DHT22 temperature and humidity sensor. It spends most of its time in deep sleep. Once a minute it wakes, powers the DHT22 from a GPIO pin (so the sensor draws nothing while idle), and takes a reading, retrying up to 3 times. It then posts the reading to this API on Render, sends the same reading to a second ESP32 on the LAN that shows it on a small OLED display, and goes back to sleep. A failed read or Wi-Fi connection skips that cycle and goes straight back to sleep, so the radio is never left on.

### Firmware

The Arduino sketches are in [`firmware/`](firmware):

| Sketch | Runs on | Role |
|---|---|---|
| `weather_outdoor` | outdoor ESP32 + DHT22 | wake, read, POST to this API and to the indoor display, sleep |
| `weather_serverF` | indoor ESP32 + SSD1306 OLED | shows the latest reading. It also serves a local Highcharts page over Server-Sent Events and keeps the history on LittleFS |
| `weather_server` | indoor ESP32 | earlier version that kept the history in a RAM ring buffer |

To build one, copy `secrets.example.h` to `secrets.h` in the sketch folder and fill in your Wi-Fi details (and the backend URL for `weather_outdoor`). `secrets.h` is gitignored.

## How it works

```mermaid
flowchart LR
    ESP[ESP sensor] -->|POST /api/logs| API[Bun server]
    API -->|LPUSH| R[(Redis buffer)]
    R -->|batches of 50, or every 5 s| PG[(PostgreSQL)]
    PG -->|GET /api/history| UI[Dashboard]
```

- **Write path never waits on the database.** A reading is validated, pushed to a Redis list, and answered with `202 Accepted`. A flush writes up to 50 readings in one multi-row `INSERT`. It runs once 50 readings are waiting, and on a 5-second timer for partial batches.
- **Survives database outages.** If an insert fails, the batch goes back into Redis, and retries back off exponentially (5 s → 60 s). The buffer is capped at ~1M entries, which is about two years of once-a-minute readings, so Redis memory stays bounded.
- **Input validation**: wrong types, missing fields and malformed JSON get a `400`; `hours` is limited to 1–720.

## API

| Method | Path | Description |
|---|---|---|
| `POST` | `/api/logs` | `{ "temperature": number, "humidity": number, "wake": string }`. `wake` identifies the device. Returns `202` |
| `GET` | `/api/history?hours=N` | Readings from the last N hours (1–720), newest first. Without `hours`, the latest 50 |
| `GET` | `/` | Simple landing page |

## Running it

Requires [Bun](https://bun.sh), PostgreSQL and Redis.

```bash
bun install
psql "$DATABASE_URL" -f schema.sql
DATABASE_URL=postgres://… REDIS_URL=redis://… bun start   # PORT defaults to 3000
bun test
```

## License

[MIT](LICENSE)
