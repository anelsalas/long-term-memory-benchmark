# Native memory search

This C++17 Windows implementation stores private indexes in SQLite and searches
conversation messages, attachment text, and OneNote pages. Searches are lexical,
use Windows Unicode lowercase matching, and return bounded results. Archive
imports and file recovery use the original archives; keep them accessible.

Build for Windows ARM64 with Visual Studio, CMake and the Windows SDK:

```
cmake -S . -B build -A ARM64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

Examples below use `dumas-memory-search` and private paths. JSON output may
contain personal content. Indexes and extracted originals belong outside the
repository. Output recovery requires a new file path and refuses to overwrite.

## Chat history and attachments

```
dumas-memory-search import-history-zip <history.sqlite> <export.zip>
dumas-memory-search catalog-attachments <new-files.sqlite> <export.zip>
dumas-memory-search merge-attachment-text <new-files.sqlite> <previous-files.sqlite>
dumas-memory-search history <history.sqlite> "search words" <new-files.sqlite>
dumas-memory-search attachments <new-files.sqlite> "search words"
dumas-memory-search related <new-files.sqlite> <conversation-id>
dumas-memory-search open-attachment <new-files.sqlite> <file-id> <new-output>
```

The optional merge preserves existing OCR and extracted PDF text only when the
archive identity and complete file catalogs match. New image OCR and PDF text
extraction still use the existing Python helpers. The history and file indexes
must identify the same archive before conversation links can be returned.
Archive staging uses temporary disk space. Originals are verified against the
recorded archive identity and retrieved without overwriting files.

## OneNote

An experimental offline C++ reader can import supported sections without
opening OneNote or signing in. Use a separate catalog and keep older indexes:

```
dumas-memory-search import-onenote-offline-batch <notes.sqlite> <batch-size>
dumas-memory-search import-onenote-offline <notes.sqlite> <section-id>
dumas-memory-search inspect-onenote-offline <notes.sqlite> <section-id>
dumas-memory-search native-onenote <notes.sqlite> "search words"
dumas-memory-search open-onenote-offline <notes.sqlite> <file-id> <new-output>
dumas-memory-search find-onenote-alternate <notes.sqlite> <file-id>
dumas-memory-search open-onenote-alternate <notes.sqlite> <file-id> <new-output>
```

Catalog the backup first using the commands below. The offline batch skips
completed sections and stops after three consecutive errors. Protected content
and unsupported structures are reported as failures; unavailable embedded
files remain linked but cannot be recovered. A successful import does not
guarantee complete text or file recovery: compare against existing indexes and
review differences. Do not delete the backups or prior indexes.
Offline inspection distinguishes invalid references from external onefiles
references. Native page search matches words across the section path, page
title, page text and linked-file names when the catalog is available.
If an indexed file is unavailable, the alternate command can recover a
nonempty copy from another section in the same catalog only when the page and
file identities, name and kind match and every candidate has the same size and
digest. It labels the alternate source and verifies its bytes when reopened.
It refuses empty, inconsistent or ambiguous copies and never overwrites an
existing output. It does not search other catalogs automatically.

The alternative desktop importer is described below.

The desktop OneNote application must be installed. The importer opens a copy of
each section in a temporary notebook through its Windows interface; it does not
edit the original. ZIP and CAB-format `.onepkg` backups are supported. A `.7z`
wrapper still requires the existing helper. Only select archives you own.

```
dumas-memory-search catalog-onenote <new-notes.sqlite> <backup.zip-or-onepkg>
dumas-memory-search catalog-onenote-package <notes.sqlite> <package-id>
dumas-memory-search import-onenote-batch <notes.sqlite> <batch-size>
dumas-memory-search import-onenote <notes.sqlite> <section-id>
dumas-memory-search import-onenote-large <notes.sqlite> <section-id>
dumas-memory-search status-onenote <notes.sqlite> -
dumas-memory-search verify-onenote <notes.sqlite> <previous-notes.sqlite>
dumas-memory-search native-onenote <notes.sqlite> "search words"
dumas-memory-search open-section <notes.sqlite> <section-id> <new-output>
dumas-memory-search open-onenote-file <notes.sqlite> <file-id> <new-output>
```

Batch imports resume completed sections and stop after three consecutive errors;
the OneNote desktop interface can still stall, so supervise long runs. The
large-section command is experimental and has a 768 MiB section limit. Some
OneNote embedded objects cannot be recovered; search results flag availability.
The verification command compares page counts, not page contents. Preserve and
search the previous indexes alongside the new index until all sections and
discrepancies are reviewed. Temporary section and package copies can require
substantial disk space; OneNote can also create its own temporary cache files.
