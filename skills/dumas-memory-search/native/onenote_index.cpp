#include "onenote.hpp"
#include "unicode.hpp"
#include <winsqlite/winsqlite3.h>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <set>
#include <windows.h>
#include <bcrypt.h>
#include <limits>

namespace {
using Stmt=std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)>;
Stmt prepare(sqlite3* db,const char* sql){sqlite3_stmt* p=nullptr;if(sqlite3_prepare_v2(db,sql,-1,&p,nullptr)!=SQLITE_OK)throw std::runtime_error(sqlite3_errmsg(db));return Stmt(p,sqlite3_finalize);}
void done(sqlite3* db,int s){if(s!=SQLITE_DONE)throw std::runtime_error(sqlite3_errmsg(db));}
void exec(sqlite3* db,const char* sql){if(sqlite3_exec(db,sql,nullptr,nullptr,nullptr)!=SQLITE_OK)throw std::runtime_error(sqlite3_errmsg(db));}
std::string value(sqlite3_stmt* s,int i){auto p=sqlite3_column_text(s,i);return p?reinterpret_cast<const char*>(p):"";}
void text(sqlite3_stmt* s,int i,const std::string& v){if(sqlite3_bind_text(s,i,v.c_str(),-1,SQLITE_TRANSIENT)!=SQLITE_OK)throw std::runtime_error("Cannot bind text");}
std::string digest(const std::string& bytes){
    BCRYPT_ALG_HANDLE algorithm=nullptr;if(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)<0)throw std::runtime_error("Cannot initialize file verification");
    struct Close {BCRYPT_ALG_HANDLE a;~Close(){BCryptCloseAlgorithmProvider(a,0);}} close{algorithm};
    unsigned char hash[32]{};if(bytes.size()>(std::numeric_limits<ULONG>::max)() || BCryptHash(algorithm,nullptr,0,reinterpret_cast<PUCHAR>(const_cast<char*>(bytes.data())),static_cast<ULONG>(bytes.size()),hash,sizeof(hash))<0)throw std::runtime_error("Cannot verify file");
    const char* hex="0123456789abcdef";std::string out;out.reserve(64);for(auto b:hash){out+=hex[b>>4];out+=hex[b&15];}return out;
}
}
namespace memory_search {
void store_onenote_stream(sqlite3* db,long long section_id,const OnePageProducer& producer){
    if(!db || section_id<=0 || !producer)throw std::invalid_argument("Section index is required");
    exec(db,"CREATE TABLE IF NOT EXISTS native_onenote_sections(section_id INTEGER PRIMARY KEY); CREATE TABLE IF NOT EXISTS native_onenote_pages(id INTEGER PRIMARY KEY,section_id INTEGER NOT NULL,ordinal INTEGER NOT NULL,source_page_id TEXT NOT NULL,title TEXT NOT NULL,text TEXT NOT NULL,UNIQUE(section_id,ordinal)); CREATE TABLE IF NOT EXISTS native_onenote_files(id INTEGER PRIMARY KEY,page_id INTEGER NOT NULL,ordinal INTEGER NOT NULL,source_object_id TEXT NOT NULL,name TEXT NOT NULL,kind TEXT NOT NULL,size INTEGER NOT NULL,has_data INTEGER NOT NULL,digest TEXT NOT NULL,UNIQUE(page_id,ordinal))");
    auto exists=prepare(db,"SELECT 1 FROM native_onenote_sections WHERE section_id=?");sqlite3_bind_int64(exists.get(),1,section_id);if(sqlite3_step(exists.get())==SQLITE_ROW)return;
    exec(db,"BEGIN IMMEDIATE");
    try{
        auto p=prepare(db,"INSERT INTO native_onenote_pages(section_id,ordinal,source_page_id,title,text) VALUES(?,?,?,?,?)");auto f=prepare(db,"INSERT INTO native_onenote_files(page_id,ordinal,source_object_id,name,kind,size,has_data,digest) VALUES(?,?,?,?,?,?,?,?)");
        size_t ordinal=0;std::set<std::string> page_ids;
        producer([&](const OnePage& page){if(page.id.empty() || !page_ids.insert(page.id).second)throw std::runtime_error("Missing or duplicate page ID");std::set<std::string> ids;for(const auto& file:page.files)if(!file.object_id.empty() && !ids.insert(file.object_id).second)throw std::runtime_error("Duplicate page file ID");sqlite3_bind_int64(p.get(),1,section_id);sqlite3_bind_int64(p.get(),2,static_cast<sqlite3_int64>(ordinal++));text(p.get(),3,page.id);text(p.get(),4,page.title);text(p.get(),5,page.text);done(db,sqlite3_step(p.get()));auto pid=sqlite3_last_insert_rowid(db);sqlite3_reset(p.get());sqlite3_clear_bindings(p.get());
            for(size_t file_ordinal=0;file_ordinal<page.files.size();++file_ordinal){const auto& file=page.files[file_ordinal];sqlite3_bind_int64(f.get(),1,pid);sqlite3_bind_int64(f.get(),2,static_cast<sqlite3_int64>(file_ordinal));text(f.get(),3,file.object_id);text(f.get(),4,file.name);text(f.get(),5,file.kind);sqlite3_bind_int64(f.get(),6,static_cast<sqlite3_int64>(file.bytes.size()));sqlite3_bind_int(f.get(),7,file.has_data?1:0);text(f.get(),8,file.has_data?digest(file.bytes):"");done(db,sqlite3_step(f.get()));sqlite3_reset(f.get());sqlite3_clear_bindings(f.get());}});
        auto finished=prepare(db,"INSERT INTO native_onenote_sections VALUES(?)");sqlite3_bind_int64(finished.get(),1,section_id);done(db,sqlite3_step(finished.get()));exec(db,"COMMIT");
    }catch(...){sqlite3_exec(db,"ROLLBACK",nullptr,nullptr,nullptr);throw;}
}
void store_onenote_section(sqlite3* db,long long section_id,const std::vector<OnePage>& pages){store_onenote_stream(db,section_id,[&](const OnePageSink& sink){for(const auto& page:pages)sink(page);});}
std::vector<NativeOneHit> search_native_onenote(sqlite3* db,const std::string& query,int limit){
    if(!db)throw std::invalid_argument("Index is required");if(limit<=0)return {};auto words=query_terms(query);register_unicode_lower(db);if(words.empty())return {};
    auto catalog=prepare(db,"SELECT 1 FROM sqlite_master WHERE type='table' AND name='sections'");auto catalog_state=sqlite3_step(catalog.get());if(catalog_state!=SQLITE_ROW && catalog_state!=SQLITE_DONE)throw std::runtime_error("Cannot inspect OneNote catalog");bool has_catalog=catalog_state==SQLITE_ROW;
    std::string sql="SELECT p.id,p.section_id,p.source_page_id,p.title,p.text FROM native_onenote_pages p WHERE 1=1";
    for(size_t i=0;i<words.size();++i){sql+=" AND (instr(unicode_lower(p.title||' '||p.text),unicode_lower(?))>0 OR p.id IN (SELECT page_id FROM native_onenote_files WHERE instr(unicode_lower(name),unicode_lower(?))>0)";if(has_catalog)sql+=" OR EXISTS (SELECT 1 FROM sections s WHERE s.id=p.section_id AND instr(unicode_lower(s.path),unicode_lower(?))>0)";sql+=")";}
    sql+=" ORDER BY p.id LIMIT ?";auto p=prepare(db,sql.c_str());int pos=1;for(const auto& w:words){text(p.get(),pos++,w);text(p.get(),pos++,w);if(has_catalog)text(p.get(),pos++,w);}sqlite3_bind_int(p.get(),pos,limit);
    auto f=prepare(db,"SELECT id,name,kind,size,has_data FROM native_onenote_files WHERE page_id=? ORDER BY id");std::vector<NativeOneHit> out;int state;
    while((state=sqlite3_step(p.get()))==SQLITE_ROW){auto rowid=sqlite3_column_int64(p.get(),0);NativeOneHit hit{sqlite3_column_int64(p.get(),1),value(p.get(),2),value(p.get(),3),value(p.get(),4),{}};sqlite3_bind_int64(f.get(),1,rowid);int fs;while((fs=sqlite3_step(f.get()))==SQLITE_ROW)hit.files.push_back({sqlite3_column_int64(f.get(),0),value(f.get(),1),value(f.get(),2),sqlite3_column_int64(f.get(),3),sqlite3_column_int(f.get(),4)!=0});done(db,fs);sqlite3_reset(f.get());sqlite3_clear_bindings(f.get());out.push_back(std::move(hit));}done(db,state);return out;
}
std::string find_onenote_file(const std::vector<OnePage>& pages,const std::string& page_id,const std::string& object_id){
    if(page_id.empty()||object_id.empty())throw std::invalid_argument("Page and object IDs are required");const OneFile* found=nullptr;
    for(const auto& page:pages)if(page.id==page_id)for(const auto& file:page.files)if(file.object_id==object_id){if(found)throw std::runtime_error("Ambiguous OneNote file");found=&file;}
    if(!found || !found->has_data)throw std::runtime_error("Original OneNote file is unavailable");return found->bytes;
}
std::string resolve_native_onenote_file(sqlite3* db,long long file_id,const std::vector<OnePage>& pages){
    if(!db || file_id<=0)throw std::invalid_argument("File index is required");auto s=prepare(db,"SELECT p.ordinal FROM native_onenote_files f JOIN native_onenote_pages p ON p.id=f.page_id WHERE f.id=?");sqlite3_bind_int64(s.get(),1,file_id);if(sqlite3_step(s.get())!=SQLITE_ROW)throw std::runtime_error("OneNote file not found");auto ordinal=sqlite3_column_int64(s.get(),0);if(sqlite3_step(s.get())!=SQLITE_DONE || ordinal<0 || static_cast<size_t>(ordinal)>=pages.size())throw std::runtime_error("Original OneNote file is unavailable");return resolve_native_onenote_file_at(db,file_id,ordinal,pages[static_cast<size_t>(ordinal)]);
}
std::string resolve_native_onenote_file_at(sqlite3* db,long long file_id,long long page_ordinal,const OnePage& page){
    if(!db || file_id<=0)throw std::invalid_argument("File index is required");auto s=prepare(db,"SELECT p.ordinal,f.ordinal,f.name,f.kind,f.size,f.has_data,f.digest FROM native_onenote_files f JOIN native_onenote_pages p ON p.id=f.page_id WHERE f.id=?");sqlite3_bind_int64(s.get(),1,file_id);if(sqlite3_step(s.get())!=SQLITE_ROW)throw std::runtime_error("OneNote file not found");auto ordinal=sqlite3_column_int64(s.get(),0),file_ordinal=sqlite3_column_int64(s.get(),1);auto name=value(s.get(),2),kind=value(s.get(),3);auto size=sqlite3_column_int64(s.get(),4);bool exists=sqlite3_column_int(s.get(),5)!=0;auto expected=value(s.get(),6);if(sqlite3_step(s.get())!=SQLITE_DONE || !exists || ordinal!=page_ordinal || file_ordinal<0 || static_cast<size_t>(file_ordinal)>=page.files.size())throw std::runtime_error("Original OneNote file is unavailable");const auto& file=page.files[static_cast<size_t>(file_ordinal)];if(!file.has_data || file.name!=name || file.kind!=kind || static_cast<sqlite3_int64>(file.bytes.size())!=size || digest(file.bytes)!=expected)throw std::runtime_error("OneNote file no longer matches the index");return file.bytes;
}
OneAlternateFile find_native_onenote_alternate(sqlite3* db,long long file_id){
    if(!db || file_id<=0)throw std::invalid_argument("File index is required");
    auto decimal=[](const std::string& v,size_t begin,size_t end){if(begin>=end)return false;for(size_t i=begin;i<end;++i)if(v[i]<'0'||v[i]>'9')return false;return true;};
    auto identity=[&](const std::string& v){if(v.size()<34 || v[32]!='-')return false;for(size_t i=0;i<32;++i)if(!((v[i]>='0'&&v[i]<='9')||(v[i]>='a'&&v[i]<='f')))return false;return decimal(v,33,v.size());};
    auto object_base=[&](const std::string& v){auto split=v.rfind('-');if(split==std::string::npos || !decimal(v,split+1,v.size()))return std::string();auto base=v.substr(0,split);return identity(base)?base:std::string();};
    auto source=prepare(db,"SELECT p.source_page_id,f.source_object_id,f.name,f.kind,f.has_data FROM native_onenote_files f JOIN native_onenote_pages p ON p.id=f.page_id WHERE f.id=?");sqlite3_bind_int64(source.get(),1,file_id);if(sqlite3_step(source.get())!=SQLITE_ROW)throw std::runtime_error("OneNote file not found");auto page=value(source.get(),0),object=object_base(value(source.get(),1)),name=value(source.get(),2),kind=value(source.get(),3);bool available=sqlite3_column_int(source.get(),4)!=0;if(sqlite3_step(source.get())!=SQLITE_DONE || available || !identity(page) || object.empty())throw std::runtime_error("No verified alternate for OneNote file");
    auto candidates=prepare(db,"SELECT f.id,p.section_id,f.source_object_id,f.digest,f.size FROM native_onenote_files f JOIN native_onenote_pages p ON p.id=f.page_id WHERE p.source_page_id=? AND f.name=? AND f.kind=? AND f.has_data=1 ORDER BY f.id");text(candidates.get(),1,page);text(candidates.get(),2,name);text(candidates.get(),3,kind);OneAlternateFile result{};std::string digest_value;sqlite3_int64 size=-1;int state;
    while((state=sqlite3_step(candidates.get()))==SQLITE_ROW){if(object_base(value(candidates.get(),2))!=object)continue;auto digest=value(candidates.get(),3);auto bytes=sqlite3_column_int64(candidates.get(),4);if(digest.size()!=64 || bytes<=0)throw std::runtime_error("Unverifiable alternate OneNote file");if(result.file_id && (digest!=digest_value || bytes!=size))throw std::runtime_error("Ambiguous alternate OneNote file");if(!result.file_id){result.file_id=sqlite3_column_int64(candidates.get(),0);result.section_id=sqlite3_column_int64(candidates.get(),1);digest_value=digest;size=bytes;}}
    done(db,state);if(!result.file_id)throw std::runtime_error("No verified alternate for OneNote file");return result;
}
}
