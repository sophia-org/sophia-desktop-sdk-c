/* Draft revision 21 AllocationRequest against rows shared with the Rust SDK
 * and written from the layout, not by this codec. */
#include "../r21/allocation.c"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

enum { SIZE = SF_R21_REQUEST_BYTES, ROOM = SIZE + 20 };

static size_t unhex(const char *s, uint8_t *b)
{
    size_t n = 0;
    unsigned v;
    for (; sscanf(s, "%2x", &v) == 1; s += 2) {
        assert(n < ROOM);
        b[n++] = (uint8_t)v;
    }
    assert(*s == '\n');
    return n;
}

static int row(const char *name, const uint8_t *b, size_t n, uint64_t extensions,
               const char *result)
{
    uint8_t again[SIZE];
    struct sf_r21_allocation_request v, before;
    size_t m = 77;
    int accept = !strcmp(result, "accept");
    assert(accept || !strcmp(result, "refuse"));
    memset(&v, 0xa5, sizeof(v));
    before = v;
    if (sf_r21_request_decode(b, n, extensions, &v) != (accept ? 0 : -1)) {
        fprintf(stderr, "row %s\n", name);
        abort();
    }
    if (!accept) {
        assert(!memcmp(&v, &before, sizeof(v)));
        return 0;
    }
    memset(again, 0xa5, sizeof(again));
    assert(sf_r21_request_encode(again, SIZE - 1, extensions, &v, &m) == -4);
    assert(m == 77 && again[0] == 0xa5);
    assert(!sf_r21_request_encode(again, SIZE, extensions, &v, &m) && m == SIZE);
    assert(!memcmp(again, b, SIZE));
    return 1;
}

/* Checks every row, or with `wanted` leaves that row's record in `found`. */
static void table(const char *wanted, uint8_t *found)
{
    FILE *f = fopen("src/tests/shell_r21_allocations.tsv", "r");
    static char line[1024];
    char name[64], golden[64], result[64];
    int rows = 0, accepted = 0, used;
    unsigned long long extensions;
    assert(f);
    while (fgets(line, sizeof(line), f)) {
        uint8_t b[ROOM];
        size_t n;
        if (line[0] == '#')
            continue;
        assert(sscanf(line, "%63s %63s %llx %63s %n", name, golden, &extensions, result, &used) ==
               4);
        n = unhex(line + used, b);
        if (!wanted) {
            rows++;
            accepted += row(name, b, n, extensions, result);
        } else if (!strcmp(name, wanted)) {
            assert(n == SIZE);
            memcpy(found, b, SIZE);
            fclose(f);
            return;
        }
    }
    fclose(f);
    assert(!wanted && rows == 148 && accepted == 54);
}

static struct sf_r21_allocation_request request(const char *name)
{
    struct sf_r21_allocation_request v;
    uint8_t b[SIZE];
    table(name, b);
    assert(!sf_r21_request_decode(b, SIZE, SF_R21_EXTENSIONS, &v));
    return v;
}

/* Values named by hand, so that two swapped fields cannot cancel out. */
static void fields(void)
{
    struct sf_r21_allocation_request v = request("opening-openings-keys");
    assert(v.header.epoch == 17 && v.header.submission == 9 && v.opening_event_id == 40);
    assert(v.base.operation == 1 && v.base.role == 2 && v.base.edge == 3 &&
           v.base.anchor_x == 100 && v.base.desired_width == 320);
    v = request("overlay-overlay");
    assert(!v.opening_event_id && v.base.operation == 1 && v.base.role == 4 && v.base.edge == 3 &&
           !v.base.anchor_width && !v.base.anchor_height && v.base.desired_width == 512 &&
           v.base.desired_height == 128);
}

static void refusals(void)
{
    const char *const others[] = {"bar-none", "overlay-overlay", "popout-change",
                                  "popout-release"};
    const struct sf_r21_allocation_request opening = request("opening-openings-keys"),
                                           overlay = request("overlay-overlay"),
                                           bar = request("bar-none");
    struct sf_r21_allocation_request v;
    struct sophia_sf_record r;
    uint8_t b[ROOM], good[SIZE], dst[SIZE];
    uint64_t set;
    size_t n, m, i;
    unsigned bit;

    for (set = 0; set < 16; set++) {
        uint64_t e = set << 30;
        assert(sf_r21_request_encode(dst, SIZE, e, &opening, &m) == ((set & 12) == 12 ? 0 : -1));
        assert(sf_r21_request_encode(dst, SIZE, e, &overlay, &m) == (set & 2 ? 0 : -1));
    }
    memset(dst, 0xa5, sizeof(dst));
    m = 77;
#define REFUSED(from, change)                                                                      \
    do {                                                                                           \
        v = from;                                                                                  \
        change;                                                                                    \
        assert(sf_r21_request_encode(dst, SIZE, SF_R21_EXTENSIONS, &v, &m) == -1);                 \
        assert(m == 77 && dst[0] == 0xa5);                                                         \
    } while (0)
    for (i = 0; i < sizeof(others) / sizeof(*others); i++)
        REFUSED(request(others[i]), v.opening_event_id = 40);
    REFUSED(overlay, v.base.anchor_width = 1);
    REFUSED(overlay, v.base.anchor_x = 1);
    REFUSED(overlay, v.base.parent_presentation_epoch = 0);
    REFUSED(overlay, v.base.desired_height = 0);
    REFUSED(overlay, v.base.role = 3);
    REFUSED(opening, v.header.kind = SOPHIA_SF_ALLOCATION_RESULT);
#undef REFUSED

    table("bar-none", good);
    for (bit = 0; bit < 64; bit++) {
        uint64_t other = UINT64_C(1) << bit;
        if (bit >= 30 && bit < 34)
            continue;
        assert(sf_r21_request_decode(good, SIZE, other, &v) == -4);
        assert(sf_r21_request_encode(dst, SIZE, other, &bar, &m) == -4);
    }
    /* Every length but the right one, with and without a matching length field. */
    for (n = 0; n <= ROOM; n++) {
        if (n == SIZE)
            continue;
        memset(b, 0, sizeof(b));
        memcpy(b, good, SIZE);
        assert(sf_r21_request_decode(b, n, 0, &v) == -1);
        sf_put(b, n, 4);
        assert(sf_r21_request_decode(b, n, 0, &v) == -1);
        assert(sf_r21_request_decode(b, SIZE, 0, &v) == -1);
    }
    /* The older decoder keeps its size and still has no overlay. */
    assert(sophia_sf_decode(good, SIZE, &r) == -1);
    sf_put(good, OLD_BYTES, 4);
    assert(!sophia_sf_decode(good, OLD_BYTES, &r));
    table("overlay-overlay", good);
    sf_put(good, OLD_BYTES, 4);
    assert(sophia_sf_decode(good, OLD_BYTES, &r) == -1);

    assert(sf_r21_request_decode(NULL, SIZE, 0, &v) == -4);
    assert(sf_r21_request_decode(good, SIZE, 0, NULL) == -4);
    assert(sf_r21_request_encode(NULL, SIZE, 0, &bar, &m) == -4);
    assert(sf_r21_request_encode(dst, SIZE, 0, NULL, &m) == -4);
    assert(sf_r21_request_encode(dst, SIZE, 0, &bar, NULL) == -4);
}

int main(void)
{
    table(NULL, NULL);
    fields();
    refusals();
    puts("shell revision 21 allocation request: 148 rows, refusals: ok");
    return 0;
}
