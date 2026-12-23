# Native search prototype

This C++17 Windows ARM64 prototype reads the existing SQLite indexes. It can
search OneNote page text and linked file names, search indexed ChatGPT file
names and text, and list files linked to a conversation ID. Queries are lexical;
case folding is SQLite's built-in ASCII folding, and the result limit is fixed.

Build with CMake and the Windows SDK, then run CTest in a Debug build:

```
cmake -S . -B build -A ARM64
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

The binary accepts `onenote`, `attachments`, `related` or `history`, an index
path and a query. `import-history <history-index> <conversation-part.json>`
imports one exported JSON part into SQLite, up to 64 MiB per part. It preserves
message IDs, roles and creation times and updates repeated message IDs. It does
not extract JSON parts from ZIP archives itself. When a history index has
verified `source_meta`, `history <history-index> <query> <attachment-index>`
adds exact conversation-linked files and refuses mismatched source identities.
Indexes created by direct `import-history` have no source identity automatically;
never fabricate that metadata. Its JSON results may contain private data.

The prototype returns file IDs and does not yet retrieve their original bytes.
The existing helper remains responsible for opening originals and importing
OneNote sections. Keep it available until native features have matching tests.
