#pragma once
#include <filesystem>
#include <string>
struct sqlite3;
namespace memory_search {
void extract_nested(const std::filesystem::path& archive,const std::string& outer_name,const std::string& inner_name,const std::filesystem::path& output);
void recover_attachment(sqlite3* db,long long id,const std::filesystem::path& output);
void recover_onenote_section(sqlite3* db,long long id,const std::filesystem::path& output);
void import_history_archive(sqlite3* db,const std::filesystem::path& archive);
long long catalog_nested_onenote_package(sqlite3* db,long long parent_id);
long long catalog_onenote_archive(sqlite3* db,const std::filesystem::path& archive);
long long catalog_chat_attachments(sqlite3* db,const std::filesystem::path& archive);
}
