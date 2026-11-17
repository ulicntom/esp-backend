import { Pool } from "pg";
import { RedisClient } from "bun";

const pool = new Pool({
	connectionString: process.env.DATABASE_URL,
	max: 3,
	connectionTimeoutMillis: 5000,
});

pool.on("error", (err) => {
	console.error("Database pool error:", err);
});

const redis = new RedisClient(process.env.REDIS_URL);
const BATCH_SIZE = 50;
const MAX_BUFFER_SIZE = 1051200; // ~120 MB in Redis, holds 2 full years (730 days) of minutely logs on a 512 MB tier
const FLUSH_INTERVAL_MS = 5000;
let isFlushing = false;
let lastDbError = 0;
let dbErrorCooldown = 5000;

export async function flushLogs() {
	if (isFlushing || Date.now() - lastDbError < dbErrorCooldown) return;
	isFlushing = true;

	try {
		const items = await redis.rpop("logs_buffer", BATCH_SIZE);
		if (!items || items.length === 0) {
			isFlushing = false;
			return;
		}

		// Construct a single Bulk INSERT query using map/flatMap
		const logs = items.map(item => JSON.parse(item));
		const values = logs.flatMap(log => [log.temperature, log.humidity, log.wake, log.timestamp]);
		const placeholders = logs.map((_, i) => `($${i * 4 + 1}, $${i * 4 + 2}, $${i * 4 + 3}, $${i * 4 + 4})`).join(", ");
		const query = `INSERT INTO logs (temp, humidity, device_id, created_at) VALUES ${placeholders}`;

		try {
			await pool.query(query, values);
			dbErrorCooldown = 5000;
		} catch (dbErr: any) {
			lastDbError = Date.now();
			dbErrorCooldown = Math.min(dbErrorCooldown * 2, 60000);
			console.error("Database error during flush, pushing items back to Redis:", dbErr?.message || dbErr);
			await redis.lpush("logs_buffer", items[0], ...items.slice(1));
			await redis.ltrim("logs_buffer", 0, MAX_BUFFER_SIZE - 1);
		}
	} catch (err) {
		console.error("Redis buffer flush error:", err);
	} finally {
		isFlushing = false;
	}
}

// Keep the interval as a fallback for incomplete batches (e.g. 49 items sitting idle)
setInterval(flushLogs, FLUSH_INTERVAL_MS);

interface LogPayload {
	temperature: number;
	humidity: number;
	wake: string;
}

// Shared CORS headers so your browser frontend is allowed to fetch data
const corsHeaders = {
	"Access-Control-Allow-Origin": "*", // In production, change "*" to your specific frontend URL
	"Access-Control-Allow-Methods": "GET, POST, OPTIONS",
	"Access-Control-Allow-Headers": "Content-Type",
};

export const server = Bun.serve({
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
				if (typeof data.temperature !== "number" || typeof data.humidity !== "number" || !data.wake) {
					return new Response("Bad Request: Missing or invalid fields", {
						status: 400,
						headers: corsHeaders
					});
				}

				console.log(`[sensor] ${new Date().toISOString()} ${data.wake}: temp=${data.temperature} humidity=${data.humidity}`);
				const listLength = await redis.lpush(
					"logs_buffer",
					JSON.stringify({ temperature: data.temperature, humidity: data.humidity, wake: data.wake, timestamp: new Date().toISOString() })
				);

				if (listLength > MAX_BUFFER_SIZE) {
					await redis.ltrim("logs_buffer", 0, MAX_BUFFER_SIZE - 1);
				}

				if (listLength >= BATCH_SIZE) {
					flushLogs(); // Fire and forget, don't await to keep the response fast
				}

				return new Response("Buffered", { status: 202, headers: corsHeaders });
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
				const hoursParam = url.searchParams.get("hours");

				if (hoursParam) {
					const hours = parseInt(hoursParam, 10);
					if (isNaN(hours) || hours <= 0 || hours > 720) {
						return new Response("Bad Request: Invalid hours parameter", { status: 400, headers: corsHeaders });
					}

					const result = await pool.query(
						"SELECT * FROM logs WHERE created_at >= NOW() - interval '1 hour' * $1 ORDER BY created_at DESC",
						[hours]
					);
					return Response.json(result.rows, { headers: corsHeaders });
				} else {
					// Fetch the latest 50 logs if no hours param is provided
					const result = await pool.query("SELECT * FROM logs ORDER BY created_at DESC LIMIT 50");
					return Response.json(result.rows, { headers: corsHeaders });
				}
			} catch (err) {
				console.error(err);
				return new Response("Internal Server Error", { status: 500, headers: corsHeaders });
			}
		}
			
		// Fallback for unmatched routes
		return new Response("Not Found", { status: 404, headers: corsHeaders });
	},
});
