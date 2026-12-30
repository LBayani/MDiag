/* Источник данных с машины: DDE7 N47 (KWP 2C 10), панель приборов, память ошибок восьми блоков.
 * Каждый параметр сначала запрашивается отдельно. Блок, у которого его нет, отвечает отказом, тогда берётся запасной номер. */
#ifndef MDIAG_DEMO
#include "data.h"
#include "car_link.h"
#include <cicfw/app.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const MdUnit md_units[MD_UNITS] = {
    {0x12, "DDE", {"Двигатель", "Engine"}, 505, 268},
    {0x29, "DSC", {"Тормоза и стабилизация", "Brakes and stability"}, 738, 478},
    {0x19, "VTG", {"Раздаточная коробка", "Transfer case"}, 838, 455},
    {0x72, "FRM", {"Свет и двери", "Lights and doors"}, 522, 338},
    {0x78, "IHKA", {"Климат", "Climate control"}, 690, 165},
    {0x60, "KOMBI", {"Панель приборов", "Instrument cluster"}, 835, 172},
    {0x40, "CAS", {"Доступ и запуск", "Access and start"}, 905, 235},
    {0x00, "JBE", {"Блок предохранителей", "Junction box"}, 640, 235},
};

/* ---- журнал: в папке приложения и на флешке, если она вставлена ---- */
#define LOG_NAME "car.log"
#define LOG_MAX 60000u
static char text[3000];
static unsigned text_size, log_total;
static int log_started, usb_off;

static void log_flush(void)
{
    if (!text_size) return;
    if (!log_started) {
        cfw_file_remove(CFW_DATA, LOG_NAME);
        cfw_file_remove(CFW_USB, LOG_NAME);
        log_started = 1;
    }
    cfw_file_append(CFW_DATA, LOG_NAME, text, text_size);
    if (!usb_off && cfw_file_append(CFW_USB, LOG_NAME, text, text_size)) usb_off = 1;
    text_size = 0;
}
void car_log(const char *format, ...)
{
    int n;
    va_list a;
    if (log_total >= LOG_MAX) return;
    if (text_size > sizeof text - 700u) log_flush();
    text_size += (unsigned)snprintf(text + text_size, 20, "%u ", (unsigned)cfw_time_ms());
    va_start(a, format);
    n = vsnprintf(text + text_size, 600, format, a);
    va_end(a);
    n = LV_CLAMP(0, n, 599);
    text[text_size + (unsigned)n] = 0;
    cfw_log("%s", text + text_size);
    text_size += (unsigned)n;
    text[text_size++] = '\n';
    log_total += (unsigned)n + 12u;
}
void car_log_hex(const char *what, const uint8_t *b, unsigned n)
{
    char t[400];
    unsigned i, at = 0;
    t[0] = 0;
    for (i = 0; i < n && at + 4 < sizeof t; ++i) at += (unsigned)snprintf(t + at, sizeof t - at, " %02X", b[i]);
    car_log("%s [%u]:%s", what, n, t);
}

/* ---- параметры двигателя ---- */
enum { P_ATM = MD_VALUES, P_BOOST_ABS, SLOTS };
typedef struct { uint8_t slot, fast; uint16_t id; uint8_t size; uint32_t mul; int16_t add; int16_t min, max; } Item; /* value = raw * mul / 1e6 + add */
static const Item items[] = {
    {MD_RPM, 1, 0x1881, 2, 500000, 0, 0, 6500},
    {MD_SPEED, 1, 0x000D, 1, 1000000, 0, 0, 254},
    {P_BOOST_ABS, 1, 0x076D, 2, 91554, 0, 500, 4500},
    {MD_TORQUE, 1, 0x07D1, 2, 114443, -2500, -400, 900},
    {MD_PEDAL, 1, 0x0162, 2, 12207, 0, 0, 101},
    {MD_COOLANT, 0, 0x0005, 1, 1000000, -40, -40, 150},
    {MD_OIL, 0, 0x0458, 2, 10000, -100, -40, 170},
    {MD_VOLT, 0, 0x012E, 1, 1000000, 0, 60, 180},
    {P_ATM, 0, 0x0C1C, 2, 30518, 0, 500, 1200},
    {MD_RAIL, 0, 0x0672, 2, 45777, 0, 0, 2200},
    {MD_INTAKE, 0, 0x0771, 2, 10000, -50, -40, 200},
    {MD_EXHAUST, 0, 0x041B, 2, 31281, -50, -40, 1100},
    {MD_DPF, 0, 0x0424, 2, 45777, -1000, -200, 1500},
    /* запасные: берутся, когда основного номера в блоке нет */
    {MD_RPM, 1, 0x000C, 2, 250000, 0, 0, 6500},
    {P_BOOST_ABS, 1, 0x0773, 1, 15686300, 0, 500, 4500},
    {MD_TORQUE, 1, 0x07D2, 2, 114443, -2500, -400, 900},
    {MD_OIL, 0, 0x01D1, 1, 854902, -48, -40, 170},
    {MD_INTAKE, 0, 0x077C, 1, 1000000, -40, -40, 200},
    {MD_EXHAUST, 0, 0x0423, 1, 3333330, -50, -40, 1100},
    {MD_DPF, 0, 0x0426, 2, 45777, -1000, -200, 1500},
};
#define ITEMS (sizeof items / sizeof items[0])
enum { NEW, GOOD, BAD };
static uint8_t state[ITEMS], misses[ITEMS];

/* Пишет фоновая задача, читает поток приложения: под cfw_lock. */
static struct { int value[SLOTS]; uint32_t at[SLOTS]; int link, error, xdrive, hmi_speed; uint32_t hmi_at, lost_at; } live;
static volatile int hidden, protocol; /* protocol: MD_LINK_*, выбирает пользователь */
static int busy;                 /* поток приложения: опрос стоит в очереди */
static uint32_t retry_at, slow_at, dash_at;
static int silent_rounds, singles, identified, turn, connected;
static CarReply reply;

static void store(int slot, int value)
{
    uint32_t t = cfw_time_ms();
    cfw_lock();
    live.value[slot] = value;
    live.at[slot] = t ? t : 1;
    cfw_unlock();
}
static void publish(int link, int error)
{
    connected = link;
    cfw_lock();
    live.link = link;
    live.error = error;
    cfw_unlock();
}

static int accept(const Item *q, const uint8_t *b)
{
    uint32_t raw = q->size == 1 ? b[0] : (uint32_t)b[0] << 8 | b[1];
    int x = (int)(((uint64_t)raw * q->mul + 500000u) / 1000000u) + q->add;
    if (x < q->min || x > q->max) return 0;
    store(q->slot, x);
    return 1;
}

/* Запрос набора параметров. 0 принят, 1 отказ, 2 молчание, -1 связь потеряна */
static int read_items(const uint8_t *list, unsigned count)
{
    uint8_t q[34] = {0x2c, 0x10};
    unsigned i, need = 2, at = 2;
    int rc;
    for (i = 0; i < count; ++i) {
        q[2 + i * 2] = (uint8_t)(items[list[i]].id >> 8);
        q[3 + i * 2] = (uint8_t)items[list[i]].id;
        need += items[list[i]].size;
    }
    rc = link_query(0x12, q, 2 + count * 2, &reply, 700, 1500);
    if (rc) return rc;
    if (reply.size != need) return 1;
    for (i = 0; i < count; at += items[list[i++]].size) accept(&items[list[i]], reply.b + at);
    return 0;
}

static int slot_good(int slot)
{
    unsigned i;
    for (i = 0; i < ITEMS; ++i) if (state[i] == GOOD && items[i].slot == slot) return 1;
    return 0;
}

/* Проверить следующий неизвестный параметр. */
static int discover(void)
{
    unsigned i, k;
    uint8_t one;
    int rc;
    for (i = 0; i < ITEMS; ++i) {
        if (state[i] != NEW || slot_good(items[i].slot)) continue;
        for (k = 0; k < i && !(items[k].slot == items[i].slot && state[k] == NEW); ++k) {}
        if (k == i) break;
    }
    if (i == ITEMS) return 0;
    one = (uint8_t)i;
    rc = read_items(&one, 1);
    if (rc < 0) return rc;
    if (rc == 0) state[i] = GOOD;
    else if (rc == 1 || ++misses[i] >= 3) state[i] = BAD;
    if (rc == 1) car_log("item %04X refused, nrc %02X, size %u", items[i].id, reply.nrc, reply.size);
    else if (rc == 0) { char t[24]; snprintf(t, sizeof t, "item %04X", items[i].id); car_log_hex(t, reply.b, reply.size); }
    return rc;
}

static int read_group(int fast)
{
    uint8_t list[16];
    unsigned i, n = 0;
    int rc;
    for (i = 0; i < ITEMS && n < sizeof list; ++i) if (state[i] == GOOD && items[i].fast == fast) list[n++] = (uint8_t)i;
    if (!n) return 0;
    if (singles) { list[0] = list[(unsigned)turn++ % n]; n = 1; }
    rc = read_items(list, n);
    if (rc == 1 && n > 1) { singles = 1; car_log("group of %u refused, nrc %02X size %u: one by one", n, reply.nrc, reply.size); }
    return rc;
}

/* Топливо и, если его не дал двигатель, напряжение. */
static int read_dash(void)
{
    static const uint8_t fuel[] = {0x21, 0x0a}, volt[] = {0x21, 0x21};
    static int shown;
    int rc = link_query(0x60, fuel, 2, &reply, 500, 1000), x;
    if (rc < 0) return rc;
    if (shown < 3) { ++shown; if (rc) car_log("fuel: %d nrc %02X", rc, reply.nrc); else car_log_hex("fuel", reply.b, reply.size); }
    if (!rc && reply.size >= 10 && (x = ((int)reply.b[8] << 8 | reply.b[9]) / 128) <= 100) store(MD_FUEL, x);
    if (slot_good(MD_VOLT)) return 0;
    rc = link_query(0x60, volt, 2, &reply, 500, 1000);
    if (rc < 0) return rc;
    if (!rc && reply.size == 4 && (x = ((int)reply.b[2] << 8 | reply.b[3]) / 100) >= 60 && x <= 180) store(MD_VOLT, x);
    return 0;
}

/* Фактический момент на передней оси (LMV_84, STATUS_ISTMOMENT) и состояние муфты, без которого нулю верить нельзя.
 * После трёх пропусков подряд раздатка спрашивается реже, но не перестаёт: опрос оживает сам. */
static int read_vtg(void)
{
    static const uint8_t actual[] = {0x22, 0x40, 0x03}, status[] = {0x22, 0x40, 0x04};
    static int misses, shown, state_seen = -1, trusted = 1;
    static uint32_t next_at, status_at;
    uint32_t now = cfw_time_ms(), raw;
    int rc;
    if (misses >= 3 && (int)(now - next_at) < 0) return 0;
    next_at = now + 5000u;
    if (!status_at || now - status_at >= 5000u) {
        status_at = now ? now : 1;
        rc = link_query(0x19, status, sizeof status, &reply, 500, 1000);
        if (rc < 0) return rc;
        if (rc == 2) { ++misses; return 0; }
        if (!rc && reply.size == 5) {
            int x = reply.b[3] << 8 | reply.b[4];
            /* 2 готова, 4 сбой при известном положении; пуск, калибровка, неизвестное положение и «нет данных» не годятся */
            trusted = reply.b[3] == 2 || reply.b[3] == 4;
            if (x != state_seen) { state_seen = x; car_log("clutch state %02X fault %02X: torque %s", reply.b[3], reply.b[4], trusted ? "used" : "ignored"); }
        } else trusted = 1; /* блок не отдаёт состояние: остаётся сам замер */
    }
    rc = link_query(0x19, actual, sizeof actual, &reply, 500, 1000);
    if (rc < 0) return rc;
    if (shown < 3) { ++shown; if (rc) car_log("front axle: %d nrc %02X", rc, reply.nrc); else car_log_hex("front axle", reply.b, reply.size); }
    if (rc || reply.size != 5) { ++misses; return 0; }
    misses = 0;
    raw = (uint32_t)reply.b[3] << 8 | reply.b[4];
    if (trusted && raw != 0xffffu) store(MD_FRONT, (int)((raw * 10u + 128u) / 256u));
    return 0;
}

static int connect_car(void)
{
    static const uint8_t ident[] = {0x1a, 0x80};
    static int used = -1;
    int rc, want = protocol;
    if (used != want) { /* протокол сменили в настройках */
        used = want;
        if (connected) { car_log("protocol changed to %d", want); link_close(); connected = 0; }
        retry_at = 0;
    }
    if (connected && link_mode() != LINK_OFF) return 0;
    connected = 0;
    if (retry_at && (int)(cfw_time_ms() - retry_at) < 0) return -1;
    publish(0, ERR_NONE);
    car_log("connecting, protocol %d", want);
    rc = link_open(want);
    retry_at = cfw_time_ms() + 6000u;
    if (!retry_at) retry_at = 1;
    if (rc) { publish(0, rc); log_flush(); return -1; }
    silent_rounds = 0;
    cfw_lock(); /* за время без связи зажигание могли выключать, и DSC вернул полный привод */
    if (live.lost_at && cfw_time_ms() - live.lost_at > 60000u) live.xdrive = XD_UNKNOWN;
    cfw_unlock();
    publish(link_mode(), ERR_NONE);
    car_log("connected: %s, tester %02X", link_mode() == LINK_MTP ? "mtp03" : "MOIP (CFW service)", link_mode() == LINK_MTP ? link_tester() : 0);
    if (!identified && !link_query(0x12, ident, 2, &reply, 1500, 3000)) { identified = 1; car_log_hex("engine ident", reply.b, reply.size); }
    log_flush();
    return 0;
}
static void stamp_lost(void)
{
    uint32_t t = cfw_time_ms();
    cfw_lock();
    live.lost_at = t ? t : 1;
    cfw_unlock();
}
static void lost(void)
{
    stamp_lost();
    car_log("connection lost");
    link_close();
    publish(0, ERR_LOST);
    retry_at = cfw_time_ms() + 1000u;
    log_flush();
}

static void round_work(void *unused)
{
    uint32_t now;
    int rc, fast, slow = 0;
    (void)unused;
    if (hidden) return;
    if (connect_car()) { cfw_sleep_ms(200); return; }
    rc = discover();
    if (rc < 0) { lost(); return; }
    fast = read_group(1);
    if (fast < 0) { lost(); return; }
    now = cfw_time_ms();
    if (now - slow_at >= (singles ? 250u : 1000u)) {
        slow_at = now;
        if (read_vtg() < 0) { lost(); return; }
        slow = read_group(0);
        if (slow < 0) { lost(); return; }
    }
    if (now - dash_at >= 5000u) {
        dash_at = now;
        if (read_dash() < 0) { lost(); return; }
        log_flush();
    }
    if (rc == 2 || fast == 2 || slow == 2) {
        if (++silent_rounds >= 6) { /* двигатель перестал отвечать: искать путь заново */
            unsigned i;
            for (i = 0; i < ITEMS; ++i) if (state[i] == BAD) { state[i] = NEW; misses[i] = 0; }
            lost();
        }
    } else silent_rounds = 0;
    cfw_sleep_ms(20);
}
static void round_done(void *unused) { (void)unused; busy = 0; }

void md_source_poll(void)
{
    hidden = 0;
    if (!busy && !cfw_job(round_work, round_done, 0)) busy = 1;
}

static void release_work(void *unused)
{
    (void)unused;
    if (!hidden || !connected) return;
    car_log("screen closed, diagnosis released");
    stamp_lost();
    link_close();
    publish(0, ERR_NONE);
    retry_at = 0;
    log_flush();
}
void md_source_hidden(void) { hidden = 1; cfw_job(release_work, 0, 0); }

/* Значения CIC: номер модели (4 байта), затем число (4 байта). */
void md_source_data(uint32_t id, const uint8_t *b, unsigned n)
{
    uint32_t x, t = cfw_time_ms();
    if (n != 8 || b[0] || b[1] || b[2] || b[3] != id) return;
    x = (uint32_t)b[4] << 24 | (uint32_t)b[5] << 16 | (uint32_t)b[6] << 8 | b[7];
    cfw_lock();
    if (id == 231u) { live.hmi_speed = x <= 400u ? (int)x : -1; live.hmi_at = t ? t : 1; }
    if (id == 236u && x <= 2000u) { live.value[MD_RANGE] = (int)x; live.at[MD_RANGE] = t ? t : 1; }
    cfw_unlock();
}

/* ---- для экрана ---- */

int md_source_is_demo(void) { return 0; }
void md_source_link(int p) { protocol = p; }
unsigned md_source_tester(void) { return link_tester(); }
int md_source_link_now(void)
{
    int link;
    cfw_lock(); link = live.link; cfw_unlock();
    return link == LINK_MTP ? MD_LINK_MTP03 : link == LINK_CFW ? MD_LINK_MOIP : 0;
}

void md_source_values(uint32_t now, MdValues *out)
{
    static struct { uint32_t at; int speed; } mark[8];
    static unsigned head;
    static uint32_t speed_seen;
    unsigned i, valid = 0;
    int v[SLOTS], link;
    uint32_t speed_at;
    cfw_lock();
    memcpy(v, live.value, sizeof v);
    for (i = 0; i < SLOTS; ++i) {
        uint32_t limit = i == MD_RANGE ? 0x7fffffffu : i == MD_FRONT ? 3000u : i == MD_FUEL ? 20000u : i == P_ATM ? 60000u : singles ? 9000u : 4000u;
        if (live.at[i] && now - live.at[i] < limit) valid |= 1u << i;
    }
    speed_at = live.at[MD_SPEED];
    out->front_at = live.at[MD_FRONT];
    link = live.link;
    cfw_unlock();
    if (!link) valid = 0;
    if ((valid >> P_BOOST_ABS) & 1u) {
        v[MD_BOOST] = v[P_BOOST_ABS] - ((valid >> P_ATM) & 1u ? v[P_ATM] : 1000);
        valid |= 1u << MD_BOOST;
    }
    if ((valid >> MD_TORQUE) & (valid >> MD_RPM) & 1u) {
        v[MD_POWER] = v[MD_TORQUE] > 0 ? (int)((int64_t)v[MD_TORQUE] * v[MD_RPM] / 7024) : 0;
        valid |= 1u << MD_POWER;
    }
    /* Продольная перегрузка по изменению скорости примерно за секунду. Поперечной в этих данных нет. */
    if (!((valid >> MD_SPEED) & 1u)) { memset(mark, 0, sizeof mark); speed_seen = 0; }
    else {
        if (speed_at != speed_seen) {
            speed_seen = speed_at;
            if (!mark[head].at || speed_at - mark[head].at >= 150u) {
                head = (head + 1u) & 7u;
                mark[head].at = speed_at;
                mark[head].speed = v[MD_SPEED];
            }
        }
        for (i = 1; i < 8; ++i) {
            unsigned k = (head - i) & 7u;
            uint32_t dt = mark[head].at - mark[k].at;
            if (!mark[k].at || dt > 3000u) break;
            if (dt < 900u && i < 7) continue;
            v[MD_GLON] = (mark[head].speed - mark[k].speed) * 2832 / (int)dt;
            valid |= 1u << MD_GLON;
            break;
        }
    }
    memcpy(out->value, v, sizeof out->value);
    out->valid = valid & ((1u << MD_VALUES) - 1u);
}

const char *md_source_status(void)
{
    static const char *const why[][2] = { /* по номерам ERR_* */
        {"Подключение...", "Connecting..."}, {"Нет канала mtp03", "No mtp03 channel"}, {"Сеть MOST не готова", "MOST network not ready"},
        {"Нет доступа к диагностике", "No diagnosis access"}, {"Блоки не отвечают", "ECUs do not answer"}, {"Связь прервалась", "Connection lost"},
        {"Нет службы MOIP (TCP)", "No MOIP service (TCP)"}, {"Нет канала диагностики", "No diagnosis channel"},
    };
    int link, error;
    cfw_lock();
    link = live.link; error = live.error;
    cfw_unlock();
    return link ? "" : why[error][md_english];
}

/* ---- ошибки ---- */

static char texts[MD_UNITS][MD_FAULTS_MAX][2][112];

/* dtc_XX.txt (тексты BMW) и dte_XX.txt (английские): строки "4130 Описание". Файл читается один раз за опрос блока. */
static void describe(unsigned unit, MdFault *f, unsigned n, int en)
{
    static char block[4096 + 160];
    char name[16];
    uint32_t at = 0;
    unsigned keep = 0, i;
    snprintf(name, sizeof name, en ? "dte_%02X.txt" : "dtc_%02X.txt", md_units[unit].address);
    for (i = 0; i < n; ++i) { texts[unit][i][en][0] = 0; f[i].text[en] = texts[unit][i][en]; }
    for (;;) {
        long got = cfw_file_read(CFW_ASSET, name, at, block + keep, 4096);
        char *p = block, *e;
        if (got <= 0) return;
        at += (uint32_t)got;
        block[keep + (unsigned)got] = 0;
        while ((e = strchr(p, '\n'))) {
            *e = 0;
            if (e - p > 5) {
                uint32_t code = (uint32_t)strtoul(p, 0, 16);
                for (i = 0; i < n; ++i) if (f[i].code == code) { strncpy(texts[unit][i][en], p + 5, sizeof texts[0][0][0] - 1); texts[unit][i][en][sizeof texts[0][0][0] - 1] = 0; }
            }
            p = e + 1;
        }
        keep = (unsigned)strlen(p);
        if (keep >= 160) keep = 0; /* такой строки в каталоге быть не может */
        memmove(block, p, keep);
    }
}

int md_source_faults(unsigned unit, MdFault *out, unsigned max)
{
    static const uint8_t read[] = {0x18, 0x02, 0xff, 0xff};
    char t[24];
    unsigned i, n;
    int rc;
    if (connect_car()) return -1;
    rc = link_query(md_units[unit].address, read, sizeof read, &reply, 2500, 6000);
    snprintf(t, sizeof t, "faults %s", md_units[unit].id);
    if (rc) car_log("%s: result %d nrc %02X", t, rc, reply.nrc);
    else car_log_hex(t, reply.b, reply.size);
    log_flush();
    if (rc < 0) lost();
    if (rc || reply.size < 2) return -1;
    n = LV_MIN((reply.size - 2u) / 3u, reply.b[1]);
    n = LV_MIN(n, max);
    for (i = 0; i < n; ++i) {
        const uint8_t *b = reply.b + 2 + i * 3;
        out[i].code = (uint32_t)b[0] << 8 | b[1];
        out[i].active = (b[2] & 0x60) == 0x60; /* биты 5-6: 01 сохранена, 11 присутствует сейчас */
    }
    if (n) { describe(unit, out, n, 0); describe(unit, out, n, 1); }
    return (int)n;
}

/* Обе скорости, если есть, должны быть нулевыми; хотя бы одна свежая. */
const char *md_source_moving(void)
{
    uint32_t now = cfw_time_ms();
    int link, dde, hmi, v, h;
    cfw_lock();
    link = live.link;
    dde = live.at[MD_SPEED] && now - live.at[MD_SPEED] < 8000u;
    hmi = live.hmi_at && now - live.hmi_at < 4000u && live.hmi_speed >= 0;
    v = live.value[MD_SPEED]; h = live.hmi_speed;
    cfw_unlock();
    if (!link) return T("Нет связи с блоками. Проверьте, что зажигание включено.", "No connection to the ECUs. Check that the ignition is on.");
    if (!dde && !hmi) return T("Скорость неизвестна, поэтому команда не отправлена.", "Vehicle speed is unknown, so the command was not sent.");
    if ((dde && v) || (hmi && h)) return T("Машина движется. Команда отправляется только на месте.", "The car is moving. The command is sent only at a standstill.");
    return 0;
}

/* Перед командой спросить скорость ещё раз. */
static int standing(void)
{
    uint8_t speed = 1;
    if (state[1] == GOOD && read_items(&speed, 1) < 0) return 0;
    return !md_source_moving();
}

int md_source_clear(unsigned unit)
{
    uint8_t clear[] = {0x14, 0xff, 0xff};
    int rc;
    if (connect_car()) return -1;
    if (!standing()) { car_log("clear refused: not standing"); return -2; }
    rc = link_query(md_units[unit].address, clear, sizeof clear, &reply, 5000, 10000);
    car_log("clear %s: result %d nrc %02X", md_units[unit].id, rc, reply.nrc);
    if (rc == 1) { /* второй вариант той же команды */
        unsigned first = reply.nrc;
        clear[2] = 0;
        rc = link_query(md_units[unit].address, clear, sizeof clear, &reply, 5000, 10000);
        car_log("clear %s, second form: result %d nrc %02X", md_units[unit].id, rc, reply.nrc);
        if (rc == 1) reply.nrc = first;
    }
    log_flush();
    if (rc < 0) lost();
    if (!rc) cfw_sleep_ms(300);
    return !rc ? 0 : rc == 1 ? (int)(reply.nrc ? reply.nrc : 0x10) : -1;
}

/* ---- передний привод: DSC DXC_90, STEUERN_KUPPLUNG, как в cic-xdrive ---- */

int md_source_xdrive_state(void)
{
    int x;
    cfw_lock(); x = live.xdrive; cfw_unlock();
    return x;
}

int md_source_xdrive(int on)
{
    static const uint8_t ident[] = {0x1a, 0x80};
    static const uint16_t known[] = {0xbc1, 0xbc5, 0xbc8, 0xbc9, 0xbca};
    uint8_t q[] = {0x31, 0x20, (uint8_t)!on};
    unsigned id, i, k;
    int rc;
    if (connect_car()) return -1;
    if (link_mode() != LINK_MTP) { car_log("xDrive refused: the CFW service passes only reading and clearing"); log_flush(); return -4; }
    rc = link_query(0x29, ident, 2, &reply, 1500, 3000);
    if (rc) { if (rc < 0) lost(); log_flush(); return -1; }
    car_log_hex("DSC ident", reply.b, reply.size);
    id = reply.size >= 14 ? (unsigned)reply.b[10] << 8 | reply.b[11] : 0;
    for (i = 0; i < sizeof known / sizeof known[0] && known[i] != id; ++i) {}
    if (i == sizeof known / sizeof known[0]) { log_flush(); return -3; }
    rc = link_query(0x19, ident, 2, &reply, 1500, 3000);
    if (rc) { car_log("VTG does not answer: %d", rc); if (rc < 0) lost(); log_flush(); return -1; }
    car_log_hex("VTG ident", reply.b, reply.size);
    if (!standing()) { car_log("xDrive refused: not standing"); log_flush(); return -2; }
    rc = link_query(0x29, q, sizeof q, &reply, 3000, 6000);
    if (rc) car_log("xDrive %s: result %d nrc %02X", on ? "on" : "off", rc, reply.nrc);
    else car_log_hex(on ? "xDrive on" : "xDrive off", reply.b, reply.size);
    if (!rc && (reply.size < 3 || reply.b[2] != q[2])) rc = 2;
    k = reply.nrc;
    if (rc != 1) { cfw_lock(); live.xdrive = rc ? XD_UNKNOWN : on ? XD_ON : XD_OFF; cfw_unlock(); }
    if (rc < 0) lost();
    log_flush();
    return !rc ? 0 : rc == 1 ? (int)(k ? k : 0x10) : -1;
}
#else
typedef int empty_unit;
#endif
