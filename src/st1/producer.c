#include "producer.h"
#include "../shell_files/internal.h"

void st1_cancel(struct st1 *p)
{
    p->phase = FAILED;
}

static int advance(struct st1 *p, int valid, enum st1_phase next)
{
    p->phase = valid ? next : FAILED;
    return valid ? 0 : -1;
}

struct sophia_sf_negotiate st1_hello(const struct st1 *p)
{
    return (struct sophia_sf_negotiate){18, 18,
        p->mode == ST1_FRAMES ? UINT64_C(0x08040781) : UINT64_C(0x08000781)};
}

int st1_welcome(struct st1 *p, const struct sophia_sf_negotiated *w)
{
    return advance(p, p->phase == NEGOTIATING && p->epoch && w->connection_epoch == p->epoch &&
                   w->selected_revision == 18 && w->capabilities == (st1_hello(p).required_capabilities | 2),
                   DISCOVERY);
}

/* This profile has one topology, allocation and output, all numbered one.
 * Exact fixed records also reject partial rectangles, wrap and nonzero padding. */
static void scope(uint8_t *b, const char *magic, size_t length, uint64_t epoch)
{
    memcpy(b, magic, 4);
    sf_put(b + 4, length, 4);
    sf_put(b + 8, epoch, 8);
    sf_put(b + 16, epoch, 8);
    sf_put(b + 24, epoch, 8);
}

int st1_discover(struct st1 *p, const uint8_t *b, size_t length)
{
    uint8_t expected[88];
    size_t i;
    scope(expected, "ST1D", sizeof expected, p->epoch);
    for (i = 32; i < 72; i += 8)
        sf_put(expected + i, 1, 8);
    sf_put(expected + 72, ST1_WIDTH, 8);
    sf_put(expected + 80, ST1_HEIGHT, 8);
    return advance(p, p->phase == DISCOVERY && p->epoch && length == sizeof expected &&
                   !memcmp(b, expected, sizeof expected), AVAILABLE);
}

static void rectangle(uint8_t *b)
{
    memset(b, 0, 8);
    sf_put(b + 8, ST1_WIDTH, 4);
    sf_put(b + 12, ST1_HEIGHT, 4);
}

int st1_offer(struct st1 *p, uint8_t out[128])
{
    size_t i;
    if (advance(p, p->phase == AVAILABLE && p->frame < UINT64_MAX - 1000002, REQUEST))
        return -1;
    p->frame++;
    scope(out, "ST1O", 128, p->epoch);
    sf_put(out + 32, p->frame, 8);
    sf_put(out + 40, p->frame, 8);
    for (i = 48; i < 96; i += 8)
        sf_put(out + i, 1, 8);
    sf_put(out + 96, ST1_WIDTH, 4);
    sf_put(out + 100, ST1_HEIGHT, 4);
    sf_put(out + 104, ST1_WIDTH * 4, 4);
    sf_put(out + 108, 1, 4);
    rectangle(out + 112);
    return 0;
}

int st1_control(struct st1 *p, const uint8_t *b, size_t length, uint64_t sequence)
{
    uint8_t expected[96] = {0};
    int request = p->phase == REQUEST;
    scope(expected, request ? "ST1Q" : "ST1R", sizeof expected, p->epoch);
    sf_put(expected + 32, sequence, 8);
    sf_put(expected + 40, p->frame, 8);
    sf_put(expected + 48, p->frame, 8);
    sf_put(expected + 56, 1, 8);
    if (request) {
        rectangle(expected + 64);
        sf_put(expected + 80, ST1_BYTES, 8);
    }
    return advance(p, (request || p->phase == RELEASE) && sequence &&
                   length == sizeof expected && !memcmp(b, expected, sizeof expected),
                   request ? SENDING : p->mode == ST1_TRANSFER ? RETIRE :
                   p->frame == 1 ? OPEN : COMMIT);
}

int st1_sent(struct st1 *p, size_t bytes)
{
    return advance(p, p->phase == SENDING && bytes == ST1_BYTES, STATUS);
}

int st1_status(struct st1 *p, const struct sophia_sf_resource_status *s)
{
    return advance(p, p->phase == STATUS && s->transaction == p->frame &&
                   s->grant_connection_epoch == p->epoch && s->grant_content_epoch == p->epoch &&
                   s->resource_id == p->frame && s->resource_generation == 1 &&
                   s->status == 2 && !s->reason && !s->next_ordinal && s->admitted_bytes == ST1_BYTES,
                   RELEASE);
}

int st1_retired(struct st1 *p)
{
    return advance(p, p->phase == RETIRE, AVAILABLE);
}

int st1_return(struct st1 *p, const struct sophia_sf_resource_released *r)
{
    uint64_t n = p->returned + 1;
    if (p->mode == ST1_FRAMES) {
        if (p->phase != CLOSE && p->phase != CLOSING && p->phase != CLOSED)
            return advance(p, 0, FAILED);
        if (n != 1 || r->transaction != 1000006)
            return advance(p, 0, FAILED);
    } else if (r->transaction != 1000002 + n)
        return advance(p, 0, FAILED);
    if (advance(p, p->phase != FAILED && n <= p->frame &&
                (n < p->frame || p->phase == AVAILABLE) &&
                r->grant_connection_epoch == p->epoch && r->grant_content_epoch == p->epoch &&
                r->resource_id == n && r->resource_generation == 1 && !r->reason, p->phase))
        return -1;
    p->returned = n;
    return 0;
}
