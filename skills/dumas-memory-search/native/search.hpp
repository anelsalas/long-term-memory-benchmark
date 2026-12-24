#pragma once
#include <string>
#include <vector>
struct sqlite3;
namespace memory_search {
struct File { long long id; std::string name; };
struct Page { long long id; std::string section; std::string title; std::string text; std::vector<File> files; };
struct Message { std::string conversation_id, message_id, title, role, text, message_time; };
struct MessageWithFiles { Message message; std::vector<File> files; bool files_more; };
std::vector<Page> onenote(sqlite3* db, const std::string& query, int limit);
std::vector<File> related(sqlite3* db, const std::string& conversation, int limit);
std::vector<File> attachments(sqlite3* db, const std::string& query, int limit);
long long merge_attachment_text(sqlite3* db,sqlite3* reference);
void import_history(sqlite3* db, const std::string& json);
std::vector<Message> history(sqlite3* db, const std::string& query, int limit);
std::vector<MessageWithFiles> history_with_files(sqlite3* db, sqlite3* files_db, const std::string& query, int limit);
}
