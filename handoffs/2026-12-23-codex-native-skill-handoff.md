# Codex handoff — native memory-search skill

Files changed: `skills/dumas-memory-search/native/` and the skill instructions,
`STATUS.md`, `DECISIONS.md`, and this session/handoff. No indexing job was
observed running. The Windows ARM64 Debug CMake build and CTest passed 1/1;
native page and linked-file behavior used synthetic fixtures. Three searches on
an existing private OneNote index took 119–150 ms including process startup.

Resume: read the skill instructions and `native/README.md`. Add failing behavioral
tests, then implement native full conversation-history indexing/search and safe
source-linked recovery, including OneNote embedded files and ZIP/package cases.
Evaluate C++ OneNote parsers for content and attachment parity; preserve the
existing helper until replacement succeeds. Check Unicode, paging and ranking;
measure accuracy and latency against the existing helper. Keep private archives
and index contents out of the repository. No background command was started.
