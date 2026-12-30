//! Окно программы: чистый Win32, без сторонних библиотек интерфейса.
use crate::convert::{self, Backdrop, H, SLOTS, W};
use crate::lang;
use std::cell::RefCell;
use std::os::windows::ffi::{OsStrExt, OsStringExt};
use std::path::{Path, PathBuf};
use std::ptr::{null, null_mut};
use windows_sys::Win32::Foundation::*;
use windows_sys::Win32::Graphics::Gdi::*;
use windows_sys::Win32::Storage::FileSystem::GetLogicalDrives;
use windows_sys::Win32::System::Diagnostics::Debug::{SetErrorMode, SEM_FAILCRITICALERRORS};
use windows_sys::Win32::System::LibraryLoader::GetModuleHandleW;
use windows_sys::Win32::UI::Controls::Dialogs::*;
use windows_sys::Win32::UI::HiDpi::GetDpiForSystem;
use windows_sys::Win32::UI::Shell::*;
use windows_sys::Win32::UI::WindowsAndMessaging::*;

const CW: i32 = 960; // размер окна внутри, при масштабе 100%
const CH: i32 = 716;
const PW: i32 = 448; // предпросмотр 8:3
const PH: i32 = 168;
const BUTTONS: [[&str; 3]; 2] = [["Сконвертировать", "Записать на флешку", "Очистить"], ["Convert", "Write to USB", "Clear"]];
const LANGUAGE: [i32; 4] = [852, 12, 936, 38]; // кнопка смены языка

fn caption() -> String {
    tr!("Задники MDiag", "MDiag Backdrops")
}

#[derive(Default)]
struct Zone {
    picture: Option<Backdrop>,
    bgr: Vec<u8>,
    name: String,
}
#[derive(Default)]
struct App {
    zones: [Zone; 5],
    usb: Option<PathBuf>,
    status: String,
    bad: bool,
    dpi: i32,
}
thread_local! { static APP: RefCell<App> = RefCell::new(App::default()); }

fn wide(s: impl AsRef<std::ffi::OsStr>) -> Vec<u16> {
    s.as_ref().encode_wide().chain([0]).collect()
}
const fn rgb(c: u32) -> COLORREF {
    (c >> 16 & 255) | (c & 0xff00) | (c & 255) << 16
}
fn zone_rect(i: usize) -> [i32; 4] {
    let (x, y) = (24 + (i as i32 % 2) * (PW + 16), 78 + (i as i32 / 2) * 206);
    [x, y, x + PW, y + PH]
}
fn button_rect(i: usize) -> [i32; 4] {
    let (x, w) = [(488, 200), (700, 148), (860, 76)][i];
    let y = 632;
    [x, y, x + w, y + 38]
}
fn inside(r: [i32; 4], x: i32, y: i32) -> bool {
    x >= r[0] && x < r[2] && y >= r[1] && y < r[3]
}

fn find_usb() -> Option<PathBuf> {
    let mask = unsafe { GetLogicalDrives() };
    (2..26).filter(|i| mask >> i & 1 == 1).map(|i| PathBuf::from(format!("{}:\\plugins\\mdiag", (b'A' + i as u8) as char))).find(|p| p.join("plugin.ini").is_file())
}

impl App {
    fn say(&mut self, bad: bool, text: impl Into<String>) {
        self.bad = bad;
        self.status = text.into();
    }
    fn put(&mut self, i: usize, path: &Path) {
        match convert::load(path) {
            Ok(image) => {
                let b = convert::convert(&image, SLOTS[i].sport);
                self.zones[i].bgr = b.rgb.chunks_exact(3).flat_map(|p| [p[2], p[1], p[0]]).collect();
                self.zones[i].name = path.file_name().unwrap_or_default().to_string_lossy().into_owned();
                self.say(false, tr!("«{}»: картинка принята.", "{}: picture accepted.", SLOTS[i].title()));
                self.zones[i].picture = Some(b);
            }
            Err(e) => self.say(true, e),
        }
    }
    fn ready(&self) -> Vec<(usize, &[u8])> {
        self.zones.iter().enumerate().filter_map(|(i, z)| z.picture.as_ref().map(|b| (i, b.rgb.as_slice()))).collect()
    }
}

struct Paint {
    dc: HDC,
    s: i32,
}
impl Paint {
    fn px(&self, v: i32) -> i32 {
        v * self.s / 96
    }
    fn rect(&self, r: [i32; 4]) -> RECT {
        RECT { left: self.px(r[0]), top: self.px(r[1]), right: self.px(r[2]), bottom: self.px(r[3]) }
    }
    fn fill(&self, r: [i32; 4], c: u32) {
        unsafe {
            let b = CreateSolidBrush(rgb(c));
            FillRect(self.dc, &self.rect(r), b);
            DeleteObject(b);
        }
    }
    fn frame(&self, r: [i32; 4], c: u32, style: i32) {
        unsafe {
            let pen = CreatePen(style, 1, rgb(c));
            let (op, ob) = (SelectObject(self.dc, pen), SelectObject(self.dc, GetStockObject(NULL_BRUSH)));
            let q = self.rect(r);
            Rectangle(self.dc, q.left, q.top, q.right, q.bottom);
            SelectObject(self.dc, op);
            SelectObject(self.dc, ob);
            DeleteObject(pen);
        }
    }
    fn text(&self, r: [i32; 4], size: i32, bold: bool, c: u32, flags: u32, t: &str) {
        unsafe {
            let font = CreateFontW(-self.px(size), 0, 0, 0, if bold { 600 } else { 400 }, 0, 0, 0, DEFAULT_CHARSET as u32, 0, 0, CLEARTYPE_QUALITY as u32, 0, wide("Segoe UI").as_ptr());
            let old = SelectObject(self.dc, font);
            SetTextColor(self.dc, rgb(c));
            SetBkMode(self.dc, TRANSPARENT as i32);
            let (mut q, w) = (self.rect(r), wide(t));
            DrawTextW(self.dc, w.as_ptr(), -1, &mut q, flags | DT_NOPREFIX);
            SelectObject(self.dc, old);
            DeleteObject(font);
        }
    }
}

fn draw(app: &App, dc: HDC) {
    let p = Paint { dc, s: app.dpi };
    const ONE: u32 = DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS;
    p.fill([0, 0, CW, CH], 0x101216);
    p.text([24, 10, 840, 34], 17, true, 0xf2f2f3, ONE, &tr!("Перетащите картинку в нужное окно или щёлкните по нему", "Drop a picture on a slot or click the slot"));
    p.fill(LANGUAGE, 0x2b2f36);
    p.text(LANGUAGE, 13, false, 0xf2f2f3, ONE | DT_CENTER, if lang::english() { "Русский" } else { "English" });
    p.text([24, 32, 840, 52], 13, false, 0x9a9ca2, ONE, &tr!("Лучше всего 1280×480. Другой размер подгонится сам, лишнее срежется по краям. Правый щелчок убирает картинку.",
        "Best size is 1280×480. Other sizes are fitted and cropped at the edges. Right click removes a picture."));
    for (i, z) in app.zones.iter().enumerate() {
        let r = zone_rect(i);
        p.text([r[0], r[1] - 22, r[0] + 230, r[1] - 2], 14, true, 0xe0b27a, ONE, SLOTS[i].title());
        match &z.picture {
            Some(b) => {
                p.text([r[0] + 200, r[1] - 22, r[2], r[1] - 2], 12, false, if b.warn { 0xffb52e } else { 0x9a9ca2 }, ONE | DT_RIGHT, &b.notes[lang::english() as usize]);
                let q = p.rect(r);
                let mut info: BITMAPINFO = unsafe { std::mem::zeroed() };
                info.bmiHeader = BITMAPINFOHEADER { biSize: std::mem::size_of::<BITMAPINFOHEADER>() as u32, biWidth: W as i32, biHeight: -(H as i32), biPlanes: 1, biBitCount: 24, ..info.bmiHeader };
                unsafe {
                    SetStretchBltMode(dc, HALFTONE);
                    SetBrushOrgEx(dc, 0, 0, null_mut());
                    StretchDIBits(dc, q.left, q.top, q.right - q.left, q.bottom - q.top, 0, 0, W as i32, H as i32, z.bgr.as_ptr().cast(), &info, DIB_RGB_COLORS, SRCCOPY);
                }
                p.frame(r, 0x4a4d54, PS_SOLID);
            }
            None => {
                p.fill(r, 0x181b20);
                p.frame(r, 0x5a5e66, PS_DASH);
                let hint = if i == 4 {
                    tr!("Перетащите сюда\nПусто: возьмётся картинка из окна «Диагностика»", "Drop here\nEmpty: the Diagnosis picture will be used")
                } else {
                    tr!("Перетащите сюда\nПусто: в плагине останется прежняя", "Drop here\nEmpty: the plugin keeps its current picture")
                };
                p.text([r[0] + 10, r[1] + 62, r[2] - 10, r[3]], 14, false, 0x7b7f87, DT_CENTER | DT_WORDBREAK, &hint);
            }
        }
    }
    let r = zone_rect(5);
    p.text([r[0], r[1] - 22, r[2], r[1] - 2], 14, true, 0xf2f2f3, ONE, &tr!("Как поставить в машину", "How to install in the car"));
    p.text([r[0], r[1], r[2], r[3] - 36], 13, false, 0xc4c6cb, DT_WORDBREAK,
        &tr!("1. Машину на картинке ставьте справа: слева её закроют приборы. Место под неё: от 655 до 1230 по ширине и от 125 до 375 по высоте.\n\
         2. «Сконвертировать» создаст папку. Скопируйте все файлы из неё на флешку в plugins\\mdiag с заменой, вместе с plugin.ini: без него CIC не заметит обновления.\n\
         3. Вставьте флешку в машину, когда CIC загружен.",
        "1. Put the car on the right side of the picture: the gauges cover the left. Room for it: 655 to 1230 across and 125 to 375 down.\n\
         2. Convert creates a folder. Copy all its files to plugins\\mdiag on the USB stick, replacing the old ones, plugin.ini included: without it the CIC does not notice the update.\n\
         3. Insert the stick when the CIC is running."));
    for (i, name) in BUTTONS[lang::english() as usize].iter().enumerate() {
        let off = i == 1 && app.usb.is_none() || app.ready().is_empty();
        let q = button_rect(i);
        p.fill(q, if off { 0x1b1e23 } else if i == 0 { 0xe0b27a } else { 0x2b2f36 });
        p.text(q, 14, i == 0, if off { 0x5a5e66 } else if i == 0 { 0x101216 } else { 0xf2f2f3 }, ONE | DT_CENTER, name);
    }
    let usb = match &app.usb {
        Some(u) => tr!("Флешка с плагином: {}", "USB stick with the plugin: {}", u.display()),
        None => tr!("Флешка с папкой plugins\\mdiag не найдена", "No USB stick with plugins\\mdiag found"),
    };
    p.text([488, 674, 936, 692], 12, false, 0x9a9ca2, ONE, &usb);
    p.text([24, 666, 472, 712], 13, false, if app.bad { 0xff7a6e } else { 0xc4c6cb }, DT_WORDBREAK | DT_END_ELLIPSIS, &app.status);
}

fn ask(hwnd: HWND, text: &str, flags: u32) -> i32 {
    unsafe { MessageBoxW(hwnd, wide(text).as_ptr(), wide(caption()).as_ptr(), flags) }
}

fn save(hwnd: HWND, to_usb: bool) {
    let (dir, base, count) = APP.with_borrow_mut(|a| {
        a.usb = find_usb();
        // пустая «Спортивная диагностика» берёт картинку обычной
        (if to_usb { a.usb.clone() } else { std::env::current_exe().ok().and_then(|e| e.parent().map(|p| p.join(if lang::english() { "MDiag_images" } else { "MDiag_картинки" }))) }, a.usb.clone(), a.ready().len())
    });
    let Some(dir) = dir else { return };
    if count == 0 {
        return;
    }
    let share = APP.with_borrow(|a| a.zones[2].picture.is_some() && a.zones[4].picture.is_none());
    let total = count + share as usize;
    if to_usb && ask(hwnd, &tr!("Заменить картинки ({total}) в папке\n{}\n\nПрежние картинки плагина на флешке пропадут.", "Replace pictures ({total}) in the folder\n{}\n\nThe current plugin pictures on the stick will be lost.", dir.display()), MB_OKCANCEL | MB_ICONQUESTION) != IDOK {
        return;
    }
    unsafe { SetCursor(LoadCursorW(null_mut(), IDC_WAIT)) };
    let result = APP.with_borrow(|a| {
        let mut ready = a.ready();
        if !to_usb && dir.is_dir() {
            for s in &SLOTS { let _ = std::fs::remove_file(dir.join(s.file)); } // от прошлого раза
        }
        let extra;
        if share {
            extra = sport_copy(a);
            if let Some(e) = &extra { ready.push((4, e.as_slice())); }
            return convert::write(&dir, base.as_deref(), &ready);
        }
        convert::write(&dir, base.as_deref(), &ready)
    });
    APP.with_borrow_mut(|a| match &result {
        Ok(v) if to_usb => a.say(false, tr!("Записано на флешку, картинок: {total}. Версия {v}. Можно нести в машину.", "Written to the stick, pictures: {total}. Version {v}. Ready for the car.")),
        Ok(v) if base.is_none() => a.say(false, tr!("Готово, картинок: {total}. Версия {v}. Если плагин новее 0.6.0, вставьте флешку с ним и нажмите ещё раз.", "Done, pictures: {total}. Version {v}. If the plugin is newer than 0.6.0, insert its stick and press again.")),
        Ok(v) => a.say(false, tr!("Готово, картинок: {total}. Версия {v}. Папка открыта: скопируйте из неё всё в plugins\\mdiag.", "Done, pictures: {total}. Version {v}. The folder is open: copy everything to plugins\\mdiag.")),
        Err(e) => a.say(true, e.clone()),
    });
    unsafe {
        InvalidateRect(hwnd, null(), 0);
        if result.is_ok() && !to_usb {
            ShellExecuteW(hwnd, wide("open").as_ptr(), wide(&dir).as_ptr(), null(), null(), SW_SHOWNORMAL);
        }
    }
}

/// Исходник «Диагностики» хранится уже с оформлением обычной темы, поэтому для спортивной он читается заново.
fn sport_copy(a: &App) -> Option<Vec<u8>> {
    SOURCES.with_borrow(|s| s[2].clone()).filter(|_| a.zones[2].picture.is_some()).and_then(|p| convert::load(&p).ok()).map(|i| convert::convert(&i, true).rgb)
}
thread_local! { static SOURCES: RefCell<[Option<PathBuf>; 5]> = const { RefCell::new([None, None, None, None, None]) }; }

fn accept(hwnd: HWND, zone: usize, files: &[PathBuf]) {
    unsafe { SetCursor(LoadCursorW(null_mut(), IDC_WAIT)) };
    for (i, f) in files.iter().take(5 - zone).enumerate() {
        APP.with_borrow_mut(|a| a.put(zone + i, f));
        if APP.with_borrow(|a| a.bad) { break; }
        SOURCES.with_borrow_mut(|s| s[zone + i] = Some(f.clone()));
    }
    unsafe { InvalidateRect(hwnd, null(), 0) };
}

fn browse(hwnd: HWND) -> Option<PathBuf> {
    let mut name = [0u16; 2048];
    let filter: Vec<u16> = tr!("Картинки\0*.jpg;*.jpeg;*.png;*.bmp;*.webp\0Все файлы\0*.*\0\0", "Pictures\0*.jpg;*.jpeg;*.png;*.bmp;*.webp\0All files\0*.*\0\0").encode_utf16().collect();
    let mut o: OPENFILENAMEW = unsafe { std::mem::zeroed() };
    o.lStructSize = std::mem::size_of::<OPENFILENAMEW>() as u32;
    o.hwndOwner = hwnd;
    o.lpstrFilter = filter.as_ptr();
    o.lpstrFile = name.as_mut_ptr();
    o.nMaxFile = name.len() as u32;
    o.Flags = OFN_FILEMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    (unsafe { GetOpenFileNameW(&mut o) } != 0).then(|| std::ffi::OsString::from_wide(&name[..name.iter().position(|c| *c == 0).unwrap_or(0)]).into())
}

unsafe extern "system" fn proc(hwnd: HWND, msg: u32, wp: WPARAM, lp: LPARAM) -> LRESULT {
    let unscale = |x: i32| APP.with_borrow(|a| x * 96 / a.dpi.max(1));
    let at = |lp: LPARAM| (unscale(lp as i16 as i32), unscale((lp >> 16) as i16 as i32));
    let zone_at = |x, y| (0..5).find(|i| { let r = zone_rect(*i); inside([r[0], r[1] - 24, r[2], r[3]], x, y) });
    match msg {
        WM_PAINT => {
            let mut ps: PAINTSTRUCT = std::mem::zeroed();
            let dc = BeginPaint(hwnd, &mut ps);
            let mut r: RECT = std::mem::zeroed();
            GetClientRect(hwnd, &mut r);
            let mem = CreateCompatibleDC(dc);
            let bmp = CreateCompatibleBitmap(dc, r.right, r.bottom);
            let old = SelectObject(mem, bmp);
            APP.with_borrow(|a| draw(a, mem));
            BitBlt(dc, 0, 0, r.right, r.bottom, mem, 0, 0, SRCCOPY);
            SelectObject(mem, old);
            DeleteObject(bmp);
            DeleteDC(mem);
            EndPaint(hwnd, &ps);
            0
        }
        WM_ERASEBKGND => 1,
        WM_DROPFILES => {
            let drop = wp as HDROP;
            let mut p = POINT { x: 0, y: 0 };
            DragQueryPoint(drop, &mut p);
            let files: Vec<PathBuf> = (0..DragQueryFileW(drop, u32::MAX, null_mut(), 0))
                .map(|i| {
                    let mut b = vec![0u16; DragQueryFileW(drop, i, null_mut(), 0) as usize + 1];
                    let n = DragQueryFileW(drop, i, b.as_mut_ptr(), b.len() as u32) as usize;
                    std::ffi::OsString::from_wide(&b[..n]).into()
                })
                .collect();
            DragFinish(drop);
            match zone_at(unscale(p.x), unscale(p.y)) {
                Some(z) => accept(hwnd, z, &files),
                None => {
                    APP.with_borrow_mut(|a| a.say(true, tr!("Отпустите картинку прямо над одним из пяти окон.", "Drop the picture right on one of the five slots.")));
                    InvalidateRect(hwnd, null(), 0);
                }
            }
            0
        }
        WM_LBUTTONUP => {
            let (x, y) = at(lp);
            if inside(LANGUAGE, x, y) {
                lang::set_english(!lang::english());
                APP.with_borrow_mut(|a| a.say(false, "")); // прежнее сообщение на другом языке
                SetWindowTextW(hwnd, wide(caption()).as_ptr());
                InvalidateRect(hwnd, null(), 0);
            } else if let Some(z) = zone_at(x, y) {
                if let Some(f) = browse(hwnd) { accept(hwnd, z, &[f]); }
            } else if inside(button_rect(0), x, y) {
                save(hwnd, false);
            } else if inside(button_rect(1), x, y) {
                save(hwnd, true);
            } else if inside(button_rect(2), x, y) {
                APP.with_borrow_mut(|a| { a.zones = Default::default(); a.say(false, ""); });
                InvalidateRect(hwnd, null(), 0);
            }
            0
        }
        WM_RBUTTONUP => {
            let (x, y) = at(lp);
            if let Some(z) = zone_at(x, y) {
                APP.with_borrow_mut(|a| { a.zones[z] = Zone::default(); a.say(false, ""); });
                InvalidateRect(hwnd, null(), 0);
            }
            0
        }
        WM_TIMER => {
            let usb = find_usb();
            if APP.with_borrow(|a| a.usb != usb) {
                APP.with_borrow_mut(|a| a.usb = usb);
                InvalidateRect(hwnd, null(), 0);
            }
            0
        }
        WM_DESTROY => { PostQuitMessage(0); 0 }
        _ => DefWindowProcW(hwnd, msg, wp, lp),
    }
}

pub fn run(files: Vec<PathBuf>) {
    unsafe {
        SetErrorMode(SEM_FAILCRITICALERRORS);
        SetProcessDPIAware();
        let mut work: RECT = std::mem::zeroed();
        SystemParametersInfoW(SPI_GETWORKAREA, 0, (&mut work as *mut RECT).cast(), 0);
        let (ww, wh) = (work.right - work.left, work.bottom - work.top);
        // на маленьком экране окно уменьшается целиком
        let dpi = (GetDpiForSystem() as i32).min((wh - 50) * 96 / CH).min((ww - 20) * 96 / CW).max(48);
        APP.with_borrow_mut(|a| { a.dpi = dpi; a.usb = find_usb(); });
        let inst = GetModuleHandleW(null());
        let class = wide("mdiag_backdrops");
        let mut wc: WNDCLASSW = std::mem::zeroed();
        wc.lpfnWndProc = Some(proc);
        wc.hInstance = inst;
        wc.lpszClassName = class.as_ptr();
        wc.hCursor = LoadCursorW(null_mut(), IDC_ARROW);
        wc.hIcon = LoadIconW(null_mut(), IDI_APPLICATION);
        RegisterClassW(&wc);
        let style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
        let mut r = RECT { left: 0, top: 0, right: CW * dpi / 96, bottom: CH * dpi / 96 };
        AdjustWindowRectEx(&mut r, style, 0, 0);
        let (w, h) = (r.right - r.left, r.bottom - r.top);
        let hwnd = CreateWindowExW(0, class.as_ptr(), wide(caption()).as_ptr(), style, work.left + (ww - w) / 2, work.top + ((wh - h) / 2).max(0), w, h, null_mut(), null_mut(), inst, null());
        DragAcceptFiles(hwnd, 1);
        if !files.is_empty() { accept(hwnd, 0, &files); } // картинки, брошенные на значок программы
        ShowWindow(hwnd, SW_SHOW);
        SetTimer(hwnd, 1, 2000, None);
        #[cfg(feature = "selftest")]
        selftest(hwnd);
        let mut m: MSG = std::mem::zeroed();
        while GetMessageW(&mut m, null_mut(), 0, 0) > 0 {
            TranslateMessage(&m);
            DispatchMessageW(&m);
        }
    }
}

/// Настоящее сообщение WM_DROPFILES на середину окна «Спортивный», затем мимо окон.
#[cfg(feature = "selftest")]
unsafe fn selftest(hwnd: HWND) {
    use windows_sys::Win32::System::Memory::*;
    let Ok(file) = std::env::var("DROP") else { return };
    for (x, y) in [(700, 380), (5, 5)] {
        if y == 5 && std::env::var("MISS").is_err() { continue; }
        let names: Vec<u16> = file.encode_utf16().chain([0, 0]).collect();
        let g = GlobalAlloc(GHND, 20 + names.len() * 2);
        let p = GlobalLock(g) as *mut u8;
        let d = APP.with_borrow(|a| a.dpi);
        (p as *mut [i32; 5]).write_unaligned([20, x * d / 96, y * d / 96, 0, 1]);
        std::ptr::copy_nonoverlapping(names.as_ptr() as *const u8, p.add(20), names.len() * 2);
        GlobalUnlock(g);
        SendMessageW(hwnd, WM_DROPFILES, g as WPARAM, 0);
    }
}
