#include "archive.hpp"
#include "search.hpp"
#include "cabinet.hpp"
#include "vendor/nlohmann/json.hpp"
#include "vendor/miniz/miniz.h"
#include <windows.h>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <vector>
#include <regex>
#include <map>
#include <limits>
#include <set>
#include <unordered_map>
#include <io.h>
#include <winsqlite/winsqlite3.h>

namespace {
using ScopedFile=std::unique_ptr<FILE,decltype(&fclose)>;
struct TempCab {std::filesystem::path path;ScopedFile file{nullptr,fclose};TempCab(){wchar_t base[MAX_PATH+1]{},name[MAX_PATH+1]{};if(!GetTempPathW(MAX_PATH,base)||!GetTempFileNameW(base,L"dcb",0,name))throw std::runtime_error("Cannot stage notebook package");path=name;FILE* f=nullptr;if(_wfopen_s(&f,name,L"w+b")!=0){DeleteFileW(name);throw std::runtime_error("Cannot stage notebook package");}file.reset(f);}~TempCab(){file.reset();if(!path.empty())DeleteFileW(path.c_str());}void close(){if(fflush(file.get())!=0)throw std::runtime_error("Cannot stage notebook package");file.reset();}};
struct CabinetCache {std::string source,parent,size,time;std::unique_ptr<TempCab> package;};
thread_local CabinetCache cabinet_cache;
struct Zip {mz_zip_archive z{}; bool active=false; ~Zip(){if(active)mz_zip_reader_end(&z);} void open(FILE* f){if(!mz_zip_reader_init_cfile(&z,f,0,0))throw std::runtime_error("Invalid ZIP archive");active=true;}};
ScopedFile open_file(const std::filesystem::path& path) {FILE* f=nullptr;if(_wfopen_s(&f,path.c_str(),L"rb")!=0)throw std::runtime_error("Cannot open archive");return ScopedFile(f,fclose);}
mz_uint unique_entry(Zip& zip,const std::string& name,mz_uint64 cap) {
    mz_uint found=0,count=0;
    for(mz_uint i=0;i<mz_zip_reader_get_num_files(&zip.z);++i){
        auto n=mz_zip_reader_get_filename(&zip.z,i,nullptr,0);if(!n)throw std::runtime_error("Invalid ZIP member");
        std::vector<char> buf(n);if(mz_zip_reader_get_filename(&zip.z,i,buf.data(),n)!=n)throw std::runtime_error("Invalid ZIP member");
        if(name==buf.data()){found=i;++count;}
    }
    if(count!=1)throw std::runtime_error("ZIP member missing or ambiguous");
    mz_zip_archive_file_stat st{};if(!mz_zip_reader_file_stat(&zip.z,found,&st)||st.m_is_directory||st.m_uncomp_size>cap)throw std::runtime_error("ZIP member unavailable or too large");
    return found;
}
size_t write_file(void* context,mz_uint64 offset,const void* buf,size_t n){
    FILE* f=static_cast<FILE*>(context);if(_ftelli64(f)<0 || static_cast<mz_uint64>(_ftelli64(f))!=offset)return 0;return fwrite(buf,1,n,f);
}
size_t write_handle(void* context,mz_uint64,const void* buf,size_t n){
    HANDLE h=static_cast<HANDLE>(context);DWORD written=0;if(n>MAXDWORD || !WriteFile(h,buf,static_cast<DWORD>(n),&written,nullptr))return 0;return written;
}
std::string filename(Zip& zip,mz_uint i){auto n=mz_zip_reader_get_filename(&zip.z,i,nullptr,0);if(!n)throw std::runtime_error("Invalid ZIP member");std::vector<char>b(n);if(mz_zip_reader_get_filename(&zip.z,i,b.data(),n)!=n)throw std::runtime_error("Invalid ZIP member");return b.data();}
std::string extracted(Zip& zip,mz_uint index,mz_uint64 cap){mz_zip_archive_file_stat st{};if(!mz_zip_reader_file_stat(&zip.z,index,&st)||!st.m_is_supported||st.m_uncomp_size>cap)throw std::runtime_error("ZIP content unavailable or too large");size_t size=0;void* raw=mz_zip_reader_extract_to_heap(&zip.z,index,&size,0);if(!raw && st.m_uncomp_size!=0)throw std::runtime_error("Cannot read ZIP member");std::unique_ptr<void,decltype(&mz_free)> p(raw,mz_free);if(size!=st.m_uncomp_size)throw std::runtime_error("ZIP member size mismatch");return raw?std::string(static_cast<const char*>(raw),size):std::string();}
bool ends_with(const std::string& value,const std::string& suffix){return value.size()>=suffix.size() && value.compare(value.size()-suffix.size(),suffix.size(),suffix)==0;}
void refs(const nlohmann::json& root,const std::unordered_map<std::string,std::string>& known,std::set<std::string>& found){
    static const std::regex pattern("file[-_][A-Za-z0-9_-]+");std::vector<const nlohmann::json*> todo{&root};
    while(!todo.empty()){auto p=todo.back();todo.pop_back();if(p->is_object() || p->is_array()){for(const auto& child:*p)todo.push_back(&child);}else if(p->is_string()){const auto& value=p->get_ref<const std::string&>();for(std::sregex_iterator i(value.begin(),value.end(),pattern),end;i!=end;++i){auto token=i->str();if(known.find(token)!=known.end())found.insert(token);}}}
}
std::string basename(const std::string& name){auto pos=name.find_last_of("/\\");return pos==std::string::npos?name:name.substr(pos+1);}
bool text_extension(const std::string& ext){static const std::set<std::string> values={".txt",".md",".csv",".json",".xml",".html",".htm",".log",".py",".cpp",".hpp"};return values.count(ext)!=0;}
bool image_extension(const std::string& ext){static const std::set<std::string> values={".png",".jpg",".jpeg",".webp",".bmp",".gif"};return values.count(ext)!=0;}
std::pair<std::string,std::string> identity(FILE* file){
    BY_HANDLE_FILE_INFORMATION info{};auto handle=reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(file)));
    if(handle==INVALID_HANDLE_VALUE || !GetFileInformationByHandle(handle,&info))throw std::runtime_error("Cannot inspect source archive");
    ULARGE_INTEGER size{},stamp{};size.LowPart=info.nFileSizeLow;size.HighPart=info.nFileSizeHigh;stamp.LowPart=info.ftLastWriteTime.dwLowDateTime;stamp.HighPart=info.ftLastWriteTime.dwHighDateTime;
    if(stamp.QuadPart<116444736000000000ULL)throw std::runtime_error("Invalid archive timestamp");
    return {std::to_string(size.QuadPart),std::to_string((stamp.QuadPart-116444736000000000ULL)*100ULL)};
}
std::string column(sqlite3_stmt* s,int n){auto p=sqlite3_column_text(s,n);return p?reinterpret_cast<const char*>(p):"";}
std::string metadata(sqlite3* db,const char* key){
    sqlite3_stmt* raw=nullptr;if(sqlite3_prepare_v2(db,"SELECT value FROM meta WHERE key=?",-1,&raw,nullptr)!=SQLITE_OK)throw std::runtime_error("Invalid index metadata");
    std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> s(raw,sqlite3_finalize);sqlite3_bind_text(s.get(),1,key,-1,SQLITE_STATIC);
    if(sqlite3_step(s.get())!=SQLITE_ROW)throw std::runtime_error("Missing index metadata");auto result=column(s.get(),0);
    if(sqlite3_step(s.get())!=SQLITE_DONE)throw std::runtime_error("Ambiguous index metadata");return result;
}
void verify(FILE* file,sqlite3* db){
    BY_HANDLE_FILE_INFORMATION info{};auto handle=reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(file)));
    if(handle==INVALID_HANDLE_VALUE || !GetFileInformationByHandle(handle,&info))throw std::runtime_error("Cannot inspect source archive");
    ULARGE_INTEGER size{},stamp{};size.LowPart=info.nFileSizeLow;size.HighPart=info.nFileSizeHigh;stamp.LowPart=info.ftLastWriteTime.dwLowDateTime;stamp.HighPart=info.ftLastWriteTime.dwHighDateTime;
    if(stamp.QuadPart<116444736000000000ULL || std::to_string(size.QuadPart)!=metadata(db,"archive_size") || std::to_string((stamp.QuadPart-116444736000000000ULL)*100ULL)!=metadata(db,"archive_mtime_ns"))throw std::runtime_error("The original archive has changed");
}
void extract_from_file(FILE* source,const std::string& outer_name,const std::string& inner_name,const std::filesystem::path& output){
    Zip outer;outer.open(source);
    auto outer_index=unique_entry(outer,outer_name,2ULL*1024*1024*1024);
    FILE* raw=nullptr;if(tmpfile_s(&raw)!=0)throw std::runtime_error("Cannot stage nested archive");ScopedFile staged(raw,fclose);
    if(!mz_zip_reader_extract_to_callback(&outer.z,outer_index,write_file,staged.get(),0) || fflush(staged.get())!=0 || _fseeki64(staged.get(),0,SEEK_SET)!=0)throw std::runtime_error("Cannot stage nested archive");
    Zip inner;inner.open(staged.get());auto inner_index=unique_entry(inner,inner_name,512ULL*1024*1024);
    HANDLE handle=CreateFileW(output.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(handle==INVALID_HANDLE_VALUE)throw std::runtime_error("Cannot create output; it may already exist");
    bool ok=mz_zip_reader_extract_to_callback(&inner.z,inner_index,write_handle,handle,0)!=0;
    if(!CloseHandle(handle))ok=false;
    if(!ok){DeleteFileW(output.c_str());throw std::runtime_error("Cannot extract original file");}
}
}
namespace memory_search {
void extract_nested(const std::filesystem::path& archive,const std::string& outer_name,const std::string& inner_name,const std::filesystem::path& output){
    auto source=open_file(archive);extract_from_file(source.get(),outer_name,inner_name,output);
}
void recover_attachment(sqlite3* db,long long id,const std::filesystem::path& output){
    if(!db)throw std::invalid_argument("Index is required");
    sqlite3_stmt* raw=nullptr;if(sqlite3_prepare_v2(db,"SELECT outer_member,inner_member FROM files WHERE id=?",-1,&raw,nullptr)!=SQLITE_OK)throw std::runtime_error("Invalid attachment index");
    std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> s(raw,sqlite3_finalize);sqlite3_bind_int64(s.get(),1,id);
    if(sqlite3_step(s.get())!=SQLITE_ROW)throw std::runtime_error("Attachment not found");auto outer=column(s.get(),0),inner=column(s.get(),1);
    if(sqlite3_step(s.get())!=SQLITE_DONE)throw std::runtime_error("Ambiguous attachment");
    auto path=std::filesystem::u8path(metadata(db,"archive"));auto source=open_file(path);verify(source.get(),db);
    extract_from_file(source.get(),outer,inner,output);
}
void recover_onenote_section(sqlite3* db,long long id,const std::filesystem::path& output){
    if(!db)throw std::invalid_argument("Index is required");
    sqlite3_stmt* raw=nullptr;if(sqlite3_prepare_v2(db,"SELECT path FROM sections WHERE id=?",-1,&raw,nullptr)!=SQLITE_OK)throw std::runtime_error("Invalid OneNote index");
    std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> s(raw,sqlite3_finalize);sqlite3_bind_int64(s.get(),1,id);
    if(sqlite3_step(s.get())!=SQLITE_ROW)throw std::runtime_error("OneNote section not found");auto member=column(s.get(),0);
    if(sqlite3_step(s.get())!=SQLITE_DONE)throw std::runtime_error("Ambiguous OneNote section");
    std::string parent,entry;sqlite3_stmt* table_raw=nullptr;if(sqlite3_prepare_v2(db,"SELECT 1 FROM sqlite_master WHERE type='table' AND name='package_members'",-1,&table_raw,nullptr)!=SQLITE_OK)throw std::runtime_error("Invalid OneNote index");
    std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> table(table_raw,sqlite3_finalize);
    if(sqlite3_step(table.get())==SQLITE_ROW){sqlite3_stmt* qraw=nullptr;if(sqlite3_prepare_v2(db,"SELECT p.path,pm.entry_name FROM package_members pm JOIN sections p ON p.id=pm.parent_id WHERE pm.section_id=?",-1,&qraw,nullptr)!=SQLITE_OK)throw std::runtime_error("Invalid notebook package index");std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> q(qraw,sqlite3_finalize);sqlite3_bind_int64(q.get(),1,id);if(sqlite3_step(q.get())==SQLITE_ROW){parent=column(q.get(),0);entry=column(q.get(),1);if(sqlite3_step(q.get())!=SQLITE_DONE || parent.find("::")!=std::string::npos || member!=parent+"::"+entry)throw std::runtime_error("Ambiguous notebook package");}}
    auto source=open_file(std::filesystem::u8path(metadata(db,"archive")));verify(source.get(),db);
    unsigned char signature[4]{};if(fread(signature,1,4,source.get())!=4 || _fseeki64(source.get(),0,SEEK_SET)!=0)throw std::runtime_error("Cannot read source archive");
    if(!parent.empty()){
        auto source_name=metadata(db,"archive"),source_size=metadata(db,"archive_size"),source_time=metadata(db,"archive_mtime_ns");
        if(!cabinet_cache.package || cabinet_cache.source!=source_name || cabinet_cache.parent!=parent || cabinet_cache.size!=source_size || cabinet_cache.time!=source_time){
            cabinet_cache.package.reset();Zip zip;zip.open(source.get());auto package=unique_entry(zip,parent,2ULL*1024*1024*1024);auto staged=std::make_unique<TempCab>();
            if(!mz_zip_reader_extract_to_callback(&zip.z,package,write_file,staged->file.get(),0))throw std::runtime_error("Cannot stage notebook package");staged->close();verify(source.get(),db);cabinet_cache.source=source_name;cabinet_cache.parent=parent;cabinet_cache.size=source_size;cabinet_cache.time=source_time;cabinet_cache.package=std::move(staged);
        }
        extract_cabinet(cabinet_cache.package->path,entry,output);return;
    }
    if(member.find("::")!=std::string::npos)throw std::runtime_error("Notebook package relationship is unavailable");
    if(signature[0]=='M' && signature[1]=='S' && signature[2]=='C' && signature[3]=='F'){
        auto source_name=metadata(db,"archive"),source_size=metadata(db,"archive_size"),source_time=metadata(db,"archive_mtime_ns");
        if(!cabinet_cache.package || cabinet_cache.source!=source_name || !cabinet_cache.parent.empty() || cabinet_cache.size!=source_size || cabinet_cache.time!=source_time){
            cabinet_cache.package.reset();auto staged=std::make_unique<TempCab>();std::vector<char> buffer(1024*1024);size_t n;while((n=fread(buffer.data(),1,buffer.size(),source.get()))!=0)if(fwrite(buffer.data(),1,n,staged->file.get())!=n)throw std::runtime_error("Cannot stage notebook package");if(ferror(source.get()))throw std::runtime_error("Cannot read notebook package");staged->close();verify(source.get(),db);cabinet_cache.source=source_name;cabinet_cache.parent.clear();cabinet_cache.size=source_size;cabinet_cache.time=source_time;cabinet_cache.package=std::move(staged);
        }
        extract_cabinet(cabinet_cache.package->path,member,output);return;
    }
    cabinet_cache.package.reset();
    Zip zip;zip.open(source.get());auto index=unique_entry(zip,member,2ULL*1024*1024*1024);
    HANDLE handle=CreateFileW(output.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(handle==INVALID_HANDLE_VALUE)throw std::runtime_error("Cannot create output; it may already exist");
    bool ok=mz_zip_reader_extract_to_callback(&zip.z,index,write_handle,handle,0)!=0;if(!CloseHandle(handle))ok=false;
    if(!ok){DeleteFileW(output.c_str());throw std::runtime_error("Cannot extract OneNote section");}
}
void import_history_archive(sqlite3* db,const std::filesystem::path& archive){
    if(!db)throw std::invalid_argument("Index is required");
    auto path=std::filesystem::weakly_canonical(archive);auto source=open_file(path);auto attrs=identity(source.get());
    auto exec=[&](const char* sql){if(sqlite3_exec(db,sql,nullptr,nullptr,nullptr)!=SQLITE_OK)throw std::runtime_error(sqlite3_errmsg(db));};
    auto table= [&](){sqlite3_stmt* q=nullptr;if(sqlite3_prepare_v2(db,"SELECT 1 FROM sqlite_master WHERE type='table' AND name='history_messages'",-1,&q,nullptr)!=SQLITE_OK)throw std::runtime_error("Cannot inspect index");std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> p(q,sqlite3_finalize);return sqlite3_step(p.get())==SQLITE_ROW;}();
    bool has_meta=false;{sqlite3_stmt* q=nullptr;if(sqlite3_prepare_v2(db,"SELECT 1 FROM sqlite_master WHERE type='table' AND name='source_meta'",-1,&q,nullptr)!=SQLITE_OK)throw std::runtime_error("Cannot inspect source");std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> p(q,sqlite3_finalize);has_meta=sqlite3_step(p.get())==SQLITE_ROW;}
    if(!has_meta && table)throw std::runtime_error("Cannot attach an unverified existing history index");
    exec("CREATE TABLE IF NOT EXISTS source_meta(key TEXT PRIMARY KEY,value TEXT NOT NULL)");
    auto get=[&](const char* key){sqlite3_stmt* q=nullptr;if(sqlite3_prepare_v2(db,"SELECT value FROM source_meta WHERE key=?",-1,&q,nullptr)!=SQLITE_OK)throw std::runtime_error("Cannot inspect source");std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> p(q,sqlite3_finalize);sqlite3_bind_text(p.get(),1,key,-1,SQLITE_STATIC);return sqlite3_step(p.get())==SQLITE_ROW?column(p.get(),0):std::string();};
    const auto path8=path.u8string();if(has_meta && (get("archive")!=path8 || get("archive_size")!=attrs.first || get("archive_mtime_ns")!=attrs.second))throw std::runtime_error("History index has a different source");
    auto set=[&](const char* key,const std::string& value){sqlite3_stmt* q=nullptr;if(sqlite3_prepare_v2(db,"INSERT OR REPLACE INTO source_meta VALUES(?,?)",-1,&q,nullptr)!=SQLITE_OK)throw std::runtime_error("Cannot write source metadata");std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> p(q,sqlite3_finalize);sqlite3_bind_text(p.get(),1,key,-1,SQLITE_STATIC);sqlite3_bind_text(p.get(),2,value.c_str(),-1,SQLITE_TRANSIENT);if(sqlite3_step(p.get())!=SQLITE_DONE)throw std::runtime_error("Cannot write source metadata");};
    set("archive",path8);set("archive_size",attrs.first);set("archive_mtime_ns",attrs.second);set("complete","0");
    Zip outer;outer.open(source.get());size_t parts=0;std::regex wanted("(^|/)conversations(-[0-9]+)?\\.json$");
    for(mz_uint i=0;i<mz_zip_reader_get_num_files(&outer.z);++i){
        auto name=filename(outer,i);if(name.rfind("Conversations/",0)!=0 || name.size()<4 || name.substr(name.size()-4)!=".zip")continue;
        auto index=unique_entry(outer,name,2ULL*1024*1024*1024);FILE* raw=nullptr;if(tmpfile_s(&raw)!=0)throw std::runtime_error("Cannot stage conversation archive");ScopedFile staged(raw,fclose);
        if(!mz_zip_reader_extract_to_callback(&outer.z,index,write_file,staged.get(),0)||fflush(staged.get())!=0||_fseeki64(staged.get(),0,SEEK_SET)!=0)throw std::runtime_error("Cannot stage conversation archive");
        Zip inner;inner.open(staged.get());
        for(mz_uint j=0;j<mz_zip_reader_get_num_files(&inner.z);++j){auto part=filename(inner,j);if(!std::regex_search(part,wanted))continue;auto part_index=unique_entry(inner,part,64ULL*1024*1024);size_t len=0;void* data=mz_zip_reader_extract_to_heap(&inner.z,part_index,&len,0);if(!data)throw std::runtime_error("Cannot extract conversation part");std::unique_ptr<void,decltype(&mz_free)> holder(data,mz_free);import_history(db,std::string(static_cast<char*>(data),len));++parts;}
    }
    if(!parts)throw std::runtime_error("No conversation parts found");if(identity(source.get())!=attrs)throw std::runtime_error("Archive changed during import");set("complete","1");
}
long long catalog_nested_onenote_package(sqlite3* db,long long parent_id){
    if(!db || parent_id<=0)throw std::invalid_argument("Notebook package index is required");
    sqlite3_stmt* raw=nullptr;if(sqlite3_prepare_v2(db,"SELECT member_index,path,status FROM sections WHERE id=?",-1,&raw,nullptr)!=SQLITE_OK)throw std::runtime_error("Invalid OneNote index");
    std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> q(raw,sqlite3_finalize);sqlite3_bind_int64(q.get(),1,parent_id);if(sqlite3_step(q.get())!=SQLITE_ROW)throw std::runtime_error("Notebook package not found");auto member_index=sqlite3_column_int64(q.get(),0);auto path=column(q.get(),1),status=column(q.get(),2);if(sqlite3_step(q.get())!=SQLITE_DONE || path.find("::")!=std::string::npos || (status!="package-not-indexed" && status!="package-expanded"))throw std::runtime_error("Notebook package cannot be cataloged");q.reset();
    auto source=open_file(std::filesystem::u8path(metadata(db,"archive")));verify(source.get(),db);Zip zip;zip.open(source.get());auto index=unique_entry(zip,path,2ULL*1024*1024*1024);TempCab staged;if(!mz_zip_reader_extract_to_callback(&zip.z,index,write_file,staged.file.get(),0))throw std::runtime_error("Cannot stage notebook package");staged.close();verify(source.get(),db);auto entries=list_cabinet(staged.path);std::map<std::string,int> counts;for(const auto& entry:entries)++counts[entry.name];
    auto exec=[&](const char* sql){if(sqlite3_exec(db,sql,nullptr,nullptr,nullptr)!=SQLITE_OK)throw std::runtime_error(sqlite3_errmsg(db));};
    exec("CREATE TABLE IF NOT EXISTS package_members(section_id INTEGER PRIMARY KEY,parent_id INTEGER,entry_name TEXT,UNIQUE(parent_id,entry_name))");exec("BEGIN IMMEDIATE");long long added=0;
    try{
        for(const auto& entry:entries){auto extension=std::filesystem::u8path(entry.name).extension().u8string();for(auto& c:extension)if(c>='A' && c<='Z')c=static_cast<char>(c-'A'+'a');if(extension!=".one" && extension!=".onepkg")continue;
            sqlite3_stmt* eraw=nullptr;if(sqlite3_prepare_v2(db,"SELECT section_id FROM package_members WHERE parent_id=? AND entry_name=?",-1,&eraw,nullptr)!=SQLITE_OK)throw std::runtime_error("Invalid package catalog");std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> exists(eraw,sqlite3_finalize);sqlite3_bind_int64(exists.get(),1,parent_id);sqlite3_bind_text(exists.get(),2,entry.name.c_str(),-1,SQLITE_TRANSIENT);if(sqlite3_step(exists.get())==SQLITE_ROW)continue;
            std::string state=counts[entry.name]>1?"ambiguous-name":extension==".onepkg"?"package-not-indexed":entry.size>64LL*1024*1024?"too-large":"pending";auto full=path+"::"+entry.name;
            sqlite3_stmt* iraw=nullptr;if(sqlite3_prepare_v2(db,"INSERT INTO sections(member_index,path,size,status) VALUES(?,?,?,?)",-1,&iraw,nullptr)!=SQLITE_OK)throw std::runtime_error("Cannot write package catalog");std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> ins(iraw,sqlite3_finalize);sqlite3_bind_int64(ins.get(),1,member_index);sqlite3_bind_text(ins.get(),2,full.c_str(),-1,SQLITE_TRANSIENT);sqlite3_bind_int64(ins.get(),3,entry.size);sqlite3_bind_text(ins.get(),4,state.c_str(),-1,SQLITE_TRANSIENT);if(sqlite3_step(ins.get())!=SQLITE_DONE)throw std::runtime_error("Cannot write package catalog");auto child=sqlite3_last_insert_rowid(db);
            sqlite3_stmt* lraw=nullptr;if(sqlite3_prepare_v2(db,"INSERT INTO package_members VALUES(?,?,?)",-1,&lraw,nullptr)!=SQLITE_OK)throw std::runtime_error("Cannot link package section");std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> link(lraw,sqlite3_finalize);sqlite3_bind_int64(link.get(),1,child);sqlite3_bind_int64(link.get(),2,parent_id);sqlite3_bind_text(link.get(),3,entry.name.c_str(),-1,SQLITE_TRANSIENT);if(sqlite3_step(link.get())!=SQLITE_DONE)throw std::runtime_error("Cannot link package section");++added;
        }
        sqlite3_stmt* uraw=nullptr;if(sqlite3_prepare_v2(db,"UPDATE sections SET status='package-expanded' WHERE id=?",-1,&uraw,nullptr)!=SQLITE_OK)throw std::runtime_error("Cannot update package catalog");std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> update(uraw,sqlite3_finalize);sqlite3_bind_int64(update.get(),1,parent_id);if(sqlite3_step(update.get())!=SQLITE_DONE)throw std::runtime_error("Cannot update package catalog");exec("COMMIT");
    }catch(...){sqlite3_exec(db,"ROLLBACK",nullptr,nullptr,nullptr);throw;}return added;
}
long long catalog_onenote_archive(sqlite3* db,const std::filesystem::path& archive){
    if(!db)throw std::invalid_argument("Index is required");
    sqlite3_stmt* check_raw=nullptr;if(sqlite3_prepare_v2(db,"SELECT count(*) FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%'",-1,&check_raw,nullptr)!=SQLITE_OK)throw std::runtime_error("Cannot inspect index");std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> check(check_raw,sqlite3_finalize);if(sqlite3_step(check.get())!=SQLITE_ROW || sqlite3_column_int64(check.get(),0)!=0)throw std::runtime_error("Choose a new empty index");check.reset();
    auto path=std::filesystem::weakly_canonical(archive);auto source=open_file(path);auto attrs=identity(source.get());unsigned char signature[4]{};if(fread(signature,1,4,source.get())!=4 || _fseeki64(source.get(),0,SEEK_SET)!=0)throw std::runtime_error("Cannot read source archive");
    struct Entry {long long index;std::string name;long long size;bool supported;};std::vector<Entry> entries;std::string format;
    if(signature[0]=='M' && signature[1]=='S' && signature[2]=='C' && signature[3]=='F'){
        TempCab staged;std::vector<char> buffer(1024*1024);size_t n;while((n=fread(buffer.data(),1,buffer.size(),source.get()))!=0)if(fwrite(buffer.data(),1,n,staged.file.get())!=n)throw std::runtime_error("Cannot stage notebook package");if(ferror(source.get()))throw std::runtime_error("Cannot read notebook package");staged.close();auto list=list_cabinet(staged.path);for(size_t i=0;i<list.size();++i)entries.push_back({static_cast<long long>(i),list[i].name,list[i].size,true});format="cab";
    }else{
        Zip zip;zip.open(source.get());for(mz_uint i=0;i<mz_zip_reader_get_num_files(&zip.z);++i){mz_zip_archive_file_stat st{};if(!mz_zip_reader_file_stat(&zip.z,i,&st))throw std::runtime_error("Invalid ZIP catalog");bool fits=st.m_uncomp_size<=static_cast<mz_uint64>((std::numeric_limits<long long>::max)());if(!st.m_is_directory)entries.push_back({static_cast<long long>(i),filename(zip,i),fits?static_cast<long long>(st.m_uncomp_size):0,st.m_is_supported!=0 && fits});}format="zip";
    }
    if(identity(source.get())!=attrs)throw std::runtime_error("Archive changed during cataloging");std::map<std::string,int> counts;for(const auto& entry:entries)++counts[entry.name];
    auto exec=[&](const char* sql){if(sqlite3_exec(db,sql,nullptr,nullptr,nullptr)!=SQLITE_OK)throw std::runtime_error(sqlite3_errmsg(db));};exec("BEGIN IMMEDIATE");long long added=0;
    try{
        exec("CREATE TABLE meta(key TEXT PRIMARY KEY,value TEXT); CREATE TABLE sections(id INTEGER PRIMARY KEY,member_index INTEGER,path TEXT,size INTEGER,status TEXT,error_type TEXT); CREATE TABLE pages(id INTEGER PRIMARY KEY,section_id INTEGER,page_index INTEGER,title TEXT,text TEXT,truncated INTEGER); CREATE TABLE attachments(id INTEGER PRIMARY KEY,page_id INTEGER,kind TEXT,name TEXT,ordinal INTEGER)");
        sqlite3_stmt* mraw=nullptr;if(sqlite3_prepare_v2(db,"INSERT INTO meta VALUES(?,?)",-1,&mraw,nullptr)!=SQLITE_OK)throw std::runtime_error("Cannot write catalog metadata");std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> m(mraw,sqlite3_finalize);
        for(const auto& item:std::vector<std::pair<std::string,std::string>>{{"archive",path.u8string()},{"archive_size",attrs.first},{"archive_mtime_ns",attrs.second},{"format",format}}){sqlite3_bind_text(m.get(),1,item.first.c_str(),-1,SQLITE_TRANSIENT);sqlite3_bind_text(m.get(),2,item.second.c_str(),-1,SQLITE_TRANSIENT);if(sqlite3_step(m.get())!=SQLITE_DONE)throw std::runtime_error("Cannot write catalog metadata");sqlite3_reset(m.get());sqlite3_clear_bindings(m.get());}
        sqlite3_stmt* iraw=nullptr;if(sqlite3_prepare_v2(db,"INSERT INTO sections(member_index,path,size,status) VALUES(?,?,?,?)",-1,&iraw,nullptr)!=SQLITE_OK)throw std::runtime_error("Cannot write catalog");std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> ins(iraw,sqlite3_finalize);
        for(const auto& entry:entries){auto extension=std::filesystem::u8path(entry.name).extension().u8string();for(auto& c:extension)if(c>='A' && c<='Z')c=static_cast<char>(c-'A'+'a');if(extension!=".one" && extension!=".onepkg")continue;std::string state=!entry.supported?"unsupported":counts[entry.name]>1?"ambiguous-name":extension==".onepkg"?"package-not-indexed":entry.size>64LL*1024*1024?"too-large":"pending";sqlite3_bind_int64(ins.get(),1,entry.index);sqlite3_bind_text(ins.get(),2,entry.name.c_str(),-1,SQLITE_TRANSIENT);sqlite3_bind_int64(ins.get(),3,entry.size);sqlite3_bind_text(ins.get(),4,state.c_str(),-1,SQLITE_TRANSIENT);if(sqlite3_step(ins.get())!=SQLITE_DONE)throw std::runtime_error("Cannot write catalog");sqlite3_reset(ins.get());sqlite3_clear_bindings(ins.get());++added;}
        exec("COMMIT");
    }catch(...){sqlite3_exec(db,"ROLLBACK",nullptr,nullptr,nullptr);throw;}return added;
}
long long catalog_chat_attachments(sqlite3* db,const std::filesystem::path& archive){
    if(!db)throw std::invalid_argument("Index is required");sqlite3_stmt* raw=nullptr;if(sqlite3_prepare_v2(db,"SELECT count(*) FROM sqlite_master WHERE type='table' AND name NOT LIKE 'sqlite_%'",-1,&raw,nullptr)!=SQLITE_OK)throw std::runtime_error("Cannot inspect index");std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> check(raw,sqlite3_finalize);if(sqlite3_step(check.get())!=SQLITE_ROW||sqlite3_column_int64(check.get(),0)!=0)throw std::runtime_error("Choose a new empty index");check.reset();
    auto path=std::filesystem::weakly_canonical(archive);auto source=open_file(path);auto attrs=identity(source.get());Zip outer;outer.open(source.get());
    std::vector<std::string> containers;for(mz_uint i=0;i<mz_zip_reader_get_num_files(&outer.z);++i){auto name=filename(outer,i);if(ends_with(name,".zip") && (name.rfind("Conversations/",0)==0 || name.rfind("Files/",0)==0))containers.push_back(name);}
    auto each=[&](bool conversations_only,const std::function<void(const std::string&,Zip&)>& action){for(const auto& name:containers){if(conversations_only && name.rfind("Conversations/",0)!=0)continue;auto index=unique_entry(outer,name,2ULL*1024*1024*1024);FILE* tmp=nullptr;if(tmpfile_s(&tmp)!=0)throw std::runtime_error("Cannot stage nested archive");ScopedFile staged(tmp,fclose);if(!mz_zip_reader_extract_to_callback(&outer.z,index,write_file,staged.get(),0)||fflush(staged.get())!=0||_fseeki64(staged.get(),0,SEEK_SET)!=0)throw std::runtime_error("Cannot stage nested archive");Zip inner;inner.open(staged.get());action(name,inner);}};
    std::unordered_map<std::string,std::string> names;std::unordered_map<std::string,std::set<std::pair<std::string,std::string>>> links;
    each(true,[&](const std::string&,Zip& zip){for(mz_uint i=0;i<mz_zip_reader_get_num_files(&zip.z);++i){auto name=filename(zip,i);if(!ends_with(name,"conversation_asset_file_names.json"))continue;auto ix=unique_entry(zip,name,128ULL*1024*1024);auto mapping=nlohmann::json::parse(extracted(zip,ix,128ULL*1024*1024));if(!mapping.is_object())throw std::runtime_error("Invalid asset catalog");for(auto item=mapping.begin();item!=mapping.end();++item)if(item.value().is_string()){auto key=item.key();if(ends_with(key,".dat"))key.resize(key.size()-4);names[key]=item.value().get<std::string>();}}});
    const std::regex conversation_name("(^|/)conversations(-[0-9]+)?\\.json$");
    each(true,[&](const std::string&,Zip& zip){for(mz_uint i=0;i<mz_zip_reader_get_num_files(&zip.z);++i){auto name=filename(zip,i);if(!std::regex_search(name,conversation_name))continue;auto ix=unique_entry(zip,name,128ULL*1024*1024);auto conversations=nlohmann::json::parse(extracted(zip,ix,128ULL*1024*1024));if(!conversations.is_array())throw std::runtime_error("Invalid conversation catalog");for(const auto& c:conversations){if(!c.is_object())continue;auto it=c.find("mapping");if(it==c.end())continue;std::set<std::string> found;refs(*it,names,found);auto str=[&](const char* key,const std::string& fallback){auto p=c.find(key);return p!=c.end()&&p->is_string()?p->get<std::string>():fallback;};auto id=str("id",str("conversation_id","")),title=str("title","Untitled");for(const auto& key:found)links[key].insert({id,title});}}});
    if(identity(source.get())!=attrs)throw std::runtime_error("Archive changed during indexing");auto exec=[&](const char* sql){if(sqlite3_exec(db,sql,nullptr,nullptr,nullptr)!=SQLITE_OK)throw std::runtime_error(sqlite3_errmsg(db));};exec("BEGIN IMMEDIATE");long long count=0;
    try{
        exec("CREATE TABLE files(id INTEGER PRIMARY KEY,outer_member TEXT,inner_member TEXT,name TEXT,text TEXT,text_status TEXT); CREATE TABLE links(file_id INTEGER,conversation_id TEXT,conversation_title TEXT); CREATE TABLE meta(key TEXT PRIMARY KEY,value TEXT)");
        sqlite3_stmt* mraw=nullptr;if(sqlite3_prepare_v2(db,"INSERT INTO meta VALUES(?,?)",-1,&mraw,nullptr)!=SQLITE_OK)throw std::runtime_error("Cannot create index metadata");std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> meta(mraw,sqlite3_finalize);for(const auto& x:std::vector<std::pair<std::string,std::string>>{{"archive",path.u8string()},{"archive_size",attrs.first},{"archive_mtime_ns",attrs.second}}){sqlite3_bind_text(meta.get(),1,x.first.c_str(),-1,SQLITE_TRANSIENT);sqlite3_bind_text(meta.get(),2,x.second.c_str(),-1,SQLITE_TRANSIENT);if(sqlite3_step(meta.get())!=SQLITE_DONE)throw std::runtime_error("Cannot write index metadata");sqlite3_reset(meta.get());sqlite3_clear_bindings(meta.get());}
        sqlite3_stmt *fraw=nullptr,*lraw=nullptr;if(sqlite3_prepare_v2(db,"INSERT INTO files(outer_member,inner_member,name,text,text_status) VALUES(?,?,?,?,?)",-1,&fraw,nullptr)!=SQLITE_OK || sqlite3_prepare_v2(db,"INSERT INTO links VALUES(?,?,?)",-1,&lraw,nullptr)!=SQLITE_OK){if(fraw)sqlite3_finalize(fraw);if(lraw)sqlite3_finalize(lraw);throw std::runtime_error("Cannot prepare attachment index");}std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> file(fraw,sqlite3_finalize),link(lraw,sqlite3_finalize);
        each(false,[&](const std::string& container,Zip& zip){for(mz_uint i=0;i<mz_zip_reader_get_num_files(&zip.z);++i){mz_zip_archive_file_stat st{};if(!mz_zip_reader_file_stat(&zip.z,i,&st))throw std::runtime_error("Invalid attachment archive");if(st.m_is_directory)continue;auto member=filename(zip,i),key=basename(member);if(ends_with(key,".dat"))key.resize(key.size()-4);auto known=names.find(key);if(container.rfind("Conversations/",0)==0 && known==names.end())continue;auto display=basename(known==names.end()?member:known->second);auto dot=display.find_last_of('.');auto ext=dot==std::string::npos?std::string():display.substr(dot);for(auto& c:ext)if(c>='A'&&c<='Z')c=static_cast<char>(c-'A'+'a');std::string body,status;
            if(!st.m_is_supported)status="unsupported";else if(st.m_uncomp_size>32ULL*1024*1024)status="too-large";else if(text_extension(ext)){auto ix=unique_entry(zip,member,32ULL*1024*1024);body=extracted(zip,ix,32ULL*1024*1024);if(body.size()>=3 && static_cast<unsigned char>(body[0])==0xef && static_cast<unsigned char>(body[1])==0xbb && static_cast<unsigned char>(body[2])==0xbf)body.erase(0,3);if(!body.empty() && !MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,body.data(),static_cast<int>(body.size()),nullptr,0)){body.clear();status="unsupported-encoding";}else status="indexed";}else status=image_extension(ext)?"image-not-indexed":"format-not-indexed";
            const std::string fields[]={container,member,display,body,status};for(int j=0;j<5;++j)sqlite3_bind_text(file.get(),j+1,fields[j].data(),static_cast<int>(fields[j].size()),SQLITE_TRANSIENT);if(sqlite3_step(file.get())!=SQLITE_DONE)throw std::runtime_error("Cannot write attachment index");auto id=sqlite3_last_insert_rowid(db);sqlite3_reset(file.get());sqlite3_clear_bindings(file.get());auto found=links.find(key);if(known!=names.end() && found!=links.end())for(const auto& l:found->second){sqlite3_bind_int64(link.get(),1,id);sqlite3_bind_text(link.get(),2,l.first.c_str(),-1,SQLITE_TRANSIENT);sqlite3_bind_text(link.get(),3,l.second.c_str(),-1,SQLITE_TRANSIENT);if(sqlite3_step(link.get())!=SQLITE_DONE)throw std::runtime_error("Cannot write conversation link");sqlite3_reset(link.get());sqlite3_clear_bindings(link.get());}++count;}});
        if(identity(source.get())!=attrs)throw std::runtime_error("Archive changed during indexing");exec("COMMIT");
    }catch(...){sqlite3_exec(db,"ROLLBACK",nullptr,nullptr,nullptr);throw;}return count;
}
}
