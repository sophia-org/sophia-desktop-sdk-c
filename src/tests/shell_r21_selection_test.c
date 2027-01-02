/* Draft revision 21 selection and Limits against rows shared with the Rust SDK
 * and written from the layout, not by this codec. */
#include "../r21/selection.c"
#include "../sophia_shell_panel.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

enum { SIZE = SF_R21_LIMITS_BYTES, ROOM = SIZE + 20 };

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

/* Returns whether the row is accepted. */
static int offer_row(const struct sophia_sf_negotiate *offer, uint64_t implemented,
                     const char *result)
{
    uint64_t capabilities = 5;
    unsigned long long welcome;
    int status = sf_r21_select(offer, implemented, &capabilities);
    if (!strcmp(result, "end-attach")) {
        assert(status == -1 && capabilities == 5);
        return 0;
    }
    assert(sscanf(result, "welcome:21:%llx", &welcome) == 1);
    assert(!status && capabilities == welcome);
    return 1;
}

static int reply_row(uint64_t mine, struct sophia_sf_negotiated reply, const char *result)
{
    struct sophia_sf_negotiate offer;
    int accept = !strcmp(result, "accept");
    assert(accept || !strcmp(result, "close"));
    assert(!sf_r21_offer(mine & ~SF_R20_BASE, &offer) && offer.required_capabilities == mine);
    assert(sf_r21_reply(&offer, &reply) == (accept ? 0 : -1));
    /* A client never accepts an answer to an offer it could not have made. */
    offer.minimum_revision = 20;
    assert(sf_r21_reply(&offer, &reply) == -1);
    return accept;
}

static int limits_row(const char *name, const uint8_t *b, size_t n, uint64_t extensions,
                      const char *result)
{
    uint8_t again[SIZE];
    struct sf_r21_limits v, before;
    size_t m = 77;
    int accept = !strcmp(result, "accept");
    assert(accept || !strcmp(result, "close"));
    memset(&v, 0xa5, sizeof(v));
    before = v;
    if (sf_r21_limits_decode(b, n, extensions, &v) != (accept ? 0 : -1)) {
        fprintf(stderr, "limits row %s\n", name);
        abort();
    }
    if (!accept) {
        assert(!memcmp(&v, &before, sizeof(v)));
        return 0;
    }
    memset(again, 0xa5, sizeof(again));
    assert(sf_r21_limits_encode(again, SIZE - 1, extensions, &v, &m) == -4);
    assert(m == 77 && again[0] == 0xa5);
    assert(!sf_r21_limits_encode(again, SIZE, extensions, &v, &m) && m == SIZE);
    assert(!memcmp(again, b, SIZE));
    return 1;
}

/* Also leaves the files of two rows for the tests below. */
static void table(uint8_t *plain, uint8_t *full)
{
    FILE *f = fopen("src/tests/shell_r21_selection.tsv", "r");
    static char line[1024];
    char name[64], golden[64], result[64];
    int offers = 0, replies = 0, limits = 0, welcomed = 0, taken = 0, accepted = 0;
    assert(f);
    while (fgets(line, sizeof(line), f)) {
        unsigned lo, hi, published;
        unsigned long long a, c;
        int used = 0;
        if (line[0] == '#')
            continue;
        if (sscanf(line, "offer %63s %63s %u %u %llx %llx %63s", name, golden, &lo, &hi, &a, &c,
                   result) == 7) {
            offers++;
            welcomed += offer_row(
                &(struct sophia_sf_negotiate){(uint16_t)lo, (uint16_t)hi, a}, c, result);
        } else if (sscanf(line, "reply %63s %63s %llx %u %llx %u %63s", name, golden, &a, &lo, &c,
                          &published, result) == 7) {
            replies++;
            taken += reply_row(a,
                               (struct sophia_sf_negotiated){(uint16_t)lo, 7, c, 16, 128, 16,
                                                             (uint16_t)published},
                               result);
        } else {
            uint8_t b[ROOM];
            size_t n;
            assert(sscanf(line, "limits %63s %63s %llx %63s %n", name, golden, &a, result, &used) ==
                       4 &&
                   used);
            limits++;
            n = unhex(line + used, b);
            accepted += limits_row(name, b, n, a, result);
            if (!strcmp(name, "denied-none"))
                memcpy(plain, b, SIZE);
            if (!strcmp(name, "granted-pointer-overlay-openings-keys"))
                memcpy(full, b, SIZE);
        }
    }
    fclose(f);
    assert(offers == 56 && welcomed == 32 && replies == 30 && taken == 16);
    assert(limits == 80 && accepted == 37);
}

/* Values named by hand, so that two swapped fields cannot cancel out. */
static void fields(const uint8_t *full)
{
    struct sf_r21_limits v;
    assert(!sf_r21_limits_decode(full, SIZE, SF_R21_EXTENSIONS, &v));
    assert(v.base.header.epoch == 7 && v.base.base.grant_connection_epoch == 7);
    assert(v.base.hover_granted && v.base.press_granted && v.base.drag_granted);
    assert(v.base.max_overlays == 1 && v.base.overlay_lifetime_ms == 5000);
    assert(v.max_named_openings == 8 && v.keys_granted == 1 && v.opening_claim_ms == 2000 &&
           v.opening_list_interval_ms == 1000);
}

static void refusals(const uint8_t *plain, const uint8_t *full)
{
    struct sophia_sf_negotiate offer = {1, 2, 3};
    struct sf_r21_limits good, v;
    struct sf_r20_limits old;
    struct sophia_sf_record r;
    uint8_t b[ROOM], dst[SIZE];
    uint64_t capabilities = 5, set;
    size_t n, m = 77;
    unsigned bit;

    assert(!sf_r21_limits_decode(full, SIZE, SF_R21_EXTENSIONS, &good));
    memset(dst, 0xa5, sizeof(dst));
    /* No other extension can be offered, served, read or written. */
    for (bit = 0; bit < 64; bit++) {
        uint64_t other = UINT64_C(1) << bit;
        if (bit >= 30 && bit < 34)
            continue;
        offer = (struct sophia_sf_negotiate){1, 2, 3};
        assert(sf_r21_offer(other, &offer) == -4 && offer.required_capabilities == 3);
        assert(!sf_r21_offer(0, &offer));
        assert(sf_r21_select(&offer, other, &capabilities) == -4 && capabilities == 5);
        assert(sf_r21_limits_decode(plain, SIZE, other, &v) == -4);
        assert(sf_r21_limits_encode(dst, SIZE, SF_R21_EXTENSIONS | other, &good, &m) == -4);
    }
    /* The full set of values needs the full selection. */
    for (set = 0; set < 15; set++)
        assert(sf_r21_limits_encode(dst, SIZE, set << 30, &good, &m) == -1);
#define REFUSED(change)                                                                            \
    do {                                                                                           \
        v = good;                                                                                  \
        change;                                                                                    \
        assert(sf_r21_limits_encode(dst, SIZE, SF_R21_EXTENSIONS, &v, &m) == -1);                         \
        assert(m == 77 && dst[0] == 0xa5);                                                         \
    } while (0)
    REFUSED(v.max_named_openings = 0);
    REFUSED(v.max_named_openings = 7);
    REFUSED(v.keys_granted = 0);
    REFUSED(v.keys_granted = 2);
    REFUSED(v.opening_claim_ms = 0);
    REFUSED(v.opening_claim_ms = 99);
    REFUSED(v.opening_claim_ms = 5001);
    REFUSED(v.opening_list_interval_ms = 249);
    REFUSED(v.opening_list_interval_ms = 10001);
    REFUSED(v.base.drag_axis_steps = 0);
    REFUSED(v.base.base.max_candidate_targets = 129);
#undef REFUSED

    /* Every length but the right one, with and without a matching length field. */
    for (n = 0; n <= ROOM; n++) {
        if (n == SIZE)
            continue;
        memset(b, 0, sizeof(b));
        memcpy(b, plain, SIZE);
        assert(sf_r21_limits_decode(b, n, 0, &v) == -1);
        sf_put(b, n, 4);
        assert(sf_r21_limits_decode(b, n, 0, &v) == -1);
        assert(sf_r21_limits_decode(b, SIZE, 0, &v) == -1);
    }
    /* Neither earlier revision reads this file, nor this one theirs. */
    assert(sophia_sf_decode(plain, SIZE, &r) == -1);
    assert(sf_r20_limits_decode(plain, SIZE, 0, &old) == -1);
    assert(!sf_r21_limits_decode(plain, SIZE, 0, &v));
    assert(!sf_r20_limits_encode(b, sizeof(b), 0, &v.base, &n) && n == SF_R20_LIMITS_BYTES);
    assert(!sf_r20_limits_decode(b, n, 0, &old) && sf_r21_limits_decode(b, n, 0, &v) == -1);
    /* Revision 20 still has only its own two extensions. */
    assert(sf_r20_offer(SF_R21_OPENINGS, &offer) == -4 && sf_r20_offer(SF_R21_KEYS, &offer) == -4);

    assert(sf_r21_limits_decode(NULL, SIZE, 0, &v) == -4);
    assert(sf_r21_limits_decode(plain, SIZE, 0, NULL) == -4);
    assert(sf_r21_limits_encode(NULL, SIZE, 0, &good, &m) == -4);
    assert(sf_r21_limits_encode(dst, SIZE, 0, NULL, &m) == -4);
    assert(sf_r21_limits_encode(dst, SIZE, 0, &good, NULL) == -4);
    assert(sf_r21_offer(0, NULL) == -4 && sf_r21_select(NULL, 0, &capabilities) == -4);
    assert(sf_r21_select(&offer, 0, NULL) == -4 && sf_r21_reply(&offer, NULL) == -4);
    /* The ordinary panel still offers revision 19. */
    assert(sophia_panel_hello().minimum_revision == 19 &&
           sophia_panel_hello().maximum_revision == 19);
}

int main(void)
{
    uint8_t plain[SIZE], full[SIZE];
    table(plain, full);
    fields(full);
    refusals(plain, full);
    puts("shell revision 21: 56 offer, 30 reply and 80 limits rows, refusals: ok");
    return 0;
}
