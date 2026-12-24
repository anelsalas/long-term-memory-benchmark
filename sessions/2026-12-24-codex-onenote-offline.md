# Assistant summary — 2026-12-24

Implemented experimental offline OneStore revision, identity, nested-property
and cross-space traversal, plus native page import and linked-file recovery.
Imported three separate private catalogs: 822/831, 48/49 and 8/8. Nine
sections reported protected content; one is a zero-byte entry. File records
without recoverable bytes total 2,067 across the catalogs.

Page counts agreed with older indexes in 670 comparable sections. In the main
catalog, 196,027 of 202,679 normalized, substantial previous-index lines
occurred in the same section, and 6,128 more matched ignoring whitespace; the
remaining 524 need investigation. Across 256 comparable desktop-imported
sections, 3,289 of 3,556 prior available file occurrences matched offline
digests within the same section, of which 3,237 also matched page positions.
The other 267 are images needing review. An independent reader returned 1,506
nonempty files across 23 affected sections, all matching offline digests; it
could not parse one additional affected section. A separate sample's unavailable
images were zero-byte outputs in the older readers as well.
In 130 sections with unavailable links, an independent reader returned 4,093
nonempty file occurrences, all present by digest in the same offline section,
and 1,952 empty occurrences. Six more sections with 81 unavailable links
could not be checked by that reader. This does not establish page-link parity.
These checks do not establish complete coverage. Debug and Release tests
passed 4/4. Installed the experimental executable beside the existing one and
appended its use to the installed skill. A search returned results and one
recovered file matched its indexed digest.

A broader comparison of 829 sections found identical page counts and matched
all 13,604 nonempty reference file occurrences by digest within their sections;
214,941 of 215,522 substantial lines matched ignoring whitespace. Sixteen
sections failed reference parsing; 33 larger sections were excluded. A
page-identity and file-link audit matched 11,996 file occurrences on uniquely
identified pages, left 366 occurrences on unmatched pages, and found no link
differences among mapped pages. A further 1,242 file occurrences matched in
sections whose page positions all agreed. A memory-limited audit of 33 larger
sections completed: page counts and all 7,535 nonempty reference file
occurrences matched within their sections; 6,885 matched identified pages and
650 remain on unmapped pages, with no differences on mapped pages. An audit
using distinctive page-text lines confirmed 691 further links, leaving 325
unresolved. Constraint-based and shorter-text checks confirmed all 1,016
ambiguous reference file occurrences without differences. In total 19,897
occurrences matched identified pages and 1,242 matched by page position. A
page-identity cross-check identified 1,238 of the latter. The other four are
two pairs of duplicate pages with matching titles, text and linked bytes;
their separate identities remain ambiguous. Across 862 independently checked
sections, all 21,139 nonempty reference-file occurrences matched within their
sections. Of 340,597 substantial reference text lines, 2,470 did not match
exactly even ignoring whitespace and need review. Private reports store only
counts and section identifiers.
