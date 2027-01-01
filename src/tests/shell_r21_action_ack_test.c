/* Draft revision 21 ActionAck and its match with a pending opening, against
 * rows shared with the Rust SDK that neither codec wrote. */
#include "../r21/openings.c"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

enum { ROOM = ACTION_BYTES + 20 };

static size_t unhex(const char *s, uint8_t *b)
{
    size_t n = 0;
    unsigned v;
    for (; sscanf(s, "%2x", &v) == 1; s += 2) {
        assert(n < ROOM);
        b[n++] = (uint8_t)v;
    }
    assert(!*s);
    return n;
}

/* Only the field that the codec reads. */
static struct sf_r21_limits limits(uint64_t extensions)
{
    struct sf_r21_limits v;
    memset(&v, 0, sizeof(v));
    v.max_named_openings = extensions & SF_R21_OPENINGS ? 8 : 0;
    return v;
}

static void ack_row(const char *name, const uint8_t *b, size_t n, uint64_t extensions, int accept)
{
    const struct sf_r21_limits with = limits(extensions);
    uint8_t again[ACTION_BYTES];
    struct sophia_sf_record v, before, old;
    size_t m = 77;
    int opening;
    memset(&v, 0xa5, sizeof(v));
    before = v;
    if (sf_r21_action_ack_decode(b, n, &with, &v) != (accept ? 0 : -1)) {
        fprintf(stderr, "ack %s\n", name);
        abort();
    }
    if (!accept) {
        assert(!memcmp(&v, &before, sizeof(v)) && sophia_sf_decode(b, n, &old));
        return;
    }
    assert(sf_r21_action_ack_encode(again, sizeof(again) - 1, &with, &v, &m) && m == 77);
    assert(!sf_r21_action_ack_encode(again, sizeof(again), &with, &v, &m) && m == n);
    assert(!memcmp(again, b, n));
    /* Earlier revisions keep their rule: an action id needs a target. */
    opening = !v.value.action_ack.target_id && v.value.action_ack.action_id;
    assert((sophia_sf_decode(b, n, &old) != 0) == opening);
    assert((sophia_sf_encode(again, sizeof(again), &v, &m) != 0) == opening);
}

/* Checks every row. Leaves the opening's ack and its pending Action. */
static void table(uint8_t *good, struct sophia_sf_record *pending)
{
    const struct sf_r21_limits with = limits(SF_R21_OPENINGS);
    FILE *f = fopen("src/tests/shell_r21_action_acks.tsv", "r");
    static char line[1024], data[512], other[512];
    char kind[16], name[64], golden[64], result[16];
    int acks[2] = {0}, receipts[2] = {0};
    unsigned long long extensions;
    assert(f);
    while (fgets(line, sizeof(line), f)) {
        uint8_t b[ROOM], p[ROOM];
        size_t n;
        if (line[0] == '#')
            continue;
        assert(sscanf(line, "%15s %63s %63s %llx %15s %511s %511s", kind, name, golden, &extensions,
                      result, data, other) == 7);
        n = unhex(data, b);
        if (!strcmp(kind, "ack")) {
            int accept = !strcmp(result, "accept");
            assert(accept || !strcmp(result, "refuse"));
            acks[accept]++;
            ack_row(name, b, n, extensions, accept);
            if (!strcmp(name, "opening-0100"))
                memcpy(good, b, ACTION_BYTES);
        } else {
            struct sophia_sf_record a, action;
            int match = !strcmp(result, "match");
            assert(!strcmp(kind, "receipt") && (match || !strcmp(result, "ignore")));
            receipts[match]++;
            assert(!sf_r21_action_ack_decode(b, n, &with, &a));
            assert(!sf_r21_action_decode(p, unhex(other, p), &with, &action));
            if (sf_r21_answers_opening(&a.value.action_ack, &action.value.action) != match) {
                fprintf(stderr, "receipt %s\n", name);
                abort();
            }
            if (!strcmp(name, "consumed"))
                *pending = action;
        }
    }
    fclose(f);
    assert(acks[0] == 49 && acks[1] == 44);
    assert(receipts[0] == 20 && receipts[1] == 3);
}

int main(void)
{
    const struct sf_r21_limits with = limits(SF_R21_OPENINGS),
                               without = limits(SF_R21_EXTENSIONS & ~SF_R21_OPENINGS);
    struct sophia_sf_record pending, good, r;
    const struct sophia_sf_action_ack *v = &good.value.action_ack;
    uint8_t bytes[ROOM] = {0}, b[ROOM], dst[ACTION_BYTES];
    size_t n, m = 77;
    uint16_t kind;
    table(bytes, &pending);

    /* Values named by hand, so that two swapped fields cannot cancel out. */
    assert(!sf_r21_action_ack_decode(bytes, ACTION_BYTES, &with, &good));
    assert(good.header.epoch == 17 && good.header.submission == 9 && v->transaction == 70 &&
           v->event_id == 40 && v->disposition == 1 && !v->target_id && !v->target_generation &&
           v->action_id == 1 && v->output_id == 10 && v->output_generation == 11 &&
           v->candidate_generation == 12 && v->presentation_epoch == 13 &&
           v->interaction_generation == 14 && v->allocation_id == 15 &&
           v->allocation_generation == 16);

    memset(dst, 0xa5, sizeof(dst));
#define REFUSED_EDIT(change)                                                                       \
    do {                                                                                           \
        r = good;                                                                                  \
        change;                                                                                    \
        assert(sf_r21_action_ack_encode(dst, sizeof(dst), &with, &r, &m) == -1);                   \
        assert(m == 77 && dst[0] == 0xa5);                                                         \
    } while (0)
    REFUSED_EDIT(r.value.action_ack.target_id = 1);
    REFUSED_EDIT(r.value.action_ack.target_generation = 1);
    REFUSED_EDIT(r.value.action_ack.disposition = 0);
    REFUSED_EDIT(r.value.action_ack.disposition = 3);
    REFUSED_EDIT(r.value.action_ack.event_id = 0);
    REFUSED_EDIT(r.value.action_ack.grant_content_epoch = 0);
    REFUSED_EDIT(r.header.kind = SOPHIA_SF_ACTION);
#undef REFUSED_EDIT
    /* Every other extension together does not allow it. */
    assert(sf_r21_action_ack_encode(dst, sizeof(dst), &without, &good, &m) == -1);
    assert(sf_r21_action_ack_encode(NULL, sizeof(dst), &with, &good, &m) == -4);
    assert(sf_r21_action_ack_encode(dst, sizeof(dst), NULL, &good, &m) == -4);
    assert(sf_r21_action_ack_encode(dst, sizeof(dst), &with, NULL, &m) == -4);
    assert(sf_r21_action_ack_encode(dst, sizeof(dst), &with, &good, NULL) == -4);
    assert(sf_r21_action_ack_decode(NULL, ACTION_BYTES, &with, &r) == -4);
    assert(sf_r21_action_ack_decode(bytes, ACTION_BYTES, NULL, &r) == -4);
    assert(sf_r21_action_ack_decode(bytes, ACTION_BYTES, &with, NULL) == -4);
    assert(m == 77 && dst[0] == 0xa5);

    for (n = 0; n <= ROOM; n++) {
        if (n == ACTION_BYTES)
            continue;
        memcpy(b, bytes, sizeof(b));
        assert(sf_r21_action_ack_decode(b, n, &with, &r) == -1);
        sf_put(b, n, 4);
        assert(sf_r21_action_ack_decode(b, n, &with, &r) == -1);
    }
    /* Only an opening is answered here, whatever its fields. */
    for (kind = 0; kind < 8; kind++) {
        r = pending;
        r.value.action.kind = kind;
        assert(sf_r21_answers_opening(v, &r.value.action) == (kind == SF_R21_ACTION_OPENING));
    }
    assert(!sf_r21_answers_opening(NULL, &pending.value.action) && !sf_r21_answers_opening(v, NULL));
    puts("shell revision 21 action ack: 93 acks, 23 receipts, refusals: ok");
    return 0;
}
