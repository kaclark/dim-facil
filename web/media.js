// Browser Media Source bindings for the four-second DASH templates in encode.c.
// WebAssembly chooses the representation at each segment boundary.
"use strict";
let dashController;
function stopDash() {
  dashController?.abort();
  dashController = null;
  video.onseeking = null;
  video.onresize = null;
  $("#streamState").textContent = "";
}
async function playbackOptions(id) {
  const quality = $("#quality"),
    audio = $("#audio"),
    state = $("#streamState"),
    current = session;
  quality.hidden = audio.hidden = true;
  quality.value = "-1";
  audio.replaceChildren();
  if (!window.MediaSource) return;
  let info;
  try {
    info = await (await request("tracks/" + id)).json();
  } catch {
    return;
  }
  if (current !== session || !info.duration) return;
  quality.hidden = false;
  audio.hidden = info.audio.length < 2;
  info.audio.forEach((a, i) =>
    audio.add(new Option([i + 1, a.language, a.title].filter(Boolean).join(" · "), i)),
  );
  function switchTo(at) {
    stopDash();
    startAt = at;
    if (quality.value === "-1") {
      audio.selectedIndex = 0;
      return startVideo("/api/stream/" + id);
    }
    video.pause();
    video.onloadedmetadata = null;
    fallback.hidden = true;
    const controller = (dashController = new AbortController());
    dashPlayback(
      id,
      info.duration,
      at,
      audio.selectedIndex,
      +quality.value,
      controller.signal,
      switchTo,
    ).catch((e) => {
      if (controller.signal.aborted) return;
      console.warn(e);
      stopDash();
      state.textContent =
        (e.message.length < 40 ? e.message : "Streaming failed") + " · Try direct play";
      revealPlayer();
    });
  }
  audio.onchange = () => {
    if (quality.value === "-1") quality.value = "0";
    switchTo(video.currentTime || startAt);
  };
  quality.onchange = () => switchTo(video.currentTime || startAt);
}
function waitEvent(target, event, signal) {
  return new Promise((resolve, reject) => {
    function clean() {
      signal.removeEventListener("abort", fail);
      target.removeEventListener("error", fail);
      target.removeEventListener(event, ok);
    }
    function fail() {
      clean();
      reject(Error("Media unavailable"));
    }
    function ok() {
      clean();
      resolve();
    }
    signal.throwIfAborted();
    signal.addEventListener("abort", fail);
    target.addEventListener("error", fail);
    target.addEventListener(event, ok);
  });
}
async function dashPlayback(id, duration, at, track, mode, signal, switchTo) {
  const route = "dash/" + id,
    state = $("#streamState");
  state.textContent = "Preparing stream…";
  async function status(start = false) {
    const value = await (await request(route, start)).text();
    signal.throwIfAborted();
    if (value === "busy") throw Error("Encoder busy");
    if (!["working", "ready", "streaming"].includes(value)) throw Error("Encoding failed");
    return value;
  }
  let job = await status(true);
  while (job === "working") {
    await sleep(600);
    job = await status();
  }
  async function read(file, tail = false) {
    for (;;) {
      const r = await fetch("/api/" + route + "/" + file, { signal });
      if (r.ok) return r.arrayBuffer();
      if (r.status !== 404) throw Error("Stream unavailable");
      // Container duration can exceed the final 24 fps video frame by a few milliseconds.
      if (job === "ready") {
        if (tail) return null;
        throw Error("Stream unavailable");
      }
      if (video.paused || video.readyState < 3) state.textContent = "Waiting for encoder…";
      await sleep(650);
      job = await status();
    }
  }
  const xml = new DOMParser().parseFromString(
    new TextDecoder().decode(await read("manifest.mpd")),
    "application/xml",
  );
  const reps = Array.from(xml.querySelectorAll("Representation"), (node) => ({
    id: node.id,
    type: node.getAttribute("mimeType"),
    codec: node.getAttribute("codecs"),
    rate: +node.getAttribute("bandwidth") / 1000,
    height: node.getAttribute("height"),
  }));
  const levels = reps.filter((r) => r.type === "video/mp4"),
    sound = reps.filter((r) => r.type === "audio/mp4")[track];
  if (levels.length !== 2 || (track >= 0 && !sound)) throw Error("Invalid manifest");
  const ms = new MediaSource(),
    url = URL.createObjectURL(ms);
  signal.addEventListener("abort", () => URL.revokeObjectURL(url), { once: true });
  const opened = waitEvent(ms, "sourceopen", signal);
  video.src = url;
  await opened;
  ms.duration = duration;
  const buffers = new Map(),
    active = new Map();
  async function prepareBuffer(rep) {
    const bytes = await read("init-" + rep.id + ".mp4");
    // Some VA-API muxers emit a bare avc1. Complete the codec from the AVC configuration box.
    if (rep.codec === "avc1") {
      const i = new TextDecoder("latin1").decode(bytes).indexOf("avcC");
      if (i >= 0)
        rep.codec +=
          "." +
          Array.from(new Uint8Array(bytes, i + 5, 3), (b) => b.toString(16).padStart(2, "0")).join("");
    }
    const mime = rep.type + '; codecs="' + rep.codec + '"';
    if (!MediaSource.isTypeSupported(mime)) throw Error("Unsupported codec");
    if (!buffers.has(rep.type)) buffers.set(rep.type, ms.addSourceBuffer(mime));
    const buffer = buffers.get(rep.type);
    if (active.has(rep.type)) buffer.changeType?.(mime);
    return async () => {
      buffer.appendBuffer(bytes);
      await waitEvent(buffer, "updateend", signal);
      active.set(rep.type, rep.id);
    };
  }
  async function segment(rep, n) {
    const buffer = buffers.get(rep.type);
    const data = await read("chunk-" + rep.id + "-" + n + ".m4s", n === last && !first);
    if (!data) return 0;
    signal.throwIfAborted();
    buffer.appendBuffer(data);
    await waitEvent(buffer, "updateend", signal);
    return data.byteLength;
  }
  const last = Math.ceil(duration / 4);
  // Start one segment earlier near a boundary so AAC frame rounding cannot leave a seek gap.
  let number = Math.min(last, Math.max(1, 1 + Math.floor((at - 0.05) / 4))),
    estimate = 0,
    level = 0,
    first = true;
  // All source buffers must exist before any initialization segment is appended.
  const initial = [levels[mode === 2 ? 1 : 0]];
  if (sound) initial.push(sound);
  const appenders = await Promise.all(initial.map(prepareBuffer));
  await Promise.all(appenders.map((append) => append()));
  video.onresize = () => {
    if (video.videoHeight) state.textContent = video.videoHeight + "p";
  };
  let initialSeek;
  video.onseeking = () => {
    const t = video.currentTime;
    if (initialSeek !== undefined) {
      const expected = initialSeek;
      initialSeek = undefined;
      if (Math.abs(t - expected) < 0.1) return;
    }
    for (let i = 0; i < video.buffered.length; i++)
      if (t >= video.buffered.start(i) - 0.05 && t <= video.buffered.end(i)) return;
    if (t < duration) switchTo(t);
  };
  while (number <= last) {
    signal.throwIfAborted();
    const ahead = first ? 0 : (number - 1) * 4 - video.currentTime;
    if (ahead > 20) {
      await sleep(400);
      continue;
    }
    level = app.quality(estimate, levels[1].rate, Math.floor(ahead), level, mode);
    const rep = levels[level];
    if (active.get(rep.type) !== rep.id) {
      const append = await prepareBuffer(rep);
      await append();
    }
    const start = performance.now();
    const sizes = await Promise.all([segment(rep, number), sound ? segment(sound, number) : 0]);
    const rate = ((sizes[0] + sizes[1]) * 8) / Math.max(1, performance.now() - start);
    estimate = Math.round(estimate ? 0.6 * rate + 0.4 * estimate : rate);
    if (!sizes[0]) break;
    if (first || state.textContent.includes("Waiting"))
      state.textContent = (video.videoHeight || rep.height) + "p";
    if (first) {
      first = false;
      if (at > 0 && at < duration) {
        // The next segment may still be encoding when the initial seek is issued.
        initialSeek = at;
        video.currentTime = at;
      }
      video.play().catch(() => {});
    }
    for (const buffer of buffers.values()) {
      if (buffer.buffered.length && buffer.buffered.start(0) < video.currentTime - 45) {
        buffer.remove(0, video.currentTime - 30);
        await waitEvent(buffer, "updateend", signal);
      }
    }
    number++;
  }
  signal.throwIfAborted();
  ms.endOfStream();
}
