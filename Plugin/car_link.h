/* Связь с блоками машины двумя путями: канал QNX mtp03 (CIC ASN) или служба CFW (MOIP, TCP 10200, остальные CIC).
 * Схема обмена взята из BMW CIC Sport Data 1.1.11, см. assets/NOTICE.txt. Все функции вызываются только из фоновой задачи. */
#ifndef MDIAG_CAR_LINK_H
#define MDIAG_CAR_LINK_H
#include <stdint.h>

/* ---- канал: car_qnx.c на ГУ, Tools/fake_car.c на ПК ---- */
int chan_open(void);                                  /* 0 или -1: каналов нет */
int chan_send(const uint8_t *b, unsigned n);          /* 1 отправлено, 0 время вышло, -1 сбой */
int chan_recv(uint8_t *b, unsigned cap, uint32_t ms); /* длина кадра, 0 время вышло, -1 сбой */
void chan_close(void);

/* ---- сеанс ---- */
enum { LINK_OFF, LINK_MTP, LINK_CFW };
enum { ERR_NONE, ERR_CHANNEL, ERR_NETWORK, ERR_REGISTRY, ERR_SILENT, ERR_LOST, ERR_NO_MOIP, ERR_NO_PATH };
#define CAR_REPLY 512u
typedef struct { unsigned size, nrc; uint8_t b[CAR_REPLY]; } CarReply;

int link_open(int protocol); /* MD_LINK_*; 0 = блоки отвечают, иначе ERR_* */
void link_close(void);
int link_mode(void);
unsigned link_tester(void);
/* 0 положительный ответ, 1 отказ (nrc), 2 блок молчит, -1 связь потеряна или запрос запрещён */
int link_query(unsigned ecu, const uint8_t *req, unsigned n, CarReply *r, uint32_t wait_ms, uint32_t pending_ms);

void car_log(const char *format, ...) __attribute__((format(printf, 1, 2)));
void car_log_hex(const char *what, const uint8_t *b, unsigned n);
#endif
