#ifndef SOPHIA_COLOUR_H
#define SOPHIA_COLOUR_H
#include "sophia_application_client.h"
#include "shared_memory/producer.h"
#include <poll.h>
#ifdef SOPHIA_APPLICATION_PULL
#include "application_pull/pull.h"
#endif

struct controls {
    uint64_t keyboard, pointer;
    unsigned colour;
};
enum action { KEEP, REDRAW, CLOSE_WINDOW };
enum action input(struct controls *, const struct sophia_app_record *);
int paint(void *, unsigned char *, size_t);

struct session {
    struct sophia_app_client app;
#ifdef SOPHIA_APPLICATION_PULL
    struct sophia_pull producer;
#else
    struct sm_px_producer producer;
#endif
    struct sm_px_configure first;
    int image;
};

uint64_t now_ms(void);
int wait_until(struct pollfd *, nfds_t, uint64_t deadline);
struct pollfd interest(const struct sophia_9p_client *);
int run_window(struct session *);
void report(const char *, ...);
#endif
