# esp-backend

An ingest and history API for ESP microcontroller temperature and humidity sensors. Devices POST readings, and the API buffers them in Redis and writes them to PostgreSQL in batches. The [esp-frontend](https://github.com/ulicntom/esp-frontend) dashboard reads the history back.

<!-- TODO: one or two sentences on the hardware/setup (which ESP board, which sensor, where it runs) -->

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
