// The site of sotf-complete. Copied to docs/ by build.py; change it here.
(function () {
  "use strict";
  const all = (what, where) => [...(where || document).querySelectorAll(what)];
  const calm = matchMedia("(prefers-reduced-motion: reduce)").matches;

  // Links from the time when both languages were one page: ?lang=ru#storm
  const asked = new URLSearchParams(location.search).get("lang");
  if (asked === "ru" && document.documentElement.lang === "en") { location.replace("ru/" + location.hash); return; }
  if (asked) history.replaceState(null, "", location.pathname + location.hash);

  // ---- A line for every picture
  const steps = { ArrowLeft: -2, ArrowDown: -2, ArrowRight: 2, ArrowUp: 2, PageDown: -10, PageUp: 10, Home: -100, End: 100 };
  function giveLine(scene) {
    const handle = scene.querySelector(".handle");
    let x = 50, pressed = false, gliding = 0;

    function place(value) {
      x = Math.min(100, Math.max(0, value));
      scene.style.setProperty("--x", x + "%");
      handle.setAttribute("aria-valuenow", Math.round(x));
    }
    function follow(event) {
      cancelAnimationFrame(gliding);
      const box = scene.getBoundingClientRect();
      place((event.clientX - box.left) / box.width * 100);
    }
    const onLink = (event) => event.target.closest("a");

    scene.addEventListener("pointerdown", (event) => {
      if (event.button || onLink(event)) return;
      pressed = true;
      // A finger may be about to scroll: it moves the line only once it goes sideways.
      if (event.pointerType === "mouse" || event.target.closest(".handle")) {
        scene.setPointerCapture(event.pointerId);
        follow(event);
      }
    });
    scene.addEventListener("pointermove", (event) => { if (pressed) follow(event); });
    for (const end of ["pointerup", "pointercancel"]) scene.addEventListener(end, () => { pressed = false; });
    scene.addEventListener("click", (event) => { if (!onLink(event)) follow(event); });
    scene.addEventListener("dragstart", (event) => event.preventDefault());
    handle.addEventListener("keydown", (event) => {
      if (!(event.key in steps)) return;
      event.preventDefault();
      cancelAnimationFrame(gliding);
      place(x + steps[event.key]);
    });

    return function glide(from, to, time) {
      let start = 0;
      const step = (now) => {
        start = start || now;
        const k = Math.min(1, (now - start) / time);
        const eased = k < 0.5 ? 4 * k * k * k : 1 - Math.pow(2 - 2 * k, 3) / 2;
        place(from + (to - from) * eased);
        if (k < 1) gliding = requestAnimationFrame(step);
      };
      place(from);
      gliding = requestAnimationFrame(step);
    };
  }
  const glides = all(".scene").map(giveLine);
  // Once, in the first picture, so that it is plain what a line does.
  if (glides.length && !calm) glides[0](90, 56, 1600);

  // ---- The rain, heard from three places. All three run at once, and one is let through.
  const shelf = document.getElementById("tapes");
  if (shelf) {
    const tapes = all(".tape", shelf).map((button) => ({ button, start: +button.dataset.start, length: +button.dataset.length }));
    let context = null, ready = null, begun = 0, playing = null, drawing = 0;

    async function load() {
      context = new (window.AudioContext || window.webkitAudioContext)();
      const sounds = await Promise.all(tapes.map(async (tape) => {
        const answer = await fetch(tape.button.dataset.src);
        if (!answer.ok) throw new Error(answer.status);
        return context.decodeAudioData(await answer.arrayBuffer());
      }));
      begun = context.currentTime;
      tapes.forEach((tape, i) => {
        const source = context.createBufferSource();
        tape.gain = context.createGain();
        tape.gain.gain.value = 0;
        Object.assign(source, { buffer: sounds[i], loop: true, loopStart: tape.start, loopEnd: tape.start + tape.length });
        source.connect(tape.gain).connect(context.destination);
        source.start(0, tape.start);
      });
    }
    function draw() {
      if (!playing) return;
      playing.button.style.setProperty("--p", (context.currentTime - begun) % playing.length / playing.length * 100 + "%");
      drawing = requestAnimationFrame(draw);
    }
    function let_through(tape) {
      playing = tape;
      cancelAnimationFrame(drawing);
      for (const other of tapes) {
        other.button.setAttribute("aria-pressed", other === tape);
        if (other !== tape) other.button.style.removeProperty("--p");
        if (other.gain) other.gain.gain.setTargetAtTime(other === tape ? 1 : 0, context.currentTime, 0.08);
      }
      if (tape) draw();
      else if (context) setTimeout(() => { if (!playing) context.suspend(); }, 500);
    }
    for (const tape of tapes) tape.button.addEventListener("click", async () => {
      if (playing === tape) return let_through(null);
      try {
        ready = ready || load();
        await ready;
        await context.resume();
        let_through(tape);
      } catch (error) {
        ready = null;
        shelf.textContent = shelf.dataset.error;
      }
    });
    new IntersectionObserver(([seen]) => { if (!seen.isIntersecting && playing) let_through(null); }).observe(shelf);
    document.addEventListener("visibilitychange", () => { if (document.hidden && playing) let_through(null); });
  }

  // ---- Clips run while they are in sight
  const clips = all(".clips video");
  if (calm) clips.forEach((clip) => { clip.controls = true; });
  else if (clips.length) {
    const watch = new IntersectionObserver((seen) => {
      for (const { target, isIntersecting } of seen) isIntersecting ? target.play().catch(() => { target.controls = true; }) : target.pause();
    }, { threshold: 0.35 });
    clips.forEach((clip) => watch.observe(clip));
  }

  // ---- The trailer comes from YouTube only when somebody wants it
  for (const film of all("[data-film]")) film.addEventListener("click", (event) => {
    if (event.ctrlKey || event.metaKey || event.shiftKey) return;
    event.preventDefault();
    const frame = document.createElement("iframe");
    frame.src = "https://www.youtube-nocookie.com/embed/" + film.dataset.film + "?autoplay=1&rel=0";
    frame.title = film.getAttribute("aria-label");
    frame.allow = "autoplay; encrypted-media; fullscreen; picture-in-picture";
    frame.allowFullscreen = true;
    const box = document.createElement("div");
    box.className = "film";
    box.append(frame);
    film.replaceWith(box);
    frame.focus();
  });

  // ---- Finding a feature
  const find = document.getElementById("find");
  if (find) {
    const found = document.getElementById("found"), groups = all(".group"), items = all(".list li");
    const plain = (text) => text.toLowerCase().replaceAll("ё", "е");
    const texts = items.map((item) => plain(item.textContent.replaceAll("_", " ") + " " + item.id));
    const look = () => {
      // Without the ending, so that "fires" finds a fire, and Russian cases do not matter.
      const words = plain(find.value).split(/\s+/).filter(Boolean).map((word) => word.slice(0, Math.max(4, word.length - 2)));
      let count = 0;
      items.forEach((item, i) => { item.hidden = !words.every((word) => texts[i].includes(word)); count += !item.hidden; });
      for (const group of groups) group.hidden = !group.querySelector("li:not([hidden])");
      found.textContent = !words.length ? "" : count || found.dataset.none;
    };
    find.addEventListener("input", look);
    if (find.value) look();
  }
})();
