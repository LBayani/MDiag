#![cfg_attr(windows, windows_subsystem = "windows")]
#[macro_use]
mod lang;
mod convert;
#[cfg(windows)]
mod window;

fn main() {
    lang::detect();
    // Без окна (сообщения на языке Windows): mdiag_backdrops --convert c_day.img картинка.jpg ПАПКА
    let args: Vec<_> = std::env::args_os().collect();
    if args.len() == 5 && args[1] == "--convert" {
        let slot = convert::SLOTS.iter().position(|s| args[2] == s.file);
        let done = slot.ok_or_else(|| tr!("Неизвестное окно", "Unknown slot")).and_then(|i| {
            let b = convert::convert(&convert::load(args[3].as_ref())?, convert::SLOTS[i].sport);
            convert::write(args[4].as_ref(), None, &[(i, &b.rgb)])
        });
        std::process::exit(match done { Ok(v) => { println!("{v}"); 0 } Err(e) => { eprintln!("{e}"); 1 } });
    }
    #[cfg(windows)]
    window::run(args.into_iter().skip(1).map(Into::into).collect());
    #[cfg(not(windows))]
    eprintln!("{}", tr!("Окно есть только в Windows", "The window exists only in Windows"));
}
