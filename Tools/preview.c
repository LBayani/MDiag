/* Стенд для ПК: настоящий app.c на той же LVGL, службы CFW заменены простыми. Снимает экраны в PPM. */
#include <cicfw/app.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint32_t now = 1000, hour = 12; static int exited; static const char *assets, *out;
static struct { CfwJobFn w, d; void *a; } q[16]; static int qn;
static lv_color_t fb[1280 * 480];
void cfw_log(const char *f, ...) { va_list v; va_start(v, f); vprintf(f, v); va_end(v); puts(""); }
uint32_t cfw_time_ms(void) { return now; }
uint32_t cfw_unix_time(void) { return hour * 3600u; }
int cfw_hmi_notice(const char *t, uint32_t m, uint32_t y) { (void)m; (void)y; puts(t); return 0; }
void cfw_exit(void) { exited = 1; } int cfw_hmi_fullscreen(int on) { if (!on) exited = 1; return 0; }
int cfw_job(CfwJobFn w, CfwJobFn d, void *a) { if (qn == 16) return -1; q[qn].w = w; q[qn].d = d; q[qn++].a = a; return 0; }
int cfw_job_cancelled(void) { return 0; }
void cfw_sleep_ms(uint32_t ms) { (void)ms; }
static struct { char name[16]; uint8_t b[64]; uint32_t size; } mem[4]; /* папка данных приложения: config, link */
static const char *setup; /* setup.ini вместо файла */
long cfw_file_read(int w, const char *n, uint32_t o, void *b, uint32_t s) {
    char p[512]; FILE *f; long r; int k;
    if (w == CFW_DATA) { for (k = 0; k < 4; ++k) if (!strcmp(mem[k].name, n)) { if (o >= mem[k].size) return 0; r = LV_MIN(s, mem[k].size - o); memcpy(b, mem[k].b + o, (size_t)r); return r; } return -1; }
    if (w == CFW_ASSET && setup && !strcmp(n, "setup.ini")) { if (o >= strlen(setup)) return 0; r = LV_MIN(s, strlen(setup) - o); memcpy(b, setup + o, (size_t)r); return r; }
    if (w != CFW_ASSET) return -1;
    snprintf(p, sizeof p, "%s/%s", assets, n); f = fopen(p, "rb"); if (!f) return -1;
    fseek(f, o, SEEK_SET); r = (long)fread(b, 1, s, f); fclose(f); return r; }
int cfw_file_write(int w, const char *n, const void *b, uint32_t s) { int k; if (w != CFW_DATA || s > 64) return -1;
    for (k = 0; k < 4 && mem[k].name[0] && strcmp(mem[k].name, n); ++k) {}
    if (k == 4) return -1;
    strcpy(mem[k].name, n); memcpy(mem[k].b, b, s); mem[k].size = s; return 0; }
void cfw_lock(void) {} void cfw_unlock(void) {}
int cfw_file_append(int w, const char *n, const void *b, uint32_t s) { (void)n; (void)b; (void)s; return w == CFW_USB ? -1 : 0; }
int cfw_file_remove(int w, const char *n) { (void)w; (void)n; return 0; }
#ifndef OWN_CAR
int cfw_car_ready(CfwCarReply *r) { r->size = 0; return -1; }
int cfw_car_query(unsigned e, const CfwCarStep *s, unsigned n, uint32_t a, uint32_t t, CfwCarReply *r) { (void)e; (void)s; (void)n; (void)a; (void)t; r->nrc = 0; return -1; }
#endif
static void flush(lv_disp_drv_t *d, const lv_area_t *a, lv_color_t *c) { (void)a; (void)c; lv_disp_flush_ready(d); }
static const CfwApp *app;
static void run(int ms) { while (ms > 0) { if (qn) { CfwJobFn d = q[0].d; void *a = q[0].a; q[0].w(a); memmove(q, q + 1, sizeof q[0] * --qn); if (d) d(a); }
    now += 20; ms -= 20; lv_tick_inc(20); app->tick(20); lv_timer_handler(); } }
static void press(unsigned k, unsigned n) { CicFwKeyEventV1 e = {sizeof e, k, n, 1}; app->key(&e); run(100); }
static void shot(const char *n) { char p[512]; FILE *f; int i; lv_refr_now(0); snprintf(p, sizeof p, "%s/%s.ppm", out, n); f = fopen(p, "wb");
    fprintf(f, "P6 1280 480 255\n"); for (i = 0; i < 1280 * 480; ++i) { fputc(fb[i].ch.red, f); fputc(fb[i].ch.green, f); fputc(fb[i].ch.blue, f); } fclose(f); }
int main(int c, char **v) {
    static lv_disp_draw_buf_t b; static lv_disp_drv_t d; int i; assets = v[1]; out = v[2];
    lv_init(); lv_disp_draw_buf_init(&b, fb, 0, 1280 * 480); lv_disp_drv_init(&d);
    d.hor_res = 1280; d.ver_res = 480; d.draw_buf = &b; d.direct_mode = 1; d.flush_cb = flush; lv_disp_drv_register(&d); if (c > 3) setup = v[3];
    app = cfw_app_query(); if (app->open(0, 1280, 480)) return 1; app->visible(1);
    run(7000); shot("1_day"); hour = 22; run(31000); shot("2_night");
    press(CICFW_KEY_RIGHT, 1); press(CICFW_KEY_PUSH, 1); run(400); shot("3_faults");
    press(CICFW_KEY_CW, 2); press(CICFW_KEY_PUSH, 1); shot("4_detail"); press(CICFW_KEY_BACK, 1); if (exited) return 2;
    press(CICFW_KEY_CCW, 1); press(CICFW_KEY_PUSH, 1); shot("5_confirm"); press(CICFW_KEY_PUSH, 1); run(200); /* «Отмена» по умолчанию */
    press(CICFW_KEY_CW, 1); press(CICFW_KEY_PUSH, 1); press(CICFW_KEY_BACK, 1);
    press(CICFW_KEY_RIGHT, 1); shot("6_setup"); press(CICFW_KEY_PUSH, 1); press(CICFW_KEY_CW, 1); press(CICFW_KEY_PUSH, 1); run(400);
    press(CICFW_KEY_CW, 6); shot("6_link"); press(CICFW_KEY_CCW, 2); press(CICFW_KEY_PUSH, 1); press(CICFW_KEY_CW, 1); press(CICFW_KEY_PUSH, 1); press(CICFW_KEY_CW, 3); press(CICFW_KEY_PUSH, 1); press(CICFW_KEY_CW, 1); press(CICFW_KEY_PUSH, 1); shot("8_xdrive");
    press(CICFW_KEY_CW, 1); press(CICFW_KEY_PUSH, 1); run(300); shot("9_xdrive_off");
    press(CICFW_KEY_LEFT, 1); press(CICFW_KEY_LEFT, 1); press(CICFW_KEY_PUSH, 1); run(8000); shot("7_sport");
    for (i = 0; i < 12000; ++i) { static const unsigned k[] = {2, 8, 8, 9, 10, 11, 12, 13, 14}; press(k[rand() % 9], (unsigned)rand() % 6); exited = 0; }
    press(CICFW_KEY_BACK, 1);
    press(CICFW_KEY_BACK, 1); press(CICFW_KEY_BACK, 1); if (!exited) return 3;
    puts("OK"); return 0; }
