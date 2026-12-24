# Codex session summary — OneStore object decoding

Test-first C++ now decodes basic property streams, object declarations,
rich-text UTF-16 and file data. Tests cover truncation, unsupported properties
and padded transaction links. Debug and Release CTest passed 4/4. One real
section yielded 139 file payloads matching 139 prior indexed digests. Two other
sections yielded 70 and 69 payloads, of which 65 and 64 matched prior digests;
revision and page associations remain unresolved. A sampled text-field
comparison did not match the prior page index. No user indexes were changed.
