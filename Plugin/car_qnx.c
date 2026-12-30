/* Канал mtp03 в QNX 6.3.2 (SH4). Заголовков QNX у свободного компилятора нет, нужное объявлено здесь.
 * Функции находятся в libc.so.2, с которой уже связан процесс cicfw-app. */
#ifndef MDIAG_DEMO
#include "car_link.h"
#include <string.h>

typedef struct { int notify, pad[3]; } SigEvent;
extern int name_open(const char *name, int flags);
extern int name_close(int coid);
extern int MsgSend_r(int coid, const void *send, int sbytes, void *reply, int rbytes);
extern int TimerTimeout(int clock, int states, const SigEvent *event, const uint64_t *ns, uint64_t *old);

#define CLOCK_MONO 2
#define ON_SEND_REPLY ((1 << 4) | (1 << 6)) /* _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY */
#define EV_UNBLOCK 5                        /* SIGEV_UNBLOCK */
#define E_INTR 4
#define E_TIMEDOUT 260

static int rx = -1, tx = -1;

static int transact(int to, const void *s, int sn, void *r, int rn, uint32_t ms)
{
    SigEvent ev;
    uint64_t ns = (uint64_t)ms * 1000000u;
    memset(&ev, 0, sizeof ev);
    ev.notify = EV_UNBLOCK;
    TimerTimeout(CLOCK_MONO, ON_SEND_REPLY, &ev, &ns, 0);
    return MsgSend_r(to, s, sn, r, rn);
}

int chan_open(void)
{
    chan_close();
    rx = name_open("mtp03-out", 0);
    if (rx < 0) return -1;
    tx = name_open("mtp03-in", 0);
    if (tx < 0) { chan_close(); return -1; }
    return 0;
}

void chan_close(void)
{
    if (rx >= 0) name_close(rx);
    if (tx >= 0) name_close(tx);
    rx = tx = -1;
}

int chan_send(const uint8_t *b, unsigned n)
{
    uint32_t taken = 0;
    int r = transact(tx, b, (int)n, &taken, sizeof taken, 500);
    if (r == -E_TIMEDOUT || r == -E_INTR) return 0;
    return r < 0 || taken != n ? -1 : 1;
}

int chan_recv(uint8_t *b, unsigned cap, uint32_t ms)
{
    uint32_t max = cap;
    unsigned n;
    int r;
    b[0] = b[1] = 0;
    r = transact(rx, &max, sizeof max, b, (int)cap, ms);
    if (r == -E_TIMEDOUT || r == -E_INTR) return 0;
    if (r < 0) return -1;
    n = (unsigned)b[0] << 8 | b[1];
    return n < 4 || n > cap ? -1 : (int)n;
}
#else
typedef int empty_unit;
#endif
