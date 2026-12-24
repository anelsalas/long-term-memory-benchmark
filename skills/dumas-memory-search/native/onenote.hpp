#pragma once
#include <string>
#include <vector>
#include <filesystem>
#include <functional>
#include <stdexcept>
#include <memory>
#include <cstdint>
struct sqlite3;
namespace memory_search {
struct OneNoteNotReady : std::runtime_error {OneNoteNotReady():std::runtime_error("OneNote section is still loading") {}};
struct OneFile {std::string object_id,name,kind,bytes,cache_path;bool has_data=false;std::string unavailable_reason;};
struct OnePage {std::string id,title,text;std::vector<OneFile> files;};
struct NativeOneFile {long long id;std::string name,kind;long long size;bool has_data;};
struct NativeOneHit {long long section_id;std::string page_id,title,text;std::vector<NativeOneFile> files;};
using OnePageSink=std::function<void(const OnePage&)>;
using OnePageProducer=std::function<void(const OnePageSink&)>;
OnePage parse_onenote_page(const std::wstring& xml);
std::vector<std::wstring> parse_onenote_hierarchy(const std::wstring& xml);
std::vector<OnePage> read_onenote_section(const std::filesystem::path& section);
class OneNoteSession {
public:
    OneNoteSession();~OneNoteSession();
    OneNoteSession(const OneNoteSession&)=delete;OneNoteSession& operator=(const OneNoteSession&)=delete;
    std::vector<OnePage> read(const std::filesystem::path& section);
    void visit(const std::filesystem::path& section,unsigned long long max_bytes,const OnePageSink& sink,long long only_page=-1);
private:
    struct Impl;std::unique_ptr<Impl> impl_;
};
std::string read_onenote_cache(const std::filesystem::path& file,const std::filesystem::path& temp_root,unsigned long long not_before);
void store_onenote_section(sqlite3* db,long long section_id,const std::vector<OnePage>& pages);
void store_onenote_stream(sqlite3* db,long long section_id,const OnePageProducer& producer);
std::vector<NativeOneHit> search_native_onenote(sqlite3* db,const std::string& query,int limit);
std::string find_onenote_file(const std::vector<OnePage>& pages,const std::string& page_id,const std::string& object_id);
std::string resolve_native_onenote_file(sqlite3* db,long long file_id,const std::vector<OnePage>& pages);
std::string resolve_native_onenote_file_at(sqlite3* db,long long file_id,long long page_ordinal,const OnePage& page);
struct OneAlternateFile {long long file_id,section_id;};
OneAlternateFile find_native_onenote_alternate(sqlite3* db,long long file_id);
void import_native_onenote_section(sqlite3* db,long long section_id);
void import_native_onenote_section(sqlite3* db,long long section_id,OneNoteSession& session);
void import_large_onenote_section(sqlite3* db,long long section_id,OneNoteSession& session);
void recover_native_onenote_file(sqlite3* db,long long file_id,const std::filesystem::path& output);
void import_offline_onenote_section(sqlite3* db,long long section_id);
void recover_offline_onenote_file(sqlite3* db,long long file_id,const std::filesystem::path& output);
struct OneOfflineInspection {long long pages=0,files=0,available=0,invalid=0,external=0;};
OneOfflineInspection inspect_offline_onenote_pages(const std::vector<OnePage>& pages);
OneOfflineInspection inspect_offline_onenote_section(sqlite3* db,long long section_id);
struct OneBatchResult {long long imported=0,failed=0;bool stopped_early=false;};
struct OneNativeStatus {long long sections=0,imported=0,pages=0,files=0,unavailable=0,failed=0,too_large=0,pending_packages=0,review_required=0;};
struct OneReferenceResult {long long checked=0,different=0;};
OneBatchResult import_onenote_batch(sqlite3* db,int limit,const std::function<void(sqlite3*,long long)>& worker,const std::function<void(const OneBatchResult&)>& progress={},std::uint64_t max_bytes=64ULL*1024*1024);
OneNativeStatus onenote_native_status(sqlite3* db);
OneReferenceResult verify_native_onenote_reference(sqlite3* db,sqlite3* reference);
}
