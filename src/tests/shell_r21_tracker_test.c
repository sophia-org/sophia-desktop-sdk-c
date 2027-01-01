/* Pointer state and an opening on one connection of draft shell revision 21,
 * from the traces that both SDKs share. */
#include "../r21/tracker.c"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

static const struct sf_r20_place A = {11, 12, 13, 14, 15, 16, 17, 18, 19, 20};
static const struct sf_r20_place B = {11, 12, 13, 14, 15, 16, 17, 28, 19, 20};

static struct sf_r21_limits limits(uint64_t extensions, unsigned places)
{
    const uint16_t pointer = (extensions & SF_R20_POINTER) != 0;
    struct sf_r21_limits v;
    memset(&v, 0, sizeof(v));
    v.base.base.grant_connection_epoch = 7;
    v.base.base.grant_content_epoch = 8;
    v.base.base.max_pending_actions = places;
    v.base.hover_granted = v.base.press_granted = v.base.drag_granted = pointer;
    v.base.drag_axis_steps = pointer ? 256 : 0;
    v.base.drag_max_rate_millihz = pointer ? 60000 : 0;
    v.max_named_openings = extensions & SF_R21_OPENINGS ? 8 : 0;
    v.opening_list_interval_ms = extensions & SF_R21_OPENINGS ? 1000 : 0;
    return v;
}

/* The action that a letter of the table stands for. */
static struct sophia_sf_action action(char letter, uint64_t id)
{
    struct sophia_sf_action v;
    memset(&v, 0, sizeof(v));
    v.transaction = 3;
    v.grant_connection_epoch = 7;
    v.grant_content_epoch = 8;
    v.output_id = 11;
    v.output_generation = 12;
    v.candidate_generation = 13;
    v.presentation_epoch = 14;
    v.interaction_generation = 15;
    v.allocation_id = 16;
    v.allocation_generation = 17;
    v.event_id = id;
    if (letter == 'o' || letter == 'O') {
        v.kind = 5;
        v.action_id = letter == 'o' ? 1 : 2;
    } else if (letter == 'd') {
        v.kind = 2;
    } else {
        assert(strchr("cCs", letter));
        v.kind = letter == 's' ? 4 : 1;
        v.target_id = letter == 'C' ? 28 : 18;
        v.target_generation = 19;
        v.action_id = 20;
    }
    return v;
}

/* One connection: what the client keeps and what Session counts. */
struct trace {
    struct sf_r21_state state;
    uint64_t press_id, sequences[3];
};

static int pointer(struct trace *t, char letter, uint64_t id)
{
    struct trace next = *t;
    struct sf_r20_pointer r;
    int status;
    memset(&r, 0, sizeof(r));
    r.header.epoch = 7;
    r.header.sequence = 5;
    r.transaction = 3;
    r.grant_content_epoch = 8;
    r.event_id = id;
    switch (letter) {
    case 'h':
    case 'H':
        r.header.kind = SF_R20_POINTER_HOVER;
        r.value.hover.place = letter == 'h' ? A : B;
        r.value.hover.state = 1;
        r.value.hover.sequence = ++next.sequences[0];
        break;
    case 'n':
        r.header.kind = SF_R20_POINTER_HOVER;
        r.value.hover.state = 2;
        r.value.hover.reason = 1;
        r.value.hover.sequence = ++next.sequences[0];
        break;
    case 'p':
        r.header.kind = SF_R20_POINTER_PRESS;
        r.value.press.place = A;
        r.value.press.press_id = ++next.press_id;
        break;
    case 'e':
        r.header.kind = SF_R20_POINTER_PRESS_END;
        r.value.press_end.press_id = next.press_id;
        r.value.press_end.outcome = 1;
        break;
    case 'g':
    case 'G':
        r.header.kind = SF_R20_POINTER_DRAG;
        r.value.drag.press_id = next.press_id;
        r.value.drag.x = 9;
        r.value.drag.final = letter == 'g';
        r.value.drag.sequence = ++next.sequences[1];
        break;
    default:
        assert(letter == 't');
        r.header.kind = SF_R20_POINTER_STEPS;
        r.value.steps.place = A;
        r.value.steps.vertical = 1;
        r.value.steps.sequence = ++next.sequences[2];
    }
    status = sf_r20_pointer_event(&next.state.pointer, &r);
    if (!status)
        *t = next;
    else /* A refusal changes nothing. */
        assert(!memcmp(&next.state, &t->state, sizeof(t->state)));
    return status;
}

/* Everything of the pointer, and nothing of the held actions or event ids. */
static int same_pointer(const struct sf_r20_pointer_state *a, const struct sf_r20_pointer_state *b)
{
    return a->hovering == b->hovering && a->pressed == b->pressed && a->drag == b->drag &&
           a->last_press == b->last_press && !memcmp(&a->hover, &b->hover, sizeof(a->hover)) &&
           !memcmp(&a->press, &b->press, sizeof(a->press)) &&
           !memcmp(a->received, b->received, sizeof(a->received));
}

static int step(struct trace *t, const char *text)
{
    const struct sf_r21_state before = t->state;
    struct sophia_sf_action got, want;
    struct sf_r20_pointer ack;
    unsigned long long id;
    int used, status, expected;
    const char letter = *text;
    assert(sscanf(text + 1, "%llu%n", &id, &used) == 1);
    text += 1 + used;
    if (*text == '=') {
        text++;
        if (letter == 'k') {
            status = sf_r20_pointer_ack(&t->state.pointer, 4, 6, &ack);
            if (*text == '-' ? status : status != 1 || ack.value.ack.kind != *text - '0')
                return -1;
        } else {
            assert(letter == 'a');
            status = sf_r21_state_answer(&t->state, id, &got);
            if (*text == '-') {
                if (status)
                    return -1;
            } else {
                want = action(*text, id);
                if (status != 1 || memcmp(&got, &want, sizeof(got)))
                    return -1;
            }
        }
        if (*text == '-' && memcmp(&t->state, &before, sizeof(before)))
            return -1;
        return same_pointer(&t->state.pointer, &before.pointer) ? 0 : -1;
    }
    expected = text[strlen(text) - 1];
    assert(strchr("+!~", expected));
    expected = expected == '+' ? 0 : expected == '!' ? -1 : SF_R20_ANSWERED;
    if (strchr("hHnpegGt", letter))
        return pointer(t, letter, id) == expected ? 0 : -1;
    if (letter == 'x') {
        want = action(*text, id);
        want.kind = 3;
        want.reason = 8;
    } else {
        want = action(letter, id);
    }
    if (sf_r21_state_action(&t->state, &want) != expected)
        return -1;
    if (expected && memcmp(&t->state, &before, sizeof(before)))
        return -1;
    return same_pointer(&t->state.pointer, &before.pointer) ? 0 : -1;
}

static char name(int set, const struct sf_r20_place *p)
{
    if (!set)
        return '-';
    assert(!memcmp(p, &A, sizeof(A)) || !memcmp(p, &B, sizeof(B)));
    return p->target_id == 18 ? 'A' : 'B';
}

static void traces(void)
{
    FILE *f = fopen("src/tests/shell_r21_traces.tsv", "r");
    char line[512], title[64], script[256], end[8], *at;
    unsigned long long extensions;
    unsigned places, rows = 0, steps = 0;
    assert(f);
    while (fgets(line, sizeof(line), f)) {
        struct trace t;
        struct sf_r21_limits with;
        if (line[0] == '#')
            continue;
        assert(sscanf(line, "%63s %llx %u\t%255[^\t]\t%7s", title, &extensions, &places, script,
                      end) == 5);
        with = limits(extensions, places);
        memset(&t, 0, sizeof(t));
        sf_r21_state_start(&t.state, &with);
        for (at = strtok(script, " "); at; at = strtok(NULL, " ")) {
            steps++;
            if (step(&t, at)) {
                fprintf(stderr, "trace %s, step %s\n", title, at);
                abort();
            }
        }
        assert(name(t.state.pointer.hovering, &t.state.pointer.hover) == end[0] &&
               name(t.state.pointer.pressed, &t.state.pointer.press) == end[1]);
        rows++;
    }
    fclose(f);
    assert(rows == 47 && steps == 247);
}

static void shape(void)
{
    const struct sf_r21_limits with = limits(SF_R20_POINTER | SF_R21_OPENINGS, 4);
    struct sf_r21_state s, before;
    struct sf_r20_pointer_state old;
    struct sophia_sf_action v;
    sf_r21_state_start(&s, &with);
    before = s;
#define REFUSED(change)                                                                            \
    do {                                                                                           \
        v = action('o', 1);                                                                        \
        change;                                                                                    \
        assert(sf_r21_state_action(&s, &v) == -1 && !memcmp(&s, &before, sizeof(s)));              \
    } while (0)
    REFUSED(v.target_id = 18);
    REFUSED(v.target_generation = 19);
    REFUSED(v.action_id = 0);
    REFUSED(v.reason = 1);
    REFUSED(v.event_id = 0);
    REFUSED(v.grant_connection_epoch = 6);
    REFUSED(v.grant_content_epoch = 6);
#undef REFUSED
    v = action('o', 1);
    assert(sf_r21_state_action(NULL, &v) == -4 && sf_r21_state_action(&s, NULL) == -4);
    assert(sf_r21_state_answer(NULL, 1, &v) == -4 && sf_r21_state_answer(&s, 1, NULL) == -4);
    assert(!sf_r21_state_action(&s, &v));
    /* Revision 20 has no such kind, whatever it holds. */
    sf_r20_pointer_start(&old, &with.base);
    assert(sf_r20_pointer_action(&old, &v) == -1);
    v = action('c', 1);
    assert(!sf_r20_pointer_action(&old, &v));
    v = action('o', 2);
    assert(sf_r20_pointer_action(&old, &v) == -1);
}

int main(void)
{
    traces();
    shape();
    puts("shell revision 21 tracker: 47 traces, 247 steps: ok");
    return 0;
}
