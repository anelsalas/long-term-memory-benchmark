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

The binary accepts `onenote`, `attachments` or `related`, an index path and a
query. Its JSON results may contain private data and should be kept private.
The prototype returns file IDs and does not yet retrieve their original bytes.
The existing helper remains responsible for opening originals, importing
OneNote sections, indexing exports and searching full conversation histories.
Keep that helper available until these native features have matching tests.
