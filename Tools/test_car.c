/* Проверка связи без машины: настоящие app.c, source_car.c и car_link.c, вместо канала mtp03 поддельная машина.
 * Отвечает только тестер FA и только по адресу шлюза; часть параметров не поддерживается; есть ожидание 78, опоздавшие ответы, обрывы. */
#define OWN_CAR
#define main preview_main
#define app the_app
#include "app.c"
#undef app
#include "preview.c"
#undef main
#include "car_link.h"
#ifndef CAR_MAIN
#define CAR_MAIN main
#endif
static uint8_t fq[64][700]; static unsigned fl[64], fw, fr; static uint32_t fat[64];
static int refuse_first, xd = -1, vtg_seen, vtg_state = 2, vtg_mute, front_raw = 0x0a00; static int opened, joined, rpm_v = 0, speed_v = 0, mute, drop, late_once, cleared, no_channel, unsafe, sent_clear;
static void push_(const uint8_t *b, unsigned n, uint32_t in) { memcpy(fq[fw % 64], b, n); fl[fw % 64] = n; fat[fw++ % 64] = now + in; }
int chan_open(void) { static const uint8_t id[] = {0,6,4,0xdb,1,0x23}, on[] = {0,4,0x0a,1}, hb[] = {0,4,5,0},
    reg[] = {0,24,7,1,0,4,0,0, 1,0x10,6,0xf7, 1,0x10,6,0xfa, 1,0x10,6,0x36, 2,0,0x22,0};
    if (no_channel) return -1;
    fr = fw = 0; opened = 1; joined = 0; push_(id, 6, 5); push_(hb, 4, 6); { static const uint8_t empty[] = {0,8,7,1,0,0,0,0}; push_(empty, 8, 8); } push_(on, 4, 10); push_(reg, 24, 900); return 0; }
void chan_close(void) { opened = 0; }
int chan_recv(uint8_t *b, unsigned cap, uint32_t ms) {
    (void)cap; if (!opened) return -1;
    if (fr != fw && (int)(fat[fr % 64] - now) <= (int)ms) { if ((int)(fat[fr % 64] - now) > 0) now = fat[fr % 64]; memcpy(b, fq[fr % 64], fl[fr % 64]); return (int)fl[fr++ % 64]; }
    now += ms; return 0; }
static void answer_(const uint8_t *q, const uint8_t *d, unsigned n, uint32_t in) { uint8_t f[600] = {0};
    f[0] = (uint8_t)((n + 14) >> 8); f[1] = (uint8_t)(n + 14); f[2] = 2; f[6] = 6; f[7] = q[7]; f[9] = 0x50; f[10] = 0x0c; f[12] = q[13]; f[13] = q[12]; memcpy(f + 14, d, n); push_(f, n + 14, in); }
int chan_send(const uint8_t *b, unsigned n) {
    const uint8_t *q = b + 14; unsigned i, at = 2; uint8_t r[64];
    if (!opened || drop) { opened = 0; return -1; }
    if (((unsigned)b[0] << 8 | b[1]) != n) { puts("BAD LENGTH"); exit(9); }
    if (n == 8 && b[2] == 1) { joined = b[6]; return 1; }
    if (b[2] != 2) return 1;
    if (joined != 0xfa || b[4] != 1 || b[5] != 0x10 || b[11] != 1 || mute) return 1;
    if (q[0] == 0x1a) { r[0] = 0x5a; r[1] = 0x80; memset(r + 2, 0x30, 20); r[10] = 0x0b; r[11] = 0xca; answer_(b, r, 22, 60); }
    else if (q[0] == 0x18) {
        static const uint8_t wait[] = {0x7f, 0x18, 0x78}, dde[] = {0x58, 2, 0x41, 0x30, 0x64, 0x40, 0x10, 0x24}, none[] = {0x58, 0}, kom[] = {0x58, 1, 0x93, 0x1b, 0x20};
        if (b[13] == 0x19) return 1; /* раздатка молчит */
        answer_(b, wait, 3, 40);
        if (b[13] == 0x12 && !cleared) answer_(b, dde, sizeof dde, 900); else if (b[13] == 0x60) answer_(b, kom, sizeof kom, 300); else answer_(b, none, 2, 200); }
    else if (q[0] == 0x14) { static const uint8_t ok[] = {0x54, 0xff, 0xff}; if (speed_v) unsafe = 1; sent_clear++; if (refuse_first && q[2]) { static const uint8_t no[] = {0x7f, 0x14, 0x12}; answer_(b, no, 3, 50); return 1; } if (b[13] == 0x12) cleared = 1; answer_(b, ok, 3, 500); }
    else if (q[0] == 0x31) { uint8_t f[3] = {0x71, 0x20, q[2]}; if (b[13] != 0x29 || speed_v) unsafe = 1; xd = q[2]; answer_(b, f, 3, 80); }
    else if (q[0] == 0x22 && vtg_mute) return 1;
    else if (q[0] == 0x22 && q[2] == 4) { uint8_t f[5] = {0x62, 0x40, 4, (uint8_t)vtg_state, 0}; answer_(b, f, 5, 60); }
    else if (q[0] == 0x22) { uint8_t f[5] = {0x62, 0x40, q[2], xd == 1 ? 0 : (uint8_t)(front_raw >> 8), xd == 1 ? 0 : (uint8_t)front_raw}; ++vtg_seen; answer_(b, f, 5, 60); }
    else if (q[0] == 0x21) { uint8_t f[12] = {0x61, q[1], 0,0,0,0,0,0, 0x13, 0x00, 0, 0}; answer_(b, f, q[1] == 0x0a ? 12 : 4, 40); }
    else if (q[0] == 0x2c) { r[0] = 0x6c; r[1] = 0x10;
        for (i = 2; i < n - 14; i += 2) { unsigned id = (unsigned)q[i] << 8 | q[i + 1], v, two = 1;
            switch (id) { case 0x1881: v = (unsigned)rpm_v * 2; break; case 0x0d: v = (unsigned)speed_v; two = 0; break; case 5: v = 128; two = 0; break;
            case 0x12e: v = 142; two = 0; break; case 0x7d1: v = 23500; break; case 0x162: v = 2048; break; case 0x76d: v = 24000; break; case 0xc1c: v = 33000; break;
            case 0x672: v = 9000; break; case 0x1d1: v = 165; two = 0; break; case 0x424: v = 22000; break; case 0x41b: v = 9000; break; case 0x77c: v = 70; two = 0; break;
            default: { uint8_t no[] = {0x7f, 0x2c, 0x31}; answer_(b, no, 3, 40); return 1; } }
            if (two) r[at++] = (uint8_t)(v >> 8);
            r[at++] = (uint8_t)v; }
        answer_(b, r, at, late_once ? 1200 : 70); late_once = 0; }
    return 1; }
/* Служба CFW: порт MOIP есть или нет; список разрешённого настоящий, из src/diag/moip.c фреймворка. */
extern int cicfw_diag_allowed(const unsigned char *r, unsigned n), cicfw_diag_clear_allowed(const unsigned char *r, unsigned n);
static int moip_port, moip_silent, moip_reason, moip_calls, refused;
int cfw_car_ready(CfwCarReply *r) { ++moip_calls; r->size = 0; r->nrc = moip_reason ? (uint32_t)moip_reason : CFW_CAR_OPEN + 1; now += moip_port ? 2500 : 5; return moip_port ? 0 : -1; }
int cfw_car_query(unsigned e, const CfwCarStep *s, unsigned n, uint32_t a, uint32_t t, CfwCarReply *r) {
    uint8_t f[200] = {0}; const uint8_t *q = s->bytes; uint32_t end = now + t; (void)a; r->size = r->nrc = 0;
    if (n != 1 || !(cicfw_diag_allowed(q, s->size) || cicfw_diag_clear_allowed(q, s->size))) { ++refused; return -1; }
    if (!moip_port || drop) { r->nrc = CFW_CAR_LOST; return -1; }
    if (moip_silent) { now += t; return 2; }
    f[1] = (uint8_t)(s->size + 14); f[2] = 2; f[4] = 1; f[5] = 0x10; f[7] = 0xfa; f[11] = 1; f[12] = 0xfa; f[13] = (uint8_t)e; memcpy(f + 14, q, s->size);
    fr = fw = 0; opened = 1; joined = 0xfa; chan_send(f, s->size + 14); opened = 0;
    for (; fr != fw && (int)(fat[fr % 64] - end) <= 0; ++fr) { const uint8_t *b = fq[fr % 64] + 14; unsigned k = fl[fr % 64] - 14; if ((int)(fat[fr % 64] - now) > 0) now = fat[fr % 64];
        if (b[0] == 0x7f) { if (b[2] == 0x78) { end = now + 5000; continue; } r->nrc = b[2]; return 1; }
        r->size = k; memcpy(r->bytes, b, k); return 0; }
    now = end; return 2; }
static MdValues val(void) { MdValues v; md_source_values(now, &v); return v; }
#define NEED(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); return 1; } } while (0)
#define OK(k) ((v.valid >> (k)) & 1u)
int CAR_MAIN(int c, char **a) {
    static lv_disp_draw_buf_t b; static lv_disp_drv_t d; MdValues v; int i; (void)c; assets = a[1]; out = a[2];
    lv_init(); lv_disp_draw_buf_init(&b, fb, 0, 1280 * 480); lv_disp_drv_init(&d);
    d.hor_res = 1280; d.ver_res = 480; d.draw_buf = &b; d.direct_mode = 1; d.flush_cb = flush; lv_disp_drv_register(&d);
    app = cfw_app_query(); app->start(); if (app->open(0, 1280, 480)) return 1; app->visible(1);
    no_channel = 1; run(3000); shot("car_0_nochannel"); NEED(!strcmp(md_source_status(), "Нет канала диагностики"));
    no_channel = 0; run(20000); v = val();
    NEED(!md_source_status()[0]); NEED(OK(MD_RPM) && v.value[MD_RPM] == 0); NEED(OK(MD_COOLANT) && v.value[MD_COOLANT] == 88);
    NEED(OK(MD_OIL) && v.value[MD_OIL] == 93); NEED(OK(MD_INTAKE) && v.value[MD_INTAKE] == 30); NEED(v.value[MD_VOLT] == 142 && v.value[MD_FUEL] == 38);
    NEED(v.value[MD_BOOST] == 1190); NEED(v.value[MD_TORQUE] == 189); NEED(v.value[MD_RAIL] == 412); NEED(!OK(MD_GLAT) && !OK(MD_RANGE));
    rpm_v = 2400; speed_v = 40; run(3000); speed_v = 46; run(600); v = val(); NEED(v.value[MD_RPM] == 2400 && v.value[MD_SPEED] == 46); NEED(v.value[MD_POWER] == 64);
    NEED(OK(MD_GLON) && v.value[MD_GLON] > 5); NEED(md_source_moving()); shot("car_1_live");
    late_once = 1; run(4000); v = val(); NEED(v.value[MD_RPM] == 2400 && v.value[MD_COOLANT] == 88 && v.value[MD_RAIL] == 412);
    press(CICFW_KEY_RIGHT, 1); press(CICFW_KEY_PUSH, 1); run(20000); shot("car_2_faults");
    NEED(units[0].count == 2 && units[0].fault[0].code == 0x4130 && units[0].fault[0].active && !units[0].fault[1].active); NEED(strstr(units[0].fault[0].text[0], "Drallkl") && strstr(units[0].fault[0].text[1], "Swirl flap actuator"));
    NEED(units[2].state == MD_UNIT_SILENT && units[5].count == 1 && units[3].state == MD_UNIT_DONE);
    press(CICFW_KEY_CW, 1); press(CICFW_KEY_PUSH, 1); NEED(view == VIEW_NOTE); shot("car_3_moving"); press(CICFW_KEY_PUSH, 1); NEED(view == VIEW_LIST); /* на ходу стирания нет */
    speed_v = 0; rpm_v = 800; run(3000); press(CICFW_KEY_PUSH, 1); NEED(view == VIEW_CONFIRM); shot("car_5_ask"); speed_v = 9; /* тронулись во время вопроса */
    press(CICFW_KEY_CW, 1); press(CICFW_KEY_PUSH, 1); run(25000); NEED(!sent_clear && clear_result[0] == 3 && view == VIEW_NOTE); press(CICFW_KEY_BACK, 1);
    speed_v = 0; refuse_first = 1; run(3000); selected = 1; press(CICFW_KEY_PUSH, 1); NEED(view == VIEW_CONFIRM); press(CICFW_KEY_CW, 1); press(CICFW_KEY_PUSH, 1); run(30000);
    NEED(sent_clear == 4 && !unsafe && !units[0].count && units[5].count == 1 && clear_result[0] == 1 && view == VIEW_NOTE); shot("car_6_report"); press(CICFW_KEY_PUSH, 1);
    press(CICFW_KEY_RIGHT, 1); press(CICFW_KEY_CW, 7); speed_v = 5; run(1500); press(CICFW_KEY_PUSH, 1); NEED(!xd_ask && xd == -1); speed_v = 0; run(1500);
    press(CICFW_KEY_PUSH, 1); NEED(xd_ask); press(CICFW_KEY_PUSH, 1); run(2000); NEED(xd == -1); /* «Отмена» по умолчанию */
    press(CICFW_KEY_PUSH, 1); press(CICFW_KEY_CW, 1); press(CICFW_KEY_PUSH, 1); run(3000); NEED(xd == 1 && md_source_xdrive_state() == XD_OFF && !unsafe); v = val(); NEED(OK(MD_FRONT) && v.value[MD_FRONT] == 0);
    press(CICFW_KEY_PUSH, 1); press(CICFW_KEY_CW, 1); press(CICFW_KEY_PUSH, 1); run(3000); NEED(xd == 0 && md_source_xdrive_state() == XD_ON); v = val(); NEED(v.value[MD_FRONT] == 100);
    { static const uint8_t range[] = {0, 0, 0, 236, 0, 0, 2, 0x1c}; app->data(236, range, 8); v = val(); NEED(OK(MD_RANGE) && v.value[MD_RANGE] == 540); }
    press(CICFW_KEY_LEFT, 1); rpm_v = 1000; run(1000); app->visible(0); run(3000); NEED(!opened); app->visible(1); run(6000); v = val(); NEED(OK(MD_RPM));
    press(CICFW_KEY_LEFT, 1); mute = 1; run(15000); v = val(); NEED(!OK(MD_RPM) && !OK(MD_COOLANT)); shot("car_4_silent");
    mute = 0; run(40000); v = val(); NEED(OK(MD_RPM) && OK(MD_COOLANT));
    drop = 1; run(2000); NEED(md_source_status()[0]); drop = 0; run(20000); v = val(); NEED(OK(MD_RPM));
    { /* колесо: достоверный ноль, пропажа раздатки, недостоверное состояние, возвращение */
        unsigned n; int gap = 0; uint32_t dead;
        cfg.theme = THEME_SPORT; build_all(); go(PAGE_LIVE); refresh(); run(9000);
        for (i = 0; i < 24; ++i) { front_raw = 0x300 + i * 0x140; run(1000); }
        NEED(!strcmp(lv_label_get_text(wheel_value), "210") || atoi(lv_label_get_text(wheel_value)) > 180);
        front_raw = 0; run(7000); NEED(!strcmp(lv_label_get_text(wheel_value), "0 Н\xc2\xb7м"));
        vtg_mute = 1; dead = now; run(9000); NEED(!strcmp(lv_label_get_text(wheel_value), DASH)); shot("wheel_gap");
        vtg_mute = 0; front_raw = 0x1400; run(12000); NEED(!strcmp(lv_label_get_text(wheel_value), "200 Н\xc2\xb7м"));
        for (n = 1; n < front_n; ++n) { unsigned k = (front_head + 160u - n) % 160u, q = (k + 159u) % 160u; NEED(front[k].at - front[q].at < 0x7fffffffu); if (front[q].at <= dead + 2000u && front[k].at - front[q].at > WHEEL_GAP) gap = 1; }
        NEED(gap); shot("wheel_back");
        { /* точка по настоящему времени: замеру 2 с, значит x = 1178 - 6 = 1172; через 3 с точки нет, линия осталась */
            MdValues w; int x, y, blue = 0, left = 0; md_source_values(now, &w); w.valid |= 1u << MD_FRONT; w.value[MD_FRONT] = 0; w.front_at = now; wheel_update(&w, now); wheel_update(&w, now + 2000);
            front_drawn = 0; wheel_update(&w, now + 2000); lv_refr_now(0);
#define BLUE(x, y) (fb[(y) * 1280 + (x)].ch.blue > 200 && fb[(y) * 1280 + (x)].ch.red < 130 && fb[(y) * 1280 + (x)].ch.green > 150)
            for (y = 384; y < 388; ++y) for (x = 1170; x < 1174; ++x) blue += BLUE(x, y);
            for (y = 360; y < 391; ++y) for (x = 1175; x < 1188; ++x) left += BLUE(x, y);
            NEED(blue >= 12 && !left); NEED(!strcmp(lv_label_get_text(wheel_value), "0 Н\xc2\xb7м"));
            wheel_update(&w, now + 3000); NEED(front_ok); wheel_update(&w, now + 3001); NEED(!front_ok && !strcmp(lv_label_get_text(wheel_value), DASH)); lv_refr_now(0);
            for (blue = 0, y = 360; y < 391; ++y) for (x = 984; x < 1165; ++x) blue += BLUE(x, y);
            NEED(blue > 100); }
        run(3000);
        vtg_state = 5; front_raw = 0; run(12000); NEED(!strcmp(lv_label_get_text(wheel_value), DASH)); /* ноль при неизвестном положении муфты */
        vtg_state = 2; front_raw = 0x1000; run(9000); NEED(!strcmp(lv_label_get_text(wheel_value), "160 Н\xc2\xb7м"));
        drop = 1; run(1500); NEED(!strcmp(lv_label_get_text(wheel_value), DASH)); drop = 0; run(20000); NEED(!strcmp(lv_label_get_text(wheel_value), "160 Н\xc2\xb7м")); shot("wheel_full");
    }
    for (i = 0; i < 1500; ++i) { static const unsigned k[] = {2, 8, 8, 9, 10, 11, 12, 13, 14}; rpm_v = rand() % 5000; speed_v = rand() % 200; mute = i % 100 > 90; press(k[rand() % 9], (unsigned)rand() % 6); if (exited) { exited = 0; app->visible(0); run(300); app->visible(1); } }
    puts("CAR OK"); return 0; }
