#include "internal.h"
#ifdef SOPHIA_PRIVATE_WM_CHECKPOINT
#include "fixture_checkpoint.h"

int sophia_ws_fixture_pending(const struct sophia_ws *s) {
  return s && !ws_final(s) && s->save.stage != WS_SAVE_IDLE;
}

int sophia_ws_fixture_save(struct sophia_ws *s, uint64_t transaction,
                           const void *payload, size_t bytes, uint64_t deadline) {
  int result;
  if (!s || s->state != SOPHIA_WS_READY || !transaction || !payload || !bytes ||
      bytes > 1048576u || deadline <= s->now)
    return SOPHIA_9P_ARGUMENT;
  if (sophia_ws_fixture_pending(s))
    return SOPHIA_9P_BUSY;
  s->save.stage = WS_SAVE_WALK;
  s->save.transaction = transaction;
  s->save.payload = payload;
  s->save.bytes = bytes;
  s->save.written = 0;
  s->save.deadline = deadline;
  result = ws_save_drive(s);
  return result ? ws_finish(s, result) : 0;
}

int ws_save_drive(struct sophia_ws *s) {
  struct ws_save *w = &s->save;
  int result;
  if (w->op.active || !w->stage)
    return 0;
  if (w->stage == WS_SAVE_WALK) {
    const char *name = "checkpoint";
    result = sophia_9p_walk(s->wire, s->root, &name, 1, &w->op.handle, &w->fid);
  } else if (w->stage == WS_SAVE_OPEN) {
    result = sophia_9p_lopen(s->wire, w->fid, 1, &w->op.handle);
  } else if (w->stage == WS_SAVE_HEADER) {
    uint8_t header[12];
    wf_put(header, w->transaction, 8);
    wf_put(header + 8, w->bytes, 4);
    result = sophia_9p_write(s->wire, w->fid, 0, header, sizeof(header),
                             &w->op.handle);
  } else if (w->stage == WS_SAVE_BODY) {
    w->chunk = w->bytes - w->written;
    if (w->chunk > w->limit)
      w->chunk = w->limit;
    result = sophia_9p_write(s->wire, w->fid, 12 + w->written,
                             w->payload + w->written, w->chunk, &w->op.handle);
  } else {
    result = sophia_9p_clunk(s->wire, w->fid, &w->op.handle);
  }
  return ws_started(&w->op, result);
}

int ws_save_reply(struct sophia_ws *s, const struct sophia_9p_reply *r) {
  struct ws_save *w = &s->save;
  w->op.active = 0;
  if (r->type == 7) {
    s->remote_error = r->error;
    return SOPHIA_9P_INVALID;
  }
  switch (w->stage) {
  case WS_SAVE_WALK:
    if (r->type != 111 || r->count != 1 || r->qid.type)
      return SOPHIA_9P_INVALID;
    w->stage = WS_SAVE_OPEN;
    break;
  case WS_SAVE_OPEN:
    if (r->type != 13 || r->qid.type || (r->iounit && r->iounit < 12))
      return SOPHIA_9P_INVALID;
    w->limit = s->wire->msize - 23u;
    if (r->iounit && r->iounit < w->limit)
      w->limit = r->iounit;
    w->stage = WS_SAVE_HEADER;
    break;
  case WS_SAVE_HEADER:
    if (r->type != 119 || r->count != 12)
      return SOPHIA_9P_INVALID;
    w->stage = WS_SAVE_BODY;
    break;
  case WS_SAVE_BODY:
    if (r->type != 119 || r->count != w->chunk)
      return SOPHIA_9P_INVALID;
    w->written += r->count;
    if (w->written == w->bytes)
      w->stage = WS_SAVE_CLUNK;
    break;
  case WS_SAVE_CLUNK:
    if (r->type != 121)
      return SOPHIA_9P_INVALID;
    memset(w, 0, sizeof(*w));
    break;
  default:
    return SOPHIA_9P_INVALID;
  }
  return 0;
}
#endif
