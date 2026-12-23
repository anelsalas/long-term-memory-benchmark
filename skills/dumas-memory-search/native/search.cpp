#include "search.hpp"
#include <winsqlite/winsqlite3.h>
#include <memory>
#include <sstream>
#include <stdexcept>
#include "vendor/nlohmann/json.hpp"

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
void import_history(sqlite3* db, const std::string& input) {
    if (!db) throw std::invalid_argument("database is required");
    auto data=nlohmann::json::parse(input);
    if (!data.is_array()) throw std::invalid_argument("Expected an array of conversations");
    auto exec=[&](const char* sql) {if (sqlite3_exec(db,sql,nullptr,nullptr,nullptr)!=SQLITE_OK) throw std::runtime_error(sqlite3_errmsg(db));};
    exec("CREATE TABLE IF NOT EXISTS history_messages(conversation_id TEXT NOT NULL,message_id TEXT NOT NULL,title TEXT NOT NULL,role TEXT NOT NULL,text TEXT NOT NULL,message_time TEXT NOT NULL DEFAULT '',PRIMARY KEY(conversation_id,message_id))");
    bool has_time=false; auto cols=prepare(db,"PRAGMA table_info(history_messages)"); int col_status;
    while((col_status=sqlite3_step(cols.get()))==SQLITE_ROW)if(value(cols.get(),1)=="message_time")has_time=true;
    check_step(col_status,db);cols.reset();
    if(!has_time)exec("ALTER TABLE history_messages ADD COLUMN message_time TEXT NOT NULL DEFAULT ''");
    auto ins=prepare(db,"INSERT OR REPLACE INTO history_messages(conversation_id,message_id,title,role,text,message_time) VALUES (?,?,?,?,?,?)");
    auto str=[](const nlohmann::json& obj,const char* key,const std::string& fallback=std::string()) {auto it=obj.find(key); return it!=obj.end() && it->is_string()?it->get<std::string>():fallback;};
    exec("BEGIN IMMEDIATE");
    try {
        for (const auto& conversation:data) {
            if (!conversation.is_object()) continue;
            auto cid=str(conversation,"id",str(conversation,"conversation_id"));
            auto title=str(conversation,"title","Untitled");
            auto map=conversation.find("mapping");
            if (cid.empty() || map==conversation.end() || !map->is_object()) continue;
            for (auto node=map->begin();node!=map->end();++node) {
                if (!node.value().is_object()) continue;
                auto msg=node.value().find("message");
                if (msg==node.value().end() || !msg->is_object()) continue;
                auto content=msg->find("content");
                if (content==msg->end() || !content->is_object()) continue;
                auto parts=content->find("parts");
                if (parts==content->end() || !parts->is_array()) continue;
                std::string body;
                for (const auto& part:*parts) if(part.is_string()) {if(!body.empty()) body+='\n';body+=part.get<std::string>();}
                if (body.empty()) continue;
                auto id=str(*msg,"id",node.key()); auto author=msg->find("author");
                auto role=author!=msg->end() && author->is_object()?str(*author,"role","unknown"):"unknown";
                auto stamp=msg->find("create_time");std::string time=stamp!=msg->end()&&!stamp->is_null()?stamp->dump():"";
                const std::string fields[]={cid,id,title,role,body,time};
                for(int i=0;i<6;i++) sqlite3_bind_text(ins.get(),i+1,fields[i].c_str(),-1,SQLITE_TRANSIENT);
                check_step(sqlite3_step(ins.get()),db); sqlite3_reset(ins.get());sqlite3_clear_bindings(ins.get());
            }
        }
        exec("COMMIT");
    } catch (...) {sqlite3_exec(db,"ROLLBACK",nullptr,nullptr,nullptr);throw;}
}
std::vector<Message> history(sqlite3* db,const std::string& query,int limit) {
    if(!db) throw std::invalid_argument("database is required");
    if(limit<=0) return {};
    std::istringstream in(query);std::vector<std::string> words;for(std::string w;in>>w;) words.push_back(w);
    if(words.empty())return {};
    std::string sql="SELECT conversation_id,message_id,title,role,text,message_time FROM history_messages WHERE 1=1";
    for(size_t i=0;i<words.size();i++)sql+=" AND instr(lower(title||' '||text),lower(?))>0";
    sql+=" ORDER BY conversation_id,message_id LIMIT ?";
    auto s=prepare(db,sql);int i=1;for(const auto& w:words)sqlite3_bind_text(s.get(),i++,w.c_str(),-1,SQLITE_TRANSIENT);sqlite3_bind_int(s.get(),i,limit);
    std::vector<Message> out;int status;while((status=sqlite3_step(s.get()))==SQLITE_ROW)out.push_back({value(s.get(),0),value(s.get(),1),value(s.get(),2),value(s.get(),3),value(s.get(),4),value(s.get(),5)});
    check_step(status,db);return out;
}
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
std::vector<MessageWithFiles> history_with_files(sqlite3* db,sqlite3* files_db,const std::string& query,int limit) {
    if(!db || !files_db) throw std::invalid_argument("Both databases are required");
    auto a=prepare(db,"SELECT value FROM source_meta WHERE key=?");
    auto b=prepare(files_db,"SELECT value FROM meta WHERE key=?");
    for(const char* key:{"archive","archive_size","archive_mtime_ns"}) {
        sqlite3_bind_text(a.get(),1,key,-1,SQLITE_STATIC);sqlite3_bind_text(b.get(),1,key,-1,SQLITE_STATIC);
        if(sqlite3_step(a.get())!=SQLITE_ROW || sqlite3_step(b.get())!=SQLITE_ROW || value(a.get(),0)!=value(b.get(),0))
            throw std::runtime_error("History and attachment indexes have different or missing sources");
        sqlite3_reset(a.get());sqlite3_clear_bindings(a.get());sqlite3_reset(b.get());sqlite3_clear_bindings(b.get());
    }
    std::vector<MessageWithFiles> result;
    for(auto& message:history(db,query,limit)) {
        auto files=related(files_db,message.conversation_id,201);bool more=files.size()>200;if(more)files.resize(200);
        result.push_back({std::move(message),std::move(files),more});
    }
    return result;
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
