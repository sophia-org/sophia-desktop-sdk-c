#ifndef SOPHIA_R21_TRACKER_H
#define SOPHIA_R21_TRACKER_H
/* What a client keeps of pointer events and held actions at draft shell
 * revision 21, when it may also be asked for an opening. Private like
 * selection.h: no client uses it. */
#include "openings.h"

/* The revision 20 tracker and its rules, with one pending opening at most. That
 * tracker holds the opening as a dismissal, which also takes a place and an
 * event id and is not about the pointer. */
struct sf_r21_state {
    struct sf_r20_pointer_state pointer;
    uint64_t opening; /* the event id of the pending opening, or 0 */
    uint16_t openings;
};
void sf_r21_state_start(struct sf_r21_state *state, const struct sf_r21_limits *limits);
/* Pass pointer events to sf_r20_pointer_event and take acks from
 * sf_r20_pointer_ack, both with `pointer`. Pass every Action and answer here.
 *
 * As sf_r20_pointer_action. An opening, kind 5, needs no hover and changes
 * neither hover nor press. -1 is also an opening without NAMED_OPENINGS, or a
 * second one while the first is neither answered nor cancelled. */
int sf_r21_state_action(struct sf_r21_state *state, const struct sophia_sf_action *action);
/* As sf_r20_pointer_answer, also for an opening. */
int sf_r21_state_answer(struct sf_r21_state *state, uint64_t event_id,
                        struct sophia_sf_action *action);
#endif
