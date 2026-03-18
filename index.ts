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

// Shared CORS headers so your browser frontend is allowed to fetch data
const corsHeaders = {
  "Access-Control-Allow-Origin": "*", // In production, change "*" to your specific frontend URL
  "Access-Control-Allow-Methods": "GET, POST, OPTIONS",
  "Access-Control-Allow-Headers": "Content-Type",
};

Bun.serve({
  port: process.env.PORT || 3000,

  async fetch(req) {
    const url = new URL(req.url);

    // 1. Handle CORS Preflight requests
    if (req.method === "OPTIONS") {
      return new Response(null, { headers: corsHeaders });
    }

    // Basic landing page
    if (url.pathname === "/" && req.method === "GET") {
      return new Response(Bun.file("index.html"));
    }

    // --- API ROUTES ---

    // 2. Data Ingest (ESP devices POST here)
    if (url.pathname === "/api/logs" && req.method === "POST") {
      try {
        const data = (await req.json()) as Partial<LogPayload>;

        // 1. Validate that all required fields are present and of the correct type
        if (typeof data.temp !== "number" || typeof data.humidity !== "number" || !data.device_id) {
          return new Response("Bad Request: Missing or invalid fields", { 
            status: 400, 
            headers: corsHeaders 
          });
        }

        await pool.query(
          "INSERT INTO logs (temp, humidity, device_id) VALUES ($1, $2, $3)",
          [data.temp, data.humidity, data.device_id]
        );

        return new Response("Saved", { status: 201, headers: corsHeaders });
      } catch (err) {
        console.error(err);
        // 2. Differentiate between a JSON parsing error (400) and a Database error (500)
        if (err instanceof SyntaxError) {
          return new Response("Bad Request: Invalid JSON", { status: 400, headers: corsHeaders });
        }
        return new Response("Internal Server Error", { status: 500, headers: corsHeaders });
      }
    }

    // 3. Data Retrieval (Frontend dashboard GETs from here)
    if (url.pathname === "/api/history" && req.method === "GET") {
      try {
        // Fetch the latest 50 logs. 
        // NOTE: Adjust 'created_at' if your DB timestamp column is named something else!
        const result = await pool.query("SELECT * FROM logs ORDER BY created_at DESC LIMIT 50");
        
        // Bun's Response.json automatically sets the Content-Type to application/json
        return Response.json(result.rows, { headers: corsHeaders });
      } catch (err) {
        console.error(err);
        return new Response("Internal Server Error", { status: 500, headers: corsHeaders });
      }
    }

    // 4. Historical Data Retrieval (Frontend dashboard requests specific timeframes)
    if (url.pathname === "/api/history" && req.method === "GET") {
      try {
        // Extract the "hours" query parameter, default to 24 if not provided
        const hoursParam = url.searchParams.get("hours") || "24";
        const hours = parseInt(hoursParam, 10);

        // Validate the input to ensure it's a valid number and within safe limits (e.g., max 30 days = 720 hours)
        if (isNaN(hours) || hours <= 0 || hours > 720) {
          return new Response("Bad Request: Invalid hours parameter", { status: 400, headers: corsHeaders });
        }

        // Multiply a 1-hour interval by our sanitized variable safely
        const result = await pool.query(
          "SELECT * FROM logs WHERE created_at >= NOW() - interval '1 hour' * $1 ORDER BY created_at DESC", 
          [hours]
        );
        
        return Response.json(result.rows, { headers: corsHeaders });
      } catch (err) {
        console.error(err);
        return new Response("Internal Server Error", { status: 500, headers: corsHeaders });
      }
    }

    // Fallback for unmatched routes
    return new Response("Not Found", { status: 404, headers: corsHeaders });
  },
});
