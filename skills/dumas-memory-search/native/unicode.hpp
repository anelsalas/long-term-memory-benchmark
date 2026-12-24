#pragma once
#include <string>
#include <vector>
struct sqlite3;
namespace memory_search {void register_unicode_lower(sqlite3* db);std::vector<std::string> query_terms(const std::string& query);}
