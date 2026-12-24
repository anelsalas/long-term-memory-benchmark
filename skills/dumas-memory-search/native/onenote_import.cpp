#include "onenote.hpp"
#include "archive.hpp"
#include "onestore_revision.hpp"
#include <windows.h>
#include <winsqlite/winsqlite3.h>
#include <memory>
#include <stdexcept>
#include <algorithm>
#include <fstream>

namespace {
struct TempSection {
    std::filesystem::path path;
    TempSection(){wchar_t base[MAX_PATH+1]{},name[MAX_PATH+1]{};if(!GetTempPathW(MAX_PATH,base)||!GetTempFileNameW(base,L"dms",0,name))throw std::runtime_error("Cannot reserve temporary section");path=name;if(!DeleteFileW(name))throw std::runtime_error("Cannot reserve temporary section");}
    ~TempSection(){if(!path.empty())DeleteFileW(path.c_str());}
};
std::pair<long long,long long> section_for_file(sqlite3* db,long long id){
    sqlite3_stmt* raw=nullptr;if(sqlite3_prepare_v2(db,"SELECT p.section_id,p.ordinal FROM native_onenote_files f JOIN native_onenote_pages p ON p.id=f.page_id WHERE f.id=?",-1,&raw,nullptr)!=SQLITE_OK)throw std::runtime_error("Invalid OneNote index");
    std::unique_ptr<sqlite3_stmt,decltype(&sqlite3_finalize)> stmt(raw,sqlite3_finalize);sqlite3_bind_int64(stmt.get(),1,id);if(sqlite3_step(stmt.get())!=SQLITE_ROW)throw std::runtime_error("OneNote file not found");auto section=sqlite3_column_int64(stmt.get(),0),ordinal=sqlite3_column_int64(stmt.get(),1);if(sqlite3_step(stmt.get())!=SQLITE_DONE||ordinal<0)throw std::runtime_error("Ambiguous OneNote file");return {section,ordinal};
}
void write_new(const std::filesystem::path& output,const std::string& bytes){
    HANDLE handle=CreateFileW(output.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);if(handle==INVALID_HANDLE_VALUE)throw std::runtime_error("Cannot create output; it may already exist");
    bool ok=true;size_t pos=0;while(pos<bytes.size()){DWORD wrote=0;auto count=static_cast<DWORD>((std::min)(bytes.size()-pos,static_cast<size_t>(1024*1024)));if(!WriteFile(handle,bytes.data()+pos,count,&wrote,nullptr)||wrote!=count){ok=false;break;}pos+=wrote;}
    if(!CloseHandle(handle))ok=false;if(!ok){DeleteFileW(output.c_str());throw std::runtime_error("Cannot recover OneNote file");}
}
std::vector<memory_search::OnePage> offline_pages(sqlite3* db,long long section_id){
    TempSection staged;memory_search::recover_onenote_section(db,section_id,staged.path);auto size=std::filesystem::file_size(staged.path);if(size>768ULL*1024*1024)throw std::runtime_error("OneNote section exceeds offline reader limit");std::ifstream input(staged.path,std::ios::binary);if(!input)throw std::runtime_error("Cannot read OneNote section");std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));if(size && !input.read(reinterpret_cast<char*>(bytes.data()),static_cast<std::streamsize>(size)))throw std::runtime_error("Cannot read complete OneNote section");return memory_search::read_onestore_document(bytes);
}
}
namespace memory_search {
void import_native_onenote_section(sqlite3* db,long long section_id){if(!db || section_id<=0)throw std::invalid_argument("Section index is required");OneNoteSession session;import_native_onenote_section(db,section_id,session);}
void import_native_onenote_section(sqlite3* db,long long section_id,OneNoteSession& session){if(!db || section_id<=0)throw std::invalid_argument("Section index is required");TempSection staged;recover_onenote_section(db,section_id,staged.path);store_onenote_stream(db,section_id,[&](const OnePageSink& sink){session.visit(staged.path,64ULL*1024*1024,sink);});}
void import_large_onenote_section(sqlite3* db,long long section_id,OneNoteSession& session){if(!db || section_id<=0)throw std::invalid_argument("Section index is required");TempSection staged;recover_onenote_section(db,section_id,staged.path);store_onenote_stream(db,section_id,[&](const OnePageSink& sink){session.visit(staged.path,768ULL*1024*1024,sink);});}
void recover_native_onenote_file(sqlite3* db,long long file_id,const std::filesystem::path& output){if(!db || file_id<=0)throw std::invalid_argument("File index is required");auto locator=section_for_file(db,file_id);TempSection staged;recover_onenote_section(db,locator.first,staged.path);OneNoteSession session;std::string bytes;bool found=false;session.visit(staged.path,768ULL*1024*1024,[&](const OnePage& page){bytes=resolve_native_onenote_file_at(db,file_id,locator.second,page);found=true;},locator.second);if(!found)throw std::runtime_error("OneNote file is unavailable");write_new(output,bytes);}
void import_offline_onenote_section(sqlite3* db,long long section_id){if(!db || section_id<=0)throw std::invalid_argument("Section index is required");auto pages=offline_pages(db,section_id);store_onenote_section(db,section_id,pages);}
OneOfflineInspection inspect_offline_onenote_pages(const std::vector<OnePage>& pages){OneOfflineInspection result;result.pages=static_cast<long long>(pages.size());for(const auto& page:pages)for(const auto& file:page.files){++result.files;if(file.has_data)++result.available;else if(file.unavailable_reason=="invalid-reference")++result.invalid;else if(file.unavailable_reason=="external-reference")++result.external;else throw std::runtime_error("Unknown OneNote file availability");}return result;}
OneOfflineInspection inspect_offline_onenote_section(sqlite3* db,long long section_id){if(!db || section_id<=0)throw std::invalid_argument("Section index is required");return inspect_offline_onenote_pages(offline_pages(db,section_id));}
void recover_offline_onenote_file(sqlite3* db,long long file_id,const std::filesystem::path& output){if(!db || file_id<=0)throw std::invalid_argument("File index is required");auto locator=section_for_file(db,file_id);auto pages=offline_pages(db,locator.first);write_new(output,resolve_native_onenote_file(db,file_id,pages));}
}
