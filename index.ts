Bun.serve({
  port: process.env.PORT || 3000,

  async fetch(req) {
    const url = new URL(req.url);

    if (req.method === "POST" && url.pathname === "/log") {
      try {
        const data = await req.json();
        console.log("Received:", data);

        return new Response("OK");
      } catch {
        return new Response("Bad Request", { status: 400 });
      }
    }

    if (url.pathname === "/") {
      return new Response("Server running");
    }

    return new Response("Not Found", { status: 404 });
  },
});
