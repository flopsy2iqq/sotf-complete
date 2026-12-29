// The site of sotf-complete. Copied to docs/ by build.py; change it here.
(function () {
  "use strict";
  // The site has moved. GitHub still serves the old address, for the links that are out there.
  if (location.hostname === "flopsy2iqq.github.io") {
    location.replace("https://sotf-complete.flopsy2iq.love/" + location.pathname.replace(/^\/sotf-complete\/?/, "") + location.search + location.hash);
    return;
  }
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
    let x = scene.matches(".hero") ? 56 : 50, pressed = false, gliding = 0;
    const stop = () => { cancelAnimationFrame(gliding); for (const running of scene.getAnimations()) running.cancel(); };

    function place(value) {
      x = Math.min(100, Math.max(0, value));
      scene.style.setProperty("--x", x + "%");
      handle.setAttribute("aria-valuenow", Math.round(x));
    }
    function follow(event) {
      stop();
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
      stop();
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
  const scenes = all(".scene"), glides = scenes.map(giveLine);

  // ---- What comes into sight arrives once, out of the mist. Every text is on the page from
  // the start and only moves when it is seen, so that nothing is lost without this script.
  const out = "cubic-bezier(.22, .8, .26, 1)";
  const arrive = (what, delay, far) => what.animate(
    [{ opacity: 0, transform: `translateY(${far || 22}px)`, filter: "blur(6px)" }, { opacity: 1, transform: "none", filter: "blur(0)" }],
    { duration: 750, delay, easing: out, fill: "backwards" });
  const grow = (bar, delay) => bar.animate([{ clipPath: "inset(-1px 100% -1px 0)" }, { clipPath: "inset(-1px 0 -1px 0)" }], { duration: 900, delay, easing: out, fill: "backwards" });
  if (!calm && "animate" in Element.prototype) {
    // In the first picture the mod moves in at once (site.css), in the others when they are nearly half in sight.
    if (glides.length) {
      const near = new IntersectionObserver((seen) => {
        for (const { target, isIntersecting } of seen) if (isIntersecting) {
          near.unobserve(target);
          glides[scenes.indexOf(target)](0, 50, 1500);
          all(".words > *", target).forEach((words, i) => arrive(words, i * 90));
        }
      }, { threshold: 0.3 });
      scenes.slice(1).forEach((scene) => { scene.style.setProperty("--x", "0%"); near.observe(scene); });
    }
    let first = true;
    const sight = new IntersectionObserver((seen) => {
      let place = 0;
      for (const { target, isIntersecting } of seen) if (isIntersecting) {
        sight.unobserve(target);
        if (first) continue;  // in sight from the start
        const delay = 40 + 70 * place++;
        if (target.matches("tr")) all("td", target).forEach((cell, i) => {
          if (target.closest(".fps")) cell.animate([{ backgroundSize: "0% 5px" }, {}], { duration: 900, delay: delay + i * 70, easing: out, fill: "backwards" });
          for (const bar of all("i", cell)) grow(bar, delay + 100);
        });
        else arrive(target, delay);
      }
      first = false;
    });
    all(".wide > h2, .about > *, .wide > .lead, .points > li, .facts > div, .clips > li, .film, .listen > h2, .listen > p, .tape, .steps > li, .get-it .buttons, .thanks .wide > *, .questions details, .guide > h2, .group > h2, .fps tbody tr, .made tbody tr").forEach((what) => sight.observe(what));
  }

  // ---- The list of contents shows where you are
  const contents = document.querySelector(".contents");
  if (contents) {
    const links = all("a", contents), heads = links.map((a) => document.getElementById(decodeURIComponent(a.hash.slice(1))));
    const mark = document.createElement("i");
    mark.className = "mark";
    contents.querySelector("ul").append(mark);
    let now = null, waiting = false;
    const find = () => {
      waiting = false;
      if (getComputedStyle(contents).position !== "sticky") { contents.classList.remove("marked"); mark.hidden = true; return; }
      contents.classList.add("marked"); mark.hidden = false;
      let at = 0;
      heads.forEach((head, i) => { if (head && head.offsetParent && head.getBoundingClientRect().top < innerHeight * 0.35) at = i; });
      if (innerHeight + scrollY >= document.documentElement.scrollHeight - 4) at = links.length - 1;
      if (links[at] !== now) {
        if (now) now.removeAttribute("aria-current");
        now = links[at];
        now.setAttribute("aria-current", "location");
      }
      const line = now.closest("li");
      contents.style.setProperty("--at", line.offsetTop + "px");
      contents.style.setProperty("--tall", line.offsetHeight + "px");
    };
    const soon = () => { if (!waiting) { waiting = true; requestAnimationFrame(find); } };
    addEventListener("scroll", soon, { passive: true });
    addEventListener("resize", soon);
    find();
  }

  // ---- The other language opens at the same place
  const language = document.querySelector(".language"), places = all("main > section[id], main .chapter > section[id]");
  if (language && places.length) language.addEventListener("click", () => {
    const at = places.filter((place) => place.getBoundingClientRect().top < innerHeight * 0.4).pop();
    language.hash = at && at !== places[0] ? at.id : "";
  });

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
