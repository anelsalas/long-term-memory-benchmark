## Offline OneNote object decoding — December 23, 2026

Added test-first C++ decoders for object property streams, declarations,
UTF-16 rich text and embedded file payloads. On one real section, all 139
recovered payloads matched previously indexed file digests; two other sections
had five unmatched recovered payloads each and need revision review. Another
section required padded transaction-log references, now covered by a test.
Debug and Release CTest passed 4/4. Page reconstruction, revision selection,
file-to-page links and full backup coverage remain unfinished. The new code
is not yet wired to production import; existing indexes remain available.

## Offline OneStore traversal — December 23, 2026

The C++ reader now interprets committed transaction counts, follows bounded
node-list references and traverses the list tree offline. Debug CTest passed 4/4;
the traversal passed on six extracted backup sections. Revision replay, page
text, embedded file payloads and comprehensive verification remain unfinished.
The existing indexes and importer remain unchanged.

## Offline OneStore foundation — December 23, 2026

Added a C++17 offline OneStore fragment and bounded node reader with tests for
header identity, bounds, sequence, cycles, invalid node sizes and footers. A
root fragment chain was read from one real extracted backup section. Debug
CTest passed 4/4. Page reconstruction, attachment recovery, transaction handling
and full backup verification are still pending; the new code is not yet used
by the production importer. Existing offline indexes remain available.

## Offline OneNote reader investigation — December 23, 2026

The original offline OneNote indexes contain 4,066 pages and 14,811 attachment
records across three backups; all attachment records have a page reference.
The native ZIP/CAB extractor recovered a previously unattempted section, but
the candidate C++ binary parser timed out on it. These counts do not establish
that linked file bytes are recoverable or that every page was indexed. A direct
C++ OneNote reader remains unfinished; preserve the existing offline indexes.

## OneNote stall investigation — December 23, 2026

A fresh native import of an unattempted section smaller than 1 MB timed out
after 30 seconds, confirming the desktop interface stall also affects small
sections. The OneNote application reports a window and appears responsive to
Windows; its window could not be inspected by the available computer-use tool.
The two page-count discrepancies remain unresolved, and the older reader also
represents some titles differently. Previous indexes remain available.

## Native memory-search migration — December 23, 2026

The C++17 Windows ARM64 skill now imports the ChatGPT ZIP history, catalogs and
recovers linked original attachments, and catalogs ZIP/CAB OneNote backups. The
native history contains 22,003 messages; its attachment catalog matches all
3,209 existing file entries and 2,107 links, and the preserved OCR/PDF text
matches the existing index. Native OneNote imported 258 of 831 sections; 22
failed, 31 require the large-section path, and two imported sections differ in
page count from the previous index. The desktop OneNote reader timed out twice
on retries. Keep the prior indexes and Python helpers, and investigate the
OneNote stall and page-count differences before claiming complete coverage.
Release native CTest passed 3/3 and existing helper tests passed 34/34.

## Cloud-first memory requirements — November 21, 2026

The [memory architecture](docs/MEMORY-ARCHITECTURE.md) maps human-memory concepts to testable requirements, specifies the three proposed storage comparisons and documents ChatGPT and Claude exports. A native in-memory reference catalog now tests category and person separation, tag replacement, capacity and deletion. Windows ARM64 CTest passed 119/119. This prototype has no cloud or SQLite persistence; cloud configuration, real provider adapters and measured comparisons remain pending.

## Standard reporting — November 21, 2026

A reusable [experiment report template](reports/REPORT-TEMPLATE.md) and [completed Mem0 example](reports/2026-11-03-mem0-executive-summary.md) standardize executive findings, comparisons, costs, resources and limitations. The example uses the existing published results; no model calls were made.

## Mem0 context-budget correction — November 3, 2026

The [ten-question Mem0 comparison](reports/2026-11-03-mem0-phase2.md) is complete. GPT judged Mem0 correct on 9/10 questions, dense search on 6/10, and labelled evidence on 10/10. Mem0 ingestion used 7,712,359 input tokens across 490 calls; the total was 512 bridge attempts including the superseded pilot. Claude reviewed the report and context-budget change; the report now clarifies reused baselines, statistical uncertainty, labelled-session counts and estimated CLI overhead. The abstention case has two labelled sessions in the checksum-verified dataset. The Windows ARM64 suite previously passed 118/118; dashboard tests passed after publishing the result page. The user has requested publication and a stop to model calls.

## Mem0 benchmark implementation — November 3, 2026

The first GPT-only Mem0 pilot completed on one published multi-session question. GPT judged both Mem0 and the existing dense baseline correct. Mem0 ingested 47 sessions using 47 calls and 741,357 reported input tokens; its reader used 17,363 input tokens versus 10,894 for the dense baseline. The [pilot report](reports/2026-11-03-mem0-pilot.md) records timing, resources and limitations. Windows ARM64 offline suites passed 118/118 C++/integration and 13/13 Node tests. The ten-question comparison is next.

## Stronger-reader report review — November 2, 2026

Independently verified 105/105 ARM64 tests, 270 matched source-ID pairs, 15 answer-summary totals and 803 cross-judge records on frozen 95e6534. The public report identifies serving-stack differences, unmeasured credit spending and judge limitations. The loopback bridge is stopped; its current access controls allow local processes to submit requests.

## Retrieval baseline integration — November 1, 2026

The frozen retrieval branch was independently built and passed 86/86 ARM64 tests. Five answer-summary counts were verified against 270 recorded outcomes; the local judge remains provisional. An ISO timestamp diagnostic was corrected with behavioral tests. The judge-audit sample details are pending. See [the benchmark report](reports/2026-11-01-retrieval-baselines.md).

## Mem0 first case — November 1, 2026

Mem0 stored and retrieved the fictional correction, and Sol answered 82. The adapted setup and synthetic evidence are in reports/2026-11-01-mem0-first-case.json and dashboard /mem0-first-case.html.

## GPT Sol validation — November 1, 2026

One frozen history, four GPT-6.1-Sol requests. The actual replies were UNKNOWN, 82, 23 and 82 for question only, full history, keyword retrieval and correction alone. All four matched Sonnet. The selected Sol model comes from the account catalog. The relay does not report a distinct serving snapshot.

## Sonnet validation — November 1, 2026

Sonnet 5.5 completed all four conditions for the first frozen history. It answered UNKNOWN, 82, 23 and 82 with no history, full history, keyword retrieval and direct evidence respectively. Read the actual replies in reports/2026-11-01-sonnet-first-case.json and dashboard /sonnet-first-case.html.

## Qwen 500-token replay — November 1, 2026

All 80 matched requests completed. Qwen stated the corrected grade in 20/20
full-history and 20/20 direct-evidence answers. Keyword retrieval missed all
20 corrections. Question-only answers abstained in all 20 cases. The original
strict integer score and the retrospective content reading are both visible in
[the report](reports/2026-11-01-qwen-500-replay.md) and dashboard Results.

## Qwen four-condition results — November 1, 2026

Completed 80 local requests across 20 correction histories. All responses reached
32 tokens; exact gold agreement was 0/20 in each condition. Full and known evidence
contained support20/20; keyword top1 support0/20. See reports/2026-11-01-qwen-controls.md
and dashboard /comparison.html. Native tests57/57 and Node checks passed.
Next: validate known-evidence answering with a declared prompt/output profile,
then compare semantic retrieval, Mem0 and Graphiti on frozen cases.
Dashboard LAN access is user-confirmed; the existing service remains running.
# Current progress

Terms are explained in the [glossary](docs/GLOSSARY.md).

Updated November 1, 2026. [Task board](TASKS.md).

## Latest measured run

Local Qwen3-0.6B completed two requests through the native command with APIcost0.
Full history answered82 correctly. Lexical top1 retrieved the original record,
answered23 and missed the correction. One fresh question/two conditions:1/2correct.
[Measured report](reports/2026-11-01-local-qwen-smoke.md) records scope and timings.

Coordinator reran Claude's original checkout:56/56 native tests passed. The
integrated dashboard/local runner passed57/57 after a startup regression fix.
Browser SaveSetup/Startdryrun/Output passed, then explicit Startlocalrun completed
with2 real Qwen requests, accuracy0.5 and APIcost0. Both observed runs are saved.
Dashboard is active on http://127.0.0.1:18080/ (PID14676), loopback-only.
[Browser acceptance](reports/2026-11-01-browser-acceptance.md).

## Verified

Target platform: native Windows ARM64 with MSVC and CMake/CTest.

- Native C++17 ARM64 core, lexical reference, source/date/person filters and CPU/RAM reports.
- P01: versioned manifests, canonical configuration SHA-256, case lifecycle records and complete coverage summaries.
- P02: provenance-checked LongMemEval selected-case loading, opaque runtime IDs and separate evaluator gold/mappings.
- Independent Release ARM64 verification: 27/27 CTest checks passed.
- Extracted public-schema case validated: 53 sessions and 550 messages; dialogue stays in ignored runtime storage.
- Research protocol, paper citations, integration guide and model-independent [research brief](research/RESEARCH-OWNER.md).

P03 bounded provider lifecycle and P04 official-compatible scoring are implemented.
P05 seeded fictional event ledgers compute expected answers and coherent corrections.
The combined native Release suite passed 27/27 checks after command integration.
Agent reports record observed behavioral TDD and scoped parity checks.

## Next

P03-P05 review is accepted with a fixed generator shortcut regression.
Coordinator observed 3/3 reviewer suites passing and independently checked
12 grader prompts against the pinned upstream function. The user has started Claude on
the separate codex/dashboard workstream. Coordinator focus is core review,
model-selection/access and the first measured comparison. G01 selects
model access and a pilot budget before live inference. P06 then compares one
published question and one fresh case under fixed conditions.

[Resource definitions](docs/RESOURCES.md) · [Schema](docs/EXPERIMENT.md) ·
[Dataset adapter](docs/LONGMEMEVAL.md)

`ltm-compare` and the Windows HTTPS transport compile. Fresh and selected-public
case dry runs produce2/6 planned requests with zero dispatch and isolated artifacts.
Independent CLI acceptance covers candidate fields, null accuracy, budget refusal,
malformed setup and unique output directories. CTest27/27 passed.

The current comparison is an adapted lexical reference. Public-case official
retrieval metrics remain unavailable until its complete-user-ranking adapter is
connected; evidence IDs remain recorded. Live API execution and returned model/
usage acceptance follow G01. The configured transport has offline injected tests;
paid calls remain zero. Local loopback Qwen execution is now observed; cloud access is optional.

## Retrieval baseline preparation — November 1, 2026

Pinned LongMemEval-S data and a 60-question stratified development selection are ready. A Windows ARM64 CPU embedding endpoint produced four normalized 1,024-dimensional vectors; the warm short-text sample ran at 2.34 texts/s. Retrieval comparison and answer evaluation are next. Details and selection: [preparation report](reports/2026-11-01-retrieval-preparation.md).

## Embedding throughput check — November 1, 2026

A 32-short-text batch returned all vectors in 7.874 s with two CPU threads and 2.106 s with twelve in separate runs. Long input throughput and concurrent workload effects require measurement.

## Dataset loader correction — November 1, 2026

The loader sorts sessions chronologically and retains repeated original session IDs as distinct opaque occurrences. The scorer accepts those mappings. New behavioral tests and validation of three affected published cases passed. Sessions dated after a question remain excluded pending a declared policy; official metric parity for repeated IDs needs further verification.

## Repeated-ID scorer parity — November 1, 2026

A synthetic repeated-ID fixture matched the pinned upstream retrieval evaluation across 162 rankings and cutoffs at session, turn, and turn-to-session levels. The upstream NumPy DCG calculation was replaced by an equivalent standard-library function for this check. Loader and scorer CTest groups passed. Post-question-date cases still require a declared policy.

## Explicit history-time policy — November 1, 2026

The loader offers a documented opt-in to preserve all source sessions while retaining the strict default. All six development cases with later timestamps loaded using that opt-in; the existing ARM64 suite passed 53/53. Their answer/retrieval metrics still require a separately labelled run.

## Integer benchmark answers — November 1, 2026

The official judge-prompt adapter supports integer gold values as decimal text. Behavioral tests first reproduced the prior failure and then passed; the configured ARM64 suite passed 53/53. The pinned 500-question dataset has 32 integer-valued answers. Claude can integrate the fix and retry affected cases.
## Native memory-search skill — December 23, 2026

A Windows ARM64 C++17 prototype searches existing OneNote pages and attachment
indexes and lists files by conversation ID. CTest passed 1/1; three local
OneNote queries took 119–150 ms each, including process startup. The production
skill still uses its existing helper for import, full conversation search and
original-file recovery. Complete and compare those native paths before replacing
the helper; confirm Unicode matching, ranking and pagination parity.

## Native chat history search — December 23, 2026

The C++ prototype imports individual exported conversation JSON parts and
searches message text, roles, IDs and times. A local private index contains
22,003 messages from 21 parts. Source-verified matching returns linked files;
an end-to-end local query returned 50 messages in 170 ms. CTest passed 1/1.
Archive staging still uses Python, and native OneNote import and original-file
recovery remain pending. The existing skill continues to support those tasks.

## Offline native OneNote reader — December 24, 2026

The experimental C++ reader reconstructs active pages and linked embedded
files without the desktop application. Across three separate local catalogs,
it imported 822/831, 48/49 and 8/8 sections. Nine failures reported protected
content and one a truncated header in a zero-byte archive entry. The indexes contain 2,067 file records
without recovered bytes; these include invalid or external references and need
review. Original backups and earlier indexes remain intact.

Page counts matched the earlier indexes for 670 comparable sections. In the
main catalog, a normalized section-level comparison found 196,027 of 202,679
earlier nontrivial text lines; another 6,128 match when whitespace is ignored,
leaving 524 for review. These are section-level matches, not page-level proof.
Across 256 comparable desktop-imported sections, 3,289 of 3,556 prior
available file occurrences matched offline file digests within their sections.
Of these, 3,237 matched at the same page position and 52 elsewhere in the same
section (50 have a uniquely matching page title); page association needs review. The
267 unmatched occurrences are images and require review. An independent
reader matched all 1,506 nonempty files it returned from 23 affected sections;
it could not parse one additional affected section. In a separate sample, both
older readers returned zero-byte image data for unavailable entries. A broader
independent check of 130 sections with unavailable links found all 4,093 of its
nonempty file occurrences in the offline index and returned 1,952 empty file
occurrences. It could not parse six more sections with 81 unavailable links.
The comparisons are section-level and do not establish link-by-link parity. This is not full
file verification. Debug and Release CTest both passed 4/4. An experimental
executable was installed alongside the existing one; a local search returned
results and one recovered original matched its indexed digest. The installed
skill notes this optional path. Keep earlier indexes available: the offline
reader is not a completed or fully verified migration.

A wider independent audit checked 829 sections across the three catalogs:
page counts matched in all, and all 13,604 nonempty file occurrences matched
bytes within their sections. It found 214,941 of 215,522 substantial text lines
ignoring whitespace. Sixteen sections could not be read by the reference
reader, and 33 larger sections were outside this audit. A separate in-progress
page-identity comparison uses unique titles or exact normalized text rather
than assuming the two readers have the same page order. That comparison
finished: 11,996 file occurrences matched their page using a unique title or
exact normalized text; 366 occurrences were on pages without a confident
match, and none of the mapped-page links differed. A further 1,242 reference
file occurrences matched in sections whose page positions all agreed. The
33 larger sections were audited separately with a memory limit: all page
counts and all 7,535 nonempty reference file occurrences matched within their
sections. Unique page title/text matched 6,885 of those to pages; 650 remained
unmapped, with no link differences on mapped pages. Across these large sections,
123,186 of 125,075 substantial lines matched ignoring whitespace. An additional
page-identification audit using distinctive matching lines confirmed another
691 links, leaving 325 unresolved and no differing links in those matches.
A constraint-based check and shorter-text pass confirmed all 1,016 previously
ambiguous reference file occurrences on identified pages, without link
differences. Together, 19,897 file occurrences matched pages by identity and
another 1,242 matched by page position. A final identity check identified the
pages for 1,238 of those; the other four are two pairs of duplicate pages
with matching titles, text and linked bytes, whose distinct identities could
not be independently distinguished. Across the 862 independently checked
sections, all 21,139 nonempty reference-file occurrences matched within their
sections; 2,470 of 340,597 substantial reference text lines did not match
exactly even ignoring whitespace and need review. Sixteen sections remain unavailable to the independent
reference reader; nine protected sections and one zero-byte entry were not
imported.

## Offline OneNote search and alternate recovery — December 24, 2026

Native search now includes the cataloged section path. An offline inspection
of all 136 sections with unavailable entries classified all 2,067 as invalid
OneNote references; none were external onefiles references. The inspected
backup packages contain no `.onebin` entries. Of those unavailable entries,
63 have a same-page, same-object, same-name and same-kind nonempty match in
another section of the same catalog, with one consistent digest. The new
explicit alternate-recovery command labels the source and refuses ambiguous,
empty or inconsistent copies. All 63 were reopened and their digests
verified; 2,004 unavailable entries have no such matching alternate in the
imported catalogs. The installed experimental executable and skill were
updated; earlier executables and indexes remain available.

A temporary in-memory correction to the independent reference reader allowed
the 16 previously failing sections to open. All page counts matched and all
903 nonempty reference files matched bytes on their mapped pages. That
temporary reference correction does not resolve object-space references, so it
is a limited comparison rather than complete independent verification.
In 32 large sections, 1,632 of the previously unmatched reference text lines
matched if a particular character was omitted for comparison only. The
original indexed text remains unchanged: the character can be legitimate.
The remaining text differences and protected/empty sections require review.
Debug and Release tests each passed 4/4; a real section-name search and an
installed alternate-file recovery also passed.
