#include "archive.hpp"
#include "search.hpp"
#include "cabinet.hpp"
#include "vendor/miniz/miniz.h"
#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <iostream>
#include <windows.h>
#include <winsqlite/winsqlite3.h>

int main() {
    try {
    auto root=std::filesystem::temp_directory_path()/(L"dumas-native-archive-test-"+std::to_wstring(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(std::filesystem::create_directory(root));
    auto outer=root/L"outer.zip", target=root/L"recovered.bin";
    mz_zip_archive inner{};assert(mz_zip_writer_init_heap(&inner,0,0));
    const char content[]="original bytes";
    assert(mz_zip_writer_add_mem(&inner,"folder/picture.bin",content,sizeof(content)-1,0));
    assert(mz_zip_writer_add_mem(&inner,"duplicate.bin",content,sizeof(content)-1,0));
    assert(mz_zip_writer_add_mem(&inner,"duplicate.bin",content,sizeof(content)-1,0));
    const char json[]="[{\"id\":\"c1\",\"title\":\"Bike\",\"mapping\":{\"n1\":{\"message\":{\"id\":\"m1\",\"content\":{\"parts\":[\"wheel details file-abc\"]}}}}}]";
    assert(mz_zip_writer_add_mem(&inner,"conversations-1.json",json,sizeof(json)-1,0));
    const char names[]="{\"file-abc.dat\":\"manual.txt\"}";assert(mz_zip_writer_add_mem(&inner,"conversation_asset_file_names.json",names,sizeof(names)-1,0));
    assert(mz_zip_writer_add_mem(&inner,"file-abc.dat",content,sizeof(content)-1,0));
    void* data=nullptr;size_t size=0;assert(mz_zip_writer_finalize_heap_archive(&inner,&data,&size));mz_zip_writer_end(&inner);
    mz_zip_archive zip{};assert(mz_zip_writer_init_file(&zip,outer.string().c_str(),0));
    assert(mz_zip_writer_add_mem(&zip,"attachments.zip",data,size,0));
    assert(mz_zip_writer_add_mem(&zip,"Conversations/chats.zip",data,size,0));mz_free(data);
    assert(mz_zip_writer_add_mem(&zip,"notebook/section.one",content,sizeof(content)-1,0));
    std::ifstream fixture(TEST_FIXTURE_PATH,std::ios::binary);std::vector<char> cab((std::istreambuf_iterator<char>(fixture)),{});assert(!cab.empty());fixture.close();
    auto listed=memory_search::list_cabinet(std::filesystem::path(TEST_FIXTURE_PATH));assert(listed.size()==1 && listed[0].name=="section.one" && listed[0].size==14);
    assert(mz_zip_writer_add_mem(&zip,"notebook.onepkg",cab.data(),cab.size(),0));
    assert(mz_zip_writer_finalize_archive(&zip));mz_zip_writer_end(&zip);
    sqlite3* catalog=nullptr;assert(sqlite3_open(":memory:",&catalog)==SQLITE_OK);
    assert(memory_search::catalog_onenote_archive(catalog,outer)==2);
    sqlite3_stmt* parent=nullptr;assert(sqlite3_prepare_v2(catalog,"SELECT id FROM sections WHERE path='notebook.onepkg'",-1,&parent,nullptr)==SQLITE_OK);assert(sqlite3_step(parent)==SQLITE_ROW);auto parent_id=sqlite3_column_int64(parent,0);sqlite3_finalize(parent);
    assert(memory_search::catalog_nested_onenote_package(catalog,parent_id)==1);sqlite3_close(catalog);
    sqlite3* attachments=nullptr;assert(sqlite3_open(":memory:",&attachments)==SQLITE_OK);
    assert(memory_search::catalog_chat_attachments(attachments,outer)==1);
    auto chat_files=memory_search::related(attachments,"c1",10);assert(chat_files.size()==1 && chat_files[0].name=="manual.txt");
    auto chat_output=root/L"chatfile.bin";memory_search::recover_attachment(attachments,chat_files[0].id,chat_output);assert(std::filesystem::file_size(chat_output)==sizeof(content)-1);sqlite3_close(attachments);std::filesystem::remove(chat_output);
    memory_search::extract_nested(outer,"attachments.zip","folder/picture.bin",target);
    std::ifstream recovered(target,std::ios::binary);std::string text((std::istreambuf_iterator<char>(recovered)),{});
    assert(text=="original bytes");recovered.close();
    bool refused=false;try{memory_search::extract_nested(outer,"attachments.zip","folder/picture.bin",target);}catch(...){refused=true;}assert(refused);
    auto missing=root/L"missing.bin";std::filesystem::remove(missing);
    refused=false;try{memory_search::extract_nested(outer,"attachments.zip","wrong.bin",missing);}catch(...){refused=true;}assert(refused && !std::filesystem::exists(missing));
    refused=false;try{memory_search::extract_nested(outer,"attachments.zip","duplicate.bin",missing);}catch(...){refused=true;}assert(refused && !std::filesystem::exists(missing));
    sqlite3* db=nullptr;assert(sqlite3_open(":memory:",&db)==SQLITE_OK);
    assert(sqlite3_exec(db,"CREATE TABLE meta(key TEXT,value TEXT); CREATE TABLE files(id INTEGER,outer_member TEXT,inner_member TEXT); INSERT INTO files VALUES(1,'attachments.zip','folder/picture.bin');",nullptr,nullptr,nullptr)==SQLITE_OK);
    WIN32_FILE_ATTRIBUTE_DATA info{};assert(GetFileAttributesExW(outer.c_str(),GetFileExInfoStandard,&info));
    ULARGE_INTEGER stamp{};stamp.LowPart=info.ftLastWriteTime.dwLowDateTime;stamp.HighPart=info.ftLastWriteTime.dwHighDateTime;
    auto ns=std::to_string((stamp.QuadPart-116444736000000000ULL)*100ULL);
    sqlite3_stmt* statement=nullptr;assert(sqlite3_prepare_v2(db,"INSERT INTO meta VALUES (?,?)",-1,&statement,nullptr)==SQLITE_OK);
    std::string path=outer.u8string(), bytes=std::to_string(std::filesystem::file_size(outer));
    for(const auto& item:std::vector<std::pair<std::string,std::string>>{{"archive",path},{"archive_size",bytes},{"archive_mtime_ns",ns}}){sqlite3_bind_text(statement,1,item.first.c_str(),-1,SQLITE_TRANSIENT);sqlite3_bind_text(statement,2,item.second.c_str(),-1,SQLITE_TRANSIENT);assert(sqlite3_step(statement)==SQLITE_DONE);sqlite3_reset(statement);sqlite3_clear_bindings(statement);}sqlite3_finalize(statement);
    memory_search::import_history_archive(db,outer);
    assert(memory_search::history(db,"wheel",10).size()==1);
    memory_search::import_history_archive(db,outer);
    assert(memory_search::history(db,"wheel",10).size()==1);
    auto linked=root/L"linked.bin";memory_search::recover_attachment(db,1,linked);assert(std::filesystem::file_size(linked)==sizeof(content)-1);
    assert(sqlite3_exec(db,"CREATE TABLE sections(id INTEGER PRIMARY KEY,member_index INTEGER,path TEXT,size INTEGER,status TEXT,error_type TEXT); INSERT INTO sections(id,path) VALUES(8,'notebook/section.one');",nullptr,nullptr,nullptr)==SQLITE_OK);
    auto section=root/L"section.one";memory_search::recover_onenote_section(db,8,section);assert(std::filesystem::file_size(section)==sizeof(content)-1);
    assert(sqlite3_exec(db,"CREATE TABLE package_members(section_id INTEGER PRIMARY KEY,parent_id INTEGER,entry_name TEXT,UNIQUE(parent_id,entry_name)); INSERT INTO sections(id,path) VALUES(10,'notebook.onepkg'); INSERT INTO sections(id,path) VALUES(11,'notebook.onepkg::section.one'); INSERT INTO package_members VALUES(11,10,'section.one'); INSERT INTO sections(id,member_index,path,size,status) VALUES(20,2,'notebook.onepkg',114,'package-not-indexed');",nullptr,nullptr,nullptr)==SQLITE_OK);
    auto nested_section=root/L"nested.one";memory_search::recover_onenote_section(db,11,nested_section);assert(std::filesystem::file_size(nested_section)==sizeof(content)-1);
    assert(memory_search::catalog_nested_onenote_package(db,20)==1);
    sqlite3_stmt* member=nullptr;assert(sqlite3_prepare_v2(db,"SELECT section_id FROM package_members WHERE parent_id=20",-1,&member,nullptr)==SQLITE_OK);assert(sqlite3_step(member)==SQLITE_ROW);auto nested_id=sqlite3_column_int64(member,0);sqlite3_finalize(member);
    auto catalogued=root/L"catalogued.one";memory_search::recover_onenote_section(db,nested_id,catalogued);assert(std::filesystem::file_size(catalogued)==sizeof(content)-1);
    assert(sqlite3_exec(db,"UPDATE meta SET value='0' WHERE key='archive_size'",nullptr,nullptr,nullptr)==SQLITE_OK);
    auto changed=root/L"changed.bin";refused=false;try{memory_search::recover_attachment(db,1,changed);}catch(...){refused=true;}assert(refused && !std::filesystem::exists(changed));
    sqlite3_close(db);std::filesystem::remove(linked);std::filesystem::remove(section);std::filesystem::remove(nested_section);std::filesystem::remove(catalogued);
    std::filesystem::remove(target);std::filesystem::remove(outer);std::filesystem::remove(root);
    }catch(const std::exception& e){std::cerr << "Unexpected test error: " << e.what() << '\n';return 1;}
}
