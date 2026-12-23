#include "search.hpp"
#include <winsqlite/winsqlite3.h>
#include <memory>
#include <sstream>
#include <stdexcept>

namespace {
using Statement = std::unique_ptr<sqlite3_stmt, decltype(&sqlite3_finalize)>;
Statement prepare(sqlite3* db, const std::string& sql) {
    sqlite3_stmt* statement = nullptr;
    if (sqlite3_prepare_v2(db, sql.c_str(), -1, &statement, nullptr) != SQLITE_OK)
        throw std::runtime_error(sqlite3_errmsg(db));
    return Statement(statement, sqlite3_finalize);
}
std::string value(sqlite3_stmt* s, int col) {
    auto p = sqlite3_column_text(s, col);
    return p ? reinterpret_cast<const char*>(p) : "";
}
void check_step(int status, sqlite3* db) {
    if (status != SQLITE_DONE) throw std::runtime_error(sqlite3_errmsg(db));
}
}

namespace memory_search {
std::vector<File> related(sqlite3* db, const std::string& conversation, int limit) {
    if (!db) throw std::invalid_argument("database is required");
    if (limit <= 0 || conversation.empty()) return {};
    auto s = prepare(db, "SELECT DISTINCT f.id,f.name FROM files f JOIN links l ON l.file_id=f.id WHERE l.conversation_id=? ORDER BY f.id LIMIT ?");
    sqlite3_bind_text(s.get(), 1, conversation.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(s.get(), 2, limit);
    std::vector<File> out;
    int result;
    while ((result=sqlite3_step(s.get())) == SQLITE_ROW) out.push_back({sqlite3_column_int64(s.get(),0), value(s.get(),1)});
    check_step(result,db);
    return out;
}
std::vector<File> attachments(sqlite3* db, const std::string& query, int limit) {
    if (!db) throw std::invalid_argument("database is required");
    if (limit <= 0) return {};
    std::istringstream input(query); std::vector<std::string> words;
    for (std::string word; input >> word;) words.push_back(word);
    if (words.empty()) return {};
    std::string sql="SELECT DISTINCT f.id,f.name FROM files f LEFT JOIN links l ON l.file_id=f.id WHERE 1=1";
    for (size_t i=0; i<words.size(); ++i)
        sql += " AND instr(lower(coalesce(f.name,'')||' '||coalesce(f.text,'')||' '||coalesce(l.conversation_title,'')),lower(?))>0";
    sql += " ORDER BY f.id LIMIT ?";
    auto s=prepare(db,sql); int index=1;
    for (const auto& word:words) {
        sqlite3_bind_text(s.get(),index++,word.c_str(),-1,SQLITE_TRANSIENT);
    }
    sqlite3_bind_int(s.get(),index,limit);
    std::vector<File> out; int result;
    while ((result=sqlite3_step(s.get())) == SQLITE_ROW) out.push_back({sqlite3_column_int64(s.get(),0),value(s.get(),1)});
    check_step(result,db);
    return out;
}
std::vector<Page> onenote(sqlite3* db, const std::string& query, int limit) {
    if (!db) throw std::invalid_argument("database is required");
    if (limit <= 0) return {};
    std::istringstream input(query);
    std::vector<std::string> words;
    for (std::string word; input >> word;) words.push_back(word);
    if (words.empty()) return {};
    std::string sql = "SELECT p.id,s.path,p.title,p.text FROM pages p JOIN sections s ON s.id=p.section_id WHERE 1=1";
    for (size_t i = 0; i < words.size(); ++i)
        sql += " AND (instr(lower(coalesce(p.title,'')||' '||coalesce(p.text,'')||' '||coalesce(s.path,'')),lower(?))>0 OR p.id IN (SELECT a.page_id FROM attachments a WHERE instr(lower(a.name),lower(?))>0))";
    sql += " ORDER BY p.id LIMIT ?";
    auto statement = prepare(db, sql);
    int parameter = 1;
    for (const auto& word : words) {
        sqlite3_bind_text(statement.get(), parameter++, word.c_str(), -1, SQLITE_TRANSIENT);
        sqlite3_bind_text(statement.get(), parameter++, word.c_str(), -1, SQLITE_TRANSIENT);
    }
    sqlite3_bind_int(statement.get(), parameter, limit);
    auto files = prepare(db, "SELECT id,name FROM attachments WHERE page_id=? ORDER BY id");
    std::vector<Page> pages;
    int status;
    while ((status = sqlite3_step(statement.get())) == SQLITE_ROW) {
        Page page{sqlite3_column_int64(statement.get(), 0), value(statement.get(), 1), value(statement.get(), 2), value(statement.get(), 3), {}};
        sqlite3_bind_int64(files.get(), 1, page.id);
        int file_status;
        while ((file_status = sqlite3_step(files.get())) == SQLITE_ROW)
            page.files.push_back({sqlite3_column_int64(files.get(), 0), value(files.get(), 1)});
        check_step(file_status, db);
        sqlite3_reset(files.get());
        sqlite3_clear_bindings(files.get());
        pages.push_back(std::move(page));
    }
    check_step(status, db);
    return pages;
}
}
