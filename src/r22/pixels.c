/* Pixel loans on a revision 22 session. See pixels.h. */
#include "pixels.h"
#include "../shell_files/session_internal.h"
#include "../shell_session/internal.h"

enum { NAMES = 2, STALE = 116, INVALID = 22, AGAIN = 11 }; /* two destinations to a pair */

static int live(const struct sf_r22_pixels *p)
{
    return p && p->session && !ss_final(p->session) && !p->session->files.terminal &&
           p->session->files.r22.pixels == p;
}

int sf_r22_pixels_attach(struct sophia_ss *s, struct sf_r22_pixels *p, uint8_t *const *sources,
                         uint32_t count)
{
    const struct sf_r22_limits *v = sf_r22_session_limits(s);
    uint32_t i;
    if (!v || !p || !sources || s->files.r22.pixels)
        return SOPHIA_9P_ARGUMENT;
    memset(p, 0, sizeof(*p));
    if (count != v->max_bar_sources ||
        sf_r22_loans_init(&p->loans, s->files.epoch, v->base.base.grant_content_epoch,
                          s->files.r22.client.channel, count, v->base.base.max_resource_ids,
                          v->base.base.max_live_resources))
        return s->files.terminal = SOPHIA_9P_INVALID;
    p->loans.names = NAMES;
    for (i = 0; i < count; i++)
        p->source[i] = sources[i];
    p->session = s;
    s->files.r22.pixels = p;
    return 0;
}

static const struct sf_r22_target *row(const struct sf_r22_pixels *p, uint64_t allocation,
                                       uint32_t *at)
{
    const struct sf_r22_record *r = sf_r22_client_record(&p->session->files.r22.client);
    for (*at = 0; r && *at < r->discovery.count; ++*at)
        if ((r->usable >> *at & 1) && r->discovery.rows[*at].allocation_id == allocation)
            return &r->discovery.rows[*at];
    return NULL;
}

static struct sf_r22_target *painting(struct sf_r22_pixels *p, uint64_t allocation)
{
    uint32_t i;
    for (i = 0; p && allocation && i < SF_R22_MAX_SOURCES; i++)
        if (p->filling[i].allocation_id == allocation)
            return &p->filling[i];
    return NULL;
}

uint8_t *sf_r22_pixels_fill(struct sf_r22_pixels *p, uint64_t allocation)
{
    const struct sf_r22_target *v;
    uint64_t id, generation;
    uint32_t at;
    if (!live(p) || !(v = row(p, allocation, &at)) || p->filling[v->source - 1].allocation_id ||
        !sf_r22_loans_name(&p->loans, &p->session->files.r22.client.record, at, &id, &generation))
        return NULL;
    p->filling[v->source - 1] = *v;
    return p->source[v->source - 1];
}

void sf_r22_pixels_abort(struct sf_r22_pixels *p, uint64_t allocation)
{
    struct sf_r22_target *v = painting(p, allocation);
    if (v)
        v->allocation_id = 0;
}

int sf_r22_pixels_offer(struct sf_r22_pixels *p, uint64_t allocation)
{
    struct sf_r22_target *painted = painting(p, allocation);
    const struct sf_r22_target *v;
    uint64_t id, generation;
    uint32_t at;
    if (!painted)
        return SOPHIA_9P_ARGUMENT;
    if (!live(p))
        return p->session->files.terminal ? p->session->files.terminal : SOPHIA_9P_CLOSED;
    v = row(p, allocation, &at);
    if (!v || memcmp(v, painted, sizeof(*v))) {
        painted->allocation_id = 0;
        return SOPHIA_9P_AGAIN;
    }
    /* Another offer waits for its reply, or the other source has taken the last place. */
    if (!sf_r22_loans_name(&p->loans, &p->session->files.r22.client.record, at, &id, &generation) ||
        sf_r22_loans_start(&p->loans, &p->session->files.r22.client.record, at, id, generation,
                           p->out))
        return SOPHIA_9P_BUSY;
    painted->allocation_id = 0;
    p->waiting = 1;
    (void)ss_pump(p->session, 0);
    return 0;
}

const struct sf_r22_picture *sf_r22_pixels_picture(const struct sf_r22_pixels *p,
                                                   uint64_t allocation)
{
    const struct sf_r22_picture *best = NULL;
    const struct sf_r22_client *c;
    uint32_t i, j;
    if (!live(p))
        return NULL;
    c = &p->session->files.r22.client;
    for (i = 0; i < c->held_count; i++)
        for (j = 0; c->held[i].allocation_id == allocation && j < p->loans.picture_count; j++) {
            const struct sf_r22_picture *v = &p->loans.pictures[j];
            if (v->live && v->loan.row.allocation_id == allocation &&
                v->loan.row.allocation_generation == c->held[i].allocation_generation &&
                (!best || v->loan.number > best->loan.number))
                best = v;
        }
    return best;
}

int sf_r22_pixels_drive(struct sf_r22_pixels *p)
{
    struct sophia_sf_client *c = &p->session->files;
    int r;
    if (!p->waiting)
        return 0;
    r = sophia_9p_write(c->wire, c->r22.pull_fid, 0, p->out, sizeof(p->out), &p->op.handle);
    if (!r)
        p->waiting = 0;
    return sf_started(&p->op, r);
}

int sf_r22_pixels_owns(const struct sf_r22_pixels *p, struct sophia_9p_handle h)
{
    return p->op.active && p->op.handle.slot == h.slot && p->op.handle.serial == h.serial;
}

int sf_r22_pixels_reply(struct sf_r22_pixels *p, const struct sophia_9p_reply *r)
{
    enum sf_r22_loan_written v = SF_R22_WRITTEN_OK;
    p->op.active = 0;
    p->refused = r->type == 7 ? r->error : 0;
    if (r->type == 7) {
        p->session->files.remote_error = r->error;
        if (r->error != STALE && r->error != INVALID && r->error != AGAIN)
            return SOPHIA_9P_INVALID;
        v = r->error == STALE ? SF_R22_WRITTEN_STALE : SF_R22_WRITTEN_REFUSED;
    } else if (r->type != 119 || r->count != SF_R22_OFFER_BYTES)
        return SOPHIA_9P_INVALID;
    return sf_r22_loans_written(&p->loans, p->loans.last_number, v) ? SOPHIA_9P_INVALID : 0;
}

int sf_r22_pixels_event(struct sf_r22_pixels *p, const uint8_t *b, size_t n, uint64_t sequence)
{
    struct sf_r22_loan_result r;
    return p ? sf_r22_loans_event(&p->loans, b, n, sequence, &r) : -1;
}
