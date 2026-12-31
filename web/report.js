// The HTML article, links and native player work before enhancement.
(async () => {
  const {instance} = await WebAssembly.instantiateStreaming(fetch("/report.wasm"));
  const wasm = instance.exports;
  const video = document.querySelector("video");
  const buttons = [...document.querySelectorAll(".cues button")];
  const entries = [...document.querySelectorAll("aside a")];
  const sections = entries.map(a => document.querySelector(a.hash));
  const bar = document.querySelector("progress");
  function select(list, active) {
    list.forEach((el, i) => {
      if (i === active) el.setAttribute("aria-current", "true");
      else el.removeAttribute("aria-current");
    });
  }
  buttons.forEach((btn, i) => btn.addEventListener("click", () => {
    video.currentTime = wasm.seek(i);
    video.play().catch(() => video.focus());
  }));
  const timeline = () => select(buttons, wasm.scene(video.currentTime));
  video.addEventListener("timeupdate", timeline);
  document.querySelector(".cues").hidden = false;
  timeline();
  function update() {
    const end = document.documentElement.scrollHeight - innerHeight;
    bar.value = wasm.progress(scrollY, end);
    wasm.begin();
    let active = 0;
    sections.forEach((el,i) => {
      active = wasm.section(i, el.getBoundingClientRect().top, 140, scrollY >= end - 2);
    });
    select(entries,active);
  }
  addEventListener("scroll", update, {passive:true});
  addEventListener("resize", update);
  document.fonts.ready.then(update);
  update();
})().catch(console.warn);
