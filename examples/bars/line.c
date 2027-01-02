/* See line.h. */
#include "line.h"
#include "sophia_shell_output_bar.h"
#include <string.h>

enum { MARGIN = 16, ROWS = 24, CELL = 8 };

static int insert(struct line *v, const uint8_t *s, size_t n)
{
    uint32_t c, more;
    int changed = 0;
    while (n && v->count < LINE_LONGEST) {
        more = *s < 0x80 ? 0 : *s < 0xe0 ? 1 : *s < 0xf0 ? 2 : 3;
        c = more ? *s & (0x3fu >> more) : *s;
        for (s++, n--; more && n; more--, n--)
            c = c << 6 | (*s++ & 0x3f);
        memmove(v->text + v->caret + 1, v->text + v->caret,
                (v->count - v->caret) * sizeof(v->text[0]));
        v->text[v->caret++] = c;
        v->count++;
        changed = 1;
    }
    return changed;
}

static int cut(struct line *v, unsigned from, unsigned to)
{
    memmove(v->text + from, v->text + to, (v->count - to) * sizeof(v->text[0]));
    v->count -= to - from;
    v->caret = from;
    return to != from;
}

int line_edit(struct line *v, unsigned kind, const char *text, size_t bytes)
{
    const unsigned old = v->caret;
    unsigned at = old;
    switch (kind) {
    case SOPHIA_OB_KEY_TEXT:
        return insert(v, (const uint8_t *)text, bytes);
    case SOPHIA_OB_KEY_LEFT:
        v->caret -= old > 0;
        break;
    case SOPHIA_OB_KEY_RIGHT:
        v->caret += old < v->count;
        break;
    case SOPHIA_OB_KEY_HOME:
        v->caret = 0;
        break;
    case SOPHIA_OB_KEY_END:
        v->caret = v->count;
        break;
    case SOPHIA_OB_KEY_BACKSPACE:
        return cut(v, old - (old > 0), old);
    case SOPHIA_OB_KEY_DELETE:
        return cut(v, old, old + (old < v->count));
    case SOPHIA_OB_KEY_DELETE_TO_START:
        return cut(v, 0, old);
    case SOPHIA_OB_KEY_DELETE_TO_END:
        return cut(v, old, v->count);
    case SOPHIA_OB_KEY_DELETE_WORD:
        while (at && v->text[at - 1] == ' ')
            at--;
        while (at && v->text[at - 1] != ' ')
            at--;
        return cut(v, at, old);
    default:
        break;
    }
    return v->caret != old;
}

void line_paint(const struct line *v, uint8_t *pixels, uint32_t width, uint32_t height,
                uint32_t back, uint32_t front)
{
    const uint32_t top = height > ROWS ? (height - ROWS) / 2 : 0;
    uint32_t x, y;
    for (y = 0; y < ROWS && top + y < height; y++)
        for (x = MARGIN; x + MARGIN < width; x++) {
            const uint32_t cell = (x - MARGIN) / CELL, column = (x - MARGIN) % CELL;
            const uint32_t code = cell < v->count ? v->text[cell] : 0;
            const uint32_t rgb = v->keys && !column && cell == v->caret             ? 0xffffff
                                 : column >= 1 && column <= 6 && (code >> y & 1) ? front
                                                                                    : back;
            uint8_t *to = pixels + ((size_t)(top + y) * width + x) * 4;
            to[0] = (uint8_t)rgb;
            to[1] = (uint8_t)(rgb >> 8);
            to[2] = (uint8_t)(rgb >> 16);
            to[3] = 255;
        }
}
