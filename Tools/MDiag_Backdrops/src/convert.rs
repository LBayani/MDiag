//! Картинка -> задник MDiag: 1280x480, поверх карточки и полосы, как их рисует Tools/make_assets.py.
use image::{imageops, DynamicImage, ImageDecoder, ImageReader, RgbImage};
use std::fs;
use std::path::{Path, PathBuf};
use std::time::{SystemTime, UNIX_EPOCH};

pub const W: u32 = 1280;
pub const H: u32 = 480;

pub struct Slot {
    pub titles: [&'static str; 2], // русский, английский
    pub file: &'static str,
    pub sport: bool,
}
impl Slot {
    pub fn title(&self) -> &'static str {
        self.titles[crate::lang::english() as usize]
    }
}
pub const SLOTS: [Slot; 5] = [
    Slot { titles: ["Основной экран, день", "Main screen, day"], file: "c_day.img", sport: false },
    Slot { titles: ["Основной экран, ночь", "Main screen, night"], file: "c_night.img", sport: false },
    Slot { titles: ["Диагностика", "Diagnosis"], file: "c_xray.img", sport: false },
    Slot { titles: ["Спортивный", "M Sport"], file: "s_night.img", sport: true },
    Slot { titles: ["Спортивный, диагностика", "M Sport, diagnosis"], file: "s_xray.img", sport: true },
];

/// Готовое оформление: цвет, который добавляется, и альфа = доля исходной картинки.
static CHROME: [&[u8]; 2] = [include_bytes!("chrome_c.png"), include_bytes!("chrome_s.png")];
const INI: &str = include_str!("plugin.ini");

pub struct Backdrop {
    pub rgb: Vec<u8>,
    pub notes: [String; 2], // русский, английский
    pub warn: bool,
}

pub fn load(path: &Path) -> Result<DynamicImage, String> {
    let bad = |e: String| tr!("Не удалось открыть «{}»: {}", "Cannot open \"{}\": {}", path.file_name().unwrap_or_default().to_string_lossy(), e);
    let reader = ImageReader::open(path).and_then(|r| r.with_guessed_format()).map_err(|e| bad(e.to_string()))?;
    if reader.format().is_none() {
        return Err(bad(tr!("нужен JPG, PNG, BMP или WebP", "JPG, PNG, BMP or WebP is needed")));
    }
    let mut decoder = reader.into_decoder().map_err(|e| bad(e.to_string()))?;
    let turn = decoder.orientation().map_err(|e| bad(e.to_string()))?;
    let mut image = DynamicImage::from_decoder(decoder).map_err(|e| bad(e.to_string()))?;
    image.apply_orientation(turn);
    Ok(image)
}

/// Заполнить экран целиком: лишнее срезается поровну с двух сторон, пропорции не меняются.
fn fit(image: &DynamicImage) -> (RgbImage, [String; 2], bool) {
    // прозрачные места становятся чёрными, а не случайного цвета
    let rgba = image.to_rgba8();
    let (w, h) = rgba.dimensions();
    let mut rgb = RgbImage::new(w, h);
    for (d, s) in rgb.pixels_mut().zip(rgba.pixels()) {
        let a = s.0[3] as u32;
        for c in 0..3 {
            d.0[c] = ((s.0[c] as u32 * a + 127) / 255) as u8;
        }
    }
    if (w, h) == (W, H) {
        return (rgb, ["1280×480, точно по экрану".into(), "1280×480, exact fit".into()], false);
    }
    let (cw, ch) = if w as u64 * H as u64 > h as u64 * W as u64 {
        (((h as u64 * W as u64 + H as u64 / 2) / H as u64).max(1) as u32, h)
    } else {
        (w, ((w as u64 * H as u64 + W as u64 / 2) / W as u64).max(1) as u32)
    };
    let (cw, ch) = (cw.min(w), ch.min(h));
    let part = imageops::crop_imm(&rgb, (w - cw) / 2, (h - ch) / 2, cw, ch).to_image();
    let cut = 100 - (cw as u64 * ch as u64 * 100 / (w as u64 * h as u64)) as u32;
    let small = cw < W;
    let notes = if small {
        [format!("{w}×{h}: мала, на экране будет мыльной"), format!("{w}×{h}: too small, will look blurry")]
    } else if cut > 1 {
        let (ru, en) = if cw < w { ("по бокам", "at the sides") } else { ("сверху и снизу", "at top and bottom") };
        [format!("{w}×{h}, обрезано {ru}: {cut}%"), format!("{w}×{h}, cropped {en}: {cut}%")]
    } else {
        [format!("{w}×{h}, уменьшено до экрана"), format!("{w}×{h}, scaled to the screen")]
    };
    (imageops::resize(&part, W, H, imageops::FilterType::Lanczos3), notes, small)
}

pub fn convert(image: &DynamicImage, sport: bool) -> Backdrop {
    let (photo, notes, warn) = fit(image);
    let chrome = image::load_from_memory(CHROME[sport as usize]).expect("встроенная маска").to_rgba8();
    let mut rgb = Vec::with_capacity((W * H * 3) as usize);
    let mut seed = 0x2545_f491u32;
    for (p, c) in photo.pixels().zip(chrome.pixels()) {
        // слабый шум против полос на тёмных переходах
        seed ^= seed << 13;
        seed ^= seed >> 17;
        seed ^= seed << 5;
        let noise = seed as f32 / u32::MAX as f32 - 0.5;
        let k = c.0[3] as f32 / 255.0;
        for i in 0..3 {
            rgb.push((p.0[i] as f32 * k + c.0[i] as f32 + noise).round().clamp(0.0, 255.0) as u8);
        }
    }
    Backdrop { rgb, notes, warn }
}

/// Формат .img: ширина и высота по два байта, затем строки RGB.
pub fn img_bytes(rgb: &[u8]) -> Vec<u8> {
    let mut out = Vec::with_capacity(rgb.len() + 4);
    out.extend_from_slice(&(W as u16).to_le_bytes());
    out.extend_from_slice(&(H as u16).to_le_bytes());
    out.extend_from_slice(rgb);
    out
}

/// Установщик CFW пропускает плагин с той же версией, поэтому к версии добавляется четвёртое число,
/// которое всегда растёт: минуты с начала 2026 года.
pub fn new_ini(ini: &str) -> Result<(String, String), String> {
    let now = SystemTime::now().duration_since(UNIX_EPOCH).map(|d| d.as_secs()).unwrap_or(0);
    let stamp = now.saturating_sub(1_767_225_600) / 60;
    let mut version = String::new();
    let mut lines = Vec::new();
    for line in ini.lines() {
        match line.trim().strip_prefix("version=") {
            Some(old) if version.is_empty() => {
                let mut parts: Vec<&str> = old.trim().split('.').take(3).collect();
                if parts.iter().any(|p| p.is_empty() || !p.bytes().all(|b| b.is_ascii_digit())) {
                    return Err(tr!("Непонятная версия в plugin.ini: {old}", "Unexpected version in plugin.ini: {old}"));
                }
                while parts.len() < 3 {
                    parts.push("0");
                }
                let last = old.trim().split('.').nth(3).and_then(|x| x.parse::<u64>().ok()).unwrap_or(0);
                version = format!("{}.{}", parts.join("."), stamp.max(last + 1));
                lines.push(format!("version={version}"));
            }
            _ => lines.push(line.to_string()),
        }
    }
    if version.is_empty() || !ini.lines().any(|l| l.trim() == "id=mdiag") {
        return Err(tr!("Это не plugin.ini от MDiag", "This is not the plugin.ini of MDiag"));
    }
    Ok((lines.join("\n") + "\n", version))
}

/// Записать готовые картинки и plugin.ini. Каждый файл сначала пишется рядом, потом встаёт на место.
pub fn write(dir: &Path, base: Option<&Path>, ready: &[(usize, &[u8])]) -> Result<String, String> {
    let ini = match base {
        Some(p) => fs::read_to_string(p.join("plugin.ini")).map_err(|e| tr!("Не читается plugin.ini на флешке: {e}", "Cannot read plugin.ini on the USB stick: {e}"))?,
        None => INI.to_string(),
    };
    let (ini, version) = new_ini(&ini)?;
    fs::create_dir_all(dir).map_err(|e| tr!("Нельзя создать папку {}: {e}", "Cannot create folder {}: {e}", dir.display()))?;
    let put = |name: &str, data: &[u8]| -> Result<(), String> {
        let (tmp, to): (PathBuf, PathBuf) = (dir.join(format!("{name}.tmp")), dir.join(name));
        fs::write(&tmp, data)
            .and_then(|_| fs::read(&tmp))
            .and_then(|b| if b == data { Ok(()) } else { Err(std::io::Error::other(tr!("записалось с ошибкой", "written with errors"))) })
            .and_then(|_| {
                // Windows не заменяет файлы «только для чтения»
                if let Ok(m) = fs::metadata(&to) {
                    let mut p = m.permissions();
                    #[allow(clippy::permissions_set_readonly_false)]
                    if p.readonly() { p.set_readonly(false); fs::set_permissions(&to, p)?; }
                }
                fs::rename(&tmp, &to)
            })
            .map_err(|e| {
                let _ = fs::remove_file(&tmp);
                format!("{name}: {e}")
            })
    };
    for (slot, rgb) in ready {
        put(SLOTS[*slot].file, &img_bytes(rgb))?;
    }
    put("plugin.ini", ini.as_bytes())?; // последним: новая версия появляется, когда картинки уже на месте
    Ok(version)
}

#[cfg(test)]
mod tests {
    use super::*;
    #[test]
    fn version_grows() {
        let (a, v) = new_ini("[plugin]\nid=mdiag\nversion=0.5.3\ntype=app\n").unwrap();
        assert!(v.starts_with("0.5.3.") && v.len() <= 15 && a.contains("type=app"));
        let (_, w) = new_ini(&a).unwrap();
        assert!(w.rsplit('.').next().unwrap().parse::<u64>().unwrap() > v.rsplit('.').next().unwrap().parse::<u64>().unwrap());
        assert!(new_ini("[plugin]\nid=other\nversion=1.0.0\n").is_err());
    }
    #[test]
    fn sizes() {
        for (w, h) in [(1280, 480), (3840, 2160), (600, 2000), (5000, 400), (1, 1), (640, 240)] {
            let b = convert(&DynamicImage::new_rgb8(w, h), w % 2 == 0);
            assert_eq!(img_bytes(&b.rgb).len(), 1_843_204);
        }
    }
}
