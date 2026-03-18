import { Pool } from "pg";

const pool = new Pool({
  connectionString: process.env.DATABASE_URL,
  max: 3,
});

interface LogPayload {
  temp: number;
  humidity: number;
  device_id: string;
}

Bun.serve({
  port: process.env.PORT || 3000,

  async fetch(req) {
    const url = new URL(req.url);

    // Basic landing page
    if (url.pathname === "/" && req.method === "GET") {
      return new Response(Bun.file("index.html"));
    }

    if (url.pathname === "/log") {
      if (req.method !== "POST") {
        return new Response("Method Not Allowed", { status: 405 });
      }

      try {
        const data = (await req.json()) as Partial<LogPayload>;

        // 1. Validate that all required fields are present and of the correct type
        if (typeof data.temp !== "number" || typeof data.humidity !== "number" || !data.device_id) {
          return new Response("Bad Request: Missing or invalid fields", { status: 400 });
        }

        await pool.query(
          "INSERT INTO logs (temp, humidity, device_id) VALUES ($1, $2, $3)",
          [data.temp, data.humidity, data.device_id]
        );

        return new Response("Saved", { status: 201 });
      } catch (err) {
        console.error(err);
        // 2. Differentiate between a JSON parsing error (400) and a Database error (500)
        if (err instanceof SyntaxError) {
          return new Response("Bad Request: Invalid JSON", { status: 400 });
        }
        return new Response("Internal Server Error", { status: 500 });
      }
    }

    return new Response("Not Found", { status: 404 });
  },
});
