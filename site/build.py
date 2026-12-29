"""build.py: makes the site of the mod in docs/ out of the files in this folder and the documents in docs/.

    python site/build.py            writes the pages and looks them over
    python site/build.py --check    writes nothing; fails when a page is not up to date or a link leads nowhere
    python site/build.py --release  asks GitHub for the newest release first (needs the GitHub CLI)

Both languages come from one template: [[English||Russian]]. The list of features and the
guide come from docs/FEATURES*.md and docs/INSTALL*.md, so they are changed there. Needs
nothing but Python.
"""
import argparse, hashlib, html, json, re, subprocess, sys
import base64
import datetime
from html.parser import HTMLParser
from pathlib import Path
from urllib.parse import quote, unquote, urljoin, urlsplit

SITE = Path(__file__).resolve().parent
DOCS = SITE.parent / "docs"
BASE = "https://sotf-complete.flopsy2iq.love/"
REPO = "https://github.com/flopsy2iqq/sotf-complete"
TRAILER = "8uecoH932PU"
INDEXNOW = "5b0f7a1de6c94c2f9d3e8a47b1c6f02e"  # public by design: proves to Bing and Yandex that this site sent the addresses
GOOGLE = ("-Y0Z1K-ymSxxKch0ijh2fshT1QVQQoes07JbuahOA78", "ViQ1H-WSIK0haH0ESqHG1y7Hru5xGmKEc_AY5QVhbGY")  # public by design: proves to Google Search Console whose site this is; keep it in the pages
PAGES = {"home": "", "features": "features/", "install": "install/"}
LANGS = ("en", "ru")

read = lambda path: Path(path).read_text(encoding="utf-8")
esc = lambda text: html.escape(text, quote=True)


# ---- Words

def say(text, lang):
    return re.sub(r"\[\[(.*?)\|\|(.*?)\]\]", lambda m: m[1 + LANGS.index(lang)], text, flags=re.S)


def many(n, one, few, lots):
    if n % 10 == 1 and n % 100 != 11: return one
    return few if n % 10 in (2, 3, 4) and n % 100 not in (12, 13, 14) else lots


def plain(markup):
    return html.unescape(re.sub(r"\s+", " ", re.sub(r"<[^>]+>", "", markup))).strip()


def slug(text):
    """The id GitHub gives a heading, so that a link to a document works here too."""
    return re.sub(r"[^\w\- ]", "", re.sub(r"[`*]", "", text).strip().lower()).replace(" ", "-")


# ---- Addresses

def path_of(lang, page):
    return ("ru/" if lang == "ru" else "") + PAGES[page]


def root_of(lang, page):
    return "../" * path_of(lang, page).count("/")


def link(lang, here, there):
    return root_of(lang, here) + path_of(lang, there) or "./"


# ---- The documents

def document_link(target, lang, here):
    """Where a link of a Markdown document leads on the site."""
    file, _, part = target.partition("#")
    part = "#" + part if part else ""
    if not file or "://" in file: return target
    name = file.rsplit("/", 1)[-1]
    if name.startswith("INSTALL"): return ("" if here == "install" and part else link(lang, here, "install")) + part
    if name.startswith("FEATURES"): return link(lang, here, "features") + part
    if name.startswith("README"): return link(lang, here, "home") + ("#speed" if part in ("#speed", "#скорость") else part)
    return f"{REPO}/blob/main/docs/{name}{part}"


def inline(text, lang, here):
    codes = []
    def keep(m): codes.append(f"<code>{esc(m[1])}</code>"); return f"\0{len(codes) - 1}\0"
    text = esc(re.sub(r"`([^`]+)`", keep, text)).replace("&quot;", '"').replace("&#x27;", "'")
    text = re.sub(r"\[([^\]]+)\]\(([^)\s]+)\)", lambda m: f'<a href="{esc(document_link(m[2], lang, here))}">{m[1]}</a>', text)
    text = re.sub(r"\*\*(.+?)\*\*", r"<strong>\1</strong>", text)
    return re.sub(r"\0(\d+)\0", lambda m: codes[int(m[1])], text)


def cells(line):
    return [c.strip() for c in line.strip().strip("|").split("|")]


def markdown(text, lang, here):
    """The part of Markdown that the documents use: headings, lists, tables, code and paragraphs."""
    out, lines, i, say_ = [], text.splitlines(), 0, lambda t: inline(t, lang, here)
    while i < len(lines):
        line = lines[i]
        if not line.strip(): i += 1; continue
        if line.startswith("```"):
            end = next(k for k in range(i + 1, len(lines)) if lines[k].startswith("```"))
            out.append(f"<pre><code>{esc(chr(10).join(lines[i + 1:end]))}</code></pre>"); i = end + 1; continue
        if m := re.match(r"(#{2,4}) (.+)", line):
            n = len(m[1]); out.append(f'<h{n} id="{esc(slug(m[2]))}">{say_(m[2])}</h{n}>'); i += 1; continue
        if line.startswith("|"):
            end = i
            while end < len(lines) and lines[end].startswith("|"): end += 1
            head = "".join(f'<th scope="col">{say_(c)}</th>' for c in cells(line))
            body = "\n".join("<tr>" + "".join(f"<td>{say_(c)}</td>" for c in cells(l)) + "</tr>" for l in lines[i + 2:end])
            out.append(f'<div class="scroll" tabindex="0">\n<table>\n<thead><tr>{head}</tr></thead>\n<tbody>\n{body}\n</tbody>\n</table>\n</div>'); i = end; continue
        if m := re.match(r"(\d+\.|-) ", line):
            mark = r"\d+\. " if m[1] != "-" else r"- "; items = []
            while i < len(lines) and re.match(mark, lines[i]): items.append(f"<li>{say_(re.sub(mark, '', lines[i], count=1))}</li>"); i += 1
            tag = "ul" if m[1] == "-" else "ol"; out.append(f"<{tag}>\n" + "\n".join(items) + f"\n</{tag}>"); continue
        end = i
        while end < len(lines) and lines[end].strip() and not re.match(r"```|#{2,4} |\||\d+\. |- ", lines[end]): end += 1
        out.append(f"<p>{say_(' '.join(lines[i:end]))}</p>"); i = end
    return "\n".join(out)


STATES = {"works": "works", "runs": "runs", "written": "written", "dropped": "dropped",
          "проверено": "works", "сделано": "runs", "написано": "written", "отброшено": "dropped"}


def features(lang):
    """[(title, [(name, description, host?, state)])] without what was dropped."""
    parts = []
    for line in read(DOCS / ("FEATURES.md" if lang == "en" else "FEATURES.ru.md")).splitlines():
        if line.startswith("## "): parts.append((line[3:].strip(), []))
        elif line.startswith("| `") and parts:
            name, text, who, _, state = cells(line)[:5]
            state = STATES[state.split(":")[0].strip()]
            if state != "dropped": parts[-1][1].append((name.strip("`"), text, who in ("host", "хост"), state))
    return [p for p in parts if p[1]]


# ---- Parts of the pages

SCENES = {
    "dawn": ("Dawn at the lake||Рассвет на озере", "",
             "Dawn at a lake in Sons Of The Forest without the mod: a clear, even light||Рассвет на озере в Sons Of The Forest без мода: ясный ровный свет",
             "The same lake with sotf-complete: golden mist on the water and shafts of light||То же озеро с sotf-complete: золотой туман над водой и лучи света"),
    "forest": ("Morning light you can see||Утренний свет, который видно", "Light falls between the trees, and the mist makes it visible. Drag the line: it is the same place at the same moment.||Свет падает между стволами, и туман делает его видимым. Потяните линию: это одно место в одно и то же мгновение.",
               "A forest in the morning without the mod: dark and even||Утренний лес без мода: тёмный и ровный",
               "The same forest with the mod: light falls between the trees||Тот же лес с модом: между деревьями падает свет"),
    "water": ("Water you can look into||Вода, в которую можно заглянуть", "You see the bottom, the stems of the lilies and the shadows of their leaves.||Видно дно, стебли кувшинок и тени их листьев.",
              "A lake by the shore without the mod: the bottom is dim and grey||Озеро у берега без мода: дно тусклое и серое",
              "The same lake with the mod: the bottom and the stems of the water lilies are clear||То же озеро с модом: ясно видны дно и стебли кувшинок"),
    "storm": ("Storms that close in||Грозы, которые подступают", "Clouds close the sky, and the rain hides the far shore.||Тучи закрывают небо, дождь прячет дальний берег.",
              "Heavy rain without the mod: the far shore is in plain sight||Ливень без мода: дальний берег хорошо виден",
              "The same rain with the mod: the far shore is gone||Тот же ливень с модом: дальнего берега не видно"),
    "stars": ("Stars over a dark forest||Звёзды над тёмным лесом", "The Milky Way over a ground that stays as dark as it is. Both pictures are brightened so that a screen can show them.||Млечный Путь над землёй, которая осталась такой же тёмной. Оба кадра осветлены, чтобы их было видно на экране.",
              "A clear night without the mod: a few stars||Ясная ночь без мода: редкие звёзды",
              "The same night with the mod: the Milky Way over a dark forest||Та же ночь с модом: Млечный Путь над тёмным лесом"),
    "snow": ("Winters that look cold||Зима, от которой холодно", "Thick flakes drive past, and the mountain fades.||Густые хлопья летят по ветру, гора тает вдали.",
             "Snowfall without the mod: hardly a flake, and a clear mountain||Снегопад без мода: хлопьев почти нет, гора ясно видна",
             "The same snowfall with the mod: thick flakes, and the mountain fades||Тот же снегопад с модом: густые хлопья, гора тает вдали"),
}
FPS = [("A lake at noon||Озеро в полдень", 113, 125, 114, 113), ("Forest||Лес", 101, 119, 105, 104), ("The lake in a storm||То же озеро в грозу", 107, 115, 104, 105)]
TAPES = [("outside", "Outside||На улице"), ("without", "Indoors, without the mod||В доме, без мода"), ("with", "Indoors, with the mod||В доме, с модом")]
ARROWS = '<svg viewBox="0 0 24 24" aria-hidden="true"><path d="M9 5 2 12l7 7zM15 5v14l7-7z"/></svg>'

pair = lambda text, lang: text.split("||")[LANGS.index(lang)]


def buttons(release, lang):
    f = release["files"]; base = f"{REPO}/releases/download/v{release['version']}/"
    size = lambda k: f"{f[k]['size'] / 1e6:.1f}".replace(".", "," if lang == "ru" else ".")
    return say(f'<a class="button" href="{base}{f["windows"]["name"]}">[[Download for Windows||Скачать для Windows]]</a> '
               f'<a class="second" href="{base}{f["linux"]["name"]}">[[Download for Linux||Скачать для Linux]]</a> '
               f'<span class="version">[[Version {release["version"]}, {size("windows")} MB||Версия {release["version"]}, {size("windows")} МБ]]</span>', lang)


def scene(name, lang, release):
    title, text, without, with_ = (pair(t, lang) if t else "" for t in SCENES[name])
    hero = name == "dawn"; lazy = ' fetchpriority="high"' if hero else ' loading="lazy"'
    def picture(kind, alt):
        src = f"%root%media/page/{name}-{kind}"
        return (f'<div class="{kind}"><img{lazy} src="{src}-2400.webp" srcset="{src}-1200.webp 1200w, {src}-2400.webp 2400w" '
                f'sizes="max(100vw, 140vh)" width="2400" height="1350" alt="{esc(alt)}"></div>')
    words = f"<h2>{title}</h2>\n      <p>{text}</p>" if not hero else say(
        "<h1><span>SOTF Complete</span> [[the all-in-one mod for||мод «всё в одном» для]] <b>Sons Of The Forest</b></h1>\n"
        "      <p>[[Fixes, more FPS, easier building, better sound and a better picture: one mod instead of dozens, and a switch for nearly every part of it. Free, without a mod loader, and your friends do not need it.||"
        "Исправления, больше FPS, удобное строительство, звук и картинка лучше: один мод вместо десятков, и почти у каждой части свой переключатель. Бесплатно, без загрузчика модов, и друзьям ставить ничего не нужно.]]</p>\n"
        f'      <p class="buttons">{buttons(release, lang)}</p>', lang)
    return say(f"""<section class="scene{' hero' if hero else ''}" id="{name}">
    {picture("without", without)}
    {picture("with", with_)}
    <div class="words">
      {words}
    </div>
    <div class="line"></div><span class="side left">[[With the mod||С модом]]</span><span class="side right">[[Without||Без мода]]</span>
    <div class="handle" role="slider" tabindex="0" aria-valuemin="0" aria-valuemax="100" aria-valuenow="{56 if hero else 50}" aria-label="{esc(title)}: [[how much of the picture shows the mod||какая часть кадра показывает мод]]">{ARROWS}</div>
  </section>""", lang)


def tapes(lang):
    rain, out = json.loads(read(SITE / "rain.json")), []
    for key, name in TAPES:
        peaks = rain[key]["peaks"]
        wave = "".join(f"M{i} {20 - h:.1f}h.6v{2 * h:.1f}h-.6z" for i, h in ((i, max(.5, p * 22)) for i, p in enumerate(peaks)))
        out.append(f'      <button type="button" class="tape {key}" data-src="%root%media/page/rain-{key}.m4a" data-start="{rain["pad"]}" data-length="{rain[key]["length"]}" aria-pressed="false">'
                   f'<svg class="sign" viewBox="0 0 24 24" aria-hidden="true"><path class="go" d="M7 4v16l13-8z"/><path class="stop" d="M6 5h4v14H6zM14 5h4v14h-4z"/></svg><span>{pair(name, lang)}</span>'
                   f'<svg class="wave" viewBox="0 0 {len(peaks)} 40" preserveAspectRatio="none" aria-hidden="true"><path d="{wave}"/><path class="done" d="{wave}"/></svg></button>')
    return "\n".join(out)


def fps(lang):
    row = lambda name, *v: f'      <tr><th scope="row">{pair(name, lang)}</th>' + "".join(f'<td class="{k}" style="--v:{n / 1.3:.0f}">{n}</td>' for k, n in zip(("without", "low", "medium", "high"), v)) + "</tr>"
    return "\n".join(row(*r) for r in FPS)


DLSSG = [("GeForce RTX 3080", "3X", 76, 228), ("RTX 3050 Ti Laptop, 4 GB||RTX 3050 Ti Laptop, 4 ГБ", "2X", 31, 62), ("RTX 3050 Ti Laptop, 4 GB||RTX 3050 Ti Laptop, 4 ГБ", "4X", 32, 130)]


def frames(lang):
    """What sotf-dlssg measured: real frames and all that reach the screen"""
    return "\n".join(f'      <tr><th scope="row">{pair(c, lang) if "||" in c else c}</th><td>{m}</td><td>{a}</td><td class="shown"><b>{b}</b><i style="--a:{a / 2.4:.0f}%;--b:{b / 2.4:.0f}%"></i></td></tr>' for c, m, a, b in DLSSG)


def questions(lang):
    """[(question, answer)] of faq.html"""
    return [tuple(pair(part.lstrip("? ") if n == 0 else part, lang) for n, part in enumerate(block.split("\n", 1)))
            for block in re.split(r"\n\s*\n", read(SITE / "faq.html").strip())]


def fill(text, lang, page, values):
    text = say(text, lang)
    for _ in range(2):  # a part may hold a name itself
        text = re.sub(r"%([a-z_]+)%", lambda m: str(values[m[1]]) if m[1] in values else m[0], text)
    return re.sub(r"%scene:(\w+)%", lambda m: scene(m[1], lang, values["release"]).replace("%root%", values["root"]), text)


# ---- Whole pages

KOFI = '<svg viewBox="0 0 24 24" width="28" height="28" aria-hidden="true"><path d="M2 6h15v8.5a4.5 4.5 0 0 1-4.5 4.5h-6A4.5 4.5 0 0 1 2 14.5zM18.5 6.5h.5a4 4 0 0 1 0 8h-.7v-2.3h.7a1.7 1.7 0 0 0 0-3.4h-.5z"/><path class="heart" d="M9.5 15.2 6.3 12a2 2 0 0 1 3.2-2.3A2 2 0 0 1 12.7 12z"/></svg>'
HEART = '<svg viewBox="0 0 24 24" width="20" height="20" aria-hidden="true"><path class="heart" d="M12 21 3.3 12.2a5.4 5.4 0 0 1 8.7-6.3 5.4 5.4 0 0 1 8.7 6.3z"/></svg>'
PATREON = '<svg viewBox="0 0 24 24" width="28" height="28" aria-hidden="true"><path d="M2 3h3.8v18H2z"/><circle cx="15" cy="9.8" r="6.8"/></svg>'


def frame(lang, page, title, description, body, data, extra=""):
    root, other = root_of(lang, page), "ru" if lang == "en" else "en"
    url = lambda l: BASE + path_of(l, page)
    style, script = (hashlib.sha256(read(SITE / f).encode()).hexdigest()[:8] for f in ("site.css", "site.js"))
    home = link(lang, page, "home")
    alternates = "\n".join(f'<link rel="alternate" hreflang="{h}" href="{url(l)}">' for h, l in (("en", "en"), ("ru", "ru"), ("x-default", "en")))
    current = lambda p: ' aria-current="page"' if p == page else ""
    here = lambda p: '<i class="here"></i>' if p == page else ""
    google = "\n".join(f'<meta name="google-site-verification" content="{g}">' for g in GOOGLE)
    return say(f"""<!DOCTYPE html>
<html lang="{lang}">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>{esc(title)}</title>
<meta name="description" content="{esc(description)}">
{google}
<link rel="canonical" href="{url(lang)}">
{alternates}
<meta name="theme-color" content="#0a1119">
<meta property="og:type" content="website">
<meta property="og:site_name" content="SOTF Complete">
<meta property="og:locale" content="[[en_US||ru_RU]]">
<meta property="og:url" content="{url(lang)}">
<meta property="og:title" content="{esc(title)}">
<meta property="og:description" content="{esc(description)}">
<meta property="og:image" content="{BASE}logo/social-preview.png">
<meta property="og:image:width" content="1280">
<meta property="og:image:height" content="640">
<meta name="twitter:card" content="summary_large_image">
<link rel="icon" type="image/svg+xml" href="{root}logo/sotf-complete-mark.svg">
<link rel="icon" type="image/png" sizes="96x96" href="{root}logo/icon-96.png">
<link rel="icon" sizes="16x16 32x32 48x48" href="{root}favicon.ico">
<link rel="apple-touch-icon" href="{root}logo/icon-180.png">
<style>@media (prefers-reduced-motion: no-preference) {{ @view-transition {{ navigation: auto; }} }}</style>
<link rel="stylesheet" href="{root}site.css?v={style}">
<script src="{root}site.js?v={script}" defer></script>
{extra}<script type="speculationrules">{{"prefetch":[{{"where":{{"href_matches":"{urlsplit(BASE).path}*"}},"eagerness":"moderate"}}]}}</script>
<script type="application/ld+json">
{json.dumps({"@context": "https://schema.org", "@graph": data}, ensure_ascii=False, indent=1).replace("</", "<" + chr(92) + "/")}
</script>
</head>
<body>
<a class="skip" href="#top">[[To the content||К содержанию]]</a>
<header class="bar">
  <a class="brand" href="{home}"><img src="{root}logo/sotf-complete-mark.svg" width="32" height="32" alt="">SOTF Complete</a>
  <nav aria-label="[[Pages||Страницы]]">
    <a href="{link(lang, page, "features")}"{current("features")}>[[Features||Функции]]{here("features")}</a>
    <a href="{link(lang, page, "install")}"{current("install")}>[[Install||Установка]]{here("install")}</a>
    <a href="{home if page != "home" else ""}#questions">[[Questions||Вопросы]]</a>
    <a href="{REPO}">GitHub</a>
  </nav>
  <a class="support" href="#thanks">{HEART}<span>[[Support||Поддержать]]</span></a>
  <a class="language" href="{root + path_of(other, page) or "./"}" hreflang="{other}" lang="{other}">{"Русский" if other == "ru" else "English"}</a>
  <a class="get" href="{home if page != "home" else ""}#download">[[Download||Скачать]]</a>
<i class="read" aria-hidden="true"></i></header>
""", lang) + body + say(f"""
<footer class="foot">
  <section class="thanks" id="thanks">
    <div class="wide">
      <h2>[[Say thank you||Сказать спасибо]]</h2>
      <p>[[SOTF Complete is free, and every feature stays free. If you like it, you can buy its author a coffee on <span class="whole">Ko-fi</span> or join on Patreon. It is optional, and money unlocks nothing extra.||SOTF Complete бесплатный, и все функции останутся бесплатными. Если мод вам по душе, можно угостить автора кофе на <span class="whole">Ko-fi</span> или подписаться на Patreon. Это по желанию: за деньги ничего дополнительно не открывается.]]</p>
      <p class="buttons"><a class="give kofi" href="https://ko-fi.com/flopsy2iq">{KOFI}<span>[[Buy a coffee on Ko-fi||Угостить кофе на Ko-fi]]</span></a> <a class="give patreon" href="https://www.patreon.com/c/flopsy2iq">{PATREON}<span>[[Join on Patreon||Подписаться на Patreon]]</span></a></p>
    </div>
  </section>
  <div class="wide">
    <ul>
      <li><a href="{home}">SOTF Complete</a></li>
      <li><a href="{link(lang, page, "features")}">[[All features||Все функции]]</a></li>
      <li><a href="{link(lang, page, "install")}">[[How to install||Как установить]]</a></li>
      <li><a href="{REPO}/releases">[[All versions||Все версии]]</a></li>
      <li><a href="{REPO}">[[Source code||Исходный код]]</a></li>
      <li><a href="https://youtu.be/{TRAILER}">[[Trailer||Трейлер]]</a></li>
      <li><a href="https://github.com/flopsy2iqq/sotf-dlssg">sotf-dlssg</a></li>
      <li><a href="https://ac-dlssg.flopsy2iq.love/{"ru/" if lang == "ru" else ""}">[[For Assetto Corsa: ac-dlssg||Для Assetto Corsa: ac-dlssg]]</a></li>
    </ul>
    <p>[[An unofficial fan project, not affiliated with, endorsed or supported by Endnight Games. Sons Of The Forest is a trademark of its owner. In the comparisons both sides are the running game, filmed by the mod's own camera.||Неофициальный проект фанатов: он не связан с Endnight Games, не одобрен и не поддерживается ими. Sons Of The Forest является товарным знаком своего владельца. В сравнениях с обеих сторон работающая игра, снятая камерой самого мода.]]</p>
  </div>
</footer>
</body>
</html>
""", lang)


def crumbs(lang, page, name):
    return {"@type": "BreadcrumbList", "itemListElement": [
        {"@type": "ListItem", "position": 1, "name": "SOTF Complete", "item": BASE + path_of(lang, "home")},
        {"@type": "ListItem", "position": 2, "name": name, "item": BASE + path_of(lang, page)}]}


def software(lang, release, description, count):
    return {"@type": "SoftwareApplication", "@id": BASE + "#mod", "name": "SOTF Complete", "alternateName": ["sotf-complete", "Sons Of The Forest Complete"],
            "description": description, "url": BASE + path_of(lang, "home"), "applicationCategory": "GameApplication", "applicationSubCategory": pair("Game mod||Мод для игры", lang),
            "operatingSystem": "Windows 10, Windows 11, Linux", "softwareVersion": release["version"], "datePublished": "2026-12-27", "dateModified": release["published"],
            "downloadUrl": f"{REPO}/releases/download/v{release['version']}/{release['files']['windows']['name']}", "fileSize": f"{release['files']['windows']['size'] / 1e6:.1f} MB",
            "softwareRequirements": "Sons Of The Forest (Steam)", "releaseNotes": f"{REPO}/releases/tag/v{release['version']}", "license": "https://www.gnu.org/licenses/gpl-3.0.html",
            "isAccessibleForFree": True, "offers": {"@type": "Offer", "price": "0", "priceCurrency": "USD"}, "image": BASE + "logo/social-preview.png",
            "screenshot": [f"{BASE}media/page/{s}-with-2400.webp" for s in SCENES], "featureList": pair(f"{count} features for light, weather, sound, building, interface and speed||{count} {many(count, 'функция', 'функции', 'функций')} для света, погоды, звука, строительства, интерфейса и скорости", lang),
            "author": {"@type": "Person", "name": "flopsy2iq", "url": "https://flopsy2iq.love", "sameAs": ["https://github.com/flopsy2iqq"]}, "sameAs": [REPO],
            "about": {"@type": "VideoGame", "name": "Sons Of The Forest", "url": "https://store.steampowered.com/app/1326470/Sons_Of_The_Forest/"}}


# How to report a weakness (RFC 9116). Renew the date once a year: --check complains a month before.
EXPIRES = "2027-12-01T00:00:00Z"
SECURITY_TXT = f"""Contact: {REPO}/security/advisories/new
Expires: {EXPIRES}
Preferred-Languages: en, ru
Canonical: {BASE}.well-known/security.txt
Policy: {REPO}/blob/main/SECURITY.md
"""


def style_hashes(out):
    blocks = {b for name, text in out.items() if name.endswith(".html") for b in re.findall(r"<style>(.*?)</style>", text, re.S)}
    return sorted("'sha256-" + base64.b64encode(hashlib.sha256(b.encode()).digest()).decode() + "'" for b in blocks)


def headers(out):
    """What Cloudflare sends with every answer, after the OWASP Secure Headers Project. The pages load
    nothing from elsewhere; the one exception is the YouTube player, after a click."""
    policy = "; ".join(("default-src 'none'", "script-src 'self' 'inline-speculation-rules'", "style-src 'self' 'unsafe-inline'",
                        "style-src-elem 'self' " + " ".join(style_hashes(out)), "style-src-attr 'unsafe-inline'", "img-src 'self'", "media-src 'self'",
                        "font-src 'self'", "connect-src 'self'", "manifest-src 'self'", "frame-src https://www.youtube-nocookie.com", "object-src 'none'",
                        "base-uri 'self'", "form-action 'none'", "frame-ancestors 'none'", "upgrade-insecure-requests"))
    return f"""/*
  Content-Security-Policy: {policy}
  Strict-Transport-Security: max-age=31536000
  X-Content-Type-Options: nosniff
  X-Frame-Options: DENY
  Referrer-Policy: strict-origin-when-cross-origin
  Permissions-Policy: camera=(), microphone=(), geolocation=(), payment=(), usb=()
  Cross-Origin-Opener-Policy: same-origin
  ! Access-Control-Allow-Origin

https://:project.pages.dev/*
  X-Robots-Tag: noindex

https://:version.:project.pages.dev/*
  X-Robots-Tag: noindex
"""


def build():
    release, out = json.loads(read(SITE / "release.json")), {}
    out["site.css"], out["site.js"] = read(SITE / "site.css"), read(SITE / "site.js")
    out[f"{INDEXNOW}.txt"] = INDEXNOW
    out["robots.txt"] = f"User-agent: *\nAllow: /\n\nSitemap: {BASE}sitemap.xml\n"
    out[".well-known/security.txt"] = SECURITY_TXT
    out["CNAME"] = urlsplit(BASE).hostname + "\n"  # GitHub Pages sends the old address on to this one
    for lang in LANGS:
        parts = features(lang); every = [f for _, p in parts for f in p]; count = len(every)
        n = {s: sum(f[3] == s for f in every) for s in ("works", "runs", "written")}
        common = dict(release=release, version=release["version"], repo=REPO, count=count, count_word=many(count, "функция", "функции", "функций"), **n)

        # The first page
        values = dict(common, root=root_of(lang, "home"), features=link(lang, "home", "features"), install=link(lang, "home", "install"), fps=fps(lang), frames=frames(lang), tapes=tapes(lang), buttons=buttons(release, lang))
        asked = questions(lang)
        values["faq"] = "\n".join(f"  <details><summary>{q}</summary><p>{a}</p></details>" for q, a in asked)
        title = pair("SOTF Complete: the all-in-one mod for Sons Of The Forest||SOTF Complete: мод «всё в одном» для Sons Of The Forest", lang)
        text = pair("SOTF Complete: one free mod for Sons Of The Forest instead of dozens. Fixes, more FPS, easier building, better sound and picture, each with a switch.||"
                    "SOTF Complete: один бесплатный мод для Sons Of The Forest вместо десятков. Исправления, больше FPS, стройка, звук и картинка, и всё с выключателями.", lang)
        data = [software(lang, release, text, count),
                {"@type": "WebSite", "name": "SOTF Complete", "alternateName": ["sotf-complete", "Sons Of The Forest Complete"], "url": BASE + path_of(lang, "home"), "inLanguage": lang},
                {"@type": "VideoObject", "name": pair("SOTF Complete: trailer of the Sons Of The Forest overhaul mod||SOTF Complete: трейлер большого мода для Sons Of The Forest", lang),
                 "description": pair("Scenes of Sons Of The Forest with the mod and without it: mist, storms, indoor sound, stars, building and snow.||Сцены Sons Of The Forest с модом и без него: туман, грозы, звук в доме, звёзды, строительство и снег.", lang),
                 "thumbnailUrl": BASE + "media/page/trailer-1920.webp", "uploadDate": "2026-12-27", "duration": "PT1M41S", "embedUrl": f"https://www.youtube.com/embed/{TRAILER}", "url": f"https://youtu.be/{TRAILER}"},
                {"@type": "FAQPage", "inLanguage": lang, "mainEntity": [{"@type": "Question", "name": q, "acceptedAnswer": {"@type": "Answer", "text": plain(a)}} for q, a in asked]}]
        first = "".join(f'<link rel="preload" as="image" fetchpriority="high" imagesrcset="%root%media/page/dawn-{k}-1200.webp 1200w, %root%media/page/dawn-{k}-2400.webp 2400w" imagesizes="max(100vw, 140vh)">\n' for k in ("with", "without"))
        out[path_of(lang, "home") + "index.html"] = frame(lang, "home", title, text, fill(read(SITE / "home.html"), lang, "home", values), data, first.replace("%root%", values["root"]))

        # The features
        who = {False: pair("Changes only your game||Меняет только вашу игру", lang), True: pair("Runs on the host, for everybody||Работает у хоста, для всех", lang)}
        state = {"works": pair("Seen at work in the game||Проверено в игре", lang), "runs": pair("Runs, not looked at closely yet||Запускается, ещё не рассмотрено", lang), "written": pair("Not tried in the game yet||В игре ещё не пробовали", lang)}
        title = pair(f"All {count} features of SOTF Complete for Sons Of The Forest||Все {count} {common['count_word']} SOTF Complete, мода для Sons Of The Forest", lang)
        text = pair(f"Every feature of the Sons Of The Forest mod SOTF Complete: sound, light, weather, wildlife, building, interface, co-op and speed, and how far each one is.||"
                    f"Каждая функция мода SOTF Complete для Sons Of The Forest: звук, свет, погода, живность, строительство, интерфейс, кооператив, скорость и готовность.", lang)
        blocks = "\n".join(f'<section class="group" aria-labelledby="{esc(slug(t))}">\n<h2 id="{esc(slug(t))}">{esc(t)}</h2>\n<ul class="list">\n' + "\n".join(
            f'<li id="{name}"><h3><code>{name}</code></h3><p>{inline(d, lang, "features")}</p><p class="state {s}">{who[h]}<br>{state[s]}</p></li>' for name, d, h, s in p) + "\n</ul>\n</section>" for t, p in parts)
        contents = "\n".join(f'<li><a href="#{esc(slug(t))}">{esc(t)}</a> <span>{len(p)}</span></li>' for t, p in parts)
        body = say(f"""<main id="top" class="doc">
<header class="wide">
<h1>[[All {count} features||Все {count} {common['count_word']}]]</h1>
<p class="lead">[[What SOTF Complete changes in Sons Of The Forest, one by one. The names are the switches in <code>sotf-complete.ini</code>; you find the same switches in the game, under Options, on the tab SOTF-COMPLETE.||Что SOTF Complete меняет в Sons Of The Forest, по порядку. Имена это переключатели в <code>sotf-complete.ini</code>; те же переключатели есть в игре: Настройки, вкладка SOTF-COMPLETE.]]</p>
<p class="find"><label for="find">[[Find a feature||Найти функцию]]</label><input type="search" id="find" autocomplete="off" placeholder="[[rain, fire, log||дождь, костёр, бревно]]"><output for="find" id="found" data-none="[[Nothing found. Try another word.||Ничего не нашлось. Попробуйте другое слово.]]"></output></p>
</header>
<div class="wide columns">
<nav class="contents" aria-label="[[On this page||На этой странице]]"><ul>
{contents}
</ul></nav>
<div class="text">
""", lang) + blocks + say(f"""
<p>[[Ideas that were dropped, and why, are in <a href="{REPO}/blob/main/docs/FEATURES.md">the list on GitHub</a>, together with what each feature costs per frame.||Что решено не делать и почему, написано в <a href="{REPO}/blob/main/docs/FEATURES.ru.md">списке на GitHub</a>, там же указано, сколько времени на кадр занимает каждая функция.]]</p>
</div>
</div>
</main>""", lang)
        out[path_of(lang, "features") + "index.html"] = frame(lang, "features", title, text, body, [crumbs(lang, "features", pair("All features||Все функции", lang))])

        # The guide
        guide = read(DOCS / ("INSTALL.md" if lang == "en" else "INSTALL.ru.md")).replace("<version>", release["version"]).replace("<версия>", release["version"])
        guide = re.sub(r"\n## [^\n]+\n(?:(?!\n## ).)*ko-fi\.com.*", "\n", guide, flags=re.S)  # GitHub needs its own thanks, here every page ends with them
        guide = guide[guide.index("\n", guide.index("\n# ") + 1):]
        intro, rest = guide.split("\n## ", 1); rest = "## " + rest
        contents = "\n".join(f'<li><a href="#{esc(slug(h))}">{esc(re.sub("[`*]", "", h))}</a></li>' for h in re.findall(r"^## (.+)$", rest, flags=re.M))
        title = pair("How to install SOTF Complete, a Sons Of The Forest mod||Как установить SOTF Complete, мод для Sons Of The Forest", lang)
        text = pair("Install the Sons Of The Forest mod SOTF Complete on Windows or Linux in a few steps, copy your saves, check the download, update it or remove it.||"
                    "Как поставить мод SOTF Complete для Sons Of The Forest на Windows или Linux, скопировать сохранения, проверить файл, обновить мод и удалить.", lang)
        body = say(f"""<main id="top" class="doc">
<header class="wide">
<h1>[[How to install SOTF Complete||Как установить SOTF Complete]]</h1>
<div class="lead">{markdown(intro, lang, "install")}</div>
<p class="buttons">{buttons(release, lang)}</p>
</header>
<div class="wide columns">
<nav class="contents" aria-label="[[On this page||На этой странице]]"><ul>
{contents}
</ul></nav>
<div class="text guide">
""", lang) + markdown(rest, lang, "install") + "\n</div>\n</div>\n</main>"
        out[path_of(lang, "install") + "index.html"] = frame(lang, "install", title, text, body, [crumbs(lang, "install", pair("How to install||Установка", lang))])

    # Wrong addresses, and the list of pages for the search engines
    lost = frame("en", "home", "Page not found: SOTF Complete", "This page of SOTF Complete does not exist.", '<main id="top" class="doc"><header class="wide"><h1>There is no such page</h1>'
                 '<p class="lead">The address may be old. Go to <a href="./">the first page</a>, <a href="features/">all features</a> or <a href="install/">how to install</a>.</p>'
                 '<p class="lead" lang="ru">Такой страницы нет. Вот <a href="ru/">главная</a>, <a href="ru/features/">все функции</a> и <a href="ru/install/">установка</a>.</p></header></main>', [])
    lost = re.sub(r'<link rel="(?:canonical|alternate)"[^>]*>\n|<meta property="og:[^>]*>\n|<script type="application/ld\+json">.*?</script>\n', "", lost, flags=re.S)
    lost = lost.replace('<meta charset="utf-8">', '<meta charset="utf-8">\n<base href="/">\n<meta name="robots" content="noindex">').replace('href="#', 'href="./#')
    out["404.html"] = lost
    urls = []
    for page in PAGES:
        for lang in LANGS:
            alternates = "".join(f'\n    <xhtml:link rel="alternate" hreflang="{h}" href="{BASE + path_of(l, page)}"/>' for h, l in (("en", "en"), ("ru", "ru"), ("x-default", "en")))
            images = "".join(f"\n    <image:image><image:loc>{BASE}media/page/{s}-{k}-2400.webp</image:loc></image:image>" for s in SCENES for k in ("with", "without")) if page == "home" else ""
            urls.append(f"  <url>\n    <loc>{BASE + path_of(lang, page)}</loc>\n    <lastmod>{release['updated']}</lastmod>{alternates}{images}\n  </url>")
    out["sitemap.xml"] = ('<?xml version="1.0" encoding="UTF-8"?>\n<urlset xmlns="http://www.sitemaps.org/schemas/sitemap/0.9" xmlns:xhtml="http://www.w3.org/1999/xhtml" '
                          'xmlns:image="http://www.google.com/schemas/sitemap-image/1.1">\n' + "\n".join(urls) + "\n</urlset>\n")
    out["_headers"] = headers(out)
    return out


# ---- Looking the pages over

class Page(HTMLParser):
    def __init__(self, text):
        super().__init__(); self.ids, self.links, self.wrong, self.h1, self.meta, self.alternates, self.data, self.title, self.base, self._in = set(), [], [], 0, {}, {}, [], "", "", None
        self.feed(text)

    def handle_starttag(self, tag, attrs):
        a = dict(attrs); self._in = "data" if a.get("type") == "application/ld+json" else tag
        if "id" in a:
            if a["id"] in self.ids: self.wrong.append(f"id {a['id']} twice")
            self.ids.add(a["id"])
        if tag == "h1": self.h1 += 1
        if tag == "base": self.base = a["href"]
        if tag == "img" and "alt" not in a: self.wrong.append(f"no alt: {a.get('src')}")
        if tag == "meta" and "name" in a: self.meta[a["name"]] = a["content"]
        if tag == "link" and "hreflang" in a: self.alternates[a["hreflang"]] = a["href"]
        if tag == "link" and a.get("rel") == "canonical": self.meta["canonical"] = a["href"]
        for key in ("href", "src", "poster", "data-src"):
            if a.get(key) is not None: self.links.append(a[key])
        for key in ("srcset", "imagesrcset"):
            if key in a: self.links += [s.split()[0] for s in a[key].split(",")]

    def handle_data(self, text):
        if self._in == "title": self.title += text
        if self._in == "data": self.data.append(text)

    def handle_endtag(self, tag): self._in = None


def look_over(out):
    wrong, pages = [], {name: Page(text) for name, text in out.items() if name.endswith(".html")}
    # What the security headers would block, and the date in security.txt
    for name, text in out.items():
        if name.endswith(".html"):
            if re.search(r"<[a-z][^>]*\son[a-z]+=", text): wrong.append(f"{name}: a script in an attribute")
            for attrs, body in re.findall(r"<script([^>]*)>(.*?)</script>", text, re.S):
                if body.strip() and not re.search(r'type="(?:application/ld\+json|speculationrules)"', attrs): wrong.append(f"{name}: a script inside of the page")
            wrong += [f"{name}: loads {u}" for u in re.findall(r'<(?:script|img|source|video|audio|iframe|link rel="stylesheet")[^>]*\s(?:src|href)="(https?:[^"]+)"', text)]
    left = (datetime.datetime.fromisoformat(EXPIRES.replace("Z", "+00:00")) - datetime.datetime.now(datetime.timezone.utc)).days
    if not 30 < left <= 366: wrong.append(f"security.txt: {left} days until it expires, it must be between 30 and 366")
    address = lambda name: BASE + ("" if name == "404.html" else name[:-len("index.html")])
    by_address = {address(n): p for n, p in pages.items() if n != "404.html"}
    for name, page in pages.items():
        say_ = lambda what: wrong.append(f"{name}: {what}")
        for w in page.wrong: say_(w)
        if page.h1 != 1: say_(f"{page.h1} headings of the first level")
        if left := re.search(r"\[\[|\]\]|\|\||%[a-z_:]+%|<version>|<версия>", out[name].replace("%command%", "")): say_(f"left over: {left[0]}")
        for text in page.data: json.loads(text)
        if name != "404.html":
            if not 30 <= len(page.title) <= 66: say_(f"title of {len(page.title)} letters")
            if not 110 <= len(page.meta["description"]) <= 160: say_(f"description of {len(page.meta['description'])} letters")
            if page.meta["canonical"] != address(name): say_("canonical address")
            for lang, there in page.alternates.items():
                if there not in by_address or by_address[there].alternates != page.alternates: say_(f"hreflang {lang}")
        for target in page.links:
            url = urljoin(urljoin(address(name), page.base), target)
            if not url.startswith(BASE): continue
            parts = urlsplit(url); file = unquote(parts.path)[len(urlsplit(BASE).path):]
            file = file + "index.html" if not file or file.endswith("/") else file
            if file not in out and not (DOCS / file).is_file(): say_(f"leads nowhere: {target}")
            elif parts.fragment and file in pages and unquote(parts.fragment) not in pages[file].ids: say_(f"no such place: {target}")
    return wrong


def ask_github():
    r = json.loads(subprocess.run(["gh", "release", "list", "--repo", REPO.split("github.com/")[1], "--limit", "1", "--json", "tagName"], capture_output=True, check=True, encoding="utf-8").stdout)[0]
    r = json.loads(subprocess.run(["gh", "release", "view", r["tagName"], "--repo", REPO.split("github.com/")[1], "--json", "tagName,publishedAt,assets"], capture_output=True, check=True, encoding="utf-8").stdout)
    pick = lambda end: next({"name": a["name"], "size": a["size"]} for a in r["assets"] if a["name"].endswith(end))
    day = r["publishedAt"][:10]
    data = {"version": r["tagName"].lstrip("v"), "published": day, "updated": day, "files": {"windows": pick(".zip"), "linux": pick("-linux.tar.gz")}}
    (SITE / "release.json").write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8", newline="\r\n")


def main():
    p = argparse.ArgumentParser(); p.add_argument("--check", action="store_true"); p.add_argument("--release", action="store_true"); o = p.parse_args()
    if o.release: ask_github()
    out = build(); wrong = look_over(out)
    for name, text in out.items():
        file = DOCS / name
        if o.check:
            if not file.is_file() or read(file) != text: wrong.append(f"{name}: not up to date, run python site/build.py")
        else:
            file.parent.mkdir(parents=True, exist_ok=True); file.write_text(text, encoding="utf-8", newline="\r\n")
    for w in wrong: print("WRONG", w)
    print(f"{len(out)} files, {len(wrong)} wrong"); sys.exit(bool(wrong))


if __name__ == "__main__": main()
