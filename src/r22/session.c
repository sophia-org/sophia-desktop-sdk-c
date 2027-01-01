/* Reading output-bindings at draft shell revision 22. See session.h. */
#include "session.h"
#include "../shell_files/session_internal.h"
#include "../shell_session/internal.h"

struct sophia_sf_negotiate sf_r22_session_hello(void)
{
    struct sophia_sf_negotiate v = {0};
    (void)sf_r22_offer(0, &v);
    return v;
}

int sf_r22_bar_offer(const struct sophia_sf_negotiate *v)
{
    return v->minimum_revision == SF_R22_REVISION && v->maximum_revision == SF_R22_REVISION &&
           v->required_capabilities == SF_R22_BASE;
}

int sf_r22_bar_limits(struct sophia_sf_client *c, size_t bytes)
{
    struct sf_r22_limits v;
    if (sf_r22_limits_decode(c->object_storage, bytes, 0, &v))
        return -1;
    memset(&c->object, 0, sizeof(c->object));
    c->object.header = v.base.header;
    c->object.value.limits = v.base.base;
    /* The object is immutable for the connection. */
    if (c->have_limits)
        return 0;
    c->r22.limits = v;
    /* The first Linux host uses the content epoch as its pixel channel. It is known
     * before any SP2D, and no SP2D can change it. */
    if (sf_r22_client_init(&c->r22.client, c->epoch, v.base.base.grant_content_epoch,
                           v.base.base.grant_content_epoch, &v, 0))
        return -1;
    /* An event can wait here since before Limits. One that was taken before is not
     * missed: no file was opened yet, and each later open shows at least its facts. */
    return c->event_ready ? sf_r22_bar_heard(c, &c->event) : 0;
}

int sf_r22_bar_heard(struct sophia_sf_client *c, const struct sophia_sf_record *r)
{
    return r->header.kind == SOPHIA_SF_OBJECT_PUBLISHED
               ? sf_r22_client_announced(&c->r22.client, c->event_bytes,
                                         (size_t)sf_get(c->event_bytes, 4))
               : 0;
}

static int feed(uint16_t kind)
{
    return kind == SOPHIA_SF_OUTPUTS        ? SF_R22_READ_OUTPUTS
           : kind == SF_R22_OUTPUT_BINDINGS ? SF_R22_READ_BINDINGS
                                            : 0;
}

void sf_r22_bar_opening(struct sophia_sf_client *c, uint16_t kind)
{
    const int file = feed(kind);
    if (!c->have_limits || !file)
        return;
    /* The session has one open at a time, so an earlier one has failed. */
    c->r22.client.feeds[file - 1].open = 0;
    (void)sf_r22_client_opened(&c->r22.client, file);
}

int sf_r22_bar_outputs(struct sophia_sf_client *c, size_t bytes)
{
    return sf_r22_client_read(&c->r22.client, SF_R22_READ_OUTPUTS, c->object_storage, bytes,
                              c->object_qid);
}

int sf_r22_bar_event(const uint8_t *b, size_t n, struct sophia_sf_record *r)
{
    if (sf_get(b + 6, 2) == SOPHIA_SF_OBJECT_PUBLISHED)
        return sf_r22_published_decode(b, n, r);
    return sophia_sf_decode(b, n, r) ? -1 : 0;
}

int sf_r22_bar_event_allowed(const struct sophia_sf_record *r)
{
    const uint16_t object = r->value.object_published.object_kind;
    if (r->header.kind != SOPHIA_SF_OBJECT_PUBLISHED)
        return r->header.kind >= SOPHIA_SF_NEGOTIATED && r->header.kind <= SOPHIA_SF_SUBMITTED;
    /* Limits never changes, so no host announces it. */
    return object == SOPHIA_SF_OUTPUTS || object == SOPHIA_SF_INDICATORS ||
           object == SF_R22_OUTPUT_BINDINGS;
}

/* One whole file, opened at c->object_qid. */
int sf_r22_bar_bindings(struct sophia_sf_client *c, size_t bytes)
{
    const struct sf_r22_bindings *last = &c->r22.bindings;
    struct sf_r22_bindings v;
    if (!c->have_limits || !c->object_qid ||
        sf_r22_bindings_decode(c->object_storage, bytes, c->r22.limits.max_bar_sources, &v) ||
        v.connection_epoch != c->epoch || v.content_epoch != c->limits.grant_content_epoch ||
        (c->object_generation && v.facts_generation != c->object_generation))
        return -1;
    /* Revisions can be skipped, because a superseded file is never read. */
    if (c->object_qid == c->r22.qid
            ? v.facts_generation != last->facts_generation ||
                  v.bindings_revision != last->bindings_revision
            : c->r22.qid && (v.facts_generation < last->facts_generation ||
                             v.bindings_revision <= last->bindings_revision))
        return -1;
    if (sf_r22_client_read(&c->r22.client, SF_R22_READ_BINDINGS, c->object_storage, bytes,
                           c->object_qid))
        return -1;
    if (c->object_qid != c->r22.qid)
        c->r22.discovery_due = 1;
    c->r22.bindings = v;
    c->r22.qid = c->object_qid;
    memset(&c->object, 0, sizeof(c->object));
    c->object.header.kind = SF_R22_OUTPUT_BINDINGS;
    c->object.header.epoch = v.connection_epoch;
    return 0;
}

enum { PULL_WALK, PULL_OPEN, PULL_READ };

int sf_r22_bar_drive(struct sophia_sf_client *c)
{
    static const char *const name = "pixel-pull-v1";
    struct sophia_9p_handle *op = &c->r22.pull_op.handle;
    int r;
    if (!c->have_limits || c->r22.pull_op.active)
        return 0;
    if (c->r22.pull_stage == PULL_WALK)
        r = sophia_9p_walk(c->wire, c->root, &name, 1, op, &c->r22.pull_fid);
    else if (c->r22.pull_stage == PULL_OPEN)
        r = sophia_9p_lopen(c->wire, c->r22.pull_fid, 2, op);
    else if (!c->r22.discovery_due)
        return 0;
    else if (!(r = sophia_9p_read(c->wire, c->r22.pull_fid, 0, SF_R22_DISCOVERY_BYTES, op)))
        c->r22.discovery_due = 0; /* what falls due from here on is read again */
    return sf_started(&c->r22.pull_op, r);
}

int sf_r22_bar_reply(struct sophia_sf_client *c, const struct sophia_9p_reply *r)
{
    if (r->type == 7)
        c->remote_error = r->error;
    if (c->r22.pull_stage == PULL_READ)
        return r->type == 117 && r->data && !sf_r22_client_discovery(&c->r22.client, r->data, r->count)
                   ? 0
                   : SOPHIA_9P_INVALID;
    /* The record must arrive in one read. */
    if (c->r22.pull_stage == PULL_WALK
            ? r->type != 111 || r->count != 1
            : r->type != 13 || (r->iounit && r->iounit < SF_R22_DISCOVERY_BYTES))
        return SOPHIA_9P_INVALID;
    c->r22.pull_stage++;
    return 0;
}

static int ready(const struct sophia_ss *s)
{
    return s && s->state == SOPHIA_SS_READY && !s->files.terminal &&
           sf_session_output_bar(&s->files) && s->files.have_limits;
}

const struct sf_r22_limits *sf_r22_session_limits(const struct sophia_ss *s)
{
    return ready(s) ? &s->files.r22.limits : NULL;
}

const struct sf_r22_bindings *sf_r22_session_bindings(const struct sophia_ss *s)
{
    return ready(s) && s->files.r22.qid ? &s->files.r22.bindings : NULL;
}

const struct sf_r22_client *sf_r22_session_client(const struct sophia_ss *s)
{
    return ready(s) ? &s->files.r22.client : NULL;
}

/* Has everything that was received been judged? The buffer holds an event until it is
 * taken. That event, or a part of the next one, can be a newer publication. An SP2D
 * record can show a bar that was asked for. */
static int settled(const struct sophia_ss *s)
{
    const struct sophia_sf_client *c = &s->files;
    return ready(s) && !c->event_used && !c->r22.discovery_due &&
           !(c->r22.pull_stage == PULL_READ && c->r22.pull_op.active);
}

int sf_r22_session_may_ask(const struct sophia_ss *s, uint64_t binding_generation)
{
    return settled(s) && sf_r22_client_may_ask(&s->files.r22.client, binding_generation);
}

int sf_r22_session_may_change(const struct sophia_ss *s, uint64_t allocation_id)
{
    return settled(s) && sf_r22_client_may_change(&s->files.r22.client, allocation_id);
}
