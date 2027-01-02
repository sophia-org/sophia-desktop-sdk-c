#ifndef SOPHIA_R22_INPUT_H
#define SOPHIA_R22_INPUT_H
/* Draft shell revision 22: Action, the pointer records of TARGET_POINTER and their two acks,
 * the names of NAMED_OPENINGS, and the key lease of POPOUT_KEYS with its ack. Pure state over
 * that of revision 21, which is one for the connection: event ids, hover, a press, the three
 * pointer sequences and that of the keys run across all outputs. Private like selection.h. */
#include "../r21/tracker.h"
#include "streams.h"

/* SDK-owned fields. */
struct sf_r22_input {
    struct sf_r21_state state;
    struct sf_r21_numbers names; /* of every list that was sent */
    struct sf_r20_pointer pointer; /* the last pointer record */
    struct sf_r21_key_event key;   /* the last of a key lease: its text is that of the event */
    uint64_t taken;   /* the highest key input that the caller has taken */
    uint64_t opening; /* the last opening answered with 1 and not claimed, or 0 */
    /* The last Actions of kind 1 that were answered as consumed, and not activated yet. */
    struct sophia_sf_action consumed[SF_R20_MAX_ACTIONS];
    uint32_t consumed_count;
};

/* Takes the decoded Limits. What an extension grants is 0 there if it was not selected. */
void sf_r22_input_init(struct sf_r22_input *, const struct sf_r22_limits *);
/* Is this the kind of an Action, a pointer record or an event of a key lease? */
int sf_r22_input_kind(uint16_t kind);
/* One of those, envelope included, in journal order. Returns 0, or -1 if Session may not send
 * it: then the connection must end. Besides the rules of revision 20, a place may not name an
 * allocation that was never granted, a held one with another output or a later generation, or
 * a candidate that was never sent. Input for an allocation that has ended can cross, and is
 * answered like any other. Hover leaves one output before it enters another. An opening names
 * a number that was sent, though perhaps not in the last list. A key lease is for a popout. */
int sf_r22_input_event(struct sf_r22_input *, const struct sf_r22_client *,
                       const struct sf_r22_streams *, const void *src, size_t bytes);

/* Each writes one record with submission 0 and a transaction of the connection's series. They
 * wait for no file, event or read. Returns 0, -1 if there is nothing to answer, or -4 for a
 * bad argument.
 *
 * Disposition 1 is consumed and 2 stale. An Action is held until it is answered or cancelled. */
int sf_r22_input_answer(struct sf_r22_input *, struct sf_r22_streams *, uint64_t event_id,
                        uint16_t disposition, void *out, size_t room, size_t *written);
/* An IndicatorActivate for a consumed Action on an indicator: target_id is the indicator.
 * Once for each, after its answer. Session refuses it as stale after the Action's deadline.
 * `snapshot_generation` is that of the Indicators which the caller has read. */
int sf_r22_input_activate(struct sf_r22_input *, struct sf_r22_streams *, uint64_t event_id,
                          uint64_t snapshot_generation, void *out, size_t room, size_t *written);
/* NamedOpenings with these names, the whole list. -4 is also a list that is not valid, or
 * Limits without openings. */
int sf_r22_input_names(struct sf_r22_input *, struct sf_r22_streams *, const char *const *names,
                       size_t count, void *out, size_t room, size_t *written);
/* Every pointer record of one kind so far. Call until -1. */
int sf_r22_input_ack(struct sf_r22_input *, struct sf_r22_streams *, void *out, size_t room,
                     size_t *written);
/* Every key input up to `taken`. */
int sf_r22_input_key_ack(struct sf_r22_input *, struct sf_r22_streams *, void *out, size_t room,
                         size_t *written);
#endif
