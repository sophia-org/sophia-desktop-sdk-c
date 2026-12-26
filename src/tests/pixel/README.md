# Experimental shared pixel records (Sophia t444)

This directory contains the independent C-side corpus for the [reviewed
draft 3 manifest](manifest.md), SHA-256
`edb21d468fd54f613cbfc70565a7b63d9528fb2cdae95d953fca824a14d8893a`.
It follows the draft in Sophia `a8d5a0365` with the four application-only
reuse rules from the review of open item 14. The manifest identifies the
source documents and the column order for all three tables. These files
are provisional until Sophia records the KDL and both codecs agree.

Run `make check-pixel-codec` or the regular `make check`. The tests use
only the private archive. No SDK header, connection negotiation, grant,
mapping, release or publication path depends on these records.

- `pixel-records.tsv` has 70 valid records and 634 refusals. Literal
  bytes were packed from the draft fields independently of the C codec.
  The separate decimal columns supply expected field values and encoder
  inputs. The test checks every valid prefix for truncation, compares
  each field on decode, compares all bytes on encode and checks that
  failure preserves outputs. Only applications can reuse storage.
- `pixel-layout.tsv` gives wire slot extents and source lengths, before
  host allocation or accounting rounding. Do not round wire offsets to
  the source charge unit.
- `pixel-admission.tsv` isolates image size, damage and generation checks.
  A valid record may still fail these checks. Live grant limits, ownership,
  serial order, settlement and Engine withdrawal require state elsewhere.

For a separately authored set with the same columns, run
`build/pixel_codec_test records.tsv layout.tsv admission.tsv external`.
This skips only the fixed corpus counts. Record tests must still match
both ways. The C and Rust implementations are independent. Compare both
against both sets before drawing a conclusion about interoperability.

For Sophia's shared draft tables, use
`build/pixel_codec_test records.tsv layout.tsv admission.tsv shared`.
The layout table marks a refusal with `reject` and `-` in its last two
columns. The admission table uses `reject` in its last column. Success
requires positive byte counts. The original draft 3 and external tables
keep their numeric zero convention.

## Application channel draft

Sophia 769925c1e adds the read-only file `pixel-channel-v1`. Select
`PX_CHANNEL_FILE` on an application connection. The 160-byte Channel,
Ready and Closed records use SAW1 framing. Channel contains fixed image
grant ceilings. It carries no live balance or access rights. The endpoint
is a single ASCII name with an explicit length and zero padding. A
64-byte name has no trailing NUL. The codec copies it into the record.
It does not open the endpoint or track the current state across reads.

The Rust draft in `sophia_shell_protocol::pixel_ring` uses
`Family::Channel`. Both drafts check the same Sophia tables in shared
mode, including 541 new rows (29 accepted and 512 refused). The local
test also has three literal controls for builds without Sophia's tables.
There is no change to the pinned role protocols or host admission.
