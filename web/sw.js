// Cache only public assets. Never store authenticated library responses.
const cacheName = "dim-shell-4";
const shell = [
  "/",
  "/style.css?v=4",
  "/dm.woff2",
  "/bridge.js?v=4",
  "/accounts.js?v=4",
  "/media.js?v=4",
  "/app.wasm?v=4",
  "/manifest.json",
  "/icon-192.png",
  "/icon-512.png",
  "/credits.html",
  "/report.html",
  "/report.css",
  "/report.wasm",
  "/report.js",
  "/launch.jpg",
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
  if (!url.pathname.startsWith("/art/") && !shell.includes(url.pathname + url.search)) return;
  event.respondWith(
    (async () => {
      const cache = await caches.open(cacheName);
      try {
        const response = await fetch(req);
        if (response.ok) await cache.put(req, response.clone()).catch(() => {});
        return response;
      } catch {
        const saved = await cache.match(req);
        if (!saved) return Response.error();
        return saved;
      }
    })(),
  );
});
