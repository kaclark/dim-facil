// Only cache the local app shell, artwork, and last complete library index.
// Never cache movie streams, byte ranges, or writes.
const cacheName = "dim-shell-2";
const shell = [
  "/",
  "/style.css",
  "/dm.woff2",
  "/bridge.js",
  "/app.wasm",
  "/manifest.json",
  "/icon-192.png",
  "/icon-512.png",
  "/credits.html",
  "/report.html", "/report.css", "/report.wasm", "/report.js", "/launch.jpg",
];
self.addEventListener("install", (event) =>
  event.waitUntil(
    caches
      .open(cacheName)
      .then((cache) => cache.addAll(shell))
      .then(() => self.skipWaiting()),
  ),
);
self.addEventListener("activate", (event) =>
  event.waitUntil(
    (async () => {
      for (const name of await caches.keys())
        if (name.startsWith("dim-shell-") && name !== cacheName) await caches.delete(name);
      await self.clients.claim();
    })(),
  ),
);
self.addEventListener("fetch", (event) => {
  const req = event.request,
    url = new URL(req.url);
  if (req.method !== "GET" || url.origin !== location.origin || req.headers.has("range")) return;
  const catalog = url.pathname === "/api/catalog";
  const art = url.pathname.startsWith("/art/") || url.pathname.startsWith("/api/art/");
  if (!catalog && !art && !shell.includes(url.pathname)) return;
  event.respondWith(
    (async () => {
      const cache = await caches.open(cacheName);
      try {
        const response = await fetch(req);
        if (response.ok && (!catalog || (await response.clone().text()).startsWith("0\n")))
          await cache.put(req, response.clone()).catch(() => {});
        return response;
      } catch {
        const saved = await cache.match(req);
        if (!saved) return Response.error();
        return catalog ? new Response(saved.body, { headers: { "X-Offline": "1" } }) : saved;
      }
    })(),
  );
});
