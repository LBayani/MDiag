//! Язык программы: русский или английский. При запуске берётся из Windows, в окне меняется кнопкой.
use std::sync::atomic::{AtomicBool, Ordering};

static ENGLISH: AtomicBool = AtomicBool::new(false);

pub fn english() -> bool {
    ENGLISH.load(Ordering::Relaxed)
}
pub fn set_english(on: bool) {
    ENGLISH.store(on, Ordering::Relaxed);
}
pub fn detect() {
    #[cfg(windows)]
    {
        // русский, украинский, белорусский, казахский интерфейс Windows: русский; остальные: английский
        let id = unsafe { windows_sys::Win32::Globalization::GetUserDefaultUILanguage() } & 0x3ff;
        set_english(![0x19, 0x22, 0x23, 0x3f].contains(&id));
    }
    match std::env::var("MDIAG_LANG").as_deref() {
        Ok("en") => set_english(true),
        Ok("ru") => set_english(false),
        _ => {}
    }
}

/// Строка на текущем языке: tr!("по-русски {x}", "in English {x}").
macro_rules! tr {
    ($ru:literal, $en:literal $(, $arg:expr)* $(,)?) => {
        if $crate::lang::english() { format!($en $(, $arg)*) } else { format!($ru $(, $arg)*) }
    };
}
