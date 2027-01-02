#ifndef SOPHIA_R21_TRACKER_H
#define SOPHIA_R21_TRACKER_H
/* What a client keeps of pointer events, held actions, an opening and a key
 * lease at draft shell revision 21. Private like selection.h: the client of
 * revision 22 uses it. */
#include "key_lease.h"
#include "openings.h"

/* Session sends no input while this many are unacknowledged. */
#define SF_R21_MAX_KEY_INPUTS 32u

/* The revision 20 tracker and its rules, with one pending opening and one key
 * lease at most. That
 * tracker holds the opening as a dismissal, which also takes a place and an
 * event id and is not about the pointer. */
struct sf_r21_state {
    struct sf_r20_pointer_state pointer;
    struct sf_r21_limits limits;
    uint64_t opening;           /* the event id of the pending opening, or 0 */
    uint64_t lease, last_lease; /* the held one, or 0, and the newest */
    uint64_t allocation;        /* the id that the held lease belongs to */
    /* The highest input sequences of the connection, across leases: received,
     * acknowledged or settled by the end of a lease, and a repeat. */
    uint64_t input, settled, repeat;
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
/* Every key lease event goes through this, in journal order with the rest. -1 is
 * a record Session may not send: close the connection. The state is then as
 * before. */
int sf_r21_state_key_event(struct sf_r21_state *state, const struct sf_r21_key_event *event);
/* 1 if the popout with this allocation id holds the keys. A resize raises the
 * generation and keeps both the id and the lease. */
int sf_r21_state_holds_keys(const struct sf_r21_state *state, uint64_t allocation_id);
/* 1 and an ack for every input so far, or 0 when none is owed. It counts as
 * sent: keep it until it is. The end of a lease settles its inputs. */
int sf_r21_state_key_ack(struct sf_r21_state *state, uint64_t transaction, uint64_t submission,
                         struct sf_r21_key_ack *ack);
/* The same for the inputs up to `taken` only. */
int sf_r21_state_key_ack_through(struct sf_r21_state *state, uint64_t transaction,
                                 uint64_t submission, uint64_t taken, struct sf_r21_key_ack *ack);
#endif
