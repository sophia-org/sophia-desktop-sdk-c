/* See bars.h. */
#define _POSIX_C_SOURCE 200809L
#include "bars.h"
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

enum { BAR = 1, POPOUT = 2 };
enum { CREATE = 1, RELEASE = 3 };
enum { GRANTED = 1, REFUSED = 2, INVALIDATED = 4 };
enum { ACCEPTED = 2 };
enum { PREPARED = 1, PRESENTED = 2 };
enum { CANCELLED = 11 }; /* the reason */
/* A cancelled picture is offered once more. Session may be short of memory for long, so
 * after that only a click on the bar allows another try. */
enum { TRIES = 2 };

static int fail(const char *what)
{
    fprintf(stderr, "sophia-bars-c: %s\n", what);
    return -1;
}

/* One line in one write, so that no other writer can split it. */
static void line(const char *format, ...)
{
    char b[128];
    va_list v;
    int n;
    va_start(v, format);
    n = vsnprintf(b, sizeof(b), format, v);
    va_end(v);
    if (n > 0 && write(STDERR_FILENO, b, (size_t)n) < 0)
        return; /* nobody reads it */
}

void bars_paint(uint8_t *to, uint32_t source, int popout, uint32_t tone, uint32_t width,
                uint32_t height)
{
    static const uint32_t palette[3][4] = {{0x102040, 0x2060a0, 0x40a0e0, 0xa0e0ff},
                                           {0x401020, 0xa02060, 0xe040a0, 0xffa0e0},
                                           {0x204010, 0x60a020, 0xa0e040, 0xe0ffa0}};
    uint32_t x, y;
    for (y = 0; y < height; y++)
        for (x = 0; x < width; x++, to += 4) {
            const uint32_t at = popout ? 3 * ((x / 20 + y / 20) % 2) : (x / 32 + y / 8 + tone) % 4;
            const uint32_t rgb = palette[source - 1][at];
            to[0] = (uint8_t)rgb;
            to[1] = (uint8_t)(rgb >> 8);
            to[2] = (uint8_t)(rgb >> 16);
            to[3] = 255;
        }
}

int bars_start(struct bars *b, struct sophia_ss *s, uint8_t *const *sources, uint32_t count)
{
    memset(b, 0, sizeof(*b));
    b->session = s;
    return sf_r22_pixels_attach(s, &b->px, sources, count)
               ? fail("the sources are not those that Session grants")
               : 0;
}

static const struct sf_r22_client *client(const struct bars *b)
{
    return sf_r22_session_client(b->session);
}

/* What is held on this binding: its bar or its popout. */
static const struct sf_r22_target *held(const struct bars *b, uint64_t binding, uint32_t role)
{
    const struct sf_r22_client *c = client(b);
    uint32_t i;
    for (i = 0; c && i < c->held_count; i++)
        if (c->held[i].binding_generation == binding && c->held[i].role == role)
            return &c->held[i];
    return NULL;
}

/* Still Bound, as far as the files that were read and announced say? Otherwise what
 * Session refuses for it is no error. */
static int bound(const struct bars *b, uint64_t binding)
{
    const struct sf_r22_client *c = client(b);
    uint32_t i;
    for (i = 0; c && !sf_r22_client_to_read(c) && i < c->bindings.count; i++)
        if (c->bindings.rows[i].binding_generation == binding)
            return c->bindings.rows[i].state == SF_R22_BOUND;
    return 0;
}

static uint32_t with_binding(const struct bars *b, uint64_t binding)
{
    uint32_t i;
    for (i = 0; i < SF_R22_MAX_SOURCES; i++)
        if (binding && b->bar[i].binding == binding)
            return i + 1;
    return 0;
}

/* 1 if it went, 0 if it must wait, or -1. */
static int took(struct bars *b, int status, const uint64_t *ticket)
{
    if (status == SOPHIA_9P_BUSY)
        return 0;
    if (status || b->ticket_count == SOPHIA_SS_SLOTS)
        return fail("a record could not be sent");
    b->tickets[b->ticket_count++] = *ticket;
    return 1;
}

static int check_tickets(struct bars *b)
{
    unsigned i = 0;
    while (i < b->ticket_count) {
        enum sophia_ss_outcome outcome;
        if (sophia_ss_outcome(b->session, b->tickets[i], &outcome, NULL))
            return fail("a record was lost");
        if (outcome == SOPHIA_SS_SUBMITTED)
            b->tickets[i] = b->tickets[--b->ticket_count];
        else if (outcome == SOPHIA_SS_ADMITTED_LOCAL || outcome == SOPHIA_SS_IN_FLIGHT)
            i++;
        else
            return fail("Session did not take a record");
    }
    return 0;
}

/* Returns 1 when the answer must wait for room. */
static int action(struct bars *b, const struct sophia_sf_action *a)
{
    const struct sf_r22_stream *v;
    const struct sf_r22_target *t;
    uint32_t i = 0;
    uint64_t ticket;
    int known = 0, sent;
    if (a->kind == 3) /* Session withdrew it. */
        return 0;
    if (a->kind == 2)
        known = b->popout.allocation && b->popout.allocation == a->allocation_id;
    else
        for (i = 0; i < SF_R22_MAX_SOURCES && !known; i++) {
            t = held(b, b->bar[i].binding, BAR);
            v = sf_r22_pixels_stream(&b->px, b->bar[i].binding);
            known = t && v && v->shown[0].id && t->allocation_id == a->allocation_id &&
                    t->allocation_generation == a->allocation_generation && a->kind == 1 &&
                    (a->target_id == 1 || a->target_id == 2) && a->target_generation == 1 &&
                    a->action_id == a->target_id;
        }
    sent = sf_r22_pixels_answer(&b->px, a->event_id, known ? 1 : 2, &ticket);
    if (sent == SOPHIA_9P_AGAIN) /* a cancel has crossed */
        return 0;
    sent = took(b, sent, &ticket);
    if (sent <= 0)
        return sent ? -1 : 1;
    if (!known)
        return 0;
    if (a->kind == 2) {
        b->popout.closing = 1;
        line("r22 dismiss %llu\n", (unsigned long long)a->output_id);
        return 0;
    }
    line("r22 action %llu %llu\n", (unsigned long long)a->output_id,
         (unsigned long long)a->target_id);
    if (a->target_id == 1) {
        b->bar[i - 1].repaints++;
        b->bar[i - 1].owed = 0;
        if (b->bar[i - 1].cancelled >= TRIES)
            b->bar[i - 1].cancelled = TRIES - 1;
    } else if ((!b->popout.allocation && !b->popout.request) || b->popout.closing)
        b->wish = i;
    return 0;
}

static int allocated(struct bars *b, const struct sophia_sf_allocation_result *a)
{
    uint32_t i;
    if (a->status == INVALIDATED) {
        if (a->allocation_id == b->popout.allocation)
            b->popout.closing = b->popout.ended = 1;
        else
            for (i = 0; i < SF_R22_MAX_SOURCES; i++)
                if (bound(b, b->bar[i].binding) && !held(b, b->bar[i].binding, BAR) &&
                    b->bar[i].painted)
                    return fail("Session took back a bar");
        return 0;
    }
    if (b->popout.request == a->allocation_request_id) {
        b->popout.request = 0;
        if (b->popout.allocation) /* released, or refused because status 4 crossed it */
            b->popout.ended = 1;
        else if (a->status == GRANTED)
            b->popout.allocation = a->allocation_id;
        else if (bound(b, b->popout.binding))
            return fail("Session refused a popout");
        return 0;
    }
    for (i = 0; i < SF_R22_MAX_SOURCES; i++)
        if (b->bar[i].request == a->allocation_request_id) {
            b->bar[i].request = 0;
            b->bar[i].reserve = a->pixel_height < a->allowed_reservation_extent
                                    ? a->pixel_height
                                    : a->allowed_reservation_extent;
            return a->status == GRANTED || !bound(b, b->bar[i].binding)
                       ? 0
                       : fail("Session refused a bar");
        }
    return fail("an answer to no request");
}

/* A loan that ended without a picture. That is normal for a popout that is dismissed
 * meanwhile, and when the allocation has ended and its event is still to come. */
static int not_lent(struct bars *b, uint32_t source, uint32_t role, int normal)
{
    b->bar[source - 1].lent = 0;
    if (normal) {
        if (role == POPOUT)
            b->popout.closing = 1;
        return 0;
    }
    return bound(b, b->bar[source - 1].binding) ? fail("Session did not take a picture") : 0;
}

static int status(struct bars *b, const struct sophia_sf_resource_status *v)
{
    uint32_t i;
    for (i = 0; i < SF_R22_MAX_SOURCES; i++) {
        const struct sf_r22_loan *l = &b->px.loans.slots[i].loan;
        if (!b->bar[i].lent || l->resource_id != v->resource_id ||
            l->resource_generation != v->resource_generation)
            continue;
        if (v->status != ACCEPTED) {
            if (l->row.role == BAR && v->reason == CANCELLED) {
                b->bar[i].painted = 0; /* the repaint is still owed */
                b->bar[i].cancelled++;
            }
            return not_lent(b, i + 1, l->row.role, v->reason == CANCELLED);
        }
        b->bar[i].lent = 0;
        if (l->row.role == BAR)
            b->bar[i].cancelled = 0;
        return 0;
    }
    return 0;
}

static int outcome(struct bars *b, const struct sophia_sft_outcome *o)
{
    const uint32_t i = with_binding(b, o->facts_generation);
    struct bars_bar *v = &b->bar[i ? i - 1 : 0];
    if (!i || o->candidate.kind == PREPARED)
        return 0;
    if (o->candidate.kind != PRESENTED) {
        const struct sf_r22_stream *s = sf_r22_pixels_stream(&b->px, v->binding);
        /* Only the bar was to change. A lock does this, and nothing tells of its end, so
         * another frame has to wait for a click. */
        if (o->candidate.reason == CANCELLED && !v->with_popout && s && !s->shown[1].id) {
            v->owed = 1;
            return 0;
        }
        if (!bound(b, v->binding))
            return 0;
        if (o->candidate.reason != CANCELLED || !v->with_popout)
            return fail("Session did not show a frame");
        b->popout.closing = 1; /* Session is withdrawing it. */
        return 0;
    }
    if (!v->ready) {
        v->ready = 1;
        line("r22 ready %llu %llu %u\n", (unsigned long long)v->output,
             (unsigned long long)v->binding, i);
    }
    if (v->with_popout && !b->popout.told) {
        b->popout.told = 1;
        line("r22 popout %llu\n", (unsigned long long)v->output);
    }
    return 0;
}

/* 0, 1 to hear it again later, or -1. */
static int event(struct bars *b, const struct sophia_sf_record *e)
{
    uint32_t i;
    switch (e->header.kind) {
    case SOPHIA_SF_OBJECT_PUBLISHED: {
        const struct sophia_sf_object_published *v = &e->value.object_published;
        b->objects[v->object_kind].generation = v->generation;
        b->objects[v->object_kind].qid = v->qid;
        b->objects[v->object_kind].due = 1;
        return 0;
    }
    case SOPHIA_SF_ALLOCATION_RESULT:
        return allocated(b, &e->value.allocation_result);
    case SOPHIA_SF_RESOURCE_STATUS:
        return status(b, &e->value.resource_status);
    case SOPHIA_SF_ACTION:
        return action(b, &e->value.action);
    case SOPHIA_SFT_OUTCOME:
        return outcome(b, &e->value.frame.outcome);
    case SOPHIA_SFT_REFUSED:
        /* A commit that crossed the end of its stream goes again on the next one. */
        for (i = 0; i < SF_R22_MAX_SOURCES; i++) {
            const struct sf_r22_stream *v = sf_r22_pixels_stream(&b->px, b->bar[i].binding);
            if (v && v->frame.key.stream_id == e->value.frame.refused.stream_id &&
                (e->value.frame.refused.request_kind != SOPHIA_SFT_COMMIT ||
                 v->frame.state == SOPHIA_SS_FRAME_OPEN) &&
                bound(b, b->bar[i].binding))
                return fail("Session refused a frame");
        }
        return 0;
    default: /* A stream opened or closed, a picture is back, or a pointer record. */
        return 0;
    }
}

/* An announced object must be fetched before later events can be acknowledged. */
static int fetch(struct bars *b)
{
    const struct sophia_sf_record *o;
    int kind, r;
    if (b->fetching) {
        r = sophia_ss_object_result(b->session, &o);
        if (r == SOPHIA_9P_BUSY)
            return 0;
        /* AGAIN: a newer one replaced it, and its own announcement follows. */
        if (r && r != SOPHIA_9P_AGAIN)
            return fail("an object could not be read");
        b->fetching = 0;
    }
    for (kind = SOPHIA_SF_LIMITS; kind <= (int)SOPHIA_SF_OBJECT_KINDS; kind++) {
        if (!b->objects[kind].due)
            continue;
        r = sophia_ss_object(b->session, (uint16_t)kind, b->objects[kind].generation,
                             b->objects[kind].qid);
        if (r == SOPHIA_9P_BUSY)
            return 0;
        if (r)
            return fail("an object could not be asked for");
        b->objects[kind].due = 0;
        b->fetching = 1;
        return 0;
    }
    return 0;
}

static int request(struct bars *b, const struct sophia_sf_allocation_request *want,
                   uint64_t binding, uint64_t *id)
{
    uint64_t ticket, given;
    const int r = took(b, sf_r22_session_request(b->session, want, binding, &given, &ticket),
                       &ticket);
    if (r > 0)
        *id = given;
    return r;
}

static int ask_bar(struct bars *b, struct bars_bar *v)
{
    const struct sf_r22_client *c = client(b);
    struct sophia_sf_allocation_request want = {
        .transaction = 1, .operation = CREATE, .role = BAR, .edge = 1,
        .desired_height = BARS_HEIGHT};
    uint32_t i;
    if (!sf_r22_session_may_ask(b->session, v->binding))
        return 0;
    /* This read of SP2D came before any grant. */
    if (!c->highest_allocation && (!c->have_record || c->record.discovery.count))
        return fail("Session shows targets that nobody asked for");
    for (i = 0; i < c->outputs.output_count; i++)
        if (c->outputs.outputs[i].output_id == v->output)
            want.desired_width = c->outputs.outputs[i].local_width;
    return request(b, &want, v->binding, &v->request);
}

static int ask_popout(struct bars *b)
{
    const struct bars_bar *v = &b->bar[b->wish - 1];
    const struct sf_r22_target *t = held(b, v->binding, BAR);
    const struct sf_r22_stream *s = sf_r22_pixels_stream(&b->px, v->binding);
    struct sophia_sf_allocation_request want = {
        .transaction = 1, .operation = CREATE, .role = POPOUT, .edge = 1,
        .desired_width = BARS_POPOUT_WIDTH, .desired_height = BARS_POPOUT_HEIGHT};
    int r;
    if (!t || !s || !s->shown[0].id) { /* its bar has gone */
        b->wish = 0;
        return 1;
    }
    if (s->next[0].id) /* the epoch must be the one on screen */
        return 0;
    want.parent_id = t->allocation_id;
    want.parent_presentation_epoch = s->presentation_epoch;
    want.anchor_width = (uint32_t)t->width;
    want.anchor_height = (uint32_t)t->height;
    r = request(b, &want, 0, &b->popout.request);
    if (r > 0) {
        b->popout.binding = v->binding;
        b->wish = 0;
    }
    return r;
}

/* Takes the popout apart: off the screen, its picture back, then its allocation. */
static int close_popout(struct bars *b)
{
    const struct sophia_sf_allocation_request want = {
        .transaction = 1, .operation = RELEASE, .prior_id = b->popout.allocation};
    const struct sf_r22_stream *s = sf_r22_pixels_stream(&b->px, b->popout.binding);
    uint64_t ticket;
    uint32_t i;
    if ((s && (s->shown[1].id || s->next[1].id)) || b->popout.request)
        return 0;
    for (i = 0; i < b->px.loans.picture_count; i++) {
        const struct sf_r22_picture *p = &b->px.loans.pictures[i];
        if (p->live && !p->retiring && p->loan.row.role == POPOUT)
            return took(b, sf_r22_pixels_retire(&b->px, p->loan.resource_id, &ticket), &ticket);
    }
    if (sf_r22_loans_popout(&b->px.loans))
        return 0;
    if (!b->popout.ended)
        return request(b, &want, 0, &b->popout.request);
    memset(&b->popout, 0, sizeof(b->popout));
    return 1;
}

/* The next frame of this bar, if there is something to show. */
static int show(struct bars *b, uint32_t source)
{
    struct bars_bar *v = &b->bar[source - 1];
    const struct sf_r22_stream *s = sf_r22_pixels_stream(&b->px, v->binding);
    const struct sf_r22_target *t = held(b, v->binding, BAR);
    const struct sf_r22_picture *p = t ? sf_r22_pixels_picture(&b->px, t->allocation_id) : NULL;
    const int mine = b->popout.binding == v->binding && b->popout.allocation;
    const struct sf_r22_picture *q =
        mine && !b->popout.closing ? sf_r22_pixels_picture(&b->px, b->popout.allocation) : NULL;
    struct sf_r22_scene scene = {.binding_generation = v->binding,
                                 .reservation_extent = v->reserve, .count = 2};
    struct sf_r20_target targets[2] = {{{0}, 0}, {{0}, 0}};
    uint64_t ticket;
    uint32_t i;
    int r;
    /* A popout that is asked for names what the bar shows now. */
    if (!t || (s && s->next[0].id) ||
        (b->popout.request && !b->popout.allocation && b->popout.binding == v->binding))
        return 0;
    if (mine && b->popout.closing && s && s->shown[1].id)
        scene.change = SF_R22_CHANGE_LEAVE;
    else if (p && !v->owed && (!s || p->loan.resource_id != s->shown[0].id ||
                               p->loan.resource_generation != s->shown[0].generation))
        scene.change = SF_R22_CHANGE_BAR;
    else if (q && s && !s->shown[1].id)
        scene.change = SF_R22_CHANGE_POPOUT;
    else
        return 0;
    /* Session closes a stream that idles, so open one when a frame is ready. */
    if (!s || s->frame.state == SOPHIA_SS_FRAME_CLOSED)
        return took(b, sf_r22_pixels_open(&b->px, v->binding, &ticket), &ticket);
    if (!s->frame.credit)
        return 0;
    for (i = 0; i < 2; i++) {
        const uint32_t half = (uint32_t)t->width / 2;
        targets[i].target = (struct sophia_sf_content_target){
            0, 1, i + 1, 1, i + 1, i ? (int32_t)half : 0, 0,
            i ? (uint32_t)t->width - half : half, (uint32_t)t->height};
    }
    scene.targets = targets;
    r = took(b, sf_r22_pixels_commit(&b->px, &scene, &ticket), &ticket);
    if (r > 0)
        v->with_popout = s->next[1].id != 0;
    return r;
}

/* Paints and lends the next picture of this source. */
static int draw(struct bars *b, uint32_t source)
{
    struct bars_bar *v = &b->bar[source - 1];
    const struct sf_r22_target *t = held(b, v->binding, BAR);
    const struct sf_r22_stream *s = sf_r22_pixels_stream(&b->px, v->binding);
    const struct sf_r22_picture *p = t ? sf_r22_pixels_picture(&b->px, t->allocation_id) : NULL;
    const int popout = b->popout.binding == v->binding && b->popout.allocation && !b->popout.closing &&
                       !b->popout.painted;
    /* One repaint at a time, so that each of them is seen. */
    const int bar = (!v->painted && v->cancelled < TRIES &&
                     (!v->cancelled || bound(b, v->binding))) ||
                    (v->painted && v->repaints && s && p && p->loan.resource_id == s->shown[0].id &&
                     p->loan.resource_generation == s->shown[0].generation && !s->next[0].id);
    uint32_t role = v->filled;
    uint8_t *pixels;
    int r;
    if (role && !held(b, v->binding, role)) { /* it ended before its picture could go */
        sf_r22_pixels_abort(&b->px, b->px.filling[source - 1].allocation_id);
        v->filled = 0;
        return 1;
    }
    if (!t || v->lent || (!role && !popout && !bar))
        return 0;
    if (!role) {
        role = popout ? POPOUT : BAR;
        t = held(b, v->binding, role);
        pixels = t ? sf_r22_pixels_fill(&b->px, t->allocation_id) : NULL;
        if (!pixels) /* no row in SP2D yet, or no name has come back */
            return 0;
        if (role == POPOUT)
            b->popout.painted = 1;
        else if (v->painted) {
            v->tone++;
            v->repaints--;
        }
        if (role == BAR)
            v->painted = 1;
        bars_paint(pixels, source, role == POPOUT, v->tone, (uint32_t)t->width,
                   (uint32_t)t->height);
        v->filled = (uint8_t)role;
    }
    t = held(b, v->binding, role);
    r = sf_r22_pixels_offer(&b->px, t->allocation_id);
    if (r == SOPHIA_9P_BUSY)
        return 0;
    v->filled = 0;
    if (r == SOPHIA_9P_AGAIN) { /* not usable now: the same picture once it is again */
        if (role == POPOUT)
            b->popout.painted = 0;
        else
            v->painted = 0;
        return 1;
    }
    if (r)
        return fail("a picture could not be offered");
    v->lent = (uint8_t)role;
    return 1;
}

/* 1 if anything was done. */
static int advance(struct bars *b)
{
    const struct sf_r22_client *c = client(b);
    uint32_t i;
    int r = 0;
    for (i = 0; c && i < c->bindings.count && !r; i++) {
        const struct sf_r22_binding *row = &c->bindings.rows[i];
        struct bars_bar *v = row->source ? &b->bar[row->source - 1] : NULL;
        if (!v || row->state != SF_R22_BOUND)
            continue;
        if (v->binding != row->binding_generation && !v->lent && !v->request) {
            memset(v, 0, sizeof(*v));
            if (b->wish == row->source)
                b->wish = 0;
            v->binding = row->binding_generation;
            v->output = row->output_id;
        }
        if (v->binding == row->binding_generation && !v->request && !held(b, v->binding, BAR))
            r = ask_bar(b, v);
    }
    for (i = 0; i < SF_R22_MAX_SOURCES && !r; i++) {
        /* The write of an offer was refused, so no event tells of it. */
        if (b->bar[i].lent && b->px.loans.slots[i].phase == SF_R22_LOAN_FREE)
            r = not_lent(b, i + 1, b->bar[i].lent, b->px.refused == 116) ? -1 : 1;
        if (!r)
            r = show(b, i + 1);
        if (!r)
            r = draw(b, i + 1);
    }
    if (!r && b->popout.allocation && b->popout.closing)
        r = close_popout(b);
    if (!r && b->wish && !b->popout.allocation && !b->popout.request)
        r = ask_popout(b);
    return r;
}

int bars_step(struct bars *b)
{
    const struct sophia_sf_record *e;
    int r = 0;
    if (check_tickets(b))
        return -1;
    while (!sophia_ss_event(b->session, &e) && !(r = event(b, e)))
        if (sophia_ss_consume(b->session))
            return 0; /* the session has ended, and the caller sees why */
    if (r < 0 || fetch(b))
        return -1;
    while ((r = advance(b)) > 0)
        ;
    if (r < 0)
        return sophia_ss_state(b->session) == SOPHIA_SS_READY ? -1 : 0;
    (void)sophia_ss_ack(b->session);
    return 0;
}
