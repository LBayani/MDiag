/* Оба протокола, выбор языка, setup.ini и список запрещённых команд. Поддельная машина из test_car.c.
 * Собирать вместе с src/diag/moip.c фреймворка: оттуда берётся настоящий список службы CFW. */
#define CAR_MAIN car_main
#include "test_car.c"
#define SEND(...) ((const uint8_t[]){__VA_ARGS__}), sizeof((const uint8_t[]){__VA_ARGS__})
static void live_page(void) { while (current) press(CICFW_KEY_LEFT, 1); }
static int goto_row(int what) { while (current != PAGE_SETUP) press(CICFW_KEY_RIGHT, 1); if (xd_ask || editing) press(CICFW_KEY_BACK, 1); press(CICFW_KEY_CCW, 20); press(CICFW_KEY_CW, (unsigned)what); return set_selected == what; }
static void choose(int what, unsigned steps) { goto_row(what); press(CICFW_KEY_PUSH, 1); press(CICFW_KEY_CW, steps); press(CICFW_KEY_PUSH, 1); }
int main(int c, char **a) {
    static lv_disp_draw_buf_t b; static lv_disp_drv_t d; MdValues v; CarReply r; unsigned e, s, x, i, passed = 0; (void)c; assets = a[1]; out = a[2];
    lv_init(); lv_disp_draw_buf_init(&b, fb, 0, 1280 * 480); lv_disp_drv_init(&d);
    d.hor_res = 1280; d.ver_res = 480; d.draw_buf = &b; d.direct_mode = 1; d.flush_cb = flush; lv_disp_drv_register(&d);
    /* setup.ini из Блокнота: BOM, CRLF, пробелы, регистр */
    setup = "\xef\xbb\xbf# x\r\n Language = EN \r\nprotocol=MOIP";
    app = cfw_app_query(); app->start(); if (app->open(0, 1280, 480)) return 1; app->visible(1);
    NEED(md_english && cfg.link == MD_LINK_MOIP && !strcmp(car_name, "BMW X1 xDrive")); /* строки car= нет: прежнее название */
    { static const char *const in[][2] = {{"car= BMW M3 F80 = Competition \r\nlanguage=en", "BMW M3 F80 = Competition"}, {"\xef\xbb\xbf" "car=\nprotocol=moip", ""}, {"CAR = Лада Нива", "Лада Нива"},
        {"car=Citro\xc3\xabn \xf0\x9f\x9a\x97 C5\xd0", "Citron  C5"}, {"#car=X\ncar=A\xff\xfe" "B", "AB"}}; char big[300] = "car=";
      const char *old = setup; for (i = 0; i < 5; ++i) { setup = in[i][0]; setup_load(); if (strcmp(car_name, in[i][1])) { printf("CAR %u [%s]\n", i, car_name); return 1; } }
      for (i = 0; i < 100; ++i) strcat(big, "Ж");
      setup = big; setup_load(); NEED(strlen(car_name) == 96); build_all(); refresh(); run(300); shot("car_long"); NEED(lv_obj_get_x(speed_unit) > 46);
      setup = "car=BMW M3 F80 Competition"; setup_load(); build_all(); refresh(); scene_apply(); setup = old; }
    run(9000); NEED(!opened && !strcmp(md_source_status(), "No MOIP service (TCP)")); shot("en_nomoip"); /* выбран MOIP: канал mtp03 не трогаем */
    { static const uint8_t v2[] = {2, 1, 0, 0, 1, 2, 3, 9, 9}, bad[] = {3, 0, 0, 0, 1, 2, 3, 9, 9, 7, 9}; /* настройки 0.5.3 сохраняются, язык и протокол берутся из setup.ini */
      cfw_file_write(CFW_DATA, "config", v2, sizeof v2); cfg.english = 0; config_load(); NEED(cfg.theme == 1 && cfg.english == 1 && cfg.link == MD_LINK_MOIP && cfg.version == 3);
      cfg.theme = 0; cfw_file_write(CFW_DATA, "config", bad, sizeof bad); config_load(); NEED(cfg.theme == 0 && cfg.english == 1); mem[0].size = 0; memset(mem, 0, sizeof mem); }

    /* обычный CIC: порт есть, каналов mtp03 нет */
    no_channel = 1; moip_port = 1; run(30000); v = val();
    NEED(!md_source_status()[0] && link_mode() == LINK_CFW && md_source_link_now() == MD_LINK_MOIP);
    NEED(OK(MD_RPM) && v.value[MD_COOLANT] == 88 && v.value[MD_OIL] == 93 && v.value[MD_FUEL] == 38 && v.value[MD_FRONT] == 100 && v.value[MD_RAIL] == 412); shot("en_live");
    rpm_v = 2400; speed_v = 46; run(4000); v = val(); NEED(v.value[MD_RPM] == 2400 && v.value[MD_SPEED] == 46);
    press(CICFW_KEY_RIGHT, 1); press(CICFW_KEY_PUSH, 1); run(30000); shot("en_faults");
    NEED(units[0].count == 2 && units[5].count == 1 && units[2].state == MD_UNIT_SILENT);
    press(CICFW_KEY_CW, 1); press(CICFW_KEY_PUSH, 1); NEED(view == VIEW_NOTE && !sent_clear); shot("en_moving"); press(CICFW_KEY_PUSH, 1);
    speed_v = 0; rpm_v = 0; run(4000); press(CICFW_KEY_PUSH, 1); NEED(view == VIEW_CONFIRM); shot("en_ask"); press(CICFW_KEY_CW, 1); press(CICFW_KEY_PUSH, 1); run(40000);
    NEED(sent_clear == 2 && !unsafe && !units[0].count && clear_result[0] == 1 && view == VIEW_NOTE); shot("en_report"); press(CICFW_KEY_PUSH, 1);
    press(CICFW_KEY_CCW, 9); press(CICFW_KEY_CW, 2); press(CICFW_KEY_PUSH, 1); NEED(view == VIEW_DETAIL); shot("en_detail"); press(CICFW_KEY_BACK, 1);
    NEED(goto_row(SET_XDRIVE)); press(CICFW_KEY_PUSH, 1); NEED(!xd_ask && xd_result == -4 && xd == -1); shot("en_xdrive_moip"); NEED(md_source_xdrive(0) == -4 && xd == -1); NEED(!refused);
    NEED(goto_row(SET_LINK)); shot("en_link");
    drop = 1; run(3000); NEED(md_source_status()[0]); drop = 0; run(20000); NEED(!md_source_status()[0]); /* обрыв и возврат */
    app->visible(0); run(2000); app->visible(1); run(9000); NEED(link_mode() == LINK_CFW);

    /* тот же блок стал ASN: порта нет, канал есть. Явный выбор MOIP не меняется сам, а правка на mtp03 работает сразу */
    moip_port = 0; no_channel = 0; run(20000); NEED(link_mode() == LINK_OFF && !opened);
    choose(SET_LINK, 2); NEED(cfg.link == MD_LINK_MTP03); run(20000); NEED(link_mode() == LINK_MTP && link_tester() == 0xfa); shot("en_link_mtp"); v = val(); NEED(OK(MD_COOLANT));
    NEED(mem[0].name[0] && mem[1].name[0]);

    /* авто: запомненный путь идёт один, без лишних обращений к другому */
    choose(SET_LINK, 1); NEED(cfg.link == MD_LINK_MOIP); choose(SET_LINK, 1); NEED(cfg.link == MD_LINK_AUTO); moip_calls = 0; run(20000); NEED(link_mode() == LINK_MTP && !moip_calls);
    app->visible(0); run(2000); app->visible(1); run(9000); NEED(link_mode() == LINK_MTP && !moip_calls);
    /* каналы пропали, появился порт: после пяти неудач авто находит его и запоминает */
    no_channel = 1; moip_port = 1; drop = 1; run(1500); drop = 0; run(60000); NEED(link_mode() == LINK_CFW); { uint8_t k = 0; NEED(cfw_file_read(CFW_DATA, "link", 0, &k, 1) == 1 && k == LINK_CFW); }
    /* зажигание выключено: порт отвечает, блоки молчат. Это не связь */
    moip_silent = 1; run(40000); NEED(link_mode() == LINK_OFF && !strcmp(md_source_status(), "ECUs do not answer")); moip_silent = 0; run(20000); NEED(link_mode() == LINK_CFW);
    /* сеть MOST спит: причина на экране */
    moip_port = 0; moip_reason = CFW_CAR_OPEN + 2; drop = 1; run(12000); drop = 0; NEED(!strcmp(md_source_status(), "MOST network not ready")); moip_reason = 0; moip_port = 1; run(20000); NEED(link_mode() == LINK_CFW);

    /* до машины доходит только разрешённое: все службы, все вторые байты, длины 1..5, несколько блоков */
    link_close(); moip_port = 0; no_channel = 0; NEED(!link_open(MD_LINK_MTP03));
    for (e = 0; e < 256; ++e) if (e < 0x20 || e == 0x28 || e == 0x29 || e == 0x40 || e == 0x60 || e > 0xda) for (s = 0; s < 256; ++s) for (x = 0; x < 256; ++x) for (i = 1; i <= 5; ++i) {
        uint8_t q[5] = {(uint8_t)s, (uint8_t)x, 0xff, 0xff, 0xff}; unsigned before = fw; int good; opened = 1; joined = 0; /* машина молча пропускает: смотрим, был ли отправлен кадр */
        good = e < 0xdf && (((s == 0x1a || s == 0x21) && i == 2) || (s == 0x18 && i == 4) || (s == 0x2c && x == 0x10 && i == 4) || (s == 0x14 && x == 0xff && i == 3));
        if (good) { ++passed; continue; }
        if (link_query(e, q, i, &r, 1, 1) != -1 || fw != before || link_mode() != LINK_MTP) { printf("LEAK ecu %02X: %02X %02X, %u\n", e, s, x, i); return 1; } }
    NEED(passed > 0); NEED(link_query(0x29, SEND(0x31, 0x20, 2), &r, 1, 1) == -1); NEED(link_query(0x28, SEND(0x31, 0x20, 1), &r, 1, 1) == -1); NEED(link_query(0x12, SEND(0x31, 0x20, 0), &r, 1, 1) == -1);

    /* язык на ходу: весь экран перестраивается, выбор записан */
    link_close(); choose(SET_LANGUAGE, 1); NEED(!md_english && !strcmp(lv_label_get_text(tab[1]), "Ошибки")); run(300); shot("ru_setup"); choose(SET_LANGUAGE, 1); NEED(md_english && !strcmp(lv_label_get_text(tab[1]), "Faults"));
    setup = "language=ru\nprotocol=moip\n"; config_load(); NEED(md_english && cfg.link == MD_LINK_AUTO); /* выбор на экране важнее файла */
    choose(SET_THEME, 1); live_page(); run(15000); NEED(SPORT); shot("en_sport");
    puts("LINK OK"); return 0; }
