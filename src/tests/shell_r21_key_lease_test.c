/* The key lease records of draft shell revision 21, against rows shared with
 * the Rust SDK that neither codec wrote. */
#include "../r21/key_lease.c"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

enum { ROOM = 400, RECORDS = 4 };
static const char *const names[RECORDS] = {"begin", "input", "end", "ack"};

/* The accepted row of each record with only POPOUT_KEYS. */
static struct {
    uint8_t b[ROOM];
    size_t n;
} good[RECORDS];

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
static struct sf_r21_limits limits(uint64_t extensions, int granted)
{
    struct sf_r21_limits v;
    memset(&v, 0, sizeof(v));
    v.max_named_openings = extensions & SF_R21_OPENINGS ? 8 : 0;
    v.keys_granted = (uint16_t)granted;
    return v;
}

/* 0 when a record is refused and nothing was written, 1 when it is accepted and
 * encodes to the same bytes, -1 otherwise. */
static int row(int ack, const uint8_t *b, size_t n, uint64_t extensions, int granted)
{
    const struct sf_r21_limits with = limits(extensions, granted);
    union {
        struct sf_r21_key_event event;
        struct sf_r21_key_ack ack;
    } v, before;
    uint8_t again[ROOM];
    size_t m = 77;
    int status;
    memset(&v, 0xa5, sizeof(v));
    before = v;
    status = ack ? sf_r21_key_ack_decode(b, n, extensions, &v.ack)
                 : sf_r21_key_event_decode(b, n, &with, &v.event);
    if (status)
        return status == -1 && !memcmp(&v, &before, sizeof(v)) ? 0 : -1;
    status = ack ? sf_r21_key_ack_encode(again, n - 1, extensions, &v.ack, &m)
                 : sf_r21_key_event_encode(again, n - 1, &with, &v.event, &m);
    if (status != -4 || m != 77)
        return -1;
    status = ack ? sf_r21_key_ack_encode(again, n, extensions, &v.ack, &m)
                 : sf_r21_key_event_encode(again, n, &with, &v.event, &m);
    return !status && m == n && !memcmp(again, b, n) ? 1 : -1;
}

static void table(void)
{
    static const int expected[RECORDS][2] = {{74, 15}, {108, 57}, {47, 21}, {30, 17}};
    FILE *f = fopen("src/tests/shell_r21_key_leases.tsv", "r");
    static char line[1024], data[2 * ROOM + 1];
    char record[16], name[64], golden[64], result[16];
    int seen[RECORDS][2] = {{0}}, granted, r, accept;
    unsigned long long extensions;
    assert(f);
    while (fgets(line, sizeof(line), f)) {
        uint8_t b[ROOM];
        size_t n;
        if (line[0] == '#')
            continue;
        assert(sscanf(line, "%15s %63s %63s %llx %d %15s %800s", record, name, golden, &extensions,
                      &granted, result, data) == 7);
        for (r = 0; r < RECORDS && strcmp(record, names[r]); r++)
            ;
        assert(r < RECORDS);
        accept = !strcmp(result, "accept");
        assert(accept || !strcmp(result, "refuse"));
        seen[r][accept]++;
        n = unhex(data, b);
        if (row(r == 3, b, n, extensions, granted) != accept) {
            fprintf(stderr, "%s %s\n", record, name);
            abort();
        }
        if (strstr(name, "-1000-granted") && accept) {
            memcpy(good[r].b, b, n);
            good[r].n = n;
        }
    }
    fclose(f);
    assert(!memcmp(seen, expected, sizeof(seen)));
}

static const struct sf_r21_key_event *read_event(int record, struct sf_r21_key_event *v)
{
    const struct sf_r21_limits with = limits(SF_R21_KEYS, 1);
    assert(!sf_r21_key_event_decode(good[record].b, good[record].n, &with, v));
    assert(v->header.epoch == 17 && !v->header.submission && v->header.sequence == 6 &&
           v->transaction == 3 && v->grant_content_epoch == 8 && v->lease == 5 &&
           v->event_id == 40u + (unsigned)record);
    return v;
}

/* Values named by hand, so that two swapped fields cannot cancel out. */
static void fields(void)
{
    struct sf_r21_key_event v;
    struct sf_r21_key_ack a;
    read_event(0, &v);
    assert(v.value.begin.output_id == 10 && v.value.begin.output_generation == 11 &&
           v.value.begin.allocation_id == 15 && v.value.begin.allocation_generation == 16 &&
           v.value.begin.candidate_generation == 12 && v.value.begin.presentation_epoch == 13 &&
           v.value.begin.target_id == 18 && v.value.begin.target_generation == 19);
    read_event(1, &v);
    assert(v.value.input.sequence == 4 && v.value.input.issued_mono_usec == 999 &&
           v.value.input.kind == SF_R21_KEY_TEXT && !v.value.input.repeat &&
           v.value.input.text.size == 1 && v.value.input.text.data[0] == 'a');
    read_event(2, &v);
    assert(v.value.end.reason == 1 && v.value.end.last_sequence == 4);
    assert(!sf_r21_key_ack_decode(good[3].b, good[3].n, SF_R21_KEYS, &a));
    assert(a.header.epoch == 17 && a.header.submission == 9 && a.transaction == 3 &&
           a.grant_content_epoch == 8 && a.lease == 5 && a.sequence == 4);
}

static void encoder(void)
{
    const struct sf_r21_limits with = limits(SF_R21_KEYS, 1),
                               denied = limits(SF_R21_EXTENSIONS, 0);
    struct sf_r21_key_event v;
    struct sf_r21_key_ack a, ack;
    uint8_t long_text[257], dst[ROOM];
    size_t m = 77;
    memset(long_text, 'a', sizeof(long_text));
    memset(dst, 0xa5, sizeof(dst));
#define REFUSED(record, change)                                                                    \
    do {                                                                                           \
        read_event(record, &v);                                                                    \
        change;                                                                                    \
        assert(sf_r21_key_event_encode(dst, sizeof(dst), &with, &v, &m) == -1);                    \
        assert(m == 77 && dst[0] == 0xa5);                                                         \
    } while (0)
    REFUSED(0, v.header.kind = SF_R21_KEY_LEASE_ACK);
    REFUSED(0, v.header.epoch = 0);
    REFUSED(0, v.header.submission = 1);
    REFUSED(0, v.header.sequence = 0);
    REFUSED(0, v.transaction = 0);
    REFUSED(0, v.grant_content_epoch = 0);
    REFUSED(0, v.lease = 0);
    REFUSED(0, v.event_id = 0);
    REFUSED(0, v.value.begin.target_id = 0);
    REFUSED(0, v.value.begin.target_generation = 0);
    REFUSED(0, v.value.begin.target_id = v.value.begin.target_generation = 0);
    REFUSED(1, v.value.input.kind = 2);
    REFUSED(1, v.value.input.kind = 12);
    REFUSED(1, v.value.input.repeat = 2);
    REFUSED(1, v.value.input.text.size = 0);
    REFUSED(1, v.value.input.text.data = NULL);
    REFUSED(1, (v.value.input.text.data = long_text, v.value.input.text.size = 257));
    REFUSED(1, v.value.input.text.data = (const uint8_t *)"\n");
    REFUSED(1, (v.value.input.kind = 17, v.value.input.text.size = 0, v.value.input.repeat = 1));
    REFUSED(2, v.value.end.reason = 0);
    REFUSED(2, v.value.end.reason = 12);
#undef REFUSED
    read_event(0, &v);
    assert(sf_r21_key_event_encode(dst, sizeof(dst), &denied, &v, &m) == -1);
    assert(sf_r21_key_event_encode(NULL, sizeof(dst), &with, &v, &m) == -4);
    assert(sf_r21_key_event_encode(dst, sizeof(dst), NULL, &v, &m) == -4);
    assert(sf_r21_key_event_encode(dst, sizeof(dst), &with, NULL, &m) == -4);
    assert(sf_r21_key_event_encode(dst, sizeof(dst), &with, &v, NULL) == -4);
    assert(sf_r21_key_event_decode(NULL, good[0].n, &with, &v) == -4);
    assert(sf_r21_key_event_decode(good[0].b, good[0].n, NULL, &v) == -4);
    assert(sf_r21_key_event_decode(good[0].b, good[0].n, &with, NULL) == -4);

    assert(!sf_r21_key_ack_decode(good[3].b, good[3].n, SF_R21_KEYS, &ack));
#define REFUSED(change)                                                                            \
    do {                                                                                           \
        a = ack;                                                                                   \
        change;                                                                                    \
        assert(sf_r21_key_ack_encode(dst, sizeof(dst), SF_R21_KEYS, &a, &m) == -1);                \
    } while (0)
    REFUSED(a.header.kind = SF_R21_KEY_LEASE_END);
    REFUSED(a.header.epoch = 0);
    REFUSED(a.header.submission = 0);
    REFUSED(a.header.sequence = 1);
    REFUSED(a.transaction = 0);
    REFUSED(a.grant_content_epoch = 0);
    REFUSED(a.lease = 0);
    REFUSED(a.sequence = 0);
#undef REFUSED
    a = ack;
    assert(sf_r21_key_ack_encode(dst, sizeof(dst), SF_R21_EXTENSIONS & ~SF_R21_KEYS, &a, &m) == -1);
    assert(sf_r21_key_ack_encode(dst, sizeof(dst), SF_R21_KEYS | 1, &a, &m) == -4);
    assert(sf_r21_key_ack_encode(NULL, sizeof(dst), SF_R21_KEYS, &a, &m) == -4);
    assert(sf_r21_key_ack_encode(dst, sizeof(dst), SF_R21_KEYS, NULL, &m) == -4);
    assert(sf_r21_key_ack_encode(dst, sizeof(dst), SF_R21_KEYS, &a, NULL) == -4);
    assert(sf_r21_key_ack_decode(NULL, good[3].n, SF_R21_KEYS, &a) == -4);
    assert(sf_r21_key_ack_decode(good[3].b, good[3].n, SF_R21_KEYS | 1, &a) == -4);
    assert(sf_r21_key_ack_decode(good[3].b, good[3].n, SF_R21_KEYS, NULL) == -4);
    assert(m == 77 && dst[0] == 0xa5);
}

static void sizes(void)
{
    int r, declare;
    size_t n;
    for (r = 0; r < RECORDS; r++)
        for (n = 0; n < ROOM; n++)
            for (declare = 0; declare < 2; declare++) {
                /* Exactly n bytes, so that a sanitizer sees a read past them. */
                uint8_t *b = malloc(n ? n : 1);
                assert(b);
                if (n)
                    memcpy(b, good[r].b, n);
                if (declare && n >= 4)
                    sf_put(b, n, 4);
                if (n != good[r].n)
                    assert(!row(0, b, n, SF_R21_KEYS, 1) && !row(1, b, n, SF_R21_KEYS, 1));
                free(b);
            }
}

/* Earlier revisions know none of the four kinds. */
static void older(void)
{
    struct sophia_sf_record v;
    struct sf_r20_pointer p;
    int r;
    for (r = 0; r < RECORDS; r++) {
        assert(sophia_sf_decode(good[r].b, good[r].n, &v));
        assert(sf_r20_pointer_decode(good[r].b, good[r].n, &p));
    }
}

int main(void)
{
    table();
    fields();
    encoder();
    sizes();
    older();
    puts("shell revision 21 key lease: 369 records, refusals, sizes: ok");
    return 0;
}
