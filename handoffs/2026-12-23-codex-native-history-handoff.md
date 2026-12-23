# Codex handoff — native history indexing

The `skills/dumas-memory-search/native` prototype now imports text messages from
individual JSON parts, queries them and joins files after source metadata checks.
The skill documentation describes the prototype. CTest passed 1/1. Python was
used only to stage the real export's 21 JSON parts; the C++ importer indexed
22,003 messages. Original archives and private SQLite indexes stayed local.

Resume by implementing C++ ZIP staging and safe original-file recovery with
tests for changed archives, overwrite refusal, duplicate members and exact file
associations. Evaluate a C++ OneNote parser for page and embedded-file fidelity.
Migrate source metadata into the C++ import pipeline and verify Unicode,
pagination and complete message coverage before retiring the existing helper.
No background commands remain active.
