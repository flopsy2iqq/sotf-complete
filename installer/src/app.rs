//! The program's course: find the game, ask what is to be asked, do it, say what
//! was done.

use std::ffi::OsString;
use std::io;
use std::path::{Path, PathBuf};
use std::sync::Arc;
use std::time::Duration;

use crate::cli::{Action, Args};
use crate::game::{self, Hid, Wrong};
use crate::ini::{self, Quality};
use crate::install::{self, Request, Stop};
use crate::manifest::Manifest;
use crate::package::{self, Package, Problem};
use crate::paths::{self, local, within};
use crate::ui::{ask, Tone, Ui};
use crate::update::{self, Version, Web, Wrong as Failure, RELEASES};
use crate::{logs, os, steam, tr, uninstall};
use crate::{GAME, GAME_EXE, HID, INI, ISSUES, MANIFEST, MOD, PROGRAM, SETUP, SETUP_OLD, VERSION};

/// The PC around the program. The tests put in their own.
pub struct Env {
    /// The running program.
    pub exe: PathBuf,
    pub steam_roots: Vec<PathBuf>,
    /// Where the log archive goes: the first folder that takes it.
    pub archive_dirs: Vec<PathBuf>,
    pub game_running: Box<dyn Fn() -> bool>,
    /// Whether this account may write into a folder.
    pub writable: Box<dyn Fn(&Path) -> io::Result<bool>>,
    /// Whether the program has administrator rights already.
    pub elevated: bool,
    /// Runs the program again with administrator rights and these arguments.
    pub elevate: Box<dyn Fn(&[OsString]) -> io::Result<i32>>,
    /// Whether this is Linux, where Steam's Proton runs the game.
    pub linux: bool,
    /// The way to GitHub; `None` in a build that does not go online.
    pub web: Option<Arc<dyn Web>>,
    /// How long the menu waits for it when it opens.
    pub patience: Duration,
    /// Where a fetched package is unpacked, in a folder of its own.
    pub scratch: PathBuf,
    /// Runs a program in this window and returns its exit code.
    pub start: Box<dyn Fn(&Path, &[OsString]) -> io::Result<i32>>,
}

impl Env {
    pub fn of_this_pc() -> Env {
        let exe = std::env::current_exe().unwrap_or_default();
        let again = exe.clone();
        let beside = exe.parent().map(Path::to_path_buf);
        Env {
            exe,
            steam_roots: steam::roots(),
            archive_dirs: os::desktop().into_iter().chain(beside).collect(),
            game_running: Box::new(|| os::process_running(GAME_EXE)),
            writable: Box::new(paths::writable),
            elevated: os::elevated(),
            elevate: Box::new(move |args| os::run_as_administrator(&again, args)),
            linux: cfg!(unix),
            #[cfg(feature = "update")]
            web: Some(Arc::new(crate::net::Net)),
            #[cfg(not(feature = "update"))]
            web: None,
            patience: update::PATIENCE,
            scratch: os::scratch(),
            start: Box::new(|exe, args| Ok(std::process::Command::new(exe).args(args).status()?.code().unwrap_or(1))),
        }
    }

    fn folder(&self) -> &Path {
        self.exe.parent().unwrap_or(Path::new(""))
    }
}

/// Runs the program and returns its exit code.
pub fn run(args: &Args, env: &Env, ui: &mut dyn Ui) -> i32 {
    if args.action == Action::Help {
        help(ui);
        return 0;
    }
    say_title(ui);
    if env.linux && env.elevated {
        let lang = ui.lang();
        ui.say(
            Tone::Bad,
            &tr!(
                lang,
                "Run this program as yourself, without sudo: Proton cannot use files that belong to root.",
                "Запустите программу от своего имени, без sudo: Proton не сможет пользоваться файлами, которые принадлежат root."
            ),
        );
        return 1;
    }
    let Some(game) = find_game(args, env, ui) else { return 1 };
    // Still there when that program has not ended yet; then the next start gets it.
    let _ = std::fs::remove_file(within(&game, SETUP_OLD));
    let done = match args.action {
        Action::Install => install(&game, args.quality, args, env, ui),
        Action::Uninstall => uninstall(&game, args.yes, env, ui),
        Action::Update => update_if_newer(&game, args, env, ui),
        Action::CollectLogs => collect_logs(&game, env, ui),
        Action::Menu | Action::Help => {
            menu(game, args, env, ui);
            true
        }
    };
    i32::from(!done)
}

fn say_title(ui: &mut dyn Ui) {
    ui.say(Tone::Title, &format!("{MOD} {VERSION}, {GAME}"));
}

pub fn help(ui: &mut dyn Ui) {
    let lang = ui.lang();
    ui.say(
        Tone::Plain,
        &tr!(
            lang,
            "{PROGRAM} [folder of the game] [switches]

Without switches it shows a menu.

  --install          install or update
  --uninstall        remove the mod
  --update           fetch the newest version from GitHub and install it
  --collect-logs     make a zip for a bug report
  --game <folder>    the folder with {GAME_EXE}; found through Steam without it
  --quality <tier>   auto: picked for this computer (recommended),
                     or low, medium, high, ultra; with --install
  --yes              answer yes: move another program's hid.dll aside, keep the settings
  --offline          do not ask GitHub for a newer version when the menu opens
  --help             this text

Exit codes: 0 done, 1 refused or failed, 2 wrong command line.",
            "{PROGRAM} [папка игры] [параметры]

Без параметров открывается меню.

  --install          установить или обновить
  --uninstall        удалить мод
  --update           скачать новейшую версию с GitHub и установить
  --collect-logs     собрать zip для сообщения об ошибке
  --game <папка>     папка с {GAME_EXE}; без параметра ищется через Steam
  --quality <режим>  auto: подбирается под компьютер (рекомендуется),
                     или low, medium, high, ultra; вместе с --install
  --yes              отвечать «да»: убрать чужой hid.dll в копию, оставить настройки
  --offline          не спрашивать у GitHub новую версию при открытии меню
  --help             этот текст

Коды выхода: 0 сделано, 1 отказ или ошибка, 2 неверная командная строка."
        ),
    );
}

// ---- the game folder

fn find_game(args: &Args, env: &Env, ui: &mut dyn Ui) -> Option<PathBuf> {
    let lang = ui.lang();
    if let Some(given) = &args.game {
        let game = game::locate(given);
        let Err(wrong) = game::check(&game) else { return Some(game) };
        say_wrong(ui, &game, wrong);
        let may_ask = args.action == Action::Menu && ui.interactive();
        return if may_ask { pick(ui, Some(game)) } else { None };
    }
    // The copy in <game>\sotf-complete belongs to that game.
    if env.folder().file_name().is_some_and(|name| name.eq_ignore_ascii_case(MOD)) {
        if let Some(game) = env.folder().parent().filter(|game| game::check(game).is_ok()) {
            return Some(game.to_path_buf());
        }
    }
    if let Some(game) = steam::find_game(&env.steam_roots) {
        return Some(game);
    }
    if ui.interactive() {
        let text = if env.linux {
            tr!(lang, "The game was not found through Steam. Choose its folder.", "Через Steam игра не нашлась. Выберите её папку.")
        } else {
            tr!(
                lang,
                "The game was not found through Steam. Choose its folder in the window that opened.",
                "Через Steam игра не нашлась. Выберите её папку в открывшемся окне."
            )
        };
        ui.say(Tone::Plain, &text);
        return pick(ui, None);
    }
    let example = if env.linux { "/games/steamapps/common/" } else { "D:\\Games\\" };
    ui.say(
        Tone::Bad,
        &tr!(
            lang,
            "The game was not found through Steam. Name its folder: --game \"{example}{GAME}\"",
            "Через Steam игра не нашлась. Укажите её папку: --game \"{example}{GAME}\""
        ),
    );
    None
}

/// The window for choosing a folder, until the folder is the game's. `None` when cancelled.
fn pick(ui: &mut dyn Ui, mut start: Option<PathBuf>) -> Option<PathBuf> {
    let lang = ui.lang();
    let title = tr!(lang, "Choose the {GAME} folder, the one with {GAME_EXE}", "Выберите папку {GAME}, ту, где лежит {GAME_EXE}");
    loop {
        let Some(chosen) = ui.pick_folder(&title, start.as_deref()) else {
            ui.say(Tone::Warn, &tr!(lang, "No game folder was chosen.", "Папка игры не выбрана."));
            return None;
        };
        let game = game::locate(&chosen);
        match game::check(&game) {
            Ok(()) => return Some(game),
            Err(wrong) => say_wrong(ui, &game, wrong),
        }
        start = Some(game);
    }
}

fn say_wrong(ui: &mut dyn Ui, dir: &Path, wrong: Wrong) {
    let (lang, dir) = (ui.lang(), dir.display());
    let text = match wrong {
        Wrong::NoFolder => tr!(lang, "{dir}: there is no such folder.", "{dir}: такой папки нет."),
        Wrong::Server => tr!(
            lang,
            "{dir}: this is a dedicated server. The mod belongs into the game itself.",
            "{dir}: это выделенный сервер. Мод ставится в саму игру."
        ),
        Wrong::NoGame => tr!(
            lang,
            "{dir}: there is no {GAME_EXE} in this folder, so it is not the game's.",
            "{dir}: в этой папке нет {GAME_EXE}, значит, это не папка игры."
        ),
    };
    ui.say(Tone::Bad, &text);
}

// ---- menu

fn menu(mut game: PathBuf, args: &Args, env: &Env, ui: &mut dyn Ui) {
    let lang = ui.lang();
    let has_package = env.folder().join("files").is_dir();
    let mut chosen = args.quality;
    let mut first = true;
    // Only for a person: a script that pipes its keys in does not want to wait.
    let web = env.web.as_ref().filter(|_| ui.interactive() && !args.offline);
    let mut newest = web.and_then(|web| look(web, env.patience, ui));
    loop {
        // The first menu stands below what the program said so far. Whoever comes
        // back finds the menu alone; a run with --yes keeps everything it wrote.
        if !std::mem::take(&mut first) && !args.yes && ui.clear() {
            say_title(ui);
        }
        let manifest = Manifest::load(&game);
        let removable = !matches!(manifest, Ok(None));
        let present = removable || matches!(game::hid(&game, None), Ok(Hid::Ours));
        let set = std::fs::read(within(&game, INI)).ok().and_then(|text| Quality::parse(&ini::get(&text, "general", "quality")?));
        let quality = chosen.or(set).unwrap_or(Quality::Auto);
        let state = match &manifest {
            Ok(Some(m)) if !matches!(game::hid(&game, Some(m)), Ok(Hid::Ours)) => {
                tr!(lang, "The mod is there only in part: {HID} is missing or another program's.", "Мод на месте лишь частично: {HID} нет или он от другой программы.")
            }
            Ok(Some(m)) => {
                let version = &m.version;
                tr!(lang, "The mod is installed, version {version}.", "Мод установлен, версия {version}.")
            }
            _ if present => tr!(lang, "The mod is there, but without a record of its install.", "Мод на месте, но записи об установке нет."),
            _ => tr!(lang, "The mod is not installed.", "Мод не установлен."),
        };
        let folder = game.display();
        let newer = newest.filter(|newest| *newest > here(manifest.as_ref().ok().and_then(Option::as_ref), has_package));
        ui.say(Tone::Plain, "");
        ui.say(Tone::Plain, &tr!(lang, "Game folder: {folder}", "Папка игры: {folder}"));
        ui.say(Tone::Plain, &state);
        if let Some(newer) = newer {
            ui.say(Tone::Good, &tr!(lang, "Version {newer} is out.", "Вышла версия {newer}."));
        } else if web.is_some() && !has_package {
            if newest.is_some() {
                say_newest(ui);
            } else {
                ui.say(Tone::Plain, &tr!(lang, "GitHub did not answer, so it is not known whether there is a newer version.", "GitHub не ответил, поэтому неизвестно, есть ли версия новее."));
            }
        }
        ui.say(Tone::Plain, "");
        if let Some(newer) = newer {
            let text = if present {
                tr!(lang, "  1  Update to {newer} (Enter)", "  1  Обновить до {newer} (Enter)")
            } else {
                tr!(lang, "  1  Install {newer} (Enter)", "  1  Установить {newer} (Enter)")
            };
            ui.say(Tone::Title, &text);
            say_quality(ui, quality);
        } else if web.is_some() && !has_package {
            ui.say(Tone::Title, &tr!(lang, "  1  Look for an update (Enter)", "  1  Проверить обновления (Enter)"));
        } else if has_package {
            let text = if present {
                tr!(lang, "  1  Update (Enter)", "  1  Обновить (Enter)")
            } else {
                tr!(lang, "  1  Install (Enter)", "  1  Установить (Enter)")
            };
            ui.say(Tone::Title, &text);
            say_quality(ui, quality);
        }
        if removable {
            ui.say(Tone::Plain, &tr!(lang, "  3  Uninstall", "  3  Удалить"));
        }
        ui.say(Tone::Plain, &tr!(lang, "  4  Collect logs for a bug report", "  4  Собрать логи для сообщения об ошибке"));
        ui.say(Tone::Plain, &tr!(lang, "  5  Choose another game folder", "  5  Выбрать другую папку игры"));
        if newer.is_some() && has_package {
            ui.say(Tone::Plain, &tr!(lang, "  6  Install {VERSION} from this folder", "  6  Установить {VERSION} из этой папки"));
        }
        ui.say(Tone::Plain, &tr!(lang, "  0  Exit", "  0  Выход"));

        loop {
            let Some(key) = ui.key() else { return };
            match key {
                '1' | '\r' | '\n' if newer.is_some() => {
                    let (Some(web), Some(newer)) = (web, newer) else { continue };
                    if update(&game, newer, chosen, args.yes, web, env, ui) {
                        // This program is the old version now.
                        ui.say(Tone::Plain, "");
                        ui.say(Tone::Plain, &tr!(lang, "Press any key to close this window.", "Нажмите любую клавишу, чтобы закрыть окно."));
                        ui.key();
                        return;
                    }
                }
                '1' | '6' | '\r' | '\n' if has_package && (key == '6') == newer.is_some() => {
                    if install(&game, chosen, args, env, ui) {
                        chosen = None;
                    }
                }
                '1' | '\r' | '\n' if web.is_some() => {
                    newest = web.and_then(|web| look(web, update::ASKED, ui));
                    break;
                }
                '2' if has_package || newer.is_some() => {
                    chosen = Some(quality.next());
                    break;
                }
                '3' if removable => {
                    uninstall(&game, args.yes, env, ui);
                }
                '4' => {
                    collect_logs(&game, env, ui);
                }
                '5' => {
                    if let Some(other) = pick(ui, Some(game.clone())) {
                        game = other;
                        chosen = args.quality;
                        break;
                    }
                }
                '0' | '\u{1b}' => return,
                _ => continue,
            }
            ui.say(Tone::Plain, "");
            ui.say(Tone::Plain, &tr!(lang, "Press any key for the menu.", "Нажмите любую клавишу, чтобы вернуться в меню."));
            if ui.key().is_none() {
                return;
            }
            break;
        }
    }
}

fn say_quality(ui: &mut dyn Ui, quality: Quality) {
    let lang = ui.lang();
    let quality = quality.text();
    ui.say(Tone::Plain, &tr!(lang, "  2  Quality: {quality}", "  2  Качество: {quality}"));
    ui.say(
        Tone::Plain,
        &tr!(
            lang,
            "     auto (recommended: picked for this computer), low, medium, high, ultra",
            "     auto (рекомендуется: подбирается под компьютер), low, medium, high, ultra"
        ),
    );
}

// ---- update

/// The version that a newer one has to beat: the installed one, or that of the package
/// beside this program, whichever is newer.
fn here(manifest: Option<&Manifest>, has_package: bool) -> Version {
    let own = Version::parse(VERSION).expect("a version of three numbers");
    match manifest.and_then(|m| Version::parse(&m.version)) {
        Some(installed) if has_package => installed.max(own),
        Some(installed) => installed,
        None => own,
    }
}

fn look(web: &Arc<dyn Web>, patience: Duration, ui: &mut dyn Ui) -> Option<Version> {
    let lang = ui.lang();
    ui.say(Tone::Plain, &tr!(lang, "Looking on GitHub for a newer version...", "Проверяю на GitHub, нет ли версии новее..."));
    update::look(web, patience)
}

fn say_newest(ui: &mut dyn Ui) {
    let lang = ui.lang();
    ui.say(Tone::Plain, &tr!(lang, "This is the newest version.", "Это новейшая версия."));
}

/// `--update`, for scripts.
fn update_if_newer(game: &Path, args: &Args, env: &Env, ui: &mut dyn Ui) -> bool {
    let lang = ui.lang();
    let Some(web) = &env.web else {
        ui.say(
            Tone::Bad,
            &tr!(
                lang,
                "This build does not go online. Newer versions are on the page you downloaded it from.",
                "Эта сборка не выходит в интернет. Новые версии лежат на странице, с которой вы её скачали."
            ),
        );
        return false;
    };
    let newest = match update::newest(&**web) {
        Ok(newest) => newest,
        Err(e) => {
            say_failed(&Failure::Net(e), ui);
            return false;
        }
    };
    let manifest = Manifest::load(game).ok().flatten();
    if newest <= here(manifest.as_ref(), false) {
        say_newest(ui);
        return true;
    }
    update(game, newest, args.quality, args.yes, web, env, ui)
}

/// Fetches this version and lets its own setup program install it.
fn update(game: &Path, version: Version, quality: Option<Quality>, yes: bool, web: &Arc<dyn Web>, env: &Env, ui: &mut dyn Ui) -> bool {
    let lang = ui.lang();
    if !closed(env, ui) {
        return false;
    }
    ui.say(Tone::Plain, &tr!(lang, "Fetching {version} from GitHub...", "Скачиваю {version} с GitHub..."));
    let mut shown = None;
    let mut loaded = |bytes: usize| {
        let tenths = bytes / 100_000;
        if shown != Some(tenths) {
            shown = Some(tenths);
            let (whole, part) = (tenths / 10, tenths % 10);
            ui.progress(&tr!(lang, "  {whole}.{part} MB", "  {whole},{part} МБ"));
        }
    };
    let fetched = update::fetch(&**web, version, cfg!(unix), &mut loaded).and_then(|bytes| {
        let folder = update::Folder::new(&env.scratch).map_err(|e| Failure::Unpack(e.to_string()))?;
        let program = folder.unpack(&update::archive(version, cfg!(unix)), &bytes)?;
        Ok((folder, program))
    });
    let (_folder, program) = match fetched {
        Ok(fetched) => fetched,
        Err(wrong) => {
            say_failed(&wrong, ui);
            return false;
        }
    };
    let mut args: Vec<OsString> = vec!["--install".into(), "--updating".into()];
    if let Some(quality) = quality {
        args.extend(["--quality".into(), quality.text().into()]);
    }
    if yes {
        args.push("--yes".into());
    }
    args.extend(["--game".into(), game.into()]);
    let done = (env.start)(&program, &args);
    let why = match done {
        Ok(0) => return true,
        Ok(_) => String::new(),
        Err(e) => format!(" ({e})"),
    };
    ui.say(Tone::Bad, &tr!(lang, "The update did not finish{why}. You can also install it by hand: {RELEASES}", "Обновление не завершилось{why}. Можно поставить и вручную: {RELEASES}"));
    false
}

fn say_failed(wrong: &Failure, ui: &mut dyn Ui) {
    let lang = ui.lang();
    let text = match wrong {
        Failure::Net(e) => tr!(lang, "GitHub cannot be reached: {e}", "Не удалось связаться с GitHub: {e}"),
        Failure::Changed => tr!(
            lang,
            "The fetched file is not the one that was released: its SHA-256 differs. It was not opened.",
            "Скачанный файл отличается от выпущенного: не совпадает SHA-256. Он не открывался."
        ),
        Failure::Unpack(e) => tr!(lang, "The package could not be unpacked: {e}", "Не удалось распаковать архив: {e}"),
    };
    ui.say(Tone::Bad, &text);
    ui.say(Tone::Plain, &tr!(lang, "The newest version is also here: {RELEASES}", "Новейшая версия лежит и здесь: {RELEASES}"));
    nothing_changed(ui);
}

// ---- what install and uninstall share

fn closed(env: &Env, ui: &mut dyn Ui) -> bool {
    let running = (env.game_running)();
    if running {
        let lang = ui.lang();
        ui.say(
            Tone::Bad,
            &tr!(
                lang,
                "{GAME_EXE} is running. Close the game first. If its window is gone, wait a few seconds.",
                "{GAME_EXE} запущен. Сначала закройте игру. Если окна уже нет, подождите несколько секунд."
            ),
        );
    }
    !running
}

fn nothing_changed(ui: &mut dyn Ui) {
    let lang = ui.lang();
    ui.say(Tone::Warn, &tr!(lang, "Nothing was changed.", "Ничего не изменено."));
}

/// `None` to go on in this process; otherwise a run with administrator rights did
/// the work, or nobody could.
fn hand_over(game: &Path, args: &[&str], env: &Env, ui: &mut dyn Ui) -> Option<bool> {
    let lang = ui.lang();
    let folder = game.display();
    match (env.writable)(game) {
        Ok(true) => return None,
        no if env.linux => {
            let why = no.err().map(|e| format!(": {e}")).unwrap_or_default();
            ui.say(
                Tone::Bad,
                &tr!(
                    lang,
                    "Your account cannot write into {folder}{why}. Look who owns that folder, and whether its drive is mounted read-only.",
                    "Ваша учётная запись не может писать в {folder}{why}. Проверьте, кому принадлежит папка и не подключён ли диск только для чтения."
                ),
            );
            nothing_changed(ui);
            return Some(false);
        }
        Ok(false) => {}
        Err(e) => {
            ui.say(Tone::Bad, &tr!(lang, "Windows cannot write into {folder}: {e}", "Windows не может писать в {folder}: {e}"));
            nothing_changed(ui);
            return Some(false);
        }
    }
    if env.elevated {
        ui.say(
            Tone::Bad,
            &tr!(
                lang,
                "Windows lets not even an administrator write into {folder}. Check the permissions of that folder.",
                "Windows не даёт писать в {folder} даже администратору. Проверьте права на эту папку."
            ),
        );
        nothing_changed(ui);
        return Some(false);
    }
    ui.say(
        Tone::Warn,
        &tr!(
            lang,
            "This folder needs administrator rights: {folder}. Windows now asks for them, and the work goes on in a second window.",
            "Для этой папки нужны права администратора: {folder}. Сейчас Windows их запросит, и работа продолжится во втором окне."
        ),
    );
    let mut all: Vec<OsString> = args.iter().map(OsString::from).collect();
    all.extend(["--game".into(), game.into()]);
    match (env.elevate)(&all) {
        Ok(0) => {
            ui.say(Tone::Good, &tr!(lang, "The second window has finished.", "Второе окно закончило работу."));
            Some(true)
        }
        Ok(_) => {
            ui.say(Tone::Bad, &tr!(lang, "The second window did not finish the work.", "Второе окно не довело работу до конца."));
            Some(false)
        }
        Err(e) => {
            ui.say(Tone::Bad, &tr!(lang, "No administrator rights: {e}", "Прав администратора нет: {e}"));
            nothing_changed(ui);
            Some(false)
        }
    }
}

fn list(paths: &[impl AsRef<Path>]) -> String {
    paths.iter().map(|p| format!("\n  {}", local(&p.as_ref().display().to_string()))).collect()
}

// ---- install

fn install(game: &Path, quality: Option<Quality>, given: &Args, env: &Env, ui: &mut dyn Ui) -> bool {
    let (lang, yes) = (ui.lang(), given.yes);
    if !closed(env, ui) {
        return false;
    }
    let Some(package) = open_package(env, ui) else { return false };
    let dll = package.files.iter().find(|f| f.path.eq_ignore_ascii_case(HID)).map_or(&[][..], |f| &f.bytes);
    let missing = game::missing_functions(game, dll);
    if !missing.is_empty() {
        let missing = missing.join(", ");
        ui.say(
            Tone::Bad,
            &tr!(
                lang,
                "This version of the game needs functions that the mod's hid.dll does not have ({missing}), and would not start with it. Please report it: {ISSUES}",
                "Этой версии игры нужны функции, которых нет в hid.dll мода ({missing}), и с ним она не запустится. Сообщите, пожалуйста: {ISSUES}"
            ),
        );
        nothing_changed(ui);
        return false;
    }
    let old = Manifest::load(game).ok().flatten();
    let foreign = match game::hid(game, old.as_ref()) {
        Ok(Hid::Foreign(info)) => Some(info),
        Ok(_) => None,
        Err(e) => {
            ui.say(Tone::Bad, &tr!(lang, "{HID} in the game folder cannot be read: {e}", "Не удалось прочитать {HID} в папке игры: {e}"));
            nothing_changed(ui);
            return false;
        }
    };
    let replace_foreign = foreign.is_some();
    if let Some(info) = foreign {
        let who = match info.filter(|i| !i.product.is_empty()) {
            Some(info) => format!("\"{}\" {}", info.product, info.version),
            None => tr!(lang, "it does not say which", "какой, в нём не сказано"),
        };
        ui.say(
            Tone::Warn,
            &tr!(
                lang,
                "The game folder already holds the hid.dll of another program ({who}). sotf-complete needs this file name itself. The other file can be kept as a copy in sotf-complete\\backup: that program then does not work in the game until you uninstall sotf-complete, which puts the file back.",
                "В папке игры уже лежит hid.dll другой программы ({who}). sotf-complete нужно это же имя файла. Чужой файл можно сохранить в sotf-complete\\backup: та программа не будет работать в игре, пока вы не удалите sotf-complete, а при удалении файл вернётся на место."
            ),
        );
        if !yes && ask(ui, &tr!(lang, "Move it aside and install?", "Убрать его в копию и установить мод?"), false) != Some(true) {
            nothing_changed(ui);
            return false;
        }
    }
    let mut args = vec!["--install"];
    if given.updating {
        args.push("--updating");
    }
    if let Some(quality) = quality {
        args.extend(["--quality", quality.text()]);
    }
    if yes || replace_foreign {
        args.push("--yes");
    }
    if let Some(done) = hand_over(game, &args, env, ui) {
        if done {
            say_protected(ui, true);
        }
        return done;
    }
    match install::install(&Request { game, package: &package, exe: &env.exe, quality, replace_foreign }) {
        Ok(done) => {
            say_installed(game, done, given.updating, env, ui);
            if env.elevated {
                say_protected(ui, false);
            }
            true
        }
        Err(Stop::Foreign) => {
            // It appeared after the check above.
            ui.say(Tone::Bad, &tr!(lang, "Another program's hid.dll has just appeared. Run this again.", "Только что появился hid.dll другой программы. Запустите ещё раз."));
            nothing_changed(ui);
            false
        }
        Err(Stop::Failed { path, error, not_restored }) => {
            let path = local(&path);
            ui.say(Tone::Bad, &tr!(lang, "{path} could not be written: {error}", "Не удалось записать {path}: {error}"));
            if not_restored.is_empty() {
                ui.say(Tone::Warn, &tr!(lang, "The game folder is as it was before.", "Папка игры осталась такой, какой была."));
            } else {
                let list = list(&not_restored);
                ui.say(Tone::Bad, &tr!(lang, "These could not be put back:{list}", "Это не удалось вернуть на место:{list}"));
            }
            false
        }
    }
}

/// The game runs without administrator rights, so in a protected folder the mod can
/// write neither its settings nor its log. `sure` when this account was refused.
fn say_protected(ui: &mut dyn Ui, sure: bool) {
    let lang = ui.lang();
    let ini = local(INI);
    let text = if sure {
        tr!(
            lang,
            "The game folder is write-protected, and the game runs without administrator rights. So what you change on the mod's settings page lasts only until you close the game, and the mod writes no log. To change a setting for good, edit {ini} in a text editor started as administrator.",
            "Папка игры защищена от записи, а игра работает без прав администратора. Поэтому то, что вы меняете на странице настроек мода, действует только до закрытия игры, и лог мода не пишется. Чтобы изменить настройку насовсем, правьте {ini} в текстовом редакторе, запущенном от имени администратора."
        )
    } else {
        tr!(
            lang,
            "This ran with administrator rights. If the game folder is write-protected without them, what you change on the mod's settings page lasts only until you close the game. To change a setting for good, edit {ini} in a text editor started as administrator.",
            "Установка шла с правами администратора. Если без них папка игры защищена от записи, то, что вы меняете на странице настроек мода, действует только до закрытия игры. Чтобы изменить настройку насовсем, правьте {ini} в текстовом редакторе, запущенном от имени администратора."
        )
    };
    ui.say(Tone::Warn, &text);
}

fn say_installed(game: &Path, done: install::Done, updating: bool, env: &Env, ui: &mut dyn Ui) {
    let lang = ui.lang();
    if let Some(backup) = done.backup {
        let backup = local(&backup);
        ui.say(Tone::Plain, &tr!(lang, "The other hid.dll is kept as {backup}.", "Чужой hid.dll сохранён как {backup}."));
    }
    if !done.added.is_empty() {
        let (ini, added) = (local(INI), done.added.join(", "));
        ui.say(Tone::Plain, &tr!(lang, "Your settings are kept. New options in {ini}: {added}.", "Ваши настройки сохранены. Новые параметры в {ini}: {added}."));
    }
    let neighbours = game::neighbours(game).join(", ");
    if !neighbours.is_empty() {
        ui.say(
            Tone::Plain,
            &tr!(
                lang,
                "Also in this folder: {neighbours}. They stay as they are; sotf-complete uses another file name and is built to run next to them.",
                "В этой папке есть и {neighbours}. Они остаются как есть: у sotf-complete другое имя файла, и он рассчитан на работу рядом с ними."
            ),
        );
    }
    let setup = within(game, SETUP);
    let setup = setup.display();
    ui.say(Tone::Good, &tr!(lang, "Installed. Start the game as usual.", "Установлено. Запускайте игру как обычно."));
    if env.linux {
        ui.say(
            Tone::Plain,
            &tr!(
                lang,
                "Proton loads the mod by itself: Steam needs no launch options for it.",
                "Proton загружает мод сам: параметры запуска в Steam для него не нужны."
            ),
        );
    }
    if updating {
        // The program that fetched this one tidies up, and lies there itself.
        return;
    }
    let archive = if env.linux { "tar.gz" } else { "zip" };
    ui.say(
        Tone::Plain,
        &tr!(
            lang,
            "The unpacked folder and the {archive} can be deleted. To uninstall or to collect logs later: {setup}",
            "Распакованную папку и архив можно удалить. Удалить мод или собрать логи потом: {setup}"
        ),
    );
}

fn open_package(env: &Env, ui: &mut dyn Ui) -> Option<Package> {
    let lang = ui.lang();
    let text = match package::open(env.folder()) {
        Ok(Some(package)) => return Some(package),
        Ok(None) if env.linux => tr!(
            lang,
            "The folder \"files\" is not next to this program. Unpack the whole archive first, then start {PROGRAM} from the unpacked folder.",
            "Рядом с программой нет папки «files». Сначала распакуйте весь архив, затем запустите {PROGRAM} из распакованной папки."
        ),
        Err(problem) if env.linux => {
            let (Problem::Missing(file) | Problem::Changed(file) | Problem::Unknown(file) | Problem::Unreadable(file, _)) = &problem;
            let file = local(file);
            tr!(
                lang,
                "{file} is missing, damaged or not from this package. Download the archive again and unpack it into an empty folder.",
                "Файла {file} нет, он повреждён или не из этого архива. Скачайте архив заново и распакуйте в пустую папку."
            )
        }
        Ok(None) => tr!(
            lang,
            "The folder \"files\" is not next to this program. Unpack the whole zip first (right-click it, Extract All), then start sotf-complete-setup.exe from the unpacked folder.",
            "Рядом с программой нет папки «files». Сначала распакуйте весь архив (правой кнопкой, «Извлечь всё»), затем запустите sotf-complete-setup.exe из распакованной папки."
        ),
        Err(Problem::Missing(file)) => tr!(
            lang,
            "The package is not complete: {file} is missing. Unpack the zip again. If it goes missing again, look whether your antivirus removed it.",
            "Архив неполный: нет файла {file}. Распакуйте его заново. Если файл снова пропадёт, проверьте, не удалил ли его антивирус."
        ),
        Err(Problem::Changed(file)) => tr!(
            lang,
            "{file} is not the file that was released: its SHA-256 differs. Download the zip again.",
            "{file} отличается от выпущенного: не совпадает SHA-256. Скачайте архив заново."
        ),
        Err(Problem::Unknown(file)) => tr!(
            lang,
            "{file} does not belong to this package. Unpack the zip into an empty folder.",
            "{file} не относится к этому архиву. Распакуйте архив в пустую папку."
        ),
        Err(Problem::Unreadable(file, e)) => tr!(
            lang,
            "{file} cannot be read: {e} Your antivirus may be holding it.",
            "Не удалось прочитать {file}: {e} Возможно, файл держит антивирус."
        ),
    };
    ui.say(Tone::Bad, &text);
    nothing_changed(ui);
    None
}

// ---- uninstall

fn uninstall(game: &Path, yes: bool, env: &Env, ui: &mut dyn Ui) -> bool {
    let lang = ui.lang();
    let record = local(MANIFEST);
    if !closed(env, ui) {
        return false;
    }
    let manifest = match Manifest::load(game) {
        Ok(Some(manifest)) => manifest,
        Ok(None) => {
            let text = if matches!(game::hid(game, None), Ok(Hid::Ours)) {
                tr!(
                    lang,
                    "There is no record of an install, so this program does not know what to remove. Delete the mod by hand: {HID} and the folder {MOD} in the game folder.",
                    "Записи об установке нет, и программа не знает, что удалять. Удалите мод вручную: {HID} и папку {MOD} в папке игры."
                )
            } else {
                tr!(lang, "sotf-complete is not installed there.", "sotf-complete там не установлен.")
            };
            ui.say(Tone::Warn, &text);
            return false;
        }
        Err(e) => {
            ui.say(
                Tone::Bad,
                &tr!(
                    lang,
                    "The record of the install, {record}, cannot be used ({e}). Install the mod again, then uninstall it.",
                    "Запись об установке {record} непригодна ({e}). Установите мод ещё раз, затем удалите."
                ),
            );
            nothing_changed(ui);
            return false;
        }
    };
    let mut args = vec!["--uninstall"];
    if yes {
        args.push("--yes");
    }
    if let Some(done) = hand_over(game, &args, env, ui) {
        return done;
    }
    let keep = yes
        || !uninstall::has_settings(game)
        || ask(ui, &tr!(lang, "Keep your settings and the mod's logs?", "Оставить ваши настройки и логи мода?"), true) != Some(false);
    match uninstall::uninstall(game, &manifest, keep, &env.exe) {
        Ok(report) => say_removed(game, keep, &report, ui),
        Err(e) => {
            ui.say(Tone::Bad, &tr!(lang, "{HID} could not be removed: {e}", "Не удалось удалить {HID}: {e}"));
            nothing_changed(ui);
            false
        }
    }
}

/// Whether everything that was to be removed is gone, and no hid.dll of a third
/// program keeps the record of the install alive.
fn say_removed(game: &Path, kept_settings: bool, report: &uninstall::Report, ui: &mut dyn Ui) -> bool {
    let lang = ui.lang();
    if report.restored {
        ui.say(Tone::Plain, &tr!(lang, "The other program's hid.dll was put back.", "hid.dll другой программы возвращён на место."));
    }
    if !report.changed.is_empty() {
        let list = list(&report.changed);
        ui.say(Tone::Warn, &tr!(lang, "These files were changed after the install and stay:{list}", "Эти файлы изменились после установки и остались:{list}"));
    }
    if !report.backups.is_empty() {
        let list = list(&report.backups);
        ui.say(Tone::Warn, &tr!(lang, "Copies of other programs' hid.dll files stay here:{list}", "Копии hid.dll других программ остались здесь:{list}"));
    }
    if !report.own.is_empty() {
        let list = list(&report.own);
        ui.say(
            Tone::Warn,
            &tr!(
                lang,
                "These files are your own, such as saved points of the camera, and stay:{list}",
                "Эти файлы ваши, например сохранённые точки камеры, и остались:{list}"
            ),
        );
    }
    if report.foreign {
        ui.say(
            Tone::Bad,
            &tr!(
                lang,
                "{HID} in the game folder is another program's now and stays. The mod no longer runs, but it is not removed completely. If you do not need that file, delete it and uninstall again.",
                "{HID} в папке игры теперь от другой программы и остаётся. Мод больше не работает, но удалён не полностью. Если этот файл вам не нужен, удалите его и запустите удаление ещё раз."
            ),
        );
    }
    for (path, e) in &report.stuck {
        let path = local(path);
        ui.say(Tone::Bad, &tr!(lang, "{path} could not be removed: {e}", "Не удалось удалить {path}: {e}"));
    }
    if !report.stuck.is_empty() {
        ui.say(
            Tone::Warn,
            &tr!(
                lang,
                "The game already runs without the mod. Uninstall again later to remove the rest.",
                "Игра уже работает без мода. Чтобы убрать остальное, запустите удаление ещё раз позже."
            ),
        );
    }
    if report.foreign || !report.stuck.is_empty() {
        return false;
    }
    ui.say(Tone::Good, &tr!(lang, "Removed. The game's own files were never changed.", "Удалено. Собственные файлы игры не менялись."));
    if report.runs_from_here {
        let folder = game.join(MOD);
        let folder = folder.display();
        let text = if kept_settings {
            tr!(
                lang,
                "This program stays next to your settings. When you no longer need them, delete the folder {folder}",
                "Эта программа осталась рядом с настройками. Когда они станут не нужны, удалите папку {folder}"
            )
        } else if [&report.own, &report.changed, &report.backups].iter().any(|kept| !kept.is_empty()) {
            // The folder also holds what was named above.
            let setup = game.join(SETUP);
            let setup = setup.display();
            tr!(
                lang,
                "This program cannot delete itself: close the window and delete {setup}",
                "Сама себя эта программа удалить не может: закройте окно и удалите {setup}"
            )
        } else {
            tr!(
                lang,
                "Only this program is left, because it cannot delete itself: close the window and delete the folder {folder}",
                "Осталась только эта программа, сама себя она удалить не может: закройте окно и удалите папку {folder}"
            )
        };
        ui.say(Tone::Plain, &text);
    }
    true
}

// ---- logs

fn collect_logs(game: &Path, env: &Env, ui: &mut dyn Ui) -> bool {
    let lang = ui.lang();
    match logs::collect(game, &env.archive_dirs) {
        Ok(done) => {
            if done.logs == 0 {
                ui.say(Tone::Warn, &tr!(lang, "There is no log of the mod yet: the game has not run with it.", "Лога мода пока нет: игра с ним ещё не запускалась."));
            }
            let archive = done.archive.display();
            ui.say(Tone::Good, &tr!(lang, "Attach this file to your report: {archive}", "Приложите этот файл к сообщению: {archive}"));
            ui.say(
                Tone::Plain,
                &tr!(
                    lang,
                    "It holds the mod's logs and settings, file versions and your hardware. User names, Steam IDs and addresses were taken out; have a look inside if you like. Report here: {ISSUES}",
                    "В нём логи и настройки мода, версии файлов и список железа. Имена пользователя, Steam ID и адреса убраны; можете сами заглянуть внутрь. Сообщить: {ISSUES}"
                ),
            );
            true
        }
        Err(e) => {
            ui.say(Tone::Bad, &tr!(lang, "The archive could not be written: {e}", "Не удалось записать архив: {e}"));
            false
        }
    }
}
