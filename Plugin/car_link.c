/* Выбор пути к блокам и сеанс диагностики поверх mtp03: регистрация тестера 06/xx в сети MOST, запросы KWP2000 к блокам. */
#ifndef MDIAG_DEMO
#include "car_link.h"
#include "data.h"
#include <cicfw/app.h>
#include <string.h>


static int mode, gmtp, network, snapshot, self_id[2];
static unsigned tester, device; /* device: адрес шлюза в сети MOST, 0 = обычный путь */
static uint8_t listed[256], late[256];  /* late: блок не ответил вовремя, его старый ответ ещё может прийти */
static uint16_t dev_of[256];
static uint8_t frame[2048];
static unsigned good_tester, good_device; /* найденный путь, до выхода из приложения */

int link_mode(void) { return mode; }
unsigned link_tester(void) { return tester; }
static int left(uint32_t end) { return (int)(end - cfw_time_ms()); }

/* Чтение, опознание, очистка памяти ошибок и муфта xDrive. Остальное до машины не доходит. */
static int allowed(unsigned ecu, const uint8_t *r, unsigned n)
{
    if (ecu >= 0xdf || !n) return 0; /* только один блок, без рассылок */
    switch (r[0]) {
    case 0x1a: case 0x21: return n == 2;
    case 0x18: return n == 4;
    case 0x2c: return n >= 4 && n <= 34 && !(n & 1u) && r[1] == 0x10;
    case 0x14: return n == 3 && r[1] == 0xff && (r[2] == 0xff || !r[2]);
    case 0x22: return ecu == 0x19 && n == 3 && r[1] == 0x40 && r[2] >= 2 && r[2] <= 4;  /* раздатка: моменты и состояние муфты */
    case 0x31: return ecu == 0x29 && n == 3 && r[1] == 0x20 && r[2] <= 1;               /* DSC, STEUERN_KUPPLUNG: 01 отключить, 00 включить */
    default: return 0;
    }
}

static void registry(const uint8_t *e, unsigned count, int on)
{
    for (; count--; e += 4)
        if (e[2] == 6) {
            listed[e[3]] = (uint8_t)on;
            if (on) dev_of[e[3]] = (uint16_t)(e[0] << 8 | e[1]);
        }
}

/* Служебные кадры. 1 = это ответ диагностики, 2 = ошибка MOST на наш запрос, 0 = учтено, -1 = связь закрыта. */
static int digest(const uint8_t *b, unsigned n)
{
    static const uint8_t alive[4] = {0, 4, 5, 1};
    if (n == 4 && b[2] == 5) { /* проверка связи */
        gmtp = 1;
        return b[3] == 0 && chan_send(alive, 4) < 0 ? -1 : 0;
    }
    if (n == 4 && b[2] == 0x0a) { gmtp = 1; network = b[3] == 1; }
    else if (n == 4 && b[2] == 3) { if (b[3] == 4) network = 1; else if (b[3] == 2 || b[3] == 5) network = 0; }
    else if (n == 6 && (b[2] == 4 || b[2] == 0x0b) && b[3] == 0xdb) { gmtp = 1; self_id[b[2] == 4] = b[4] << 8 | b[5]; }
    else if (n >= 8 && b[2] == 7 && b[3] == 1) { /* список устройств: появились, ушли */
        unsigned add = (unsigned)b[4] << 8 | b[5], gone = (unsigned)b[6] << 8 | b[7];
        if ((add + gone) * 4u != n - 8u) return 0;
        gmtp = 1;
        registry(b + 8 + add * 4u, gone, 0);
        registry(b + 8, add, 1);
        snapshot = 1;
        if (network < 0) network = 1;
    } else if (n >= 12 && b[2] == 2) {
        if (b[6] == 2 && b[8] == 0x0a && b[9] <= 1 && b[10] == 0x0c) {
            unsigned at = b[9] ? 12 : 13;
            if (n >= at && !((n - at) & 3u)) registry(b + at, (n - at) / 4u, b[9] || b[12] != 2);
            if (b[9]) snapshot = 1;
        } else if (b[6] == 6 && b[7] == tester && !b[8] && b[9] == 0x50 && b[11] != 0x12) {
            if ((b[10] == 0x0c || b[10] == 0x0d) && n >= 15) return 1;
            if (b[10] == 0x0f || b[10] == 0x09) return 2;
        }
    }
    if (!network) return -1;
    return 0;
}

/* Следующий кадр. >0 длина, 0 время вышло, -1 сбой или приложение закрывается */
static int next(uint32_t end)
{
    int ms, n;
    while ((ms = left(end)) > 0) {
        if (cfw_job_cancelled()) return -1;
        n = chan_recv(frame, sizeof frame, ms > 200 ? 200u : (uint32_t)ms);
        if (n) return n;
    }
    return 0;
}

static int has_tester(unsigned as)
{
    unsigned i;
    if (as) return listed[as];
    for (i = 0xe0; i < 0xff; ++i) if (listed[i]) return 1;
    return 0;
}

static int open_session(unsigned as)
{
    static const uint8_t hello[] = {0, 8, 6, 0xdb, 0, 1, 0, 2}, ready[] = {0, 4, 1, 9};
    uint8_t join[] = {0, 8, 1, 0, 5, 6, 0, 0};
    uint32_t end;
    int n;
    memset(listed, 0, sizeof listed); memset(dev_of, 0, sizeof dev_of); memset(late, 0, sizeof late);
    gmtp = snapshot = self_id[0] = self_id[1] = 0;
    network = -1;
    tester = as;
    device = 0;
    if (chan_open()) return ERR_CHANNEL;
    if (chan_send(hello, sizeof hello) <= 0 || chan_send(ready, sizeof ready) <= 0) { chan_close(); return ERR_LOST; }
    /* Первый список бывает пустым или неполным, пока сеть просыпается: ждём нужного тестера до конца срока. */
    for (end = cfw_time_ms() + 6000u; !(snapshot && network == 1 && has_tester(as));) {
        n = next(end);
        if (n > 0) digest(frame, (unsigned)n);
        else if (!n && snapshot && network == 1) break;
        else { chan_close(); return n < 0 ? ERR_LOST : network == 1 ? ERR_REGISTRY : ERR_NETWORK; }
    }
    if (!as) return ERR_NONE; /* нужен был только список */
    if (!listed[as]) { chan_close(); return ERR_REGISTRY; }
    join[6] = (uint8_t)as;
    join[7] = gmtp ? 0xdb : 0;
    if (chan_send(join, sizeof join) <= 0) { chan_close(); return ERR_LOST; }
    for (end = cfw_time_ms() + 2000u;;) { /* сеть должна принять регистрацию */
        n = next(end);
        if (!n) return ERR_NONE;
        if (n < 0 || digest(frame, (unsigned)n) < 0) { chan_close(); return ERR_LOST; }
    }
}

/* Ответ относится к этому запросу? */
static int matches(const uint8_t *q, unsigned qn, const uint8_t *a, unsigned n)
{
    if (a[0] != q[0] + 0x40u) return 0;
    if (q[0] == 0x1a || q[0] == 0x21 || q[0] == 0x2c || q[0] == 0x31) return n >= 2 && a[1] == q[1];
    if (q[0] == 0x22) return n >= 3 && a[1] == q[1] && a[2] == q[2];
    (void)qn;
    return 1;
}

static int ask(unsigned ecu, const uint8_t *q, unsigned qn, CarReply *r, uint32_t wait, uint32_t pending)
{
    uint8_t p[64];
    uint32_t end = cfw_time_ms() + wait;
    int n, what, waited = 0;
    r->size = r->nrc = 0;
    if (qn + 14u > sizeof p) return -1;
    memset(p, 0, 14);
    p[1] = (uint8_t)(qn + 14u);
    p[2] = 2; p[3] = 0xdb;
    p[4] = (uint8_t)(device >> 8); p[5] = (uint8_t)device;
    p[6] = 6; p[7] = (uint8_t)tester; p[9] = 0x50;
    p[11] = gmtp ? 1 : 0; /* управляющий канал MOST; с 0 ответ приходит пустым */
    p[12] = (uint8_t)tester; p[13] = (uint8_t)ecu;
    memcpy(p + 14, q, qn);
    if (chan_send(p, qn + 14u) <= 0) return -1;
    for (;;) {
        const uint8_t *a = frame + 14;
        n = next(end);
        if (n < 0) return -1;
        if (!n) { late[ecu] = 1; return 2; }
        what = digest(frame, (unsigned)n);
        if (what < 0) return -1;
        if (what == 2) { car_log("ecu %02X MOST error %02X %02X", ecu, n > 12 ? frame[12] : 0, n > 13 ? frame[13] : 0); return 2; }
        if (what != 1 || frame[12] != ecu || frame[13] != tester) continue;
        n -= 14;
        if (n >= 3 && a[0] == 0x7f && a[1] == q[0]) {
            if (a[2] == 0x78) { if (!waited) { waited = 1; end = cfw_time_ms() + pending; } continue; }
            r->nrc = a[2];
            return 1;
        }
        if (!matches(q, qn, a, (unsigned)n)) continue;
        r->size = (unsigned)n > CAR_REPLY ? CAR_REPLY : (unsigned)n;
        memcpy(r->b, a, r->size);
        return 0;
    }
}

int link_query(unsigned ecu, const uint8_t *q, unsigned n, CarReply *r, uint32_t wait, uint32_t pending)
{
    static const uint8_t ident[] = {0x1a, 0x80};
    static CarReply sync;
    int rc;
    r->size = r->nrc = 0;
    if (!allowed(ecu, q, n)) return -1;
    if (mode == LINK_CFW) {
        static CfwCarReply c;
        CfwCarStep s = {q, n};
        rc = cfw_car_query(ecu, &s, 1, 0, wait, &c); /* ожидание 7F xx 78 служба продлевает сама */
        r->nrc = c.nrc;
        if (rc == 0) { r->size = LV_MIN(c.size, CAR_REPLY); memcpy(r->b, c.bytes, r->size); }
        return rc < 0 && c.nrc == CFW_CAR_MOST ? 2 : rc;
    }
    if (mode != LINK_MTP) return -1;
    if (late[ecu]) { /* ответы 6C 10 не содержат номер параметра: сначала дождаться опоздавшего */
        rc = ask(ecu, ident, 2, &sync, wait, pending);
        if (rc < 0 || rc == 2) { if (rc < 0) link_close(); return rc; }
        late[ecu] = 0;
    }
    rc = ask(ecu, q, n, r, wait, pending);
    if (rc < 0) link_close();
    return rc;
}

/* 2 = отвечает двигатель, 1 = только кузовные блоки, 0 = никто, -1 = связь потеряна */
static int probe(void)
{
    static const uint8_t ident[] = {0x1a, 0x80}, body[] = {0x60, 0x40};
    static CarReply r;
    unsigned i, gate = dev_of[tester];
    int rc = -1, best = 0;
    for (i = 0; i < 2; ++i) {
        rc = ask(0x12, ident, 2, &r, 1500, 3000);
        if (rc < 0) return -1;
        if (rc < 2) { late[0x12] = 0; car_log("tester %02X device %04X reaches the engine", tester, device); return 2; }
        if (i || !gmtp || !gate || gate == (unsigned)self_id[0] || gate == (unsigned)self_id[1]) break;
        device = gate; /* второй путь: шлюз по его адресу из списка */
    }
    device = 0;
    for (i = 0; i < sizeof body; ++i) {
        rc = ask(body[i], ident, 2, &r, 1000, 2000);
        if (rc < 0) return -1;
        if (rc < 2) { best = 1; late[body[i]] = 0; break; }
    }
    car_log("tester %02X: engine silent, body %s", tester, best ? "answers" : "silent");
    return best;
}

static int try_mtp(void)
{
    static const uint8_t first[] = {0xf7, 0xfa, 0xf4, 0xf0, 0xf2};
    static uint8_t known[256];
    uint8_t order[40];
    unsigned n = 0, i, k, body = 0;
    int rc, reached;
    if (good_tester && !open_session(good_tester)) {
        device = good_device;
        mode = LINK_MTP;
        if (probe() > 0) return ERR_NONE;
        link_close();
        if (cfw_job_cancelled()) return ERR_LOST;
    }
    rc = open_session(0);
    if (rc) return rc;
    chan_close();
    memcpy(known, listed, sizeof known);
    for (i = 0; i < sizeof first; ++i) if (known[first[i]]) { order[n++] = first[i]; known[first[i]] = 0; }
    for (k = 0xe0; k < 0xff && n < sizeof order; ++k) if (known[k]) order[n++] = (uint8_t)k;
    car_log("mtp03: protocol %s, own device %04X/%04X, testers %u", gmtp ? "GMTP" : "MOIP", self_id[1], self_id[0], n);
    car_log_hex("testers", order, n);
    if (!n) return ERR_REGISTRY;
    rc = ERR_SILENT;
    for (i = 0; i <= n; ++i) {
        unsigned t = i < n ? order[i] : body; /* последним: тестер, которому ответил хотя бы кузов */
        if (!t) break;
        if (cfw_job_cancelled()) return ERR_LOST;
        k = (unsigned)open_session(t);
        if (k) { car_log("tester %02X: open failed, code %u", t, k); if (k == ERR_NETWORK) return ERR_NETWORK; continue; }
        reached = probe();
        if (reached == 2 || (i == n && reached == 1)) {
            if (reached == 2) { good_tester = t; good_device = device; }
            mode = LINK_MTP;
            return ERR_NONE;
        }
        if (reached == 1 && !body) body = t;
        chan_close();
    }
    return rc;
}

/* Стандартная связь: служба CFW держит сеанс MOIP (127.0.0.1:10200) одна на все приложения. Порт есть у обычных CIC, у ASN его нет. */
static int try_moip(void)
{
    static const uint8_t ident[] = {0x1a, 0x80}, ask_[] = {0x12, 0x60, 0x40};
    static CfwCarReply c;
    static CarReply r;
    unsigned i;
    int rc;
    memset(&c, 0, sizeof c);
    if (cfw_car_ready(&c)) {
        car_log("MOIP: no connection, reason %02X: %.*s", (unsigned)c.nrc, (int)LV_MIN(c.size, 200u), (const char *)c.bytes);
        return c.nrc == CFW_CAR_OPEN + 2u ? ERR_NETWORK : c.nrc == CFW_CAR_OPEN + 3u ? ERR_REGISTRY : ERR_NO_MOIP;
    }
    car_log("MOIP: %.*s", (int)LV_MIN(c.size, 200u), (const char *)c.bytes);
    mode = LINK_CFW;
    for (i = 0; i < sizeof ask_; ++i) { /* открытый порт ещё не связь: нужен ответ блока */
        rc = link_query(ask_[i], ident, 2, &r, 1500, 3000);
        if (rc == 0 || rc == 1) { car_log("MOIP: ecu %02X answers", ask_[i]); return ERR_NONE; }
        if (cfw_job_cancelled()) break;
    }
    mode = LINK_OFF;
    car_log("MOIP: port is open, ECUs are silent");
    return ERR_SILENT;
}

/* Авто: MOIP, затем mtp03. На ASN порт закрыт и первый шаг кончается сразу; на обычном CIC каналы mtp03 может занимать
 * сама служба BMW, поэтому они остаются запасным путём. Путь, по которому блоки ответили, запоминается
 * и дальше идёт один; другой снова проверяется после пяти неудач подряд. */
#define PATH_FILE "link"
int link_open(int protocol)
{
    static int last = -1, known = -1, fails;
    uint8_t b = 0;
    int rc, moip, mtp;
    link_close();
    if (known < 0) known = cfw_file_read(CFW_DATA, PATH_FILE, 0, &b, 1) == 1 && (b == LINK_MTP || b == LINK_CFW) ? b : 0;
    if (protocol != last) { last = protocol; fails = 0; }
    if (protocol == MD_LINK_MTP03) { rc = try_mtp(); goto end; }
    if (protocol == MD_LINK_MOIP) { rc = try_moip(); goto end; }
    moip = known != LINK_MTP || fails >= 5;
    mtp = known != LINK_CFW || fails >= 5;
    rc = ERR_NO_MOIP;
    if (known == LINK_MTP) {
        rc = try_mtp();
        mtp = 0;
        if (!rc) goto end;
    }
    if (moip && !cfw_job_cancelled()) {
        int got = try_moip();
        if (!got) { rc = 0; goto end; }
        if (known != LINK_MTP) rc = got; /* иначе причина отказа привычного пути важнее */
        if (got != ERR_NO_MOIP && !known && !fails) mtp = 0; /* порт есть, просто блоки молчат: сначала попробовать его ещё раз */
    }
    if (mtp && !cfw_job_cancelled()) {
        int got = try_mtp();
        if (!got) { rc = 0; goto end; }
        if (rc == ERR_NO_MOIP) rc = got == ERR_CHANNEL ? ERR_NO_PATH : got;
    }
end:
    if (rc) { mode = LINK_OFF; ++fails; car_log("no connection, code %d", rc); return rc; }
    fails = 0;
    if (known != mode) {
        known = mode;
        b = (uint8_t)mode;
        cfw_file_write(CFW_DATA, PATH_FILE, &b, 1);
    }
    return ERR_NONE;
}

void link_close(void)
{
    chan_close();
    mode = LINK_OFF;
}
#else
typedef int empty_unit;
#endif
