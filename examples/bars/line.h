/* The one line of text in a popout that takes the keys, and its picture. There is no font:
 * each character is a column of bars, one for each bit that is set. */
#ifndef SOPHIA_EXAMPLE_LINE_H
#define SOPHIA_EXAMPLE_LINE_H
#include <stddef.h>
#include <stdint.h>

enum { LINE_LONGEST = 20 }; /* more does not fit in the popout, and is left out */

/* shortcut: the caret moves by code point, use graphemes for real text. */
struct line {
    uint32_t text[LINE_LONGEST];
    unsigned count, caret;
    int keys; /* the popout holds the keys: only then a caret is drawn */
};
/* One SOPHIA_OB_EVENT_KEY, with valid UTF-8. Returns 1, or 0 if it changes nothing here. */
int line_edit(struct line *, unsigned kind, const char *text, size_t bytes);
/* Over the picture of the popout, in two of its colours. */
void line_paint(const struct line *, uint8_t *pixels, uint32_t width, uint32_t height,
                uint32_t back, uint32_t front);
#endif
