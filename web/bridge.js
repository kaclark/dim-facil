// Browser bindings for src/app.c. The catalog is transferred as bytes.
"use strict";
const $ = (selector) => document.querySelector(selector);
const main = $("main"),
  panel = $("#panel"),
  player = $("#player"),
  video = $("video");
const fallback = $("#fallback"),
  finder = $("#finder input");
let app,
  toastTimer,
  installPrompt,
  session = 0,
  startAt,
  refreshing = false;
const decoder = new TextDecoder();
const memory = () => new Uint8Array(app.memory.buffer);
function string(ptr, length) {
  const bytes = memory();
  return decoder.decode(
    bytes.subarray(ptr, length === undefined ? bytes.indexOf(0, ptr) : ptr + length),
  );
}
function toast(text) {
  clearTimeout(toastTimer);
  $("#toast").textContent = text;
  $("#toast").hidden = false;
  toastTimer = setTimeout(() => ($("#toast").hidden = true), 3200);
}
async function request(path, post = false) {
  const r = await fetch(
    "/api/" + path,
    post ? { method: "POST", headers: { "X-Dim": "1" }, keepalive: true } : {},
  );
  if (r.status === 401 && viewer?.user) location.reload();
  if (!r.ok) throw Error("Library unavailable");
  return r;
}
const sleep = (ms) => new Promise((resolve) => setTimeout(resolve, ms));
async function refresh(rescan = false) {
  if (refreshing) return;
  refreshing = true;
  try {
    if (rescan) {
      toast("Scanning library…");
      await request("scan", true);
    }
    let preview = false;
    for (;;) {
      const r = await request("catalog");
      const bytes = new Uint8Array(await r.arrayBuffer());
      if (bytes.length >= app.capacity()) throw Error("Catalog exceeds browser memory limit");
      if (bytes[0] === 49) {
        if (!preview && !panel.open && !player.open && !rescan && bytes.length > 2) {
          memory().set(bytes, app.buffer());
          app.load(bytes.length);
          preview = true;
        }
        $("#scanning").hidden = false;
        await sleep(preview ? 2000 : 650);
        continue;
      }
      while (panel.open || player.open) await sleep(250);
      memory().set(bytes, app.buffer());
      if (app.load(bytes.length) < 0) throw Error("Unreadable catalog");
      $("#offline").hidden = !r.headers.has("x-offline");
      if (rescan && bytes[0] === 48) toast("Library updated");
      break;
    }
  } catch (error) {
    if ($(".loading"))
      $(".loading").textContent = "Could not load your library. Check the connection and try again.";
    toast(error.message);
  } finally {
    $("#scanning").hidden = true;
    refreshing = false;
  }
}
function startVideo(url) {
  fallback.hidden = true;
  video.src = url;
  video.onloadedmetadata = () => {
    if (startAt && startAt < video.duration) video.currentTime = startAt;
  };
  video.play().catch(() => {}); // Native controls remain available when autoplay is blocked.
}
const browser = {
  draw(target, ptr, length) {
    const html = string(ptr, length);
    if (target === 0) {
      const positions = Array.from(document.querySelectorAll(".track"), (t) => [t.id, t.scrollLeft]);
      main.innerHTML = html;
      for (const [id, left] of positions) {
        const track = document.getElementById(id);
        if (track) track.scrollLeft = left;
      }
      layout();
    }
    if (target === 1) {
      panel.innerHTML = html;
      if (!panel.open) panel.showModal();
      panel.scrollTop = 0;
    }
    if (target === 2) {
      fallback.innerHTML = html;
      fallback.hidden = false;
    }
    if (target === 3) {
      const action = document.activeElement?.dataset.a;
      $(".hero").outerHTML = html;
      if (action) $('.slider [data-a="' + action + '"]')?.focus({ preventScroll: true });
    }
  },
  navigate(page) {
    document.querySelectorAll("nav button").forEach((b, i) => {
      if (i === page) b.setAttribute("aria-current", "page");
      else b.removeAttribute("aria-current");
    });
    document.title =
      "Dim • " + ($("nav [aria-current]")?.textContent ?? (page === 4 ? "Search" : "Library"));
    window.scrollTo(0, 0);
    $("#finder").hidden = page !== 4;
    finder.value = "";
    if (page === 4) finder.focus();
  },
  scroll(row, direction) {
    const track = $("#row" + row);
    track.scrollBy({ left: direction * track.clientWidth * 0.81, behavior: "smooth" });
  },
  close(isPlayer) {
    (isPlayer ? player : panel).close();
  },
  notify(ptr) {
    toast(string(ptr));
  },
  refresh() {
    refresh(true);
  },
  async write(save, id, value) {
    try {
      await request((save ? "save/" : "progress/") + id + "/" + value, true);
      if (save) {
        app.saved(id, value);
      }
    } catch {
      toast("Unable to save changes. Check the local server.");
    }
  },
  play(id, start, captions, title) {
    session++;
    startAt = start;
    $(".playerTop strong").textContent = string(title);
    video.replaceChildren();
    if (captions) {
      const track = document.createElement("track");
      track.kind = "captions";
      track.label = "Subtitles";
      track.srclang = "und";
      track.src = "/api/captions/" + id;
      video.append(track);
    }
    player.showModal();
    revealPlayer();
    startVideo("/api/stream/" + id);
    playbackOptions(id);
  },
  async convert(id) {
    stopDash();
    const current = session;
    let post = true;
    try {
      while (current === session) {
        const state = await (await request("convert/" + id, post)).text();
        if (current !== session) return;
        if (state === "ready") return startVideo("/api/compatible/" + id);
        if (state !== "working") return app.error(state === "busy" ? 3 : 2);
        app.error(1);
        post = false;
        await sleep(1500);
      }
    } catch {
      if (current === session) app.error(4);
    }
  },
  install() {
    installPrompt?.prompt();
    installPrompt = null;
    document.body.classList.remove("installable");
  },
};
function layout() {
  document.querySelectorAll(".track").forEach(edges);
}
function edges(track) {
  track.parentElement.classList.toggle("atStart", track.scrollLeft < 2);
  track.parentElement.classList.toggle(
    "atEnd",
    track.scrollWidth - track.clientWidth - track.scrollLeft < 2,
  );
}
function progress(force) {
  if (video.readyState && Number.isFinite(video.duration))
    app.progress(Math.floor(video.currentTime), Math.round(video.duration), force, Date.now() / 1000);
}
let controlsTimer;
function revealPlayer() {
  clearTimeout(controlsTimer);
  player.classList.remove("idle");
  if (!video.paused) controlsTimer = setTimeout(() => player.classList.add("idle"), 3000);
}
player.onpointermove = player.onpointerdown = video.onplay = player.onkeydown = revealPlayer;
video.ontimeupdate = () => progress(0);
video.onpause = () => {
  revealPlayer();
  progress(1);
};
video.onended = () => player.close();
video.onerror = () => {
  if (!player.open) return;
  if (dashController) {
    stopDash();
    $("#streamState").textContent = "Playback failed · Try direct play";
    revealPlayer();
  } else app.error(navigator.onLine ? 0 : 4);
};
player.onclose = () => {
  session++;
  stopDash();
  progress(1);
  video.pause();
  video.removeAttribute("src");
  video.load();
  app.stopped();
};
panel.oncancel = (event) => {
  event.preventDefault();
  app.act(13, 0);
};
window.addEventListener("pagehide", () => progress(1));
window.addEventListener("beforeinstallprompt", (event) => {
  event.preventDefault();
  installPrompt = event;
  document.body.classList.add("installable");
});
window.addEventListener("online", () =>
  viewer?.user || viewer?.guests ? refresh() : location.reload(),
);
window.addEventListener("offline", () => ($("#offline").hidden = false));
window.addEventListener("resize", layout);
document.addEventListener(
  "scroll",
  (event) => {
    if (event.target === document) $("header").classList.toggle("solid", scrollY > 24);
    else if (event.target.classList?.contains("track")) edges(event.target);
  },
  true,
);
document.addEventListener(
  "error",
  (event) => {
    if (event.target.classList?.contains("backdrop")) event.target.hidden = true;
  },
  true,
);
document.addEventListener("click", (event) => {
  const button = event.target.closest("[data-a]");
  if (button) app?.act(+button.dataset.a, +button.dataset.i || 0);
  else if (event.target === panel) {
    const box = panel.getBoundingClientRect();
    if (
      event.clientX < box.left ||
      event.clientX > box.right ||
      event.clientY < box.top ||
      event.clientY > box.bottom
    )
      app.act(13, 0);
  }
});
finder.oninput = () => {
  const bytes = new TextEncoder().encode(finder.value + "\0");
  memory().set(bytes, app.searchBuffer());
  app.search();
};
document.addEventListener("keydown", (event) => {
  if (document.querySelector("dialog[open]") || event.metaKey || event.ctrlKey || event.altKey) return;
  if (event.key === "Escape" && !$("#finder").hidden) app.act(0, 0);
  if (event.key === "/" && event.target !== finder) {
    event.preventDefault();
    app.act(4, 0);
  }
});
(async () => {
  const module = await WebAssembly.instantiateStreaming(fetch("/app.wasm?v=4"), { browser });
  app = module.instance.exports;
  if ("serviceWorker" in navigator) {
    try {
      await navigator.serviceWorker.register("/sw.js?v=4", { updateViaCache: "none" });
      const worker = navigator.serviceWorker;
      if (!worker.controller) {
        // ready can resolve before clients.claim() takes control of the first tab.
        await Promise.race([
          new Promise((resolve) => worker.addEventListener("controllerchange", resolve, { once: true })),
          sleep(2500),
        ]);
      }
    } catch (error) {
      console.warn(error);
    }
  }
  await authenticate();
})().catch((error) => {
  console.error(error);
  $(".loading").textContent = "Reconnect to the Dim server and reload to sign in.";
});
