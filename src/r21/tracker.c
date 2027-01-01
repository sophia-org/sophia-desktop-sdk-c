/* Draft shell revision 21: held actions with an opening among them. */
#include "tracker.h"
#include <string.h>

void sf_r21_state_start(struct sf_r21_state *s, const struct sf_r21_limits *limits)
{
    memset(s, 0, sizeof(*s));
    sf_r20_pointer_start(&s->pointer, &limits->base);
    s->openings = limits->max_named_openings != 0;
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
    if (!s->openings || s->opening || a->target_id || a->target_generation || !a->action_id ||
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
