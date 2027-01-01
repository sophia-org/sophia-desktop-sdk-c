/* Draft revision 21 NamedOpenings, Action and the rule for numbers, against
 * rows shared with the Rust SDK that neither codec wrote. */
#include "../r21/openings.c"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

enum { ROOM = SF_R21_LIST_BYTES + 64 };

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

/* Only the fields that the codec reads. */
static struct sf_r21_limits limits(uint64_t extensions, int press)
{
    struct sf_r21_limits v;
    memset(&v, 0, sizeof(v));
    v.max_named_openings = extensions & SF_R21_OPENINGS ? 8 : 0;
    v.base.press_granted = (uint16_t)press;
    return v;
}

static void list_row(const char *name, const uint8_t *b, size_t n, uint64_t extensions, int accept)
{
    uint8_t again[SF_R21_LIST_BYTES];
    struct sf_r21_openings v, before;
    size_t m = 77;
    memset(&v, 0xa5, sizeof(v));
    before = v;
    if (sf_r21_openings_decode(b, n, extensions, &v) != (accept ? 0 : -1)) {
        fprintf(stderr, "list %s\n", name);
        abort();
    }
    if (!accept) {
        assert(!memcmp(&v, &before, sizeof(v)));
        return;
    }
    memset(again, 0xa5, sizeof(again));
    assert(sf_r21_openings_encode(again, sizeof(again) - 1, extensions, &v, &m) == -4);
    assert(m == 77 && again[0] == 0xa5);
    assert(!sf_r21_openings_encode(again, sizeof(again), extensions, &v, &m) && m == n);
    assert(!memcmp(again, b, n));
}

static void action_row(const char *name, const uint8_t *b, size_t n, uint64_t extensions, int press,
                       int accept)
{
    const struct sf_r21_limits with = limits(extensions, press);
    uint8_t again[ACTION_BYTES];
    struct sophia_sf_record v, before;
    size_t m = 77;
    memset(&v, 0xa5, sizeof(v));
    before = v;
    if (sf_r21_action_decode(b, n, &with, &v) != (accept ? 0 : -1)) {
        fprintf(stderr, "action %s\n", name);
        abort();
    }
    if (!accept) {
        assert(!memcmp(&v, &before, sizeof(v)));
        return;
    }
    assert(sf_r21_action_encode(again, sizeof(again) - 1, &with, &v, &m) && m == 77);
    assert(!sf_r21_action_encode(again, sizeof(again), &with, &v, &m) && m == n);
    assert(!memcmp(again, b, n));
}

/* The lists of one connection. The result is for the last one. */
static void numbers_row(const char *name, char *data, int accept)
{
    struct sf_r21_numbers state, before;
    char *next;
    memset(&state, 0, sizeof(state));
    for (; data; data = next) {
        struct sf_r21_openings list;
        int used, status;
        memset(&list, 0, sizeof(list));
        next = strchr(data, ';');
        if (next)
            *next++ = 0;
        while (*data && *data != '-') {
            unsigned long long number;
            assert(list.count < SF_R21_MAX_OPENINGS);
            assert(sscanf(data, "%32[a-z]=%llu%n", list.entries[list.count].name, &number, &used) ==
                   2);
            list.entries[list.count++].number = number;
            data += used;
            data += *data == ',';
        }
        before = state;
        status = sf_r21_numbers_accept(&state, &list);
        if (status != (next || accept ? 0 : -1)) {
            fprintf(stderr, "numbers %s\n", name);
            abort();
        }
        assert(!status || !memcmp(&state, &before, sizeof(state)));
    }
}

/* Checks every row, or with `wanted` leaves that row's record in `found`. */
static size_t table(const char *wanted_kind, const char *wanted, uint8_t *found)
{
    FILE *f = fopen("src/tests/shell_r21_openings.tsv", "r");
    static char line[2048], data[2048];
    char kind[16], name[64], golden[64], result[16];
    int press, lists[2] = {0}, actions[2] = {0}, numbers[2] = {0};
    unsigned long long extensions;
    assert(f);
    while (fgets(line, sizeof(line), f)) {
        uint8_t b[ROOM];
        int accept;
        if (line[0] == '#')
            continue;
        assert(sscanf(line, "%15s %63s %63s %llx %d %15s %2047s", kind, name, golden, &extensions,
                      &press, result, data) == 7);
        accept = !strcmp(result, "accept");
        assert(accept || !strcmp(result, "refuse"));
        if (wanted) {
            if (!strcmp(kind, wanted_kind) && !strcmp(name, wanted)) {
                fclose(f);
                return unhex(data, found);
            }
        } else if (!strcmp(kind, "list")) {
            lists[accept]++;
            list_row(name, b, unhex(data, b), extensions, accept);
        } else if (!strcmp(kind, "action")) {
            actions[accept]++;
            action_row(name, b, unhex(data, b), extensions, press, accept);
        } else {
            assert(!strcmp(kind, "numbers"));
            numbers[accept]++;
            numbers_row(name, data, accept);
        }
    }
    fclose(f);
    assert(!wanted);
    assert(lists[0] == 63 && lists[1] == 20 && actions[0] == 45 && actions[1] == 17);
    assert(numbers[0] == 11 && numbers[1] == 12);
    return 0;
}

/* Values named by hand, so that two swapped fields cannot cancel out. */
static void fields(const struct sf_r21_openings *list, const struct sophia_sf_action *v)
{
    assert(list->header.epoch == 17 && list->header.submission == 9 && list->transaction == 70 &&
           list->grant_content_epoch == 3 && list->count == 2);
    assert(list->entries[0].number == 1 && !strcmp(list->entries[0].name, "calendar") &&
           list->entries[1].number == 2 && !strcmp(list->entries[1].name, "volume"));
    assert(v->kind == 5 && !v->reason && v->action_id == 1 && v->event_id == 40 && !v->target_id &&
           !v->target_generation && v->output_id == 10 && v->output_generation == 11 &&
           v->candidate_generation == 12 && v->presentation_epoch == 13 &&
           v->interaction_generation == 14 && v->allocation_id == 15 &&
           v->allocation_generation == 16);
}

static void refusals(const struct sf_r21_openings *list, const struct sophia_sf_record *opening)
{
    const struct sf_r21_limits with = limits(SF_R21_OPENINGS, 0), without = limits(SF_R21_KEYS, 0);
    struct sf_r21_openings v;
    struct sophia_sf_record r;
    struct sf_r21_numbers state = {0};
    uint8_t dst[SF_R21_LIST_BYTES];
    size_t m = 77, i;
    memset(dst, 0xa5, sizeof(dst));
#define REFUSED(change)                                                                            \
    do {                                                                                           \
        v = *list;                                                                                 \
        change;                                                                                    \
        assert(sf_r21_openings_encode(dst, sizeof(dst), SF_R21_OPENINGS, &v, &m) == -1);           \
        assert(m == 77 && dst[0] == 0xa5);                                                         \
    } while (0)
    REFUSED(strcpy(v.entries[1].name, "calendar"));
    REFUSED(v.entries[1].number = 1);
    REFUSED(v.entries[0].number = 0);
    REFUSED(v.entries[0].name[0] = 0);
    REFUSED(memset(v.entries[0].name, 'a', sizeof(v.entries[0].name)));
    REFUSED(strcpy(v.entries[0].name, "a/b"));
    REFUSED(v.count = 9);
    REFUSED(v.header.submission = 0);
    REFUSED(v.header.sequence = 1);
    REFUSED(v.header.kind = SF_R20_POINTER_ACK);
    REFUSED(v.grant_content_epoch = 0);
#undef REFUSED
    assert(sf_r21_openings_encode(dst, sizeof(dst), 0, list, &m) == -1);
    assert(sf_r21_openings_encode(dst, sizeof(dst), SF_R21_OPENINGS | UINT64_C(1) << 34, list,
                                  &m) == -4);
#define REFUSED(change)                                                                            \
    do {                                                                                           \
        r = *opening;                                                                              \
        change;                                                                                    \
        assert(sf_r21_action_encode(dst, sizeof(dst), &with, &r, &m) == -1);                       \
        assert(m == 77 && dst[0] == 0xa5);                                                         \
    } while (0)
    REFUSED(r.value.action.action_id = 0);
    REFUSED(r.value.action.target_id = 1);
    REFUSED(r.value.action.target_generation = 1);
    REFUSED(r.value.action.reason = 1);
    REFUSED(r.value.action.event_id = 0);
    REFUSED(r.value.action.kind = 6);
    REFUSED(r.header.kind = SOPHIA_SF_ACTION_ACK);
#undef REFUSED
    assert(sf_r21_action_encode(dst, sizeof(dst), &without, opening, &m) == -1);

    assert(sf_r21_openings_encode(NULL, sizeof(dst), SF_R21_OPENINGS, list, &m) == -4);
    assert(sf_r21_openings_encode(dst, sizeof(dst), SF_R21_OPENINGS, NULL, &m) == -4);
    assert(sf_r21_openings_encode(dst, sizeof(dst), SF_R21_OPENINGS, list, NULL) == -4);
    assert(sf_r21_openings_decode(NULL, sizeof(dst), SF_R21_OPENINGS, &v) == -4);
    assert(sf_r21_openings_decode(dst, sizeof(dst), SF_R21_OPENINGS, NULL) == -4);
    assert(sf_r21_numbers_accept(NULL, list) == -4 && sf_r21_numbers_accept(&state, NULL) == -4);
    assert(sf_r21_action_encode(NULL, sizeof(dst), &with, opening, &m) == -4);
    assert(sf_r21_action_encode(dst, sizeof(dst), NULL, opening, &m) == -4);
    assert(sf_r21_action_encode(dst, sizeof(dst), &with, NULL, &m) == -4);
    assert(sf_r21_action_encode(dst, sizeof(dst), &with, opening, NULL) == -4);
    assert(sf_r21_action_decode(NULL, ACTION_BYTES, &with, &r) == -4);
    assert(sf_r21_action_decode(dst, ACTION_BYTES, NULL, &r) == -4);
    assert(sf_r21_action_decode(dst, ACTION_BYTES, &with, NULL) == -4);
    assert(m == 77 && dst[0] == 0xa5);

    /* Every other size, with the right length field and with its own. */
    for (i = 0; i < 2; i++) {
        uint8_t good[ROOM] = {0}, b[ROOM];
        size_t size = i ? table("action", "opening-0100", good) : table("list", "one", good), n;
        for (n = 0; n <= ROOM; n++) {
            int own;
            if (n == size)
                continue;
            for (own = 0; own < 2; own++) {
                memcpy(b, good, sizeof(b));
                sf_put(b, own ? n : size, 4);
                assert((i ? sf_r21_action_decode(b, n, &with, &r)
                          : sf_r21_openings_decode(b, n, SF_R21_OPENINGS, &v)) == -1);
            }
        }
    }
}

int main(void)
{
    uint8_t list[ROOM], action[ROOM];
    const struct sf_r21_limits with = limits(SF_R21_OPENINGS, 0);
    struct sf_r21_openings v;
    struct sophia_sf_record r, old;
    size_t n;
    table(NULL, NULL, NULL);
    n = table("list", "two-0100", list);
    assert(!sf_r21_openings_decode(list, n, SF_R21_OPENINGS, &v));
    /* The older codecs have neither the record nor the kind. */
    assert(sophia_sf_decode(list, n, &old));
    n = table("action", "opening-0100", action);
    assert(!sf_r21_action_decode(action, n, &with, &r));
    assert(sophia_sf_decode(action, n, &old) == -1);
    assert(sf_r20_action_decode(action, n, &with.base, &old) == -1);
    fields(&v, &r.value.action);
    refusals(&v, &r);
    puts("shell revision 21: 83 lists, 62 actions, 23 number rows, refusals: ok");
    return 0;
}
