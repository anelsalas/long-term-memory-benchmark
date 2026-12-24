#include "onenote.hpp"
#include <winsqlite/winsqlite3.h>
#include <memory>
#include <map>
#include <stdexcept>
namespace {
using Stmt=std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)>;
Stmt prepare(sqlite3* db,const char* sql){sqlite3_stmt* p=nullptr;if(sqlite3_prepare_v2(db,sql,-1,&p,nullptr)!=SQLITE_OK)throw std::runtime_error("Cannot compare OneNote indexes");return Stmt(p,sqlite3_finalize);}
std::string value(sqlite3_stmt* s,int col){auto p=sqlite3_column_text(s,col);return p?reinterpret_cast<const char*>(p):"";}
}
namespace memory_search {
OneReferenceResult verify_native_onenote_reference(sqlite3* db,sqlite3* reference){
    if(!db||!reference)throw std::invalid_argument("Both OneNote indexes are required");auto a=prepare(db,"SELECT value FROM meta WHERE key=?"),b=prepare(reference,"SELECT value FROM meta WHERE key=?");
    for(const char* key:{"archive","archive_size","archive_mtime_ns"}){sqlite3_bind_text(a.get(),1,key,-1,SQLITE_STATIC);sqlite3_bind_text(b.get(),1,key,-1,SQLITE_STATIC);if(sqlite3_step(a.get())!=SQLITE_ROW||sqlite3_step(b.get())!=SQLITE_ROW||value(a.get(),0)!=value(b.get(),0))throw std::runtime_error("OneNote indexes have different sources");sqlite3_reset(a.get());sqlite3_clear_bindings(a.get());sqlite3_reset(b.get());sqlite3_clear_bindings(b.get());}
    struct Previous {long long pages=0;int duplicates=0;};std::map<std::string,Previous> previous;auto old=prepare(reference,"SELECT s.path,(SELECT count(*) FROM pages p WHERE p.section_id=s.id) FROM sections s WHERE s.status='parsed'");int st;while((st=sqlite3_step(old.get()))==SQLITE_ROW){auto& entry=previous[value(old.get(),0)];entry.pages=sqlite3_column_int64(old.get(),1);++entry.duplicates;}if(st!=SQLITE_DONE)throw std::runtime_error("Cannot read reference index");
    if(sqlite3_exec(db,"CREATE TABLE IF NOT EXISTS native_onenote_reviews(section_id INTEGER PRIMARY KEY,previous_pages INTEGER NOT NULL,native_pages INTEGER NOT NULL);BEGIN IMMEDIATE;DELETE FROM native_onenote_reviews",nullptr,nullptr,nullptr)!=SQLITE_OK)throw std::runtime_error("Cannot initialize OneNote review");OneReferenceResult result;
    try{auto current=prepare(db,"SELECT s.id,s.path,(SELECT count(*) FROM native_onenote_pages p WHERE p.section_id=s.id) FROM sections s JOIN native_onenote_sections n ON n.section_id=s.id");auto insert=prepare(db,"INSERT INTO native_onenote_reviews VALUES(?,?,?)");while((st=sqlite3_step(current.get()))==SQLITE_ROW){auto found=previous.find(value(current.get(),1));if(found==previous.end() || found->second.duplicates!=1)continue;++result.checked;auto count=sqlite3_column_int64(current.get(),2);if(count!=found->second.pages){++result.different;sqlite3_bind_int64(insert.get(),1,sqlite3_column_int64(current.get(),0));sqlite3_bind_int64(insert.get(),2,found->second.pages);sqlite3_bind_int64(insert.get(),3,count);if(sqlite3_step(insert.get())!=SQLITE_DONE)throw std::runtime_error("Cannot record OneNote review");sqlite3_reset(insert.get());sqlite3_clear_bindings(insert.get());}}if(st!=SQLITE_DONE)throw std::runtime_error("Cannot read OneNote index");if(sqlite3_exec(db,"COMMIT",nullptr,nullptr,nullptr)!=SQLITE_OK)throw std::runtime_error("Cannot finish OneNote review");}catch(...){sqlite3_exec(db,"ROLLBACK",nullptr,nullptr,nullptr);throw;}return result;
}
}
