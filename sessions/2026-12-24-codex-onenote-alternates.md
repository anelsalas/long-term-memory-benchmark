# Assistant summary — 2026-12-24

Continued offline OneNote verification. A temporary in-memory correction to
the independent reader opened all 16 previously failing sections: all page
counts and 903 nonempty reference file occurrences matched on mapped pages.
That correction ignores object-space references, limiting the comparison.

Classified 2,067 unavailable entries as invalid OneNote references, with no
external references in the inspected entries. Found 63 same-page and same-file
identity matches in other sections of the same catalog, implemented an explicit
C++ alternate-recovery command and verified all 63 by reopening and digest.
The command refuses conflicting or empty copies and labels the source.

Native search now includes section names. A real query found the expected page
where the old executable did not, and installed alternate recovery was checked.
Debug and Release CTest each passed 4/4. A comparison-only text experiment
explained 1,632 differences if one character is omitted; no indexed text was
changed, because that character may be meaningful. Earlier indexes and backup
executables remain available.
