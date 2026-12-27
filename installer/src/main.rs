//! `sotf-complete-setup`: see `setup` (lib.rs) and `sotf-complete-setup --help`.
//!
//! Exit codes: 0 done, 1 refused or failed (the text says why), 2 a command line
//! that was not understood.

use std::panic::{catch_unwind, AssertUnwindSafe};

use setup::app::{self, Env};
use setup::cli::{self, Action};
use setup::tr;
use setup::ui::{Console, Tone, Ui};

fn main() {
    #[cfg(windows)]
    setup::win32::load_dlls_from_system32_only();
    #[cfg(unix)]
    if setup::linux::reopened_in_a_terminal() {
        return;
    }
    let mut ui = Console::new();
    let lang = ui.lang();
    let args = match cli::parse(std::env::args_os().skip(1)) {
        Ok(args) => args,
        Err(wrong) => {
            ui.say(Tone::Bad, &tr!(lang, "Not understood: {wrong}", "Непонятный параметр: {wrong}"));
            app::help(&mut ui);
            ui.hold();
            std::process::exit(2);
        }
    };
    let code = catch_unwind(AssertUnwindSafe(|| app::run(&args, &Env::of_this_pc(), &mut ui))).unwrap_or_else(|_| {
        let page = setup::ISSUES;
        ui.say(
            Tone::Bad,
            &tr!(
                lang,
                "The program made a mistake and stopped. Please report the text above: {page}",
                "В программе ошибка, она остановилась. Сообщите, пожалуйста, текст выше: {page}"
            ),
        );
        1
    });
    // Who leaves the menu has read everything already.
    if args.action != Action::Menu || code != 0 {
        ui.hold();
    }
    std::process::exit(code);
}
