import { describe, it, expect } from "bun:test";
import { server } from "./index.ts";

describe("POST /api/logs validation", () => {
	it("should reject a request with missing fields", async () => {
		const req = new Request("http://localhost/api/logs", {
			method: "POST",
			body: JSON.stringify({ temperature: 22.5 }), // Missing humidity and wake
		});

		const res = await server.fetch(req);
		expect(res.status).toBe(400);
		expect(await res.text()).toContain("Bad Request: Missing or invalid fields");
	});

	it("should reject a request with 'temp' instead of 'temperature'", async () => {
		const req = new Request("http://localhost/api/logs", {
			method: "POST",
			body: JSON.stringify({ temp: 22.5, humidity: 45.2, wake: "sensor_1" }), 
		});

		const res = await server.fetch(req);
		expect(res.status).toBe(400);
		expect(await res.text()).toContain("Bad Request: Missing or invalid fields");
	});

	it("should reject a request with invalid types", async () => {
		const req = new Request("http://localhost/api/logs", {
			method: "POST",
			body: JSON.stringify({ temperature: "hot", humidity: "very", wake: 123 }), 
		});

		const res = await server.fetch(req);
		expect(res.status).toBe(400);
	});

	it("should reject malformed JSON", async () => {
		const req = new Request("http://localhost/api/logs", {
			method: "POST",
			body: "{ temperature: 22.5, humidity: ", // Broken JSON
		});

		const res = await server.fetch(req);
		expect(res.status).toBe(400);
		expect(await res.text()).toContain("Bad Request: Invalid JSON");
	});
});

describe("GET /api/history validation", () => {
	it("should reject an invalid hours parameter", async () => {
		const req = new Request("http://localhost/api/history?hours=invalid", {
			method: "GET",
		});

		const res = await server.fetch(req);
		expect(res.status).toBe(400);
		expect(await res.text()).toContain("Bad Request: Invalid hours parameter");
	});

	it("should reject an hours parameter that is too large", async () => {
		const req = new Request("http://localhost/api/history?hours=9999", {
			method: "GET",
		});

		const res = await server.fetch(req);
		expect(res.status).toBe(400);
	});
});