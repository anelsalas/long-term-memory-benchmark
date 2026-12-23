#pragma once
#include <string>
#include <vector>
struct sqlite3;
namespace memory_search {
struct File { long long id; std::string name; };
struct Page { long long id; std::string section; std::string title; std::string text; std::vector<File> files; };
std::vector<Page> onenote(sqlite3* db, const std::string& query, int limit);
std::vector<File> related(sqlite3* db, const std::string& conversation, int limit);
std::vector<File> attachments(sqlite3* db, const std::string& query, int limit);
}
