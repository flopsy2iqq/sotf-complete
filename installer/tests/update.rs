//! Looking for a newer version, fetching it, and handing over to its own program.
//! Nothing here reaches the internet, except the one test that is ignored.

mod support;

use std::collections::HashMap;
use std::ffi::OsString;
use std::fs;
use std::io;
use std::path::{Path, PathBuf};
use std::process::Command;
use std::sync::{Arc, Mutex};
use std::time::{Duration, Instant};

use setup::app::{self, Env};
use setup::cli::{self, Action, Args};
use setup::ini::Quality;
use setup::ui::Lang;
use setup::update::{self, Version, Web, Wrong, RELEASES};
use support::*;

const MENU: Args = Args { action: Action::Menu, game: None, quality: None, yes: false, offline: false, updating: false };

fn at(game: &Path) -> Args {
    Args { game: Some(game.to_path_buf()), ..MENU }
}

/// GitHub, as far as the program knows it.
#[derive(Default)]
struct GitHub {
    /// Where `releases/latest` leads. Without it there is no internet.
    latest: Option<String>,
    files: HashMap<String, Vec<u8>>,
    asked: Mutex<Vec<String>>,
    slow: Duration,
}

impl Web for GitHub {
    fn leads_to(&self, address: &str) -> io::Result<String> {
        self.asked.lock().unwrap().push(address.into());
        std::thread::sleep(self.slow);
        self.latest.clone().ok_or_else(|| io::Error::other("no internet"))
    }
    fn get(&self, address: &str, most: usize, loaded: &mut dyn FnMut(usize)) -> io::Result<Vec<u8>> {
        self.asked.lock().unwrap().push(address.into());
        let bytes = self.files.get(address).ok_or_else(|| io::Error::other("HTTP 404"))?;
        assert!(bytes.len() <= most, "{address} is larger than what was allowed");
        for part in [40_000, 1_460_000, 1_499_999] {
            loaded(part);
        }
        Ok(bytes.clone())
    }
}

fn newest_is(version: &str) -> GitHub {
    GitHub { latest: Some(format!("{RELEASES}/tag/v{version}")), ..GitHub::default() }
}

/// A release of the package `package_v2` under this version.
fn release(temp: &Temp, version: &str) -> GitHub {
    let mut web = newest_is(version);
    let name = update::archive(Version::parse(version).unwrap(), cfg!(unix));
    let folder = name.trim_end_matches(".zip").trim_end_matches(".tar.gz");
    let made = package_v2(temp);
    fs::copy(env!("CARGO_BIN_EXE_sotf-complete-setup"), &made.exe).unwrap();
    let out = temp.join("release");
    fs::create_dir_all(&out).unwrap();
    fs::rename(&made.dir, out.join(folder)).unwrap();
    #[cfg(windows)]
    let mut tar = Command::new(os::system_dir().join("tar.exe"));
    #[cfg(unix)]
    let mut tar = Command::new("tar");
    assert!(tar.args(["-a", "-c", "-f", &name, folder]).current_dir(&out).status().unwrap().success());
    let bytes = fs::read(out.join(&name)).unwrap();
    let address = format!("{RELEASES}/download/v{version}/{name}");
    web.files.insert(format!("{address}.sha256"), format!("{}  {name}\n", os::sha256(&bytes)).into_bytes());
    web.files.insert(address, bytes);
    web
}

/// Every start of a new setup program: its path, its arguments, and whether its
/// package was complete at that moment.
type Starts = Arc<Mutex<Vec<(PathBuf, Vec<OsString>, bool)>>>;

fn online(env: &mut Env, web: GitHub, code: i32) -> (Arc<GitHub>, Starts) {
    let (web, starts) = (Arc::new(web), Starts::default());
    let seen = starts.clone();
    env.web = Some(web.clone());
    env.start = Box::new(move |exe, args| {
        let whole = matches!(setup::package::open(exe.parent().unwrap()), Ok(Some(_)));
        seen.lock().unwrap().push((exe.to_path_buf(), args.to_vec(), whole));
        Ok(code)
    });
    (web, starts)
}

/// The mod in `game` at this version, and the surroundings of the copy of the setup
/// program that lies in the game folder.
fn installed(temp: &Temp, game: &Path) -> Env {
    let package = package_v1(temp);
    assert_eq!(app::run(&Args { action: Action::Install, ..at(game) }, &env(temp, &package.exe), &mut Script::silent()), 0);
    env(temp, &within(game, setup::SETUP))
}

fn leftovers(env: &Env) -> Vec<String> {
    fs::read_dir(&env.scratch).unwrap().map(|e| e.unwrap().file_name().to_string_lossy().into_owned()).collect()
}

#[test]
fn versions_are_compared_as_numbers() {
    let v = |text: &str| Version::parse(text).unwrap();
    assert!(v("1.0.10") > v("1.0.9") && v("1.1.0") > v("1.0.99") && v("2.0.0") > v("1.9.9"));
    assert_eq!(v("1.20.3").to_string(), "1.20.3");
    for text in ["", "1", "1.0", "1.0.0.0", "1.0.0-beta", "v1.0.0", "1.0.x", "1..0", " 1.0.0", "+1.0.0", "1.0.99999999999"] {
        assert!(Version::parse(text).is_none(), "{text:?}");
    }
    assert!(Version::parse(setup::VERSION).is_some());
}

#[test]
fn the_newest_version_is_where_github_leads_to() {
    assert_eq!(update::newest(&newest_is("3.4.5")).unwrap().to_string(), "3.4.5");
    for wrong in ["https://github.com/someone/else/releases/tag/v3.4.5", RELEASES, "https://github.com/login", "http://evil.example/tag/v3.4.5"] {
        assert!(update::newest(&GitHub { latest: Some(wrong.into()), ..GitHub::default() }).is_err(), "{wrong}");
    }
}

#[test]
fn a_slow_answer_does_not_hold_up_the_menu() {
    let web: Arc<dyn Web> = Arc::new(GitHub { slow: Duration::from_secs(3), ..newest_is("9.0.0") });
    let start = Instant::now();
    assert_eq!(update::look(&web, Duration::from_millis(50)), None);
    assert!(start.elapsed() < Duration::from_secs(2));
}

#[test]
fn enter_updates_and_the_new_program_does_the_install() {
    let temp = Temp::new("update");
    let game = fake_game(&temp);
    let mut env = installed(&temp, &game);
    let before = snapshot(&game);
    let (_, starts) = online(&mut env, release(&temp, "9.1.0"), 0);
    let mut ui = Script::new("\r ");
    assert_eq!(app::run(&at(&game), &env, &mut ui), 0, "{}", ui.said);
    ui.heard("Version 9.1.0 is out.");
    ui.heard("  1  Update to 9.1.0 (Enter)");
    let starts = starts.lock().unwrap();
    let [(exe, args, whole)] = &starts[..] else { panic!("{starts:?}\n{}", ui.said) };
    assert_eq!(exe.file_name().unwrap(), setup::PROGRAM);
    assert!(exe.starts_with(&env.scratch) && *whole);
    assert_eq!(*args, ["--install".into(), "--updating".into(), "--game".into(), OsString::from(&game)]);
    // The old program changes nothing itself, tidies up, and does not come back with
    // its menu, which would still show the old version.
    assert_eq!(snapshot(&game), before);
    assert_eq!(leftovers(&env), Vec::<String>::new());
    assert_eq!(ui.said.matches("0  Exit").count(), 1);
    ui.heard("Press any key to close this window.");
}

/// Nothing but GitHub is made up here: the package is unpacked, and the real program in
/// it installs itself.
#[test]
fn the_whole_way_with_the_real_program() {
    let temp = Temp::new("update whole way");
    let game = fake_game(&temp);
    let mut env = installed(&temp, &game);
    let before = snapshot(&game);
    online(&mut env, release(&temp, "9.1.0"), 0);
    env.start = Box::new(|exe, args| Ok(Command::new(exe).args(args).status()?.code().unwrap()));
    let mut ui = Script::new("\r ");
    assert_eq!(app::run(&at(&game), &env, &mut ui), 0, "{}", ui.said);
    ui.not_heard("did not finish");
    let program = fs::read(env!("CARGO_BIN_EXE_sotf-complete-setup")).unwrap();
    assert!(fs::read(within(&game, setup::SETUP)).unwrap() == program);
    assert_ne!(snapshot(&game), before);
    assert_eq!(leftovers(&env), Vec::<String>::new());
}

#[test]
fn a_slow_download_shows_how_far_it_is() {
    let temp = Temp::new("update progress");
    let game = fake_game(&temp);
    let mut env = installed(&temp, &game);
    online(&mut env, release(&temp, "9.1.0"), 0);
    let mut ui = Script::new("1 ");
    assert_eq!(app::run(&at(&game), &env, &mut ui), 0);
    // One line for each new tenth of a megabyte.
    assert_eq!(ui.said.matches(" MB").count(), 2, "{}", ui.said);
    ui.heard("  0.0 MB");
    ui.heard("  1.4 MB");
    let mut ui = Script::new("1 ");
    ui.lang = Lang::Ru;
    app::run(&at(&game), &env, &mut ui);
    ui.heard("  1,4 МБ");
}

#[test]
fn a_late_answer_is_waited_for_when_a_person_asks() {
    let temp = Temp::new("update late");
    let game = fake_game(&temp);
    let mut env = installed(&temp, &game);
    env.patience = Duration::from_millis(20);
    online(&mut env, GitHub { slow: Duration::from_millis(300), ..newest_is("9.1.0") }, 0);
    let mut ui = Script::new("10");
    assert_eq!(app::run(&at(&game), &env, &mut ui), 0);
    ui.heard("GitHub did not answer");
    ui.heard("  1  Update to 9.1.0 (Enter)");
}

#[test]
fn what_was_chosen_goes_along() {
    let temp = Temp::new("update quality");
    let game = fake_game(&temp);
    let mut env = installed(&temp, &game);
    let (_, starts) = online(&mut env, release(&temp, "9.1.0"), 0);
    let args = Args { yes: true, quality: Some(Quality::Low), ..at(&game) };
    assert_eq!(app::run(&args, &env, &mut Script::new("21 ")), 0);
    let expected = ["--install", "--updating", "--quality", "medium", "--yes", "--game"].map(OsString::from);
    assert_eq!(starts.lock().unwrap()[0].1[..6], expected);
}

#[test]
fn a_file_that_is_not_what_the_release_says_is_not_started() {
    let temp = Temp::new("update changed");
    let game = fake_game(&temp);
    let mut env = installed(&temp, &game);
    let before = snapshot(&game);
    let mut web = release(&temp, "9.1.0");
    let archive = web.files.iter_mut().find(|(name, _)| !name.ends_with(".sha256")).unwrap().1;
    archive[40] ^= 1;
    let (_, starts) = online(&mut env, web, 0);
    let mut ui = Script::new("1 0");
    assert_eq!(app::run(&at(&game), &env, &mut ui), 0);
    ui.heard("SHA-256");
    ui.heard("Nothing was changed.");
    ui.heard(RELEASES);
    assert!(starts.lock().unwrap().is_empty());
    assert_eq!(snapshot(&game), before);
    assert_eq!(leftovers(&env), Vec::<String>::new());
}

#[test]
fn checksums_of_another_file_do_not_count() {
    let temp = Temp::new("update other sums");
    let version = Version::parse("9.1.0").unwrap();
    let good = release(&temp, "9.1.0");
    assert!(update::fetch(&good, version, cfg!(unix), &mut |_| ()).is_ok());
    let sums = good.files.keys().find(|name| name.ends_with(".sha256")).unwrap().clone();
    for text in ["", "abc", "zz  a.zip\n", &format!("{}  another.zip\n", "0".repeat(64))] {
        let mut web = newest_is("9.1.0");
        web.files = good.files.clone();
        web.files.insert(sums.clone(), text.as_bytes().to_vec());
        assert!(matches!(update::fetch(&web, version, cfg!(unix), &mut |_| ()), Err(Wrong::Changed)), "{text:?}");
    }
    let mut web = newest_is("9.1.0");
    web.files = good.files.clone();
    web.files.remove(&sums);
    assert!(matches!(update::fetch(&web, version, cfg!(unix), &mut |_| ()), Err(Wrong::Net(_))));
}

#[test]
fn the_newest_version_has_a_key_to_look_again() {
    let temp = Temp::new("update newest");
    let game = fake_game(&temp);
    let mut env = installed(&temp, &game);
    let (web, starts) = online(&mut env, newest_is(setup::VERSION), 0);
    let mut ui = Script::new("10");
    assert_eq!(app::run(&at(&game), &env, &mut ui), 0);
    ui.heard("This is the newest version.");
    ui.heard("  1  Look for an update (Enter)");
    assert_eq!(web.asked.lock().unwrap().len(), 2);
    assert!(starts.lock().unwrap().is_empty());
}

#[test]
fn without_internet_everything_else_works() {
    let temp = Temp::new("update offline");
    let game = fake_game(&temp);
    let mut env = installed(&temp, &game);
    online(&mut env, GitHub::default(), 0);
    let mut ui = Script::new("0");
    assert_eq!(app::run(&at(&game), &env, &mut ui), 0);
    ui.heard("GitHub did not answer");
    ui.heard("  1  Look for an update (Enter)");

    // With a package beside it there is no need to talk about it.
    let mut env = support::env(&temp, &temp.join("sotf-complete-0.1.0").join(setup::PROGRAM));
    online(&mut env, GitHub::default(), 0);
    let mut ui = Script::new("\r 0");
    assert_eq!(app::run(&at(&game), &env, &mut ui), 0);
    ui.not_heard("GitHub did not answer");
    ui.heard("Installed.");
}

#[test]
fn an_old_package_offers_the_newest_version_first() {
    let temp = Temp::new("update old package");
    let game = fake_game(&temp);
    let package = package_v1(&temp);
    let mut env = env(&temp, &package.exe);
    let (_, starts) = online(&mut env, release(&temp, "9.1.0"), 0);
    let mut ui = Script::new("6 0");
    assert_eq!(app::run(&at(&game), &env, &mut ui), 0, "{}", ui.said);
    ui.heard("  1  Install 9.1.0 (Enter)");
    let version = setup::VERSION;
    ui.heard(&format!("  6  Install {version} from this folder"));
    ui.heard("Installed.");
    assert!(starts.lock().unwrap().is_empty());
    assert_eq!(app::run(&at(&game), &env, &mut Script::new("1 ")), 0);
    assert_eq!(starts.lock().unwrap().len(), 1);
}

#[test]
fn nothing_is_fetched_while_the_game_runs() {
    let temp = Temp::new("update running");
    let game = fake_game(&temp);
    let mut env = installed(&temp, &game);
    let (web, starts) = online(&mut env, release(&temp, "9.1.0"), 0);
    env.game_running = Box::new(|| true);
    let mut ui = Script::new("1 0");
    assert_eq!(app::run(&at(&game), &env, &mut ui), 0);
    ui.heard("is running. Close the game first.");
    assert_eq!(web.asked.lock().unwrap().len(), 1);
    assert!(starts.lock().unwrap().is_empty());
}

#[test]
fn a_new_program_that_fails_leaves_the_menu_open() {
    let temp = Temp::new("update fails");
    let game = fake_game(&temp);
    let mut env = installed(&temp, &game);
    online(&mut env, release(&temp, "9.1.0"), 1);
    let mut ui = Script::new("1 0");
    assert_eq!(app::run(&at(&game), &env, &mut ui), 0);
    ui.heard("The update did not finish");
    assert_eq!(ui.said.matches("0  Exit").count(), 2);
    assert_eq!(leftovers(&env), Vec::<String>::new());
}

#[test]
fn github_is_asked_only_for_a_person_in_front_of_the_menu() {
    let temp = Temp::new("update not asked");
    let game = fake_game(&temp);
    let mut env = installed(&temp, &game);
    let (web, _) = online(&mut env, newest_is("9.1.0"), 0);
    app::run(&at(&game), &env, &mut Script::silent());
    app::run(&Args { offline: true, ..at(&game) }, &env, &mut Script::new("0"));
    app::run(&Args { action: Action::CollectLogs, ..at(&game) }, &env, &mut Script::new(""));
    app::run(&Args { action: Action::Uninstall, yes: true, ..at(&game) }, &env, &mut Script::new(""));
    assert_eq!(*web.asked.lock().unwrap(), Vec::<String>::new());
}

#[test]
fn a_script_can_update() {
    let temp = Temp::new("update script");
    let game = fake_game(&temp);
    let mut env = installed(&temp, &game);
    let args = Args { action: Action::Update, ..at(&game) };
    let (_, starts) = online(&mut env, release(&temp, "9.1.0"), 0);
    assert_eq!(app::run(&args, &env, &mut Script::silent()), 0);
    assert_eq!(starts.lock().unwrap().len(), 1);

    let (_, starts) = online(&mut env, newest_is(setup::VERSION), 0);
    let mut ui = Script::silent();
    assert_eq!(app::run(&args, &env, &mut ui), 0);
    ui.heard("This is the newest version.");
    assert!(starts.lock().unwrap().is_empty());

    online(&mut env, GitHub::default(), 0);
    assert_eq!(app::run(&args, &env, &mut Script::silent()), 1);
    // The package for Nexus Mods has nothing in it that could go online.
    env.web = None;
    let mut ui = Script::silent();
    assert_eq!(app::run(&args, &env, &mut ui), 1);
    ui.heard("does not go online");
}

/// The first line is what every later version has to understand: this program will
/// start it that way.
#[test]
fn the_words_between_two_versions_stay() {
    let line = ["--install", "--updating", "--quality", "high", "--yes", "--game", "D:\\Games"].map(OsString::from);
    let args = cli::parse(line).unwrap();
    assert_eq!(args, Args { action: Action::Install, game: Some("D:\\Games".into()), quality: Some(Quality::High), yes: true, offline: false, updating: true });
    assert_eq!(cli::parse(["--update".into()]).unwrap().action, Action::Update);
    assert!(cli::parse(["--offline".into()]).unwrap().offline);
}

#[test]
fn an_install_that_is_an_update_does_not_speak_of_an_unpacked_folder() {
    let temp = Temp::new("updating");
    let game = fake_game(&temp);
    let env = env(&temp, &package_v1(&temp).exe);
    for (updating, lang, told) in [(true, Lang::En, "unpacked"), (true, Lang::Ru, "Распакованную"), (false, Lang::En, "unpacked")] {
        let mut ui = Script::silent();
        ui.lang = lang;
        assert_eq!(app::run(&Args { action: Action::Install, updating, ..at(&game) }, &env, &mut ui), 0);
        assert_eq!(ui.said.contains(told), !updating, "{}", ui.said);
    }
}

/// `cargo test --test update -- --ignored`: asks the real GitHub.
#[cfg(feature = "update")]
#[test]
#[ignore = "needs the internet"]
fn the_real_github_answers() {
    let web = setup::net::Net;
    let newest = update::newest(&web).unwrap();
    println!("newest: {newest}");
    for linux in [false, true] {
        let mut last = 0;
        let bytes = update::fetch(&web, newest, linux, &mut |bytes| last = bytes).map_err(|wrong| format!("{wrong:?}")).unwrap();
        assert!(bytes.len() > 500_000 && last == bytes.len(), "{} bytes, {last} told", bytes.len());
    }
    assert!(web.get(&format!("{RELEASES}/download/v{newest}/no-such-file"), 1000, &mut |_| ()).is_err());
    assert!(web.get(&format!("{RELEASES}/tag/v{newest}"), 1000, &mut |_| ()).is_err(), "more than was allowed");
    assert!(web.get("http://github.com/", 1_000_000, &mut |_| ()).is_err(), "not over https");
}
