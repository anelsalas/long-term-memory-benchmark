#include "search.hpp"
#include <cassert>
#include <iostream>
#include <winsqlite/winsqlite3.h>
#include <crtdbg.h>

int main() {
    try {
#ifdef _DEBUG
    _CrtSetReportMode(_CRT_ASSERT, _CRTDBG_MODE_FILE);_CrtSetReportFile(_CRT_ASSERT,_CRTDBG_FILE_STDERR);
#endif
    sqlite3* db = nullptr;
    assert(sqlite3_open(":memory:", &db) == SQLITE_OK);
    const char* setup =
        "CREATE TABLE sections(id INTEGER PRIMARY KEY,path TEXT);"
        "CREATE TABLE pages(id INTEGER PRIMARY KEY,section_id INTEGER,title TEXT,text TEXT);"
        "CREATE TABLE attachments(id INTEGER PRIMARY KEY,page_id INTEGER,kind TEXT,name TEXT);"
        "INSERT INTO sections VALUES(1,'bike.one');"
        "INSERT INTO pages VALUES(2,1,'Bicycle repair','Wheel diameter is 700');"
        "INSERT INTO attachments VALUES(3,2,'image','drawing.png');"
        "INSERT INTO pages VALUES(4,1,'Other','unrelated');";
    assert(sqlite3_exec(db, setup, nullptr, nullptr, nullptr) == SQLITE_OK);
    auto result = memory_search::onenote(db, "wheel bicycle", 10);
    assert(result.size() == 1 && result[0].id == 2);
    assert(result[0].section == "bike.one");
    assert(result[0].files.size() == 1 && result[0].files[0].id == 3);
    assert(result[0].files[0].name == "drawing.png");
    assert(memory_search::onenote(db, "missing", 10).empty());
    assert(memory_search::onenote(db, "drawing.png", 10).size() == 1);
    assert(memory_search::onenote(db, "wheel bicycle", 0).empty());
    assert(sqlite3_exec(db,"INSERT INTO pages VALUES(5,1,'Caf\xC3\xA9','informaci\xC3\xB3n')",nullptr,nullptr,nullptr)==SQLITE_OK);
    assert(memory_search::onenote(db,"CAF\xC3\x89, INFORMACI\xC3\x93N!",10).size()==1);
    sqlite3_close(db);
    assert(sqlite3_open(":memory:", &db) == SQLITE_OK);
    setup = "CREATE TABLE files(id INTEGER PRIMARY KEY,name TEXT,text TEXT,text_status TEXT);"
        "CREATE TABLE links(file_id INTEGER,conversation_id TEXT,conversation_title TEXT);"
        "INSERT INTO files VALUES(1,'drawing.png','','unsearchable');"
        "INSERT INTO files VALUES(2,'notes.txt','Wheel 700','indexed');"
        "INSERT INTO links VALUES(1,'chat-1','Bicycle repairs');"
        "INSERT INTO links VALUES(2,'chat-1','Bicycle repairs');"
        "INSERT INTO files VALUES(3,'other.png','','unsearchable');";
    assert(sqlite3_exec(db, setup, nullptr, nullptr, nullptr) == SQLITE_OK);
    const auto linked = memory_search::related(db, "chat-1", 20);
    assert(linked.size() == 2 && linked[0].id == 1 && linked[0].name == "drawing.png");
    assert(memory_search::related(db, "wrong", 20).empty());
    const auto matched = memory_search::attachments(db, "bicycle drawing", 20);
    assert(matched.size() == 1 && matched[0].id == 1);
    assert(sqlite3_exec(db, "INSERT INTO links VALUES(3,'chat-2','bicycle'); INSERT INTO links VALUES(3,'chat-3','pump');", nullptr, nullptr, nullptr) == SQLITE_OK);
    assert(memory_search::attachments(db, "bicycle pump", 20).empty());
    assert(sqlite3_exec(db,"INSERT INTO files VALUES(4,'caf\xC3\xA9.txt','','indexed')",nullptr,nullptr,nullptr)==SQLITE_OK);
    assert(memory_search::attachments(db,"CAF\xC3\x89!",20).size()==1);
    sqlite3* fresh=nullptr;sqlite3* enriched=nullptr;assert(sqlite3_open(":memory:",&fresh)==SQLITE_OK);assert(sqlite3_open(":memory:",&enriched)==SQLITE_OK);
    const char* structure="CREATE TABLE meta(key TEXT,value TEXT);INSERT INTO meta VALUES('archive','same');INSERT INTO meta VALUES('archive_size','10');INSERT INTO meta VALUES('archive_mtime_ns','20');CREATE TABLE files(id INTEGER PRIMARY KEY,outer_member TEXT,inner_member TEXT,name TEXT,text TEXT,text_status TEXT);";
    assert(sqlite3_exec(fresh,structure,nullptr,nullptr,nullptr)==SQLITE_OK && sqlite3_exec(enriched,structure,nullptr,nullptr,nullptr)==SQLITE_OK);
    assert(sqlite3_exec(fresh,"INSERT INTO files VALUES(1,'p.zip','image','image.png','','image-not-indexed')",nullptr,nullptr,nullptr)==SQLITE_OK);
    assert(sqlite3_exec(enriched,"INSERT INTO files VALUES(7,'p.zip','image','image.png','pump drawing','ocr-indexed')",nullptr,nullptr,nullptr)==SQLITE_OK);
    assert(memory_search::merge_attachment_text(fresh,enriched)==1);
    sqlite3_stmt* merged=nullptr;assert(sqlite3_prepare_v2(fresh,"SELECT text,text_status FROM files WHERE id=1",-1,&merged,nullptr)==SQLITE_OK);assert(sqlite3_step(merged)==SQLITE_ROW);assert(std::string(reinterpret_cast<const char*>(sqlite3_column_text(merged,0)))=="pump drawing");assert(std::string(reinterpret_cast<const char*>(sqlite3_column_text(merged,1)))=="ocr-indexed");sqlite3_finalize(merged);
    assert(sqlite3_exec(enriched,"UPDATE meta SET value='different' WHERE key='archive'",nullptr,nullptr,nullptr)==SQLITE_OK);bool rejected=false;try{memory_search::merge_attachment_text(fresh,enriched);}catch(...){rejected=true;}assert(rejected);sqlite3_close(enriched);sqlite3_close(fresh);
    sqlite3_close(db);
    assert(sqlite3_open(":memory:", &db) == SQLITE_OK);
    memory_search::import_history(db, R"([{"id":"chat-1","title":"Bike","mapping":{"node-1":{"message":{"id":"msg-1","create_time":1234.5,"author":{"role":"user"},"content":{"parts":["wheel size 700"]}}}}}])");
    auto messages=memory_search::history(db,"wheel bike",20);
    assert(messages.size()==1 && messages[0].conversation_id=="chat-1" && messages[0].message_id=="msg-1");
    assert(messages[0].role=="user" && messages[0].text=="wheel size 700");
    assert(messages[0].message_time=="1234.5");
    memory_search::import_history(db,R"([{"id":"chat-2","title":"Caf\u00e9","mapping":{"n":{"message":{"id":"m","content":{"parts":["informaci\u00f3n"]}}}}}])");
    assert(memory_search::history(db,"CAF\xC3\x89, INFORMACI\xC3\x93N!",10).size()==1);
    memory_search::import_history(db, R"([{"id":"chat-1","title":"Bike","mapping":{"node-1":{"message":{"id":"msg-1","author":{"role":"user"},"content":{"parts":["wheel size 700"]}}}}}])");
    assert(memory_search::history(db,"wheel",20).size()==1);
    assert(sqlite3_exec(db,"CREATE TABLE source_meta(key TEXT,value TEXT); INSERT INTO source_meta VALUES('archive','example'); INSERT INTO source_meta VALUES('archive_size','10'); INSERT INTO source_meta VALUES('archive_mtime_ns','20'); INSERT INTO source_meta VALUES('complete','1');",nullptr,nullptr,nullptr)==SQLITE_OK);
    sqlite3* link_db=nullptr;assert(sqlite3_open(":memory:",&link_db)==SQLITE_OK);
    assert(sqlite3_exec(link_db,"CREATE TABLE files(id INTEGER,name TEXT); CREATE TABLE links(file_id INTEGER,conversation_id TEXT); CREATE TABLE meta(key TEXT,value TEXT); INSERT INTO meta VALUES('archive','example'); INSERT INTO meta VALUES('archive_size','10'); INSERT INTO meta VALUES('archive_mtime_ns','20'); INSERT INTO files VALUES(9,'diagram.png'); INSERT INTO links VALUES(9,'chat-1');",nullptr,nullptr,nullptr)==SQLITE_OK);
    auto with_files=memory_search::history_with_files(db,link_db,"wheel",20);
    assert(with_files.size()==1 && with_files[0].files.size()==1 && with_files[0].files[0].id==9);
    assert(sqlite3_exec(db,"UPDATE source_meta SET value='0' WHERE key='complete'",nullptr,nullptr,nullptr)==SQLITE_OK);
    bool incomplete_refused=false;try {memory_search::history_with_files(db,link_db,"wheel",20);} catch(const std::exception&) {incomplete_refused=true;} assert(incomplete_refused);
    incomplete_refused=false;try {memory_search::history(db,"wheel",20);} catch(const std::exception&) {incomplete_refused=true;} assert(incomplete_refused);
    assert(sqlite3_exec(db,"UPDATE source_meta SET value='1' WHERE key='complete'",nullptr,nullptr,nullptr)==SQLITE_OK);
    assert(sqlite3_exec(link_db,"UPDATE meta SET value='other' WHERE key='archive'",nullptr,nullptr,nullptr)==SQLITE_OK);
    bool refused=false;try {memory_search::history_with_files(db,link_db,"wheel",20);} catch(const std::exception&) {refused=true;} assert(refused);
    sqlite3_close(link_db);
    sqlite3_close(db);
    std::cout << "OneNote search and source-linked attachments: passed\n";
    }catch(const std::exception& e){std::cerr << "Unexpected test error: " << e.what() << '\n';return 1;}
}
