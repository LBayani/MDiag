"""Подложки, иконки и шрифты MDiag. python make_assets.py [папка с node_modules]   (Pillow, numpy; для шрифтов fonttools, brotli, node)
Подложка .img: ширина, высота (uint16 LE), строки RGB888. Всё неподвижное (карточки, шкала, полосы) нарисовано в ней заранее:
CIC остаётся вывести картинку и поверх неё цифры."""
import math, struct, subprocess, sys, tempfile
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter
M = Path(__file__).resolve().parents[1]; OUT = M / 'Plugin/assets'
W, H, S = 1280, 480, 3                  # S: сглаживание
CARDS = [(24, 50, 472, 408), (488, 50, 630, 221), (488, 237, 630, 408)]
GAUGE = {'c': (300, 226, 118), 's': (200, 236, 100)}   # центр и радиус шкалы, см. dial[] в app.c
GBALL = (392, 176, 52)
PANEL = (26, 54, 470, 406)              # часть большой карточки, которую занимает шкала
CAR_S = (658.3, 124.6, .3692)            # место машины на задниках 1280x480 относительно рисунка 1536x669; те же числа в app.c
BLUE, NAVY, REDM = (62, 150, 214), (30, 48, 112), (214, 38, 52)

def smooth(x): x = np.clip(x, 0, 1); return x * x * (3 - 2 * x)
def polymask(size, polys, blur):
    m = Image.new('L', size, 0); d = ImageDraw.Draw(m)
    for q in polys: d.polygon(q, fill=255)
    return np.asarray(m.filter(ImageFilter.GaussianBlur(blur)), float)[..., None] / 255

WHEELS = [(712, 484, 94, 126), (1291, 440, 64, 102), (285, 532, 84, 42)]   # колёса целиком непрозрачны: пол их не перекрывает

# пол на рисунке: всё ниже порогов и по бокам от машины
FLOOR = [[(0, 380), (112, 380), (118, 520), (150, 552), (390, 556), (622, 552), (640, 612), (800, 612), (822, 521), (1200, 462), (1236, 470), (1240, 545), (1345, 545),
          (1352, 432), (1388, 404), (1400, 360), (1536, 360), (1536, 669), (0, 669)]]

def car(name, scale):
    im = Image.open(M / 'IMG' / name).convert('RGB').resize((1536, 669), Image.LANCZOS)
    size = (round(1536*scale), round(669*scale)); im = im.resize(size, Image.LANCZOS)
    f = im.convert('L').filter(ImageFilter.GaussianBlur(.6)).point(lambda v: min(v, 60))
    for x in range(0, f.width, 6):      # чёрный фон вокруг машины: заливка от верхнего края
        if f.getpixel((x, 0)) < 20: ImageDraw.floodfill(f, (x, 0), 255, thresh=9)
    matte = Image.fromarray(((np.asarray(f) != 255) * 255).astype('u1')).filter(ImageFilter.MedianFilter(5)).filter(ImageFilter.GaussianBlur(.8))
    w = Image.new('L', (size[0]*4, size[1]*4), 0); d = ImageDraw.Draw(w); c = scale*4
    for x, y, a, b in WHEELS: d.ellipse([(x-a)*c, (y-b)*c, (x+a)*c, (y+b)*c], fill=255)
    w = w.resize(size, Image.LANCZOS).filter(ImageFilter.GaussianBlur(.7))
    fl = polymask((1536, 669), FLOOR, 3)[..., 0]; fl = np.asarray(Image.fromarray((fl*255).astype('u1')).resize(size, Image.LANCZOS), float) / 255
    return np.asarray(im, float), np.asarray(matte, float) / 255 * (1 - fl), np.asarray(w, float) / 255

def lay(name):                           # машина и маска из рисунка 1536x669 в координатах Msport.jpg
    im, mt, wh = car(name, CAR_S[2]); h, w, _ = im.shape; ox, oy = round(CAR_S[0]), round(CAR_S[1])
    c = np.zeros((H, W, 3)); k = np.zeros((H, W, 1)); ww = min(w, W-ox)
    c[oy:oy+h, ox:ox+ww] = im[:, :ww]; k[oy:oy+h, ox:ox+ww, 0] = np.maximum(mt, wh)[:, :ww]
    return c, k

def photo(name): return np.asarray(Image.open(M / 'IMG' / name).convert('RGB').resize((W, H), Image.LANCZOS), float)   # готовый задник 1280x480
def xray_sport(): c, k = lay('Diag_L.jpg'); return photo('Msport.jpg') * (1 - k) + c * k

def layer(): i = Image.new('RGBA', (W*S, H*S), (0, 0, 0, 0)); return i, ImageDraw.Draw(i)
def sc(b): return [v*S for v in b]
def up(p): return [(x*S, y*S) for x, y in p]
def over(a, im):
    r = np.asarray(im.resize((W, H), Image.LANCZOS), float); k = r[..., 3:] / 255
    return a * (1 - k) + r[..., :3] * k

def chrome(a, theme):
    y, x = np.mgrid[0:H, 0:W].astype(float); sport = theme == 's'
    a[:36] = a[:36] * .35 + np.array((22, 24, 28)) * .65
    a[36] = (46, 48, 53)
    if sport:                           # наклонные полосы в верхней строке
        im, d = layer()
        for i, c in enumerate((BLUE, NAVY, REDM)): q = 424 + i*19; d.polygon(up([(q+20, 0), (q+39, 0), (q+19, 36), (q, 36)]), fill=c + (255,))
        a = over(a, im)
    a[428:] = a[428:] * .55 + np.array((17, 18, 21)) * .45
    a[428, :] = a[428, :] * .4 + np.array((56, 58, 62)) * .6
    t = [(420, 480), (452, 434), (458, 429), (868, 429), (874, 434), (906, 480)]
    m = Image.new('L', (W*S, H*S), 0); ImageDraw.Draw(m).polygon(up(t), fill=255)
    k = np.asarray(m.resize((W, H), Image.LANCZOS), float)[..., None] / 255
    g = (y[..., None] - 429) / 51
    fill = np.array((32, 34, 38)) * np.ones((H, W, 1)) if not sport else np.array((38, 14, 19)) * (1 - g) + np.array((104, 22, 30)) * g
    a = a * (1 - k) + fill * k
    im, d = layer(); d.line(up(t), fill=(196, 52, 62, 255) if sport else (74, 77, 83, 255), width=S); a = over(a, im)
    for n, (x0, y0, x1, y1) in enumerate(CARDS):
        m = Image.new('L', (W*S, H*S), 0); ImageDraw.Draw(m).rounded_rectangle(sc((x0, y0, x1, y1)), 11*S, fill=255)
        k = np.asarray(m.resize((W, H), Image.LANCZOS), float)[..., None] / 255
        t = ((y - y0) / (y1 - y0))[..., None]
        g = (np.array((38, 40, 45)) * (1 - t) + np.array((20, 21, 24)) * t) if n else np.zeros((H, W, 3)) + (16, 17, 20)
        if sport:
            g = g * (.82, .88, 1) + ((((x + y) // 4) % 2) * (((x - y) // 4) % 2))[..., None] * 3.5
            c = 58 if not n else 40     # цветные уголки
            top = np.clip((c - (x - x0) - (y - y0)) / c, 0, 1)[..., None]; bot = np.clip((c - (x1 - x) - (y1 - y)) / c, 0, 1)[..., None]
            up1, dn = (BLUE, REDM) if n < 2 else (REDM, REDM)
            for v, col in ((top, up1), (bot, dn)): v = np.where(v > .46, 1, v * .55); g = g * (1 - v) + np.array(col) * v
        a = a * (1 - k) + g * k
        im, d = layer(); d.rounded_rectangle(sc((x0, y0, x1, y1)), 11*S, outline=(72, 82, 98, 255) if sport else (66, 69, 75, 255), width=round(1.4*S)); a = over(a, im)
    if not sport:
        im, d = layer()
        for q, c in ((154, (74, 160, 218)), (218, (34, 52, 110)), (282, (206, 46, 52))): d.polygon(up([(q+4, 49), (q+68, 49), (q+64, 53), (q, 53)]), fill=c + (255,))
        a = over(a, im)
    return a

def dial(a, theme):
    cx, cy, r = GAUGE[theme]; im, d = layer(); sport = theme == 's'; w = 11
    d.arc(sc((cx-r, cy-r, cx+r, cy+r)), 150, 390, fill=(50, 55, 64, 255), width=w*S)
    d.arc(sc((cx-r, cy-r, cx+r, cy+r)), 350, 390, fill=(138, 98, 26, 255) if sport else (112, 38, 40, 255), width=w*S)
    for i in range(25):
        t = math.radians(150 + i*10); q = r - 17; big = i % 4 == 0; l = 10 if big else 5
        d.line(up([(cx+math.cos(t)*q, cy+math.sin(t)*q), (cx+math.cos(t)*(q-l), cy+math.sin(t)*(q-l))]), fill=(214, 214, 216, 255) if big else (92, 95, 101, 255), width=round((2.4 if big else 1.4)*S))
    if sport:
        gx, gy, g = GBALL
        for q, c, wd in ((g, REDM, 2), (g*2/3, (70, 80, 98), 1.3), (g/3, BLUE, 1.3)): d.ellipse(sc((gx-q, gy-q, gx+q, gy+q)), outline=tuple(c) + (255,), width=round(wd*S))
        d.line(up([(gx-g-7, gy), (gx+g+7, gy)]), fill=(86, 94, 110, 255), width=S); d.line(up([(gx, gy-g-7), (gx, gy+g+7)]), fill=(86, 94, 110, 255), width=S)
    d.line(up([(46, 326), (450, 326)]), fill=(52, 57, 66, 255), width=S)
    a = over(a, im); x0, y0, x1, y1 = PANEL
    return a[y0:y1, x0:x1]

def save(name, a):
    h, w, _ = a.shape; rng = np.random.default_rng(1)      # лёгкий шум против полос на тёмных переходах
    a = np.clip(a + rng.uniform(-.5, .5, (h, w, 1)), 0, 255).round().astype('u1')
    (OUT / name).write_bytes(struct.pack('<HH', w, h) + a.tobytes()); return a

for src, dst, th in (('Day_wide', 'c_day', 'c'), ('Night_wide', 'c_night', 'c'), ('Diag_wide', 'c_xray', 'c'), ('Msport', 's_night', 's')):
    save(dst + '.img', chrome(photo(src + '.jpg'), th))
save('s_xray.img', chrome(xray_sport(), 's'))
for th in 'cs': save(f'{th}_dial.img', dial(chrome(np.zeros((H, W, 3)), th), th))

# ---- иконки: прозрачность 8 бит, цвет задаёт приложение ----
K = 8
def icon(name, w, h, draw):
    i = Image.new('L', (w*K, h*K), 0); d = ImageDraw.Draw(i)
    class P:                             # координаты в пикселях иконки
        def line(s, p, t=2): d.line([(x*K, y*K) for x, y in p], fill=255, width=round(t*K), joint='curve'); [s.dot(x, y, t/2) for x, y in (p[0], p[-1])]
        def dot(s, x, y, r, v=255): d.ellipse([(x-r)*K, (y-r)*K, (x+r)*K, (y+r)*K], fill=v)
        def ring(s, x, y, r, t=2): d.ellipse([(x-r)*K, (y-r)*K, (x+r)*K, (y+r)*K], outline=255, width=round(t*K))
        def box(s, b, r=2, t=2, fill=None): d.rounded_rectangle([v*K for v in b], r*K, outline=255, width=round(t*K), fill=fill)
        def arc(s, x, y, r, a, b, t=2): d.arc([(x-r)*K, (y-r)*K, (x+r)*K, (y+r)*K], a, b, fill=255, width=round(t*K))
        def poly(s, p, v=255): d.polygon([(x*K, y*K) for x, y in p], fill=v)
    draw(P()); return name, w, h, i.resize((w, h), Image.LANCZOS).tobytes()

def thermo(p, k=1.0, dx=0):
    c = 14*k + dx
    p.box((c-5*k, 2*k, c+5*k, 34*k), 5*k, 2.2*k); p.dot(c, 38*k, 9*k); p.dot(c, 38*k, 6.8*k, 0); p.poly([(c-2.8*k, 26*k), (c+2.8*k, 26*k), (c+2.8*k, 34*k), (c-2.8*k, 34*k)], 0)
    p.dot(c, 38*k, 4.6*k); p.line([(c, 38*k), (c, 15*k)], 3*k)
    for y in (10, 17, 24): p.line([(c+9*k, y*k), (c+14*k, y*k)], 2*k)
def oil(p):
    p.line([(4, 20), (12, 20), (17, 14), (33, 14), (38, 20), (47, 13), (51, 17), (39, 31), (39, 34), (12, 34), (12, 25), (4, 25), (4, 20)], 2.4); p.line([(19, 14), (19, 9)], 2.4); p.line([(14, 8), (24, 8)], 2.4)
    p.poly([(52, 24), (55.5, 31), (48.5, 31)]); p.dot(52, 32, 3.7)
def engine(p):
    p.line([(12, 12), (22, 12), (26, 8), (36, 8), (40, 14), (46, 14), (46, 20), (51, 20), (51, 15), (54, 15), (54, 35), (51, 35), (51, 30), (46, 30), (46, 36), (20, 36), (14, 30), (12, 30), (12, 12)], 2.4)
    p.line([(20, 4), (34, 4)], 2.4); p.line([(27, 4), (27, 8)], 2.4); p.line([(5, 14), (5, 28)], 2.4); p.line([(5, 21), (12, 21)], 2.4)
def scan(p):
    p.ring(23, 19, 13, 2.4); p.line([(33, 29), (43, 39)], 3.2); p.line([(15, 19), (19, 19), (22, 13), (25, 25), (28, 19), (31, 19)], 2)
def batt(p): p.box((1, 5, 23, 19), 2, 1.8); p.poly([(23, 9), (26, 9), (26, 15), (23, 15)]); p.line([(6, 12), (10, 12)], 1.8); p.line([(14, 12), (18, 12)], 1.8); p.line([(16, 10), (16, 14)], 1.8)
def fuel(p):
    p.box((2, 2, 14, 22), 2, 1.8); p.line([(5, 9), (11, 9)], 1.8); p.line([(0.9, 22), (15.1, 22)], 1.8); p.line([(14, 12), (17, 12), (17, 18), (20, 18), (20, 8), (16.5, 4.5)], 1.6)
def warn(p): p.line([(12, 3), (22, 20), (2, 20), (12, 3)], 1.9); p.line([(12, 9), (12, 14)], 2); p.dot(12, 17, 1.2)
def turbo(p): p.ring(15, 17, 10.5, 2); p.ring(15, 17, 4, 2); p.line([(15, 6.5), (28, 6.5), (28, 13), (24, 13)], 2)
def meter(p): p.arc(23, 25, 18, 160, 380, 2.4); p.line([(23, 25), (32, 14)], 2.6); p.dot(23, 25, 3.4); [p.line([(23+math.cos(t)*13, 25+math.sin(t)*13), (23+math.cos(t)*15.5, 25+math.sin(t)*15.5)], 1.8) for t in [math.radians(180+i*30) for i in range(7)]]
def filt(p): p.box((8, 8, 40, 34), 4, 2.4); [p.line([(v, 13), (v, 29)], 2) for v in (16, 24, 32)]; p.line([(1, 21), (8, 21)], 2.4); p.line([(40, 21), (47, 21)], 2.4)
def wind(p):
    p.line([(4, 15), (28, 15)], 2.4); p.arc(28, 10.2, 6, 210, 450, 2.4); p.line([(4, 22), (38, 22)], 2.4); p.arc(38, 28.8, 8, 270, 500, 2.4); p.line([(10, 29), (24, 29)], 2.4)
def road(p): p.line([(7, 3), (2, 21)], 2); p.line([(17, 3), (22, 21)], 2); [p.line([(12, v), (12, v+2.5)], 2) for v in (4, 10.5, 17)]
def trash(p): p.line([(9, 12), (37, 12)], 2.6); p.line([(18, 12), (18, 7), (28, 7), (28, 12)], 2.4); p.line([(12, 12), (14, 38), (32, 38), (34, 12)], 2.4); [p.line([(v, 18), (v, 32)], 2) for v in (20, 26)]
def gear(p): p.ring(16, 16, 9, 2.2); p.ring(16, 16, 3.6, 2); [p.line([(16+math.cos(t)*10, 16+math.sin(t)*10), (16+math.cos(t)*13, 16+math.sin(t)*13)], 3.4) for t in [i*math.pi/4 for i in range(8)]]
def scan_s(p): p.ring(13, 13, 9, 2.2); p.line([(20, 20), (28, 28)], 3)
def left(p): p.line([(8, 2), (2, 8), (8, 14)], 2.2)
def right(p): p.line([(2, 2), (8, 8), (2, 14)], 2.2)
def ecu(p):
    p.box((13, 9, 37, 33), 3, 2.4); p.box((20, 16, 30, 26), 1.5, 2)
    for v in (15, 21, 27): p.line([(6, v), (13, v)], 2.2); p.line([(37, v), (44, v)], 2.2)
    for v in (19, 25, 31): p.line([(v, 2), (v, 9)], 2.2); p.line([(v, 33), (v, 40)], 2.2)
icons = [icon('ecu', 50, 42, ecu), icon('thermo', 32, 48, thermo), icon('oil', 58, 42, oil), icon('engine', 58, 42, engine), icon('scan', 46, 42, scan), icon('batt', 27, 24, batt),
         icon('fuel', 22, 24, fuel), icon('warn', 24, 23, warn), icon('left', 10, 16, left), icon('right', 10, 16, right), icon('turbo', 32, 32, turbo), icon('meter', 46, 34, meter),
         icon('filter', 48, 42, filt), icon('wind', 50, 42, wind), icon('road', 24, 24, road), icon('trash', 46, 42, trash), icon('gear', 32, 32, gear), icon('scan_s', 32, 32, scan_s)]
c = '/* Создано make_assets.py */\n#include "icons.h"\n'; hd = '/* Создано make_assets.py */\n#ifndef MDIAG_ICONS_H\n#define MDIAG_ICONS_H\n#include <lvgl/lvgl.h>\n'
for n, w, h, b in icons:
    c += f'static const uint8_t {n}_map[] = {{{",".join(map(str, b))}}};\nconst lv_img_dsc_t icon_{n} = {{.header = {{.cf = LV_IMG_CF_ALPHA_8BIT, .w = {w}, .h = {h}}}, .data_size = {w*h}, .data = {n}_map}};\n'
    hd += f'extern const lv_img_dsc_t icon_{n};\n'
(M/'Plugin/icons.c').write_text(c, encoding='utf-8', newline='\n'); (M/'Plugin/icons.h').write_text(hd + '#endif\n', encoding='utf-8', newline='\n')

if len(sys.argv) > 1:
    from fontTools.ttLib import TTFont
    N = Path(sys.argv[1]) / 'node_modules'; F = N / '@fontsource/inter/files'; T = Path(tempfile.mkdtemp())
    for p in ('latin', 'cyrillic'):
        for w in (400, 600):
            f = TTFont(F / f'inter-{p}-{w}-normal.woff2'); f.flavor = None; f.save(T / f'{p}-{w}.ttf')
    def font(name, size, weight, latin, cyr=None):
        cmd = ['node', str(N/'lv_font_conv/lv_font_conv.js'), '--bpp', '4', '--size', str(size), '--format', 'lvgl', '--no-compress', '--font', str(T/f'latin-{weight}.ttf'), *latin]
        if cyr: cmd += ['--font', str(T/f'cyrillic-{weight}.ttf'), *cyr]
        out = M/'Plugin'/(name+'.c'); subprocess.run([*cmd, '-o', str(out)], check=True)
        t = out.read_text(encoding='utf-8'); i = t.index('#ifdef LV_LVGL_H'); j = t.index('#endif', i) + 6
        out.write_text('/* Inter, SIL OFL 1.1 */\n#include <lvgl/lvgl.h>\n' + t[j:], encoding='utf-8', newline='\n')
    text = ['-r', '0x20-0x7E', '-r', '0xB0,0xB7,0x2013,0x2014,0x2022']; cyr = ['-r', '0x401,0x410-0x44F,0x451']
    font('font_s', 16, 400, text, cyr); font('font_b', 17, 600, text, cyr); font('font_m', 22, 600, text, cyr)
    font('font_xs', 13, 400, ['--symbols', ' 60\u2212snow'], ['--symbols', 'сейчас'])
    font('font_l', 34, 600, ['--symbols', '0123456789ABCDEF.,-\u2014']); font('font_xl', 54, 600, ['--symbols', '0123456789\u2014'])
