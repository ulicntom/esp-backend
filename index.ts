import { Pool } from "pg";

const pool = new Pool({
  connectionString: process.env.DATABASE_URL,
});

Bun.serve({
  port: process.env.PORT || 3000,

  async fetch(req) {
    const url = new URL(req.url);

    if (req.method === "POST" && url.pathname === "/log") {
      try {
        const data = await req.json();

        await pool.query(
          "INSERT INTO logs (temp, humidity, device_id) VALUES ($1, $2, $3)",
          [data.temp, data.humidity, data.device_id]
        );

        return new Response("Saved");
      } catch (err) {
        console.error(err);
        return new Response("Error", { status: 500 });
      }
    }

    return new Response("OK");
  },
});
