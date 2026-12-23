#include "search.hpp"
#include <cassert>
#include <iostream>
#include <winsqlite/winsqlite3.h>

int main() {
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
    sqlite3_close(db);
    std::cout << "OneNote search and source-linked attachments: passed\n";
}
