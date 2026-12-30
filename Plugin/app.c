/* MDiag: приборы реального времени и память неисправностей для BMW X1 E84, экран CIC 1280x480.
 * Неподвижное (карточки, шкала, полосы, машина) заранее нарисовано в подложках make_assets.py, приложение
 * выводит поверх только цифры и иконки. Фоновая задача читает подложки, опрашивает блоки и стирает ошибки. */
#include <cicfw/app.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "data.h"
#include "icons.h"

LV_FONT_DECLARE(font_s)
LV_FONT_DECLARE(font_b)
LV_FONT_DECLARE(font_m)
LV_FONT_DECLARE(font_xs)
LV_FONT_DECLARE(font_l)
LV_FONT_DECLARE(font_xl)

#define VERSION "0.6.1"
#define BASE   0x0b0c0e
#define TEXT   0xf2f2f3
#define MUTED  0x9a9ca2
#define DIM    0x4a4d54
#define RED    0xff5a4d
#define SELECT 0x2b2d32
#define DASH   "\xe2\x80\x94"
#define DEG    "\xc2\xb0"

#define DAY_FROM 7
#define DAY_TO   20
#define CAR_X    658  /* место машины на задниках, CAR_S в make_assets.py */
#define CAR_Y    125
#define CAR_PERMILLE 369

int md_english;
#define POINT (md_english ? '.' : ',') /* десятичный знак */

/* ---- настройки ---- */
enum { THEME_CLASSIC, THEME_SPORT, THEMES };
enum { SCENE_AUTO, SCENE_DAY, SCENE_NIGHT, SCENES };
#define SPORT  (cfg.theme == THEME_SPORT)
#define ACCENT (SPORT ? 0xff3d48u : 0xe0b27au)
#define ALERT  (SPORT ? 0xffb52eu : 0xff5a4du) /* в M Sport красный занят оформлением */

/* Показатели, которые можно вывести в боковые окна. */
typedef struct { uint8_t id; const char *title[2], *sub[2], *full[2], *unit[2]; const lv_img_dsc_t *icon, *small; int high, from, to; } Param; /* [2]: русский, английский */
#define TEMP {"Температура", "Temperature"}
#define PRESS {"Давление", "Pressure"}
#define ENG {"Двигатель", "Engine"}
#define CELSIUS {DEG "C", DEG "C"}
#define BAR {"бар", "bar"}
#define NM {"Нм", "Nm"}
static const Param params[] = { /* новые только в конец: номера хранятся в настройках */
    {MD_COOLANT, {"Антифриз", "Coolant"}, TEMP, {"Антифриз, температура", "Coolant temperature"}, CELSIUS, &icon_thermo, &icon_thermo_s, 112, 40, 130},
    {MD_OIL, {"Масло", "Oil"}, TEMP, {"Масло, температура", "Oil temperature"}, CELSIUS, &icon_oil, &icon_oil_s, 135, 40, 150},
    {MD_TORQUE, {"Момент", "Torque"}, ENG, {"Крутящий момент", "Engine torque"}, NM, &icon_engine, &icon_engine_s, 0, 0, 400},
    {MD_POWER, {"Мощность", "Power"}, ENG, {"Мощность", "Engine power"}, {"л.с.", "PS"}, &icon_meter, &icon_meter_s, 0, 0, 200},
    {MD_RAIL, {"Рампа", "Fuel rail"}, PRESS, {"Рампа, давление", "Fuel rail pressure"}, BAR, &icon_meter, &icon_meter_s, 0, 0, 1800},
    {MD_INTAKE, {"Впуск", "Intake air"}, TEMP, {"Воздух на впуске", "Intake air temperature"}, CELSIUS, &icon_wind, &icon_wind_s, 0, 0, 80},
    {MD_EXHAUST, {"Выхлоп", "Exhaust"}, TEMP, {"Выхлопные газы", "Exhaust gas temperature"}, CELSIUS, &icon_thermo, &icon_thermo_s, 750, 0, 800},
    {MD_DPF, {"DPF", "DPF"}, {"Перепад", "Differential"}, {"Сажевый фильтр, перепад", "DPF differential pressure"}, {"гПа", "hPa"}, &icon_filter, &icon_filter_s, 0, 0, 300},
    {MD_PEDAL, {"Педаль газа", "Accelerator"}, {"Положение", "Position"}, {"Педаль газа", "Accelerator pedal"}, {"%", "%"}, &icon_meter, &icon_meter_s, 0, 0, 100},
    {MD_BOOST, {"Наддув", "Boost"}, PRESS, {"Наддув", "Boost pressure"}, BAR, &icon_turbo, &icon_turbo, 0, 0, 2000},
    {MD_FRONT, {"Передняя ось", "Front axle"}, {"Момент", "Torque"}, {"Передняя ось, момент", "Front axle torque"}, NM, &icon_ecu, &icon_ecu_s, 0, 0, 600},
};
#define PARAMS (sizeof params / sizeof params[0])
#define P_BOOST 9
/* Нижний ряд классической темы: первые три, которых нет в окнах и на нижней шкале, чтобы ничего не повторялось. */
static const uint8_t extra[] = {4, 5, 6, 2, 3, 0};

static struct { uint8_t version, theme, scene, window[THEMES][2], bar[THEMES], english, link; } cfg = {3, THEME_CLASSIC, SCENE_AUTO, {{0, 1}, {2, 3}}, {P_BOOST, P_BOOST}, 0, MD_LINK_AUTO};

static void value_text(char *t, size_t size, const Param *p, int x)
{
    if (p->id == MD_BOOST) { x = LV_MAX(0, x); snprintf(t, size, "%d%c%02d %s", x / 1000, POINT, x % 1000 / 10, p->unit[md_english]); }
    else snprintf(t, size, "%d %s", x, p->unit[md_english]);
}

/* ---- картинки ---- */
enum { PIC_DAY, PIC_NIGHT, PIC_XRAY, PIC_DIAL, PIC_KINDS, PICS = PIC_KINDS * THEMES };
typedef struct { const char *file; lv_img_dsc_t dsc; uint8_t *pixels; int state; } Picture; /* 0 нет, 1 грузится, 2 готова, 3 сбой */
static Picture pics[PICS] = {
    {.file = "c_day.img"}, {.file = "c_night.img"}, {.file = "c_xray.img"}, {.file = "c_dial.img"},
    {.file = "s_night.img"}, {.file = "s_night.img"}, {.file = "s_xray.img"}, {.file = "s_dial.img"},
};

/* ---- экран ---- */
enum { PAGE_LIVE, PAGE_FAULTS, PAGE_SETUP, PAGES };
enum { VIEW_LIST, VIEW_DETAIL, VIEW_CONFIRM, VIEW_NOTE };
typedef struct { int cx, cy, r; } Dial;                       /* те же числа в GAUGE, make_assets.py */
static const Dial dials[THEMES] = {{300, 226, 118}, {200, 236, 100}};
#define BALL_X 392
#define BALL_Y 176
#define BALL_R 52
typedef struct { lv_obj_t *title, *sub, *icon, *value; } Card;
static lv_obj_t *link_, *back, *dial, *page[PAGES], *tab[PAGES], *clock_, *hint, *car_sub, *nav[2];
static lv_obj_t *arc, *speed, *speed_unit, *rpm, *ball, *ball_text, *col_name[3], *col[3];
static lv_obj_t *side_icon, *side_title, *side_text, *side_track, *side_bar, *side_knob;
static lv_obj_t *low_icon[3], *low[3];
static Card card[2];
static int current, shown_pic = -1;
static uint32_t values_at, scene_at, clock_at;
static MdValues last;

/* ---- спорт ---- */
static uint32_t run_from, run_ms, lap_from, lap_last, lap_best;
static int run_state; /* 0 ждём остановки, 1 стоим, 2 разгон */

/* ---- xDrive на переднем колесе (M Sport) ---- */
#define WHEEL_MS 60000u
#define WHEEL_GAP 3000u          /* дольше без замера: на графике разрыв, вместо числа прочерк */
#define WHEEL_LINE 0x65b5e3
#define CARD_X 972               /* карточка под правым порогом */
#define CARD_Y 332
#define PLOT_X1 984              /* линия графика, координаты экрана */
#define PLOT_X2 1178
#define PLOT_Y1 364
#define PLOT_Y2 386
#define PLOT_PAD 4               /* запас области рисования на толщину линии и точку */
static struct { uint32_t at; int nm, cut; } front[160]; /* только настоящие замеры, по кругу; cut: перед замером данные пропадали */
static unsigned front_n, front_head;                    /* head: куда писать следующий */
static uint32_t front_drawn;
static int front_scale = 200, front_ok, front_lost;
static lv_obj_t *wheel, *wheel_value;

/* ---- неисправности ---- */
typedef struct { int state, count; MdFault fault[MD_FAULTS_MAX]; } UnitState;
typedef struct { uint8_t unit, index; } Found;
#define FOUND_MAX (MD_UNITS * MD_FAULTS_MAX)
#define ROWS 9
#define ACTIONS 2 /* опросить, стереть */
enum { WORK_NONE, WORK_SCAN, WORK_CLEAR };
static UnitState units[MD_UNITS];      /* поток приложения */
static struct { int unit, count, clear; MdFault fault[MD_FAULTS_MAX]; } job; /* пишет задача, читает done */
static Found found[FOUND_MAX];
static int nfound, selected, top, view, choice, work, work_unit, clear_report;
static int clear_result[MD_UNITS]; /* 0 не стирали, 1 стёрто, 2 нет ответа, 3 машина движется, 256 + код отказа */
static lv_obj_t *list, *row[ROWS], *row_code[ROWS], *row_text[ROWS], *row_right[ROWS], *dot[MD_UNITS], *detail, *button[2];

/* ---- настройки ---- */
enum { SET_THEME, SET_SCENE, SET_TOP, SET_BOTTOM, SET_BAR, SET_LANGUAGE, SET_LINK, SET_XDRIVE, SETUP_ROWS };
static lv_obj_t *set_row[SETUP_ROWS], *set_value[SETUP_ROWS], *set_list, *set_ask, *set_note;
static int set_selected, editing, xd_ask, xd_choice, xd_busy, xd_want, xd_result;
static int shown_now;            /* полный экран открыт */
static uint32_t hidden_at, started_at;
static int opening;

static void refresh(void);
static void build_all(void);

static lv_color_t rgb(uint32_t c) { return lv_color_hex(c); }
static void color(lv_obj_t *o, uint32_t c) { lv_obj_set_style_text_color(o, rgb(c), 0); }
static void tint(lv_obj_t *o, uint32_t c) { lv_obj_set_style_img_recolor(o, rgb(c), 0); }
static void fill(lv_obj_t *o, uint32_t c) { lv_obj_set_style_bg_color(o, rgb(c), 0); }
static void show(lv_obj_t *o, int on) { if (on) lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN); else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN); }
static void picture(lv_obj_t *o, const lv_img_dsc_t *src) { if (lv_img_get_src(o) != src) lv_img_set_src(o, src); }

/* Одинаковый текст не перерисовывается: у CIC слабый процессор. */
static void put(lv_obj_t *o, const char *text) { if (strcmp(lv_label_get_text(o), text)) lv_label_set_text(o, text); }

static lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t bg)
{
    lv_obj_t *o = lv_obj_create(parent);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_size(o, w, h);
    lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE);
    if (bg) {
        fill(o, bg);
        lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
    }
    return o;
}

static lv_obj_t *label(lv_obj_t *parent, int x, int y, const lv_font_t *font, uint32_t c, const char *text)
{
    lv_obj_t *o = lv_label_create(parent);
    lv_obj_set_pos(o, x, y);
    lv_obj_set_style_text_font(o, font, 0);
    color(o, c);
    lv_label_set_text(o, text);
    return o;
}
static lv_obj_t *centered(lv_obj_t *parent, int cx, int y, int w, const lv_font_t *font, uint32_t c, const char *text)
{
    lv_obj_t *o = label(parent, cx - w / 2, y, font, c, text);
    lv_obj_set_width(o, w);
    lv_obj_set_style_text_align(o, LV_TEXT_ALIGN_CENTER, 0);
    return o;
}

static lv_obj_t *icon(lv_obj_t *parent, int x, int y, const lv_img_dsc_t *src, uint32_t c)
{
    lv_obj_t *o = lv_img_create(parent);
    lv_img_set_src(o, src);
    lv_obj_set_pos(o, x, y);
    tint(o, c);
    lv_obj_set_style_img_recolor_opa(o, LV_OPA_COVER, 0);
    return o;
}

/* Строка списка с полосой выбора слева. */
static lv_obj_t *line(lv_obj_t *parent, int y)
{
    lv_obj_t *o = box(parent, 0, y, 432, 36, SELECT);
    lv_obj_set_style_border_color(o, rgb(ACCENT), 0);
    lv_obj_set_style_border_side(o, LV_BORDER_SIDE_LEFT, 0);
    lv_obj_set_style_border_width(o, 3, 0);
    return o;
}
static void mark(lv_obj_t *o, int on)
{
    lv_obj_set_style_bg_opa(o, on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_opa(o, on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
}

/* ---- загрузка картинок ---- */

static void picture_work(void *arg)
{
    Picture *p = (Picture *)arg;
    uint8_t head[4], *line = 0, *out = 0;
    unsigned w, h, x, y;
    if (cfw_file_read(CFW_ASSET, p->file, 0, head, 4) != 4) goto fail;
    w = head[0] | head[1] << 8; h = head[2] | head[3] << 8;
    if (!w || !h || w > 1280 || h > 480) goto fail;
    line = (uint8_t *)malloc(w * 3u * 16u);
    out = (uint8_t *)malloc(w * h * 4u);
    if (!line || !out) goto fail;
    for (y = 0; y < h; y += 16) {
        unsigned n = (h - y < 16 ? h - y : 16) * w;
        if (cfw_job_cancelled() ||
            cfw_file_read(CFW_ASSET, p->file, 4 + y * w * 3u, line, n * 3u) != (long)(n * 3u)) goto fail;
        for (x = 0; x < n; ++x) {
            uint8_t *d = out + (y * w + x) * 4u;
            d[0] = line[x * 3 + 2]; d[1] = line[x * 3 + 1]; d[2] = line[x * 3]; d[3] = 0xff;
        }
    }
    free(line);
    p->dsc.header.always_zero = 0;
    p->dsc.header.cf = LV_IMG_CF_TRUE_COLOR;
    p->dsc.header.w = w; p->dsc.header.h = h;
    p->dsc.data_size = w * h * 4u;
    p->dsc.data = p->pixels = out;
    return;
fail:
    cfw_log("picture %s failed", p->file);
    free(line); free(out);
}

static void picture_done(void *arg)
{
    Picture *p = (Picture *)arg;
    p->state = p->pixels ? 2 : 3;
    scene_at = 0; /* применить на ближайшем такте */
}

static void picture_need(int i)
{
    if (pics[i].state) return;
    pics[i].state = 1;
    if (cfw_job(picture_work, picture_done, &pics[i])) pics[i].state = 0;
}

static void scene_apply(void)
{
    int base = cfg.theme * PIC_KINDS, want = PIC_NIGHT, i;
    unsigned hour = cfw_unix_time() / 3600u % 24u;
    if (!SPORT /* там фары горят всегда, подложка одна */ &&
        (cfg.scene == SCENE_DAY || (cfg.scene == SCENE_AUTO && hour >= DAY_FROM && hour < DAY_TO))) want = PIC_DAY;
    if (current == PAGE_FAULTS) want = PIC_XRAY;
    picture_need(base + want);
    if (pics[base + want].state == 2) {
        if (shown_pic != base + want) { lv_img_set_src(back, &pics[base + want].dsc); shown_pic = base + want; }
        /* картинки прежней темы больше не нужны: около 6 МБ */
        for (i = 0; i < PICS; ++i)
            if (i / PIC_KINDS != cfg.theme && pics[i].state == 2) {
                lv_img_cache_invalidate_src(&pics[i].dsc);
                free(pics[i].pixels);
                pics[i].pixels = 0;
                pics[i].state = 0;
            }
        picture_need(base + PIC_DIAL);
        picture_need(base + PIC_XRAY); /* заранее, чтобы раздел ошибок открылся сразу */
    }
    show(dial, current == PAGE_LIVE && pics[base + PIC_DIAL].state == 2);
    if (pics[base + PIC_DIAL].state == 2) picture(dial, &pics[base + PIC_DIAL].dsc);
}

/* Название машины над картинкой: car= из setup.ini. Остаются только знаки, которые есть в шрифте. */
static char car_name[97] = "BMW X1 xDrive";
static void car_name_set(const char *s, const char *end)
{
    unsigned n = 0, chars = 0;
    while (end > s && (unsigned char)end[-1] <= ' ') --end;
    while (s < end && (unsigned char)*s <= ' ') ++s;
    while (s < end && chars < 48) {
        unsigned a = (unsigned char)*s, b = s + 1 < end ? (unsigned char)s[1] : 0, c;
        if (a >= 0x20 && a < 0x7f) { car_name[n++] = *s++; ++chars; continue; }
        c = (a & 0xe0) == 0xc0 && (b & 0xc0) == 0x80 ? (a & 31u) << 6 | (b & 63u) : 0;
        if (c == 0x401 || c == 0x451 || (c >= 0x410 && c <= 0x44f)) { car_name[n++] = *s; car_name[n++] = s[1]; ++chars; }
        s += c ? 2 : 1;
    }
    car_name[n] = 0;
}

/* setup.ini лежит рядом с плагином на флешке и правится до установки: car=название, language=ru|en, protocol=auto|mtp03|moip.
 * Язык и протокол действуют, пока на экране не сохранён свой выбор; название всегда берётся отсюда. */
static void setup_load(void)
{
    static char b[2048];
    long n = cfw_file_read(CFW_ASSET, "setup.ini", 0, b, sizeof b - 1);
    char *p = b, *q;
    if (n <= 0) return;
    b[n] = 0;
    for (; *p; p = q) {
        char word[40];
        unsigned k = 0;
        for (q = p; *q && *q != '\n'; ++q)
            if ((unsigned char)*q > ' ' && (unsigned char)*q < 0x7f && k < sizeof word - 1) word[k++] = *q >= 'A' && *q <= 'Z' ? (char)(*q + 32) : *q;
        word[k] = 0;
        if (!strncmp(word, "car=", 4)) car_name_set(strchr(p, '=') + 1, q);
        if (*q) ++q;
        if (!strcmp(word, "language=en")) cfg.english = 1;
        else if (!strcmp(word, "language=ru")) cfg.english = 0;
        else if (!strcmp(word, "protocol=auto")) cfg.link = MD_LINK_AUTO;
        else if (!strcmp(word, "protocol=mtp03")) cfg.link = MD_LINK_MTP03;
        else if (!strcmp(word, "protocol=moip")) cfg.link = MD_LINK_MOIP;
    }
}

static void config_read(void)
{
    uint8_t b[sizeof cfg];
    unsigned i, n = 3 + THEMES * 2;
    long got = cfw_file_read(CFW_DATA, "config", 0, b, sizeof b);
    if (got < (long)n || b[1] >= THEMES || b[2] >= SCENES) return;
    if (b[0] == 3 && got == (long)sizeof b) { if (b[n + THEMES] > 1 || b[n + THEMES + 1] >= MD_LINKS) return; n = sizeof b; }
    else if (b[0] == 2 && got == (long)(n + THEMES)) n += THEMES; /* версия 2 была без языка и протокола */
    else if (b[0] != 1) return;                                   /* версия 1 была и без нижней шкалы */
    for (i = 3; i < LV_MIN(n, 3u + THEMES * 3u); ++i) if (b[i] >= PARAMS) return;
    memcpy(&cfg, b, n);
    cfg.version = 3;
}
static void config_load(void)
{
    setup_load();
    config_read();
    md_english = cfg.english;
    md_source_link(cfg.link);
}
/* Конец правки: записать и применить протокол. */
static void config_save(void)
{
    cfw_file_write(CFW_DATA, "config", &cfg, sizeof cfg);
    md_source_link(cfg.link);
}

/* ---- слова ---- */

static const char *plural(int n)
{
    int d = n % 10, h = n % 100;
    if (md_english) return n == 1 ? "fault" : "faults";
    if (d == 1 && h != 11) return "ошибка";
    if (d >= 2 && d <= 4 && (h < 12 || h > 14)) return "ошибки";
    return "ошибок";
}

static int unit_count(int state)
{
    int i, n = 0;
    for (i = 0; i < MD_UNITS; ++i) n += units[i].state == state;
    return n;
}
static void stopwatch(char *t, size_t n, uint32_t ms)
{
    if (!ms) snprintf(t, n, DASH);
    else snprintf(t, n, "%u:%02u%c%u", (unsigned)(ms / 60000u), (unsigned)(ms / 1000u % 60u), POINT, (unsigned)(ms / 100u % 10u));
}

/* ---- боковые окна ---- */

static void build_card(lv_obj_t *s, Card *c, int y)
{
    c->title = label(s, 502, y + 12, &font_b, TEXT, "");
    c->sub = label(s, 502, y + 36, &font_s, MUTED, "");
    c->icon = icon(s, 0, 0, &icon_thermo, MUTED);
    c->value = label(s, 502, y + 134, &font_m, ACCENT, "");
}

static void set_card(int i, const char *title, const char *sub, const lv_img_dsc_t *pic, const char *value, uint32_t c)
{
    Card *k = &card[i];
    put(k->title, title);
    put(k->sub, sub);
    put(k->value, value);
    color(k->value, c);
    picture(k->icon, pic);
    tint(k->icon, c == ALERT || c == RED ? c : 0xc4c6cbu);
    lv_obj_set_pos(k->icon, 559 - pic->header.w / 2, (i ? 237 : 50) + 94 - pic->header.h / 2);
}

static void param_card(int i, const MdValues *v)
{
    const Param *p = &params[cfg.window[cfg.theme][i]];
    int ok = (v->valid >> p->id) & 1u, x = v->value[p->id], hot = ok && p->high && x >= p->high;
    char t[24];
    value_text(t, sizeof t, p, x);
    set_card(i, p->title[md_english], !ok ? T("Нет данных", "No data") : hot ? T("Перегрев", "Overheating") : p->sub[md_english], p->icon, ok ? t : DASH, hot ? ALERT : TEXT);
    if (!hot) color(card[i].value, ACCENT);
}

/* ---- индикатор xDrive ---- */

/* Слева 60 секунд назад, справа сейчас. Соединяются только соседние замеры без пропуска. */
static void wheel_draw(lv_event_t *e)
{
    lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(e);
    lv_draw_line_dsc_t line_;
    lv_draw_rect_dsc_t dot_;
    lv_area_t a, r;
    lv_point_t p = {0, 0}, before = {0, 0};
    uint32_t before_at = 0;
    unsigned i;
    int have = 0;
    lv_obj_get_coords(lv_event_get_target(e), &a);
    lv_draw_line_dsc_init(&line_);
    line_.color = rgb(WHEEL_LINE); line_.width = 2; line_.round_start = line_.round_end = 1;
    lv_draw_rect_dsc_init(&dot_);
    dot_.bg_color = rgb(WHEEL_LINE); dot_.radius = LV_RADIUS_CIRCLE;
    for (i = front_n; i > 0; --i) {
        unsigned k = (front_head + 160u - i) % 160u;
        uint32_t age = front_drawn - front[k].at;
        if (age > WHEEL_MS) continue;
        p.x = (lv_coord_t)(a.x1 + PLOT_PAD + (PLOT_X2 - PLOT_X1) - (int)(age * (uint32_t)(PLOT_X2 - PLOT_X1) / WHEEL_MS));
        p.y = (lv_coord_t)(a.y1 + PLOT_PAD + (PLOT_Y2 - PLOT_Y1) - LV_CLAMP(0, front[k].nm, front_scale) * (PLOT_Y2 - PLOT_Y1) / front_scale);
        if (have && !front[k].cut && front[k].at - before_at <= WHEEL_GAP) lv_draw_line(ctx, &line_, &before, &p);
        else { /* начало отрезка или одиночный замер */
            r.x1 = p.x - 1; r.y1 = p.y - 1; r.x2 = p.x; r.y2 = p.y;
            lv_draw_rect(ctx, &dot_, &r);
        }
        before = p;
        before_at = front[k].at;
        have = 1;
    }
    if (have && front_ok) { /* последний свежий замер, на месте его настоящего времени */
        r.x1 = p.x - 3; r.y1 = p.y - 3; r.x2 = p.x + 2; r.y2 = p.y + 2;
        lv_draw_rect(ctx, &dot_, &r);
    }
}

/* Выноска от нижней правой кромки переднего диска к карточке. */
static void wheel_build(lv_obj_t *p)
{
    static const lv_point_t lead[] = {{943, 323}, {962, 344}, {CARD_X, 344}};
    lv_obj_t *o = box(p, CARD_X, CARD_Y, 218, 76, 0x11161c);
    lv_obj_set_style_bg_opa(o, 230, 0);
    lv_obj_set_style_radius(o, 6, 0);
    label(o, 12, 6, &font_s, 0xc4c6cb, T("Передняя ось", "Front axle"));
    wheel_value = label(o, 0, 0, &font_b, 0xffffff, DASH);
    lv_obj_align(wheel_value, LV_ALIGN_TOP_RIGHT, -12, 5);
    label(o, 12, 58, &font_xs, 0xa4a8af, T("\xe2\x88\x92" "60 с", "\xe2\x88\x92" "60 s"));
    lv_obj_align(label(o, 0, 0, &font_xs, 0xa4a8af, T("сейчас", "now")), LV_ALIGN_TOP_RIGHT, -12, 58);
    o = lv_line_create(p);
    lv_obj_remove_style_all(o);
    lv_obj_set_pos(o, 0, 0);
    lv_line_set_points(o, lead, 3);
    lv_obj_set_style_line_width(o, 2, 0);
    lv_obj_set_style_line_color(o, rgb(0x8ba6b8), 0);
    lv_obj_set_style_line_opa(o, LV_OPA_COVER, 0);
    wheel = box(p, PLOT_X1 - PLOT_PAD, PLOT_Y1 - PLOT_PAD, PLOT_X2 - PLOT_X1 + 1 + PLOT_PAD * 2, PLOT_Y2 - PLOT_Y1 + 1 + PLOT_PAD * 2, 0);
    lv_obj_add_event_cb(wheel, wheel_draw, LV_EVENT_DRAW_MAIN, 0);
    front_drawn = 0;
}

/* Вызывается на любой странице, чтобы история не прерывалась. */
static void wheel_update(const MdValues *v, uint32_t now)
{
    int ok = ((v->valid >> MD_FRONT) & 1u) && now - v->front_at <= WHEEL_GAP, changed = ok != front_ok, top = 0, scale = 200;
    unsigned i;
    char t[24];
    front_ok = ok;
    if (!ok) front_lost = 1;
    else if (!front_n || front[(front_head + 159u) % 160u].at != v->front_at) { /* новый замер, а не новый кадр */
        front[front_head].at = v->front_at;
        front[front_head].nm = v->value[MD_FRONT];
        front[front_head].cut = front_lost;
        front_lost = 0;
        front_head = (front_head + 1u) % 160u;
        if (front_n < 160u) ++front_n;
        changed = 1;
    }
    if (!SPORT || current != PAGE_LIVE || !wheel) return;
    snprintf(t, sizeof t, T("%d Н\xc2\xb7м", "%d Nm"), v->value[MD_FRONT]);
    put(wheel_value, ok ? t : DASH);
    if (!changed && front_drawn && now - front_drawn < 1000u) return;
    front_drawn = now ? now : 1;
    for (i = 1; i <= front_n; ++i) {
        unsigned k = (front_head + 160u - i) % 160u;
        if (now - front[k].at <= WHEEL_MS) top = LV_MAX(top, front[k].nm);
    }
    while (scale < top) scale *= 2;
    front_scale = scale;
    lv_obj_invalidate(wheel);
}

/* ---- приборы ---- */

static void build_live(lv_obj_t *p)
{
    static const int16_t at[7][2] = {{-866, 500}, {-985, -174}, {-643, -766}, {0, -1000}, {643, -766}, {985, -174}, {866, 500}};
    static const char *const sport[][2] = {{"0-100 км/ч", "0-100 km/h"}, {"Круг", "Lap"}, {"Лучший круг", "Best lap"}};
    const Dial *d = &dials[cfg.theme];
    char t[2] = "0";
    int i, r = d->r - (SPORT ? 40 : 44);
    speed = label(p, SPORT ? 60 : 46, 66, &font_xl, TEXT, DASH);
    speed_unit = label(p, 0, 0, &font_m, TEXT, T("км/ч", "km/h"));
    lv_obj_align_to(speed_unit, speed, LV_ALIGN_OUT_RIGHT_BOTTOM, 8, -9); /* до первых данных тоже на месте */

    arc = lv_arc_create(p);
    lv_obj_remove_style_all(arc);
    lv_obj_clear_flag(arc, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_pos(arc, d->cx - d->r, d->cy - d->r);
    lv_obj_set_size(arc, d->r * 2, d->r * 2);
    lv_arc_set_bg_angles(arc, 150, 30);
    lv_arc_set_range(arc, 0, 6000);
    lv_arc_set_value(arc, 0);
    lv_obj_set_style_arc_width(arc, 11, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, rgb(ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_arc_opa(arc, LV_OPA_COVER, LV_PART_INDICATOR);
    for (i = 0; i < 7; ++i) {
        t[0] = (char)('0' + i);
        lv_obj_align(label(p, 0, 0, &font_s, i >= 5 ? ALERT : MUTED, t), LV_ALIGN_CENTER,
                     d->cx - 640 + at[i][0] * r / 1000, d->cy - 240 + at[i][1] * r / 1000);
    }
    rpm = centered(p, d->cx, d->cy - 20, 90, &font_l, TEXT, DASH);
    centered(p, d->cx, d->cy + (SPORT ? 60 : 66), 130, &font_s, MUTED, T("об/мин x 1000", "rpm x 1000"));

    ball = ball_text = wheel = 0;
    if (SPORT) wheel_build(p);
    if (SPORT) {
        ball = box(p, BALL_X - 6, BALL_Y - 6, 12, 12, ACCENT);
        lv_obj_set_style_radius(ball, 6, 0);
        lv_obj_set_style_border_width(ball, 2, 0);
        lv_obj_set_style_border_color(ball, rgb(TEXT), 0);
        centered(p, BALL_X, BALL_Y + 66, 130, &font_s, MUTED, T("Перегрузка", "G-force"));
        ball_text = centered(p, BALL_X, BALL_Y + 88, 130, &font_m, TEXT, DASH);
    }
    for (i = 0; i < 3; ++i) {
        col_name[i] = label(p, 46 + i * 142, 338, &font_s, MUTED, SPORT ? sport[i][md_english] : "");
        col[i] = label(p, 46 + i * 142, 362, &font_m, TEXT, DASH);
    }
}

/* Разгон 0-100: от начала движения с полной остановки. */
static void sprint(const MdValues *v, uint32_t now)
{
    int x = v->value[MD_SPEED];
    if (!((v->valid >> MD_SPEED) & 1u)) { run_state = 0; return; }
    if (x == 0) { run_state = 1; run_from = now; }
    else if (run_state == 1) run_state = 2;
    else if (run_state == 2 && x >= 100) { run_ms = now - run_from; run_state = 0; }
}

static void show_values(const MdValues *v, uint32_t now)
{
    char t[24];
    int i, x, y, n;
#define VALID(k) ((v->valid >> (k)) & 1u)
#define CHANGED(k) (v->value[k] != last.value[k] || (((v->valid ^ last.valid) >> (k)) & 1u))
    if (current != PAGE_FAULTS) for (i = 0; i < 2; ++i) param_card(i, v);
    if (current == PAGE_LIVE) {
        if (CHANGED(MD_RPM)) {
            x = VALID(MD_RPM) ? v->value[MD_RPM] : 0;
            lv_arc_set_value(arc, LV_CLAMP(0, x, 6000));
            snprintf(t, sizeof t, "%d%c%02d", x / 1000, POINT, x % 1000 / 10);
            put(rpm, VALID(MD_RPM) ? t : DASH);
        }
        if (CHANGED(MD_SPEED)) {
            snprintf(t, sizeof t, "%d", v->value[MD_SPEED]);
            put(speed, VALID(MD_SPEED) ? t : DASH);
            lv_obj_align_to(speed_unit, speed, LV_ALIGN_OUT_RIGHT_BOTTOM, 8, -9);
        }
        if (SPORT) {
            int ok = VALID(MD_GLON);
            x = VALID(MD_GLAT) ? LV_CLAMP(-100, v->value[MD_GLAT], 100) : 0;
            y = LV_CLAMP(-100, v->value[MD_GLON], 100);
            show(ball, ok);
            lv_obj_set_pos(ball, BALL_X - 6 + x * BALL_R / 100, BALL_Y - 6 - y * BALL_R / 100);
            lv_sqrt_res_t q;
            lv_sqrt((uint32_t)(x * x + y * y), &q, 0x800);
            snprintf(t, sizeof t, "%d%c%02d g", q.i / 100, POINT, q.i % 100);
            put(ball_text, ok ? t : DASH);
            x = (int)((run_state == 2 ? now - run_from : run_ms) / 100u);
            snprintf(t, sizeof t, T("%d%c%d с", "%d%c%d s"), x / 10, POINT, x % 10);
            put(col[0], x ? t : DASH);
            color(col[0], run_state == 2 ? ACCENT : TEXT);
            stopwatch(t, sizeof t, lap_from ? now - lap_from : 0);
            put(col[1], t);
            stopwatch(t, sizeof t, lap_best);
            put(col[2], t);
        } else for (i = n = 0; i < (int)sizeof extra && n < 3; ++i) {
            const Param *p = &params[extra[i]];
            if (extra[i] == cfg.window[0][0] || extra[i] == cfg.window[0][1] || extra[i] == cfg.bar[0]) continue;
            value_text(t, sizeof t, p, v->value[p->id]);
            put(col_name[n], p->title[md_english]);
            put(col[n], VALID(p->id) ? t : DASH);
            color(col[n++], VALID(p->id) && p->high && v->value[p->id] >= p->high ? ALERT : TEXT);
        }
        put(car_sub, !VALID(MD_OIL) ? "" : v->value[MD_OIL] < 70 ? T("Двигатель прогревается", "Engine warming up") : T("Двигатель прогрет", "Engine warm"));

        {
            const Param *p = &params[cfg.bar[cfg.theme]];
            int hot = VALID(p->id) && p->high && v->value[p->id] >= p->high;
            value_text(t, sizeof t, p, v->value[p->id]);
            put(side_text, VALID(p->id) ? t : DASH);
            color(side_text, hot ? ALERT : MUTED);
            x = VALID(p->id) ? (LV_CLAMP(p->from, v->value[p->id], p->to) - p->from) * 252 / (p->to - p->from) : 0;
            lv_obj_set_width(side_bar, x ? x : 1);
            lv_obj_set_x(side_knob, 75 + x);
        }

        x = v->value[MD_VOLT];
        snprintf(t, sizeof t, T("%d%c%d В", "%d%c%d V"), x / 10, POINT, x % 10);
        put(low[0], VALID(MD_VOLT) ? t : DASH);
        color(low[0], VALID(MD_VOLT) && x < 118 ? ALERT : TEXT);
        snprintf(t, sizeof t, T("%d км", "%d km"), v->value[MD_RANGE]);
        put(low[1], VALID(MD_RANGE) ? t : DASH);
        x = v->value[MD_FUEL];
        snprintf(t, sizeof t, T("%d л", "%d L"), x);
        put(low[2], VALID(MD_FUEL) ? t : DASH);
        color(low[2], VALID(MD_FUEL) && x < 7 ? ALERT : TEXT);
    }
    last = *v;
}

/* ---- ошибки ---- */

static const MdFault *fault_at(int i) { return &units[found[i].unit].fault[found[i].index]; }
static const char *fault_text(const MdFault *f) { return f->text[md_english][0] ? f->text[md_english] : T("Нет в каталоге", "Not in the catalog"); }

static void collect(void)
{
    int u, k;
    nfound = 0;
    for (u = 0; u < MD_UNITS; ++u)
        for (k = 0; units[u].state == MD_UNIT_DONE && k < units[u].count; ++k) {
            found[nfound].unit = (uint8_t)u;
            found[nfound++].index = (uint8_t)k;
        }
    selected = LV_MIN(selected, ACTIONS + nfound - 1);
}

static void wrapped(int y, const lv_font_t *font, uint32_t c, const char *text)
{
    lv_obj_t *t = label(detail, 0, y, font, c, text);
    lv_obj_set_width(t, 404);
    lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP);
}

static void open_detail(void)
{
    const Found *q = &found[selected - ACTIONS];
    const MdFault *f = fault_at(selected - ACTIONS);
    const MdUnit *u = &md_units[q->unit];
    lv_obj_t *t;
    view = VIEW_DETAIL;
    lv_obj_clean(detail);
    t = label(detail, 0, 0, &font_l, f->active ? RED : TEXT, "");
    lv_label_set_text_fmt(t, "%04X", (unsigned)f->code);
    label(detail, 0, 46, &font_s, f->active ? RED : MUTED, f->active ? T("Присутствует сейчас", "Present now") : T("Сохранена в памяти, сейчас не активна", "Stored, not present now"));
    wrapped(88, &font_m, TEXT, fault_text(f));
    t = label(detail, 0, 200, &font_s, MUTED, "");
    lv_label_set_text_fmt(t, T("%s, блок %s, адрес %02X", "%s, ECU %s, address %02X"), u->name[md_english], u->id, u->address);
}

/* Вопрос с двумя кнопками. Выбранная залита цветом темы. */
static void ask(lv_obj_t *p, const char *title, const char *text, const char *yes)
{
    int i;
    lv_obj_clean(p);
    label(p, 0, 0, &font_m, TEXT, title);
    {
        lv_obj_t *t = label(p, 0, 38, &font_s, MUTED, text);
        lv_obj_set_width(t, 404);
        lv_label_set_long_mode(t, LV_LABEL_LONG_WRAP);
    }
    for (i = 0; i < 2; ++i) {
        button[i] = box(p, i * 170, 226, 156, 44, SELECT);
        lv_obj_set_style_radius(button[i], 8, 0);
        lv_obj_center(label(button[i], 0, 0, &font_b, TEXT, i ? yes : T("Отмена", "Cancel")));
    }
    label(p, 0, 282, &font_s, MUTED, T("Поверните, чтобы выбрать, затем нажмите", "Turn to choose, then press"));
}
static void ask_mark(int chosen)
{
    int i;
    for (i = 0; i < 2; ++i) {
        fill(button[i], i == chosen ? ACCENT : SELECT);
        color(lv_obj_get_child(button[i], 0), i == chosen ? BASE : TEXT);
    }
}

static void open_confirm(void)
{
    view = VIEW_CONFIRM;
    choice = 0;
    ask(detail, T("Стереть ошибки?", "Clear faults?"),
        T("Память будет очищена во всех блоках, где найдены ошибки. Сначала запишите коды: вернуть их нельзя. "
          "Лучше делать это с заглушенным двигателем и включённым зажиганием. Если неисправность осталась, ошибка появится снова.",
          "Fault memory will be cleared in every ECU where faults were found. Write the codes down first: they cannot be restored. "
          "Best done with the engine off and the ignition on. If the problem is still there, the fault will come back."),
        T("Стереть", "Clear"));
}

static void open_note(const char *title, const char *text)
{
    view = VIEW_NOTE;
    lv_obj_clean(detail);
    label(detail, 0, 0, &font_m, TEXT, title);
    wrapped(42, &font_s, TEXT, text);
    label(detail, 0, 282, &font_s, MUTED, T("Нажмите, чтобы закрыть", "Press to close"));
}

/* Итог стирания по блокам, после повторного опроса. */
static void open_report(void)
{
    char t[500];
    int i, at = 0, left = 0;
    for (i = 0; i < MD_UNITS; ++i) {
        int r = clear_result[i], n = units[i].state == MD_UNIT_DONE ? units[i].count : 0;
        if (!r || at > (int)sizeof t - 120) continue;
        at += snprintf(t + at, sizeof t - (size_t)at, "%s: ", md_units[i].id);
        if (r == 1) at += snprintf(t + at, sizeof t - (size_t)at, n ? T("стёрто, вернулись: %d", "cleared, came back: %d") : T("стёрто", "cleared"), n);
        else if (r == 2) at += snprintf(t + at, sizeof t - (size_t)at, T("нет ответа на команду", "no answer to the command"));
        else if (r == 3) at += snprintf(t + at, sizeof t - (size_t)at, T("не отправлено, машина не стоит", "not sent, the car is not standing"));
        else at += snprintf(t + at, sizeof t - (size_t)at, T("блок отказал, код %02X", "ECU refused, code %02X"), (unsigned)(r - 256));
        at += snprintf(t + at, sizeof t - (size_t)at, "\n");
        if (r == 1) left += n;
    }
    if (left) snprintf(t + at, sizeof t - (size_t)at, "%s", T("Ошибка вернулась сразу после стирания: причина не устранена.", "A fault that comes back right after clearing means the cause is still there."));
    open_note(T("Результат стирания", "Clearing result"), at ? t : T("Нечего стирать.", "Nothing to clear."));
}

static void show_faults(void)
{
    char t[96], s[32];
    int i, items = ACTIONS + nfound, done = unit_count(MD_UNIT_DONE), silent = unit_count(MD_UNIT_SILENT);
    int now = 0, focus = selected >= ACTIONS ? found[selected - ACTIONS].unit : -1;
    int empty = work == WORK_NONE && !nfound && done;
    for (i = 0; i < nfound; ++i) now += fault_at(i)->active;
    if (selected < top) top = selected;
    if (selected >= top + ROWS) top = selected - ROWS + 1;
    if (top > items - 1) top = 0;
    show(list, view == VIEW_LIST);
    show(detail, view != VIEW_LIST);
    for (i = 0; i < ROWS; ++i) {
        int k = top + i, f = k - ACTIONS;
        int note = empty && k == ACTIONS;
        show(row[i], k < items || note);
        if (k >= items && !note) continue;
        mark(row[i], k == selected && !note);
        show(row_code[i], f >= 0 && !note);
        lv_obj_align(row_text[i], LV_ALIGN_LEFT_MID, f >= 0 && !note ? 66 : 11, 0);
        if (note) {
            put(row_text[i], silent ? T("Ошибок нет в ответивших блоках", "No faults in the ECUs that answered") : T("Ошибок нет", "No faults"));
            color(row_text[i], MUTED);
            put(row_right[i], "");
        } else if (f < 0) {
            put(row_text[i], k ? T("Стереть ошибки", "Clear faults") : T("Опросить блоки", "Scan ECUs"));
            color(row_text[i], (k && !nfound) || work ? DIM : TEXT);
            put(row_right[i], "");
        } else {
            const MdFault *q = fault_at(f);
            snprintf(t, sizeof t, "%04X", (unsigned)q->code);
            put(row_code[i], t);
            color(row_code[i], q->active ? RED : TEXT);
            put(row_text[i], fault_text(q));
            color(row_text[i], TEXT);
            put(row_right[i], md_units[found[f].unit].id);
        }
    }
    if (view == VIEW_CONFIRM) ask_mark(choice);

    /* на машине отмечены только блоки с ошибками и тот, что опрашивается */
    for (i = 0; i < MD_UNITS; ++i) {
        int bad = units[i].state == MD_UNIT_DONE && units[i].count, busy = units[i].state == MD_UNIT_BUSY, on = i == focus;
        int size = on ? 20 : 12;
        show(dot[i], (bad || busy) && (view != VIEW_DETAIL || on));
        lv_obj_set_size(dot[i], size, size);
        lv_obj_set_pos(dot[i], CAR_X + md_units[i].x * CAR_PERMILLE / 1000 - size / 2, CAR_Y + md_units[i].y * CAR_PERMILLE / 1000 - size / 2);
        fill(dot[i], bad ? RED : 0xe0b27au);
        lv_obj_set_style_border_width(dot[i], on ? 3 : 2, 0);
        lv_obj_set_style_border_color(dot[i], rgb(on ? TEXT : BASE), 0);
        if (on) lv_obj_move_foreground(dot[i]);
    }

    snprintf(t, sizeof t, T("%d из %d блоков", "%d of %d ECUs"), done + silent, MD_UNITS);
    snprintf(s, sizeof s, "%d %s", nfound, plural(nfound));
    set_card(0, T("Результат", "Result"), t, &icon_scan, done || nfound ? s : DASH, nfound ? RED : TEXT);
    if (focus >= 0) {
        snprintf(t, sizeof t, T("Адрес %02X", "Address %02X"), md_units[focus].address);
        snprintf(s, sizeof s, "%d %s", units[focus].count, plural(units[focus].count));
        set_card(1, md_units[focus].id, t, focus ? &icon_ecu : &icon_engine, s, RED);
    } else if (selected == 1) set_card(1, T("Стирание", "Clear"), nfound ? T("Нажмите", "Press") : T("Нечего стирать", "Nothing to clear"), &icon_trash, "", TEXT);
    else set_card(1, T("Опрос", "Scan"), work ? T("Идёт", "Running") : T("Нажмите", "Press"), &icon_ecu, "", TEXT);

    if (work == WORK_CLEAR) snprintf(t, sizeof t, T("Стираю: %s", "Clearing: %s"), md_units[work_unit].id);
    else if (work) snprintf(t, sizeof t, T("Опрос, блок %d из %d", "Scanning, ECU %d of %d"), work_unit + 1, MD_UNITS);
    else if (silent) snprintf(t, sizeof t, T("Не ответили блоки: %d", "ECUs without answer: %d"), silent);
    else snprintf(t, sizeof t, "%s", done ? T("Опрос завершён", "Scan finished") : T("Опрос не запускался", "Not scanned yet"));
    put(car_sub, t);
    put(side_text, work == WORK_CLEAR ? T("Стирание", "Clearing") : work ? T("Идёт опрос", "Scanning") : done || silent ? T("Завершён", "Finished") : T("Не запускался", "Not started"));
    i = 252 * (work == WORK_SCAN ? work_unit : done || silent ? MD_UNITS : 0) / MD_UNITS;
    lv_obj_set_width(side_bar, i ? i : 1);
    lv_obj_set_x(side_knob, 75 + i);
    snprintf(t, sizeof t, T("Сейчас: %d", "Present: %d"), now);
    put(low[0], t);
    color(low[0], now ? ALERT : TEXT);
    snprintf(t, sizeof t, T("В памяти: %d", "Stored: %d"), nfound - now);
    put(low[2], t);
    color(low[2], TEXT);
}

static void work_next(void);
static void work_run(void *unused)
{
    (void)unused;
    if (job.clear) job.count = md_source_clear((unsigned)job.unit);
    else job.count = md_source_faults((unsigned)job.unit, job.fault, MD_FAULTS_MAX);
}
static void work_done(void *unused)
{
    UnitState *u = &units[job.unit];
    (void)unused;
    if (job.clear) {
        clear_result[job.unit] = !job.count ? 1 : job.count == -1 ? 2 : job.count == -2 ? 3 : 256 + job.count;
    } else {
        u->state = job.count < 0 ? MD_UNIT_SILENT : MD_UNIT_DONE;
        u->count = job.count < 0 ? 0 : job.count;
        memcpy(u->fault, job.fault, sizeof u->fault);
        collect();
    }
    ++work_unit;
    work_next();
}
static void work_next(void)
{
    if (work == WORK_CLEAR) {
        while (work_unit < MD_UNITS && !(units[work_unit].state == MD_UNIT_DONE && units[work_unit].count)) ++work_unit;
        if (work_unit == MD_UNITS) { /* проверка: что осталось в блоках на самом деле */
            memset(units, 0, sizeof units);
            collect();
            work = WORK_SCAN;
            work_unit = 0;
        }
    }
    if (work_unit < MD_UNITS) {
        job.unit = work_unit;
        job.clear = work == WORK_CLEAR;
        if (!job.clear) units[work_unit].state = MD_UNIT_BUSY;
        if (cfw_job(work_run, work_done, 0)) {
            if (!job.clear) units[work_unit].state = MD_UNIT_WAIT;
            work = WORK_NONE;
        }
    } else {
        work = WORK_NONE;
        if (clear_report) { clear_report = 0; if (current == PAGE_FAULTS) open_report(); }
    }
    if (current == PAGE_FAULTS) refresh();
}
static void work_start(int what)
{
    if (work) return;
    clear_report = what == WORK_CLEAR;
    if (clear_report) memset(clear_result, 0, sizeof clear_result);
    if (what == WORK_SCAN) { memset(units, 0, sizeof units); collect(); }
    work = what;
    work_unit = 0;
    work_next();
}

static void build_faults(lv_obj_t *p)
{
    int i;
    for (i = 0; i < MD_UNITS; ++i) {
        dot[i] = box(p, 0, 0, 12, 12, MUTED);
        lv_obj_set_style_radius(dot[i], LV_RADIUS_CIRCLE, 0);
    }
    list = box(p, 32, 60, 432, 342, 0);
    for (i = 0; i < ROWS; ++i) {
        row[i] = line(list, i * 38);
        row_code[i] = label(row[i], 0, 0, &font_b, TEXT, "");
        lv_obj_align(row_code[i], LV_ALIGN_LEFT_MID, 11, 0);
        row_text[i] = label(row[i], 11, 9, &font_s, TEXT, "");
        lv_obj_set_size(row_text[i], 290, 20);
        lv_label_set_long_mode(row_text[i], LV_LABEL_LONG_DOT);
        row_right[i] = label(row[i], 0, 0, &font_s, MUTED, "");
        lv_obj_align(row_right[i], LV_ALIGN_RIGHT_MID, -14, 0);
    }
    detail = box(p, 46, 80, 412, 318, 0);
}

/* ---- настройки ---- */

static void build_setup(lv_obj_t *p)
{
    static const char *const names[SETUP_ROWS][2] = {{"Оформление", "Theme"}, {"Фон", "Background"}, {"Верхнее окно", "Upper window"}, {"Нижнее окно", "Lower window"},
        {"Нижняя шкала", "Bottom gauge"}, {"Язык", "Language"}, {"Связь с блоками", "ECU connection"}, {"Передний привод", "Front axle drive"}};
    int i;
    set_list = box(p, 0, 0, 480, 420, 0);
    for (i = 0; i < SETUP_ROWS; ++i) {
        set_row[i] = line(set_list, 58 + i * 32 + (i == SET_XDRIVE ? 8 : 0));
        lv_obj_set_height(set_row[i], 32);
        lv_obj_set_x(set_row[i], 32);
        lv_obj_align(label(set_row[i], 0, 0, &font_s, TEXT, names[i][md_english]), LV_ALIGN_LEFT_MID, 11, 0);
        set_value[i] = label(set_row[i], 0, 0, &font_s, MUTED, "");
        lv_obj_align(set_value[i], LV_ALIGN_RIGHT_MID, -14, 0);
    }
    box(set_list, 46, 286, 404, 1, DIM);
    set_note = label(set_list, 46, 334, &font_s, MUTED, "");
    lv_obj_set_width(set_note, 404);
    lv_label_set_long_mode(set_note, LV_LABEL_LONG_WRAP);
    set_ask = box(p, 46, 80, 412, 318, 0);
    xd_ask = 0;
}

static const char *xdrive_note(void)
{
    static char t[120];
    if (xd_busy) return T("Отправляю команду в DSC...", "Sending the command to DSC...");
    if (xd_result > 0) { snprintf(t, sizeof t, T("DSC отказал, код %02X. Привод не изменён.", "DSC refused, code %02X. Drive not changed."), (unsigned)xd_result); return t; }
    if (xd_result == -1) return T("DSC или раздатка не ответили. Состояние привода неизвестно.", "DSC or the transfer case did not answer. Drive state is unknown.");
    if (xd_result == -2) return md_source_moving() ? md_source_moving() : T("Машина не стояла, команда не отправлена.", "The car was not standing, the command was not sent.");
    if (xd_result == -3) return T("Этот блок DSC не знает такой команды. Она не отправлялась.", "This DSC does not know the command. It was not sent.");
    if (xd_result == -4) return T("По MOIP недоступно: служба CFW пропускает только чтение и стирание. Команда не отправлена.",
                                  "Not available over MOIP: the CFW service passes only reading and clearing. Nothing was sent.");
    if (md_source_xdrive_state() == XD_OFF) return T("Отключён до выключения зажигания. Проверка: передняя ось под нагрузкой около 0 Нм.",
                                                      "Off until the ignition is switched off. Check: front axle torque stays near 0 Nm under load.");
    return T("Спорт-режим коробки: селектор влево. Команды для него в блоке коробки нет.", "Gearbox sport mode: selector to the left. The gearbox ECU has no command for it.");
}

/* Подсказка к строке связи: что работает сейчас. */
static const char *link_note(void)
{
    static char t[160];
    int now = md_source_link_now();
    if (now == MD_LINK_MTP03) snprintf(t, sizeof t, T("Сейчас: mtp03, тестер %02X.", "Now: mtp03, tester %02X."), md_source_tester());
    else snprintf(t, sizeof t, "%s", now == MD_LINK_MOIP ? T("Сейчас: MOIP, служба CFW.", "Now: MOIP, CFW service.") : T("Сейчас связи нет.", "Not connected now."));
    strcat(t, cfg.link == MD_LINK_AUTO ? T(" Авто находит рабочий протокол и запоминает его.", " Auto finds the protocol that works and remembers it.") :
              cfg.link == MD_LINK_MTP03 ? T(" mtp03: азиатские CIC (ASN).", " mtp03: Asian CIC (ASN).") : T(" MOIP: обычные CIC (ECE, US).", " MOIP: standard CIC (ECE, US)."));
    return t;
}

static void show_setup(void)
{
    static const char *const themes[][2] = {{"Классика", "Classic"}, {"M Sport", "M Sport"}}, *const scenes[][2] = {{"Авто", "Auto"}, {"День", "Day"}, {"Ночь", "Night"}},
        *const drive[][2] = {{"Не менялся", "Not changed"}, {"Включён", "On"}, {"Отключён", "Off"}}, *const links[][2] = {{"Авто", "Auto"}, {"mtp03 (ASN)", "mtp03 (ASN)"}, {"MOIP (TCP)", "MOIP (TCP)"}};
    int i;
    show(set_list, !xd_ask);
    show(set_ask, xd_ask);
    if (xd_ask) { ask_mark(xd_choice); return; }
    for (i = 0; i < SETUP_ROWS; ++i) {
        const char *v = i == SET_THEME ? themes[cfg.theme][md_english] :
                        i == SET_SCENE ? SPORT ? T("Фары включены", "Lights on") : scenes[cfg.scene][md_english] :
                        i == SET_LANGUAGE ? T("Русский", "English") : i == SET_LINK ? links[cfg.link][md_english] :
                        i == SET_BAR ? params[cfg.bar[cfg.theme]].full[md_english] : i == SET_XDRIVE ? xd_busy ? "..." : drive[md_source_xdrive_state()][md_english] :
                        params[cfg.window[cfg.theme][i - SET_TOP]].full[md_english];
        int on = editing && i == set_selected;
        char t[64];
        snprintf(t, sizeof t, on ? "<  %s  >" : "%s", v);
        put(set_value[i], t);
        color(set_value[i], on || (i == SET_XDRIVE && md_source_xdrive_state() == XD_OFF) ? ACCENT : MUTED);
        mark(set_row[i], i == set_selected);
    }
    put(set_note, set_selected == SET_LINK ? link_note() : xdrive_note());
}

static void setup_change(int step)
{
    if (set_selected == SET_THEME) {
        cfg.theme = (uint8_t)((cfg.theme + THEMES + step % THEMES) % THEMES);
        build_all();
    } else if (set_selected == SET_LANGUAGE) {
        if (!(step & 1)) return;
        md_english = cfg.english = !cfg.english;
        build_all();
    } else if (set_selected == SET_LINK) { cfg.link = (uint8_t)((cfg.link + MD_LINKS + step % MD_LINKS) % MD_LINKS); xd_result = 0; return; } /* сменится, когда правка закончена */
    else if (set_selected == SET_SCENE) cfg.scene = (uint8_t)((cfg.scene + SCENES + step % SCENES) % SCENES);
    else {
        uint8_t *place[3] = {&cfg.window[cfg.theme][0], &cfg.window[cfg.theme][1], &cfg.bar[cfg.theme]};
        int i = set_selected - SET_TOP, n = (int)PARAMS, x = (*place[i] + n + step % n) % n;
        while (x == *place[(i + 1) % 3] || x == *place[(i + 2) % 3]) x = (x + n + (step > 0 ? 1 : -1)) % n; /* показатели не повторяются */
        *place[i] = (uint8_t)x;
    }
    values_at = 0;
    scene_apply();
}

static void xdrive_work(void *unused) { (void)unused; xd_result = md_source_xdrive(xd_want); }
static void xdrive_done(void *unused) { (void)unused; xd_busy = 0; if (current == PAGE_SETUP) refresh(); }
static void xdrive_push(void)
{
    if (xd_ask) {
        xd_ask = 0;
        if (!xd_choice) return;
        xd_result = 0;
        xd_busy = !cfw_job(xdrive_work, xdrive_done, 0);
    } else if (!xd_busy) {
        xd_want = md_source_xdrive_state() == XD_OFF;
        if (md_source_link_now() == MD_LINK_MOIP) { xd_result = -4; return; }
        if (md_source_moving()) { xd_result = -2; return; }
        xd_ask = 1;
        xd_choice = 0;
        ask(set_ask, xd_want ? T("Включить передний привод?", "Turn front axle drive on?") : T("Отключить передний привод?", "Turn front axle drive off?"),
            xd_want ? T("Муфта раздатки снова будет работать как обычно. Машина должна стоять.", "The transfer case clutch will work as usual again. The car must be standing.")
                    : T("DSC разомкнёт муфту раздатки, поедет только задняя ось. Действует до выключения зажигания. Тяга и работа DSC изменятся, "
                        "может загореться ошибка. Никто ещё не подтвердил эту команду на E84: проверяйте на закрытой площадке. Не для буксировки и стенда.",
                        "DSC opens the transfer case clutch and only the rear axle drives. Lasts until the ignition is switched off. Traction and DSC behaviour change, "
                        "a warning may appear. Nobody has confirmed this command on an E84 yet: test it on closed ground. Not for towing or a dyno."),
            xd_want ? T("Включить", "Turn on") : T("Отключить", "Turn off"));
    }
}

/* ---- общее ---- */

static void refresh(void)
{
    static const lv_img_dsc_t *const icons[PAGES][3] = {{&icon_batt, &icon_road, &icon_fuel}, {&icon_warn, 0, &icon_ecu}, {0, 0, 0}};
    static const lv_img_dsc_t *const side[PAGES] = {0, &icon_scan_s, &icon_gear};
    const char *const titles[PAGES] = {0, T("Опрос блоков", "ECU scan"), T("Настройки", "Settings")};
    const Param *bar = &params[cfg.bar[cfg.theme]];
    int i;
    for (i = 0; i < PAGES; ++i) {
        color(tab[i], i == current ? TEXT : MUTED);
        show(page[i], i == current);
    }
    tint(nav[0], current ? TEXT : DIM);
    tint(nav[1], current < PAGES - 1 ? TEXT : DIM);
    for (i = 0; i < 3; ++i) {
        const lv_img_dsc_t *k = icons[current][i];
        if (current == PAGE_FAULTS && i == 2) k = 0;
        show(low_icon[i], k != 0);
        show(low[i], icons[current][i] != 0);
        if (k) picture(low_icon[i], k);
    }
    lv_obj_set_x(low[2], current == PAGE_FAULTS ? 690 : 798);
    picture(side_icon, current ? side[current] : bar->small);
    put(side_title, current ? titles[current] : bar->title[md_english]);
    if (current) color(side_text, MUTED);
    show(side_track, current != PAGE_SETUP);
    show(side_bar, current != PAGE_SETUP);
    show(side_knob, current != PAGE_SETUP);
    if (current == PAGE_LIVE) put(hint, SPORT ? lap_from ? T("Нажать: новый круг", "Press: new lap") : T("Нажать: старт круга", "Press: start lap") : "");
    else if (current == PAGE_FAULTS) {
        put(hint, view == VIEW_CONFIRM ? T("Повернуть и нажать", "Turn and press") : view == VIEW_DETAIL || view == VIEW_NOTE ? T("Назад: к списку", "Back: to the list") : selected >= ACTIONS ? T("Нажать: подробнее", "Press: details") : "");
        show_faults();
    } else {
        put(hint, xd_ask ? T("Повернуть и нажать", "Turn and press") : editing ? T("Повернуть: выбрать", "Turn: choose") : SPORT && set_selected == SET_SCENE ? "" : T("Нажать: изменить", "Press: change"));
        put(car_sub, "MDiag " VERSION);
        put(side_text, T("Сохраняются сами", "Saved automatically"));
        show_setup();
    }
    lv_obj_align_to(hint, link_, LV_ALIGN_OUT_LEFT_MID, lv_label_get_text(link_)[0] ? -18 : 0, 0);
}

static void build_common(lv_obj_t *s)
{
    static const char *const names[PAGES][2] = {{"Приборы", "Gauges"}, {"Ошибки", "Faults"}, {"Настройки", "Settings"}};
    static const int16_t x[PAGES] = {102, 190, 266}, low_x[3][2] = {{478, 513}, {612, 643}, {768, 798}};
    int i;
    clock_ = label(s, 24, 8, &font_b, TEXT, "--:--");
    lv_obj_set_style_radius(box(s, 84, 17, 4, 4, DIM), 2, 0);
    for (i = 0; i < PAGES; ++i) tab[i] = label(s, x[i], 9, &font_s, TEXT, names[i][md_english]);
    hint = label(s, 0, 0, &font_s, MUTED, "");
    link_ = label(s, 0, 0, &font_b, ACCENT, md_source_is_demo() ? T("Демо-данные", "Demo data") : md_source_status());
    lv_obj_align(link_, LV_ALIGN_TOP_RIGHT, -24, 9);

    {
        lv_obj_t *t = label(s, 656, 56, &font_m, TEXT, car_name);
        lv_obj_set_size(t, 600, 28); /* длинное название кончается многоточием */
        lv_label_set_long_mode(t, LV_LABEL_LONG_DOT);
    }
    car_sub = label(s, 656, 86, &font_s, MUTED, "");

    side_icon = icon(s, 28, 438, &icon_turbo, MUTED);
    side_title = label(s, 78, 432, &font_b, TEXT, "");
    side_text = label(s, 78, 450, &font_s, MUTED, "");
    side_track = box(s, 78, 474, 252, 2, DIM);
    side_bar = box(s, 78, 474, 1, 2, ACCENT);
    side_knob = box(s, 75, 472, 6, 6, ACCENT);
    lv_obj_set_style_radius(side_knob, 3, 0);
    nav[0] = icon(s, 358, 447, &icon_left, TEXT);
    nav[1] = icon(s, 392, 447, &icon_right, TEXT);
    for (i = 0; i < 3; ++i) {
        low_icon[i] = icon(s, low_x[i][0], 443, &icon_batt, SPORT ? TEXT : ACCENT);
        low[i] = label(s, low_x[i][1], 441, &font_m, TEXT, "");
    }
}

/* Тема меняет цвета и состав экрана, поэтому он строится заново. */
static void build_all(void)
{
    lv_obj_t *s = lv_scr_act();
    int i;
    lv_obj_clean(s);
    lv_obj_set_style_bg_color(s, rgb(BASE), 0);
    lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
    lv_obj_clear_flag(s, LV_OBJ_FLAG_SCROLLABLE);
    back = lv_img_create(s);
    dial = lv_img_create(s);
    lv_obj_set_pos(dial, 26, 54);
    shown_pic = -1;
    last.valid = 0;
    clock_at = 0;
    view = VIEW_LIST;
    for (i = 0; i < PAGES; ++i) page[i] = box(s, 0, 0, 1280, 480, 0);
    build_live(page[PAGE_LIVE]);
    build_faults(page[PAGE_FAULTS]);
    build_setup(page[PAGE_SETUP]);
    build_common(s);
    build_card(s, &card[0], 50);
    build_card(s, &card[1], 237);
}

static int open_screen(CicFwUi *unused, int width, int height)
{
    (void)unused;
    if (width != 1280 || height != 480) { cfw_log("screen %dx%d is not supported", width, height); return -1; }
    config_load();
    build_all();
    refresh();
    scene_apply();
    return 0;
}

static void go(int to)
{
    if (to < 0 || to >= PAGES || to == current) return;
    if (editing) { editing = 0; config_save(); }
    current = to;
    xd_ask = 0;
    view = VIEW_LIST;
    last.valid = 0; /* общие надписи заполнить заново */
    values_at = 0;
    refresh();
    scene_apply();
}

static void push(void)
{
    if (current == PAGE_LIVE) {
        if (!SPORT) return;
        if (lap_from) {
            lap_last = cfw_time_ms() - lap_from;
            if (!lap_best || lap_last < lap_best) lap_best = lap_last;
        }
        lap_from = cfw_time_ms();
        if (!lap_from) lap_from = 1;
    } else if (current == PAGE_SETUP) {
        if (set_selected == SET_XDRIVE) { xdrive_push(); return; }
        if (SPORT && set_selected == SET_SCENE) return; /* менять нечего */
        editing = !editing;
        if (!editing) config_save();
    } else if (view == VIEW_CONFIRM) {
        view = VIEW_LIST;
        if (choice) { selected = 0; work_start(WORK_CLEAR); }
    } else if (view == VIEW_NOTE) {
        view = VIEW_LIST;
    } else if (view == VIEW_LIST) {
        if (selected == 0) work_start(WORK_SCAN);
        else if (selected >= ACTIONS) open_detail();
        else if (nfound && !work) {
            const char *why = md_source_moving();
            if (why) open_note(T("Стирание не начато", "Clearing not started"), why);
            else open_confirm();
        }
    }
}

static int key(const CicFwKeyEventV1 *k)
{
    int steps = k->steps ? (int)LV_MIN(k->steps, 32u) : 1, move;
    if (!k->pressed) return 1;
    if (!k->steps && (k->key == CICFW_KEY_CW || k->key == CICFW_KEY_CCW)) return 1; /* поворота не было */
    switch (k->key) {
    case CICFW_KEY_BACK:
        if (current == PAGE_FAULTS && view != VIEW_LIST) view = VIEW_LIST;
        else if (editing) { editing = 0; config_save(); }
        else if (current == PAGE_SETUP && xd_ask) xd_ask = 0;
        else { cfw_hmi_fullscreen(0); return 1; }
        refresh();
        return 1;
    case CICFW_KEY_LEFT: go(current - 1); return 1;
    case CICFW_KEY_RIGHT: go(current + 1); return 1;
    case CICFW_KEY_PUSH: push(); refresh(); return 1;
    case CICFW_KEY_CW: case CICFW_KEY_DOWN: move = steps; break;
    case CICFW_KEY_CCW: case CICFW_KEY_UP: move = -steps; break;
    default: return 1;
    }
    if (current == PAGE_SETUP) {
        if (xd_ask) xd_choice = move > 0;
        else if (editing) setup_change(move);
        else set_selected = LV_CLAMP(0, set_selected + move, SETUP_ROWS - 1);
    } else if (current == PAGE_FAULTS && view == VIEW_CONFIRM) choice = move > 0;
    else if (current == PAGE_FAULTS && view == VIEW_LIST) selected = LV_CLAMP(0, selected + move, ACTIONS + nfound - 1);
    else return 1;
    refresh();
    return 1;
}

static void tick(uint32_t unused)
{
    uint32_t now = cfw_time_ms();
    int i;
    (void)unused;
    if (opening && (shown_now || now - started_at >= 700u)) { /* страница меню должна успеть появиться, иначе «Назад» вернётся не туда */
        opening = 0;
        if (!shown_now) cfw_hmi_fullscreen(1);
    }
    if (!back || !shown_now) return;
    if (!values_at || now - values_at >= 200u) {
        MdValues v;
        values_at = now ? now : 1;
        md_source_values(now, &v);
        for (i = 0; i < PICS && pics[i].state != 1; ++i) {} /* сначала картинки: подключение занимает очередь на секунды */
        if (i == PICS) md_source_poll();
        if (!md_source_is_demo() && strcmp(lv_label_get_text(link_), md_source_status())) {
            lv_label_set_text(link_, md_source_status());
            refresh();
        }
        v.value[MD_RPM] = (v.value[MD_RPM] + 25) / 50 * 50; /* мельче на дуге не видно, а перерисовка дорогая */
        sprint(&v, now);
        wheel_update(&v, now);
        show_values(&v, now);
    }
    if (!clock_at || now - clock_at >= 1000u) {
        uint32_t m = cfw_unix_time() / 60u % 1440u;
        char t[8];
        clock_at = now ? now : 1;
        snprintf(t, sizeof t, "%02u:%02u", (unsigned)(m / 60u), (unsigned)(m % 60u));
        put(clock_, t);
    }
    if (!scene_at || now - scene_at >= 30000u) { scene_at = now ? now : 1; scene_apply(); }
}

/* Пункт меню открывает приборы сразу, без строки «Open MDiag». Процесс после «Назад» остаётся в памяти и к машине не обращается. */
static int start(void) { started_at = cfw_time_ms(); opening = 1; return 0; }

static void visible(int on)
{
    shown_now = on;
    if (on) { values_at = scene_at = clock_at = 0; return; }
    hidden_at = cfw_time_ms();
    if (editing) { editing = 0; config_save(); }
    if (view == VIEW_CONFIRM) view = VIEW_LIST;
    xd_ask = 0;
    if (back) refresh();
    md_source_hidden();
}

/* CFW заново раздаёт язык, единицы и часовой пояс, когда открывают пункт меню. Сразу после «Назад» они тоже приходят: это не вход. */
static void data(uint32_t id, const uint8_t *bytes, unsigned size)
{
    if (id == 231u || id == 236u) { md_source_data(id, bytes, size); return; }
    cfw_log("cic data %u, shown %d, hidden for %u ms", (unsigned)id, shown_now, (unsigned)(cfw_time_ms() - hidden_at));
    if (!shown_now && hidden_at && cfw_time_ms() - hidden_at > 1500u) cfw_hmi_fullscreen(1);
}

static const CfwApp app = {
    .abi = CFW_APP_ABI,
    .struct_size = sizeof(CfwApp),
    .flags = CFW_APP_OWN_UI | CFW_APP_BACKGROUND,
    .data_mask = CICFW_DATA_SPEED | CICFW_DATA_TANKRANGE | CICFW_DATA_LANGUAGE | CICFW_DATA_UNITS | CICFW_DATA_TIMEZONE,
    .start = start,
    .visible = visible,
    .data = data,
    .contract = CICFW_UI_CONTRACT,
    .open = open_screen,
    .key = key,
    .tick = tick,
};

const CfwApp *cfw_app_query(void) { return &app; }
