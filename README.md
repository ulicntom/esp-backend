# esp-backend

A small API that collects temperature and humidity readings from an ESP32 sensor and stores them. Readings are buffered in Redis and written to PostgreSQL in batches, so a database outage doesn't lose data.

The sensor is an outdoor ESP32 with a DHT22. It wakes once a minute, sends a reading and goes back to sleep. Its firmware, and a second ESP32 that shows the latest reading on a small OLED display, are in [firmware/](firmware).

Built with Bun and TypeScript.

## Running it

Needs PostgreSQL and Redis.

```bash
bun install
psql "$DATABASE_URL" -f schema.sql
DATABASE_URL=postgres://… REDIS_URL=redis://… bun start
bun test
```

Run with Docker: `docker compose up -d` starts the API with PostgreSQL and Redis on port 3000.

For the firmware, copy `secrets.example.h` to `secrets.h` in a sketch folder and fill in your Wi-Fi details.

## License

[MIT](LICENSE)
