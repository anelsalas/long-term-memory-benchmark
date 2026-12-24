# Codex handoff — OneStore object decoding

Changed CMake, onestore.cpp/.hpp, onestore_property.cpp/.hpp and onestore_test.
Debug and Release CTest passed 4/4. One real section yielded 139 payloads, all
matching previous indexed digests. Two others each contained five unmatched
payloads; compare revisions and page references before drawing conclusions.
The real test diagnostic can optionally write decoded fields/payloads to a
private temporary directory; never commit those outputs. No command is running.

Resume by implementing global ID tables, revision replay, active page root
selection, object graph links and file-to-page association. The sample text
comparison did not match the previous page index. Property types 0x10 and 0x11
remain unsupported. Run corpus coverage and byte comparisons before wiring the
production importer. Preserve the old indexes and original archives.
