/* Draft shell revision 21: held actions with an opening among them, and a key
 * lease. */
#include "tracker.h"
#include <string.h>

void sf_r21_state_start(struct sf_r21_state *s, const struct sf_r21_limits *limits)
{
    memset(s, 0, sizeof(*s));
    sf_r20_pointer_start(&s->pointer, &limits->base);
    s->limits = *limits;
}

int sf_r21_state_action(struct sf_r21_state *s, const struct sophia_sf_action *a)
{
    struct sophia_sf_action held;
    int status;
    if (!s || !a)
        return -4;
    if (a->kind != SF_R21_ACTION_OPENING) {
        status = sf_r20_pointer_action(&s->pointer, a);
        if (!status && a->kind == 3 && a->event_id == s->opening)
            s->opening = 0;
        return status;
    }
    if (!s->limits.max_named_openings || s->opening || a->target_id || a->target_generation || !a->action_id ||
        a->reason)
        return -1;
    held = *a;
    held.kind = 2;
    status = sf_r20_pointer_action(&s->pointer, &held);
    if (!status)
        s->opening = a->event_id;
    return status;
}

int sf_r21_state_answer(struct sf_r21_state *s, uint64_t event_id, struct sophia_sf_action *action)
{
    int status;
    if (!s || !action)
        return -4;
    status = sf_r20_pointer_answer(&s->pointer, event_id, action);
    if (status == 1 && event_id == s->opening) {
        s->opening = 0;
        action->kind = SF_R21_ACTION_OPENING;
    }
    return status;
}

int sf_r21_state_key_event(struct sf_r21_state *s, const struct sf_r21_key_event *e)
{
    if (!s || !e)
        return -4;
    /* The counter of event ids is that of the pointer events and actions. */
    if (sf_r21_key_event_check(e, &s->limits) || e->header.epoch != s->pointer.connection_epoch ||
        e->grant_content_epoch != s->pointer.content_epoch || e->event_id <= s->pointer.last_event)
        return -1;
    if (e->header.kind == SF_R21_KEY_LEASE_BEGIN) {
        if (s->lease || e->lease <= s->last_lease)
            return -1;
        s->lease = s->last_lease = e->lease;
        s->allocation = e->value.begin.allocation_id;
    } else if (e->lease != s->lease) {
        return -1;
    } else if (e->header.kind == SF_R21_KEY_LEASE_INPUT) {
        if (e->value.input.sequence - 1 != s->input ||
            s->input - s->settled >= SF_R21_MAX_KEY_INPUTS ||
            (e->value.input.repeat && s->repeat > s->settled))
            return -1;
        s->input = e->value.input.sequence;
        if (e->value.input.repeat)
            s->repeat = s->input;
    } else {
        if (e->value.end.last_sequence != s->input)
            return -1;
        s->lease = s->allocation = 0;
        s->settled = s->input;
    }
    s->pointer.last_event = e->event_id;
    return 0;
}

int sf_r21_state_holds_keys(const struct sf_r21_state *s, uint64_t allocation_id)
{
    return s && s->lease && s->allocation == allocation_id;
}

int sf_r21_state_key_ack(struct sf_r21_state *s, uint64_t transaction, uint64_t submission,
                         struct sf_r21_key_ack *ack)
{
    return sf_r21_state_key_ack_through(s, transaction, submission, UINT64_MAX, ack);
}

int sf_r21_state_key_ack_through(struct sf_r21_state *s, uint64_t transaction,
                                 uint64_t submission, uint64_t taken, struct sf_r21_key_ack *ack)
{
    if (!s || !transaction || !submission || !ack)
        return -4;
    if (taken > s->input)
        taken = s->input;
    if (!s->lease || taken <= s->settled)
        return 0;
    memset(ack, 0, sizeof(*ack));
    ack->header.kind = SF_R21_KEY_LEASE_ACK;
    ack->header.epoch = s->pointer.connection_epoch;
    ack->header.submission = submission;
    ack->transaction = transaction;
    ack->grant_content_epoch = s->pointer.content_epoch;
    ack->lease = s->lease;
    ack->sequence = s->settled = taken;
    return 1;
}
