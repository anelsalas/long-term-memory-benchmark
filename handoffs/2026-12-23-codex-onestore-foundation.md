# Codex handoff — offline OneStore foundation

Changed native `onestore.hpp`, `onestore.cpp`, `onestore_test.cpp`, and CMake.
Debug CTest passed 4/4. A real section extracted from the private backup passed
the root-fragment test. No import remains running; no existing index changed.

Resume: implement transaction-log committed node counts, references and object
spaces, revision/property parsing, pages and embedded file payload retrieval,
with synthetic tests first and private real-backup parity checks. The fragment
walker is a building block, not a complete reader; it is not wired to the CLI.
Keep the old indexes and source archives.
