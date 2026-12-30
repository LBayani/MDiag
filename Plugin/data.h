/* Граница между интерфейсом и источником данных. Интерфейс знает только эти структуры:
 * source_car.c работает с машиной, source_demo.c (-DMDIAG_DEMO) нужен для просмотра на ПК.
 * В скобках запрос к DDE D73N47A0 (KWP, 2C 10 xxxx) из профиля BMW CIC Live Monitor 0.5.9; на машине ещё не проверены. */
#ifndef MDIAG_DATA_H
#define MDIAG_DATA_H
#include <stdint.h>

/* Язык интерфейса. Задаёт app.c: 0 русский, 1 английский. Тексты пишутся парой прямо на месте. */
extern int md_english;
#define T(ru, en) (md_english ? (en) : (ru))

enum {
    MD_RPM,      /* об/мин (1881) */
    MD_SPEED,    /* км/ч, 000D */
    MD_COOLANT,  /* градусы C (0005) */
    MD_OIL,      /* градусы C (0458) */
    MD_VOLT,     /* 0,1 В (012E) */
    MD_FUEL,     /* л, KOMBI 21 0A */
    MD_RANGE,    /* км, CFW vehicle.tankrange */
    MD_BOOST,    /* мбар сверх атмосферы (076D минус 0C1C) */
    MD_RAIL,     /* бар (0672) */
    MD_INTAKE,   /* градусы C (0771) */
    MD_EXHAUST,  /* градусы C (041B) */
    MD_DPF,      /* гПа, перепад на сажевом фильтре (0424) */
    MD_TORQUE,   /* Нм (07D1) */
    MD_POWER,    /* л.с., из момента и оборотов */
    MD_PEDAL,    /* % (0162) */
    MD_GLAT,     /* 0,01 g, вправо плюс; с машины не приходит */
    MD_GLON,     /* 0,01 g, разгон плюс */
    MD_FRONT,    /* Нм на передней оси, раздатка LMV_84 (22 40 03) */
    MD_VALUES
};
typedef struct {
    int value[MD_VALUES];
    unsigned valid;        /* бит (1u << MD_x) */
    uint32_t front_at;     /* когда раздатка прислала MD_FRONT; новый замер = новое время */
} MdValues;

typedef struct {
    uint32_t code;
    int active;            /* 1 = присутствует сейчас, 0 = сохранена в памяти */
    const char *text[2];   /* русский режим (тексты BMW), английский; "" = кода нет в каталоге */
} MdFault;

enum { MD_UNIT_WAIT, MD_UNIT_BUSY, MD_UNIT_DONE, MD_UNIT_SILENT };
typedef struct {
    uint8_t address;
    const char *id, *name[2]; /* русский, английский */
    int16_t x, y;          /* точка на «рентгене», пиксели исходника Diag_L.jpg */
} MdUnit;

#define MD_UNITS 8
#define MD_FAULTS_MAX 16
extern const MdUnit md_units[MD_UNITS];

int md_source_is_demo(void);
void md_source_poll(void);   /* поток приложения: поставить следующий опрос, если прошлый закончен */
const char *md_source_status(void); /* "" = связь есть */
/* Протокол связи с блоками. AUTO сам находит рабочий и запоминает его. Номера хранятся в настройках. */
enum { MD_LINK_AUTO, MD_LINK_MTP03, MD_LINK_MOIP, MD_LINKS };
void md_source_link(int protocol);
int md_source_link_now(void);       /* по какому протоколу связь сейчас: MD_LINK_MTP03, MD_LINK_MOIP или 0 */
unsigned md_source_tester(void);    /* адрес тестера для mtp03 */
void md_source_values(uint32_t now_ms, MdValues *out);
/* Две функции ниже вызываются из фоновой задачи и могут ждать. */
int md_source_faults(unsigned unit, MdFault *out, unsigned max); /* >= 0 число ошибок, -1 нет ответа */
int md_source_clear(unsigned unit);  /* 0 стёрто, > 0 код отказа блока, -1 нет ответа, -2 машина движется */
const char *md_source_moving(void);  /* 0 = машина точно стоит, иначе почему нет */
void md_source_hidden(void);         /* экран закрыт: отпустить диагностику для других программ */
void md_source_data(uint32_t id, const uint8_t *b, unsigned n); /* значения CIC (скорость, запас хода) */

/* Передний привод. Команда действует до выключения зажигания. */
enum { XD_UNKNOWN, XD_ON, XD_OFF };
int md_source_xdrive_state(void);
int md_source_xdrive(int on);        /* фоновая задача. 0 готово, > 0 код отказа, -1 нет ответа, -2 машина движется, -3 блок не подходит, -4 этот протокол команду не передаёт */
#endif
