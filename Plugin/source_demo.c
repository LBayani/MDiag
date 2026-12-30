/* Демонстрационный источник: к машине не обращается.
 * Коды взяты из каталога BMW Diagnostics 0.3.3 (D73N47A0, IHKA87_2), но сами неисправности вымышлены. */
#ifdef MDIAG_DEMO
#include "data.h"
#include <cicfw/app.h>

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

int md_source_is_demo(void) { return 1; }
static int protocol;
void md_source_link(int p) { protocol = p; }
int md_source_link_now(void) { return protocol ? protocol : MD_LINK_MTP03; }
unsigned md_source_tester(void) { return 0xfa; }

/* Кусочно-линейный цикл: время мс, обороты, скорость. */
static const int cycle[][3] = {
    {0, 790, 0}, {4000, 800, 0}, {5000, 3400, 24}, {5400, 2300, 26}, {7600, 4100, 52}, {8000, 2700, 54},
    {11400, 3900, 84}, {11800, 2800, 86}, {15400, 3500, 112}, {19000, 2050, 114}, {25000, 1950, 108}, {30000, 1250, 52},
    {33500, 1050, 20}, {36000, 800, 0}, {40000, 790, 0},
};
static volatile int xdrive;
static volatile int cleared; /* после «стирания» память остаётся пустой до выхода из приложения */


void md_source_values(uint32_t now, MdValues *out)
{
    static const int8_t bend[16] = {0, 8, 21, 34, 38, 30, 12, -6, -22, -36, -41, -30, -14, -4, 0, 0};
    unsigned i, n = sizeof cycle / sizeof cycle[0];
    int t = (int)(now % 40000u), dt, k, up, rpm, speed, load, s = t / 2500, *v = out->value;
    for (i = 1; i < n - 1 && t > cycle[i][0]; ++i) {}
    dt = cycle[i][0] - cycle[i - 1][0];
    k = (t - cycle[i - 1][0]) * 1000 / dt;
    up = cycle[i][2] - cycle[i - 1][2];
    rpm = cycle[i - 1][1] + (cycle[i][1] - cycle[i - 1][1]) * k / 1000;
    speed = cycle[i - 1][2] + up * k / 1000;
    v[MD_GLON] = up * 2831 / dt;                        /* км/ч за мс -> 0,01 g */
    v[MD_GLAT] = speed ? bend[s] + (bend[(s + 1) & 15] - bend[s]) * (t % 2500) / 2500 : 0;
    load = v[MD_GLON] > 3 ? 45 + LV_MIN(v[MD_GLON], 55) : v[MD_GLON] < -3 ? 0 : speed ? 24 : 6;
    v[MD_RPM] = rpm;
    v[MD_SPEED] = speed;
    v[MD_COOLANT] = 88 + (int)(now / 9000u % 3u);
    v[MD_OIL] = 94 + (int)(now / 7000u % 4u);
    v[MD_VOLT] = 142 + (int)(now / 4000u % 3u);
    v[MD_FUEL] = 38;
    v[MD_RANGE] = 540;
    v[MD_BOOST] = rpm > 1200 ? load * 15 : load * 4;
    v[MD_RAIL] = 280 + load * 14;
    v[MD_INTAKE] = 24 + load / 9;
    v[MD_EXHAUST] = 190 + load * 4;
    v[MD_DPF] = 4 + load * rpm / 9000;
    v[MD_TORQUE] = load * 38 / 10;
    v[MD_POWER] = (int)((int64_t)v[MD_TORQUE] * rpm / 7024);
    v[MD_PEDAL] = load;
    v[MD_FRONT] = xdrive == XD_OFF ? 0 : load * 3;
    out->valid = (1u << MD_VALUES) - 1u;
    out->front_at = now / 1000u * 1000u;
}

int md_source_faults(unsigned unit, MdFault *out, unsigned max)
{
    static const MdFault dde[] = {
        {0x4130, 1, {"Привод вихревых заслонок, управление", "Swirl flap actuator, activation"}},
        {0x4010, 0, {"Датчик противодавления перед сажевым фильтром, сигнал", "Exhaust back-pressure sensor before DPF, signal"}},
    };
    static const MdFault ihka[] = {{0x9C49, 0, {"Правая заслонка смешивания воздуха (LIN)", "Right air mixing flap (LIN)"}}};
    const MdFault *from = unit == 0 ? dde : unit == 4 ? ihka : 0;
    unsigned i, n = cleared ? 0u : unit == 0 ? 2u : unit == 4 ? 1u : 0u;
    cfw_sleep_ms(320);
    for (i = 0; i < n && i < max; ++i) out[i] = from[i];
    return (int)i;
}

int md_source_clear(unsigned unit)
{
    (void)unit;
    cfw_sleep_ms(500);
    cleared = 1;
    return 0;
}

void md_source_poll(void) {}
void md_source_hidden(void) {}
void md_source_data(uint32_t id, const uint8_t *b, unsigned n) { (void)id; (void)b; (void)n; }
const char *md_source_moving(void) { return 0; }
int md_source_xdrive_state(void) { return xdrive; }
int md_source_xdrive(int on) { cfw_sleep_ms(600); xdrive = on ? XD_ON : XD_OFF; return 0; }
const char *md_source_status(void) { return ""; }
#else
typedef int empty_unit;
#endif
