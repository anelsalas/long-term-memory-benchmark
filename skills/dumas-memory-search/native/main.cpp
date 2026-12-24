#include "search.hpp"
#include "archive.hpp"
#include "onenote.hpp"
#include <winsqlite/winsqlite3.h>
#include <windows.h>
#include <iostream>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>

namespace {
std::string utf8(const wchar_t* text) {
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text,-1,nullptr,0,nullptr,nullptr);
    if (!n) throw std::runtime_error("Invalid command argument");
    std::string out(static_cast<size_t>(n),'\0');
    if (!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text,-1,out.data(),n,nullptr,nullptr)) throw std::runtime_error("Invalid command argument");
    out.pop_back(); return out;
}
std::string json(const std::string& text) {
    std::string out="\""; const char* hex="0123456789abcdef";
    for (unsigned char c:text) {
        if (c=='\"' || c=='\\') {out+='\\';out+=static_cast<char>(c);}
        else if (c<0x20) {out+="\\u00";out+=hex[c>>4];out+=hex[c&15];}
        else out+=static_cast<char>(c);
    }
    return out+'\"';
}
}
int wmain(int argc,wchar_t** argv) {
    try {
        if (argc!=4 && argc!=5) throw std::runtime_error("Usage: dumas-memory-search <mode> <index.sqlite> <query> [attachment-index]");
        auto mode=utf8(argv[1]), path=utf8(argv[2]), query=utf8(argv[3]);
        if (mode!="onenote" && mode!="attachments" && mode!="related" && mode!="history" && mode!="import-history" && mode!="open-attachment" && mode!="open-section" && mode!="import-history-zip" && mode!="inspect-onenote" && mode!="inspect-onenote-offline" && mode!="import-onenote" && mode!="import-onenote-large" && mode!="native-onenote" && mode!="open-onenote-file" && mode!="catalog-onenote" && mode!="catalog-onenote-package" && mode!="catalog-attachments" && mode!="import-onenote-batch" && mode!="status-onenote" && mode!="verify-onenote" && mode!="merge-attachment-text" && mode!="import-onenote-offline" && mode!="open-onenote-offline" && mode!="find-onenote-alternate" && mode!="open-onenote-alternate" && mode!="import-onenote-offline-batch") throw std::runtime_error("Unknown search mode");
        if (argc==5 && mode!="history" && mode!="open-attachment" && mode!="open-section" && mode!="open-onenote-file" && mode!="open-onenote-offline" && mode!="open-onenote-alternate") throw std::runtime_error("Unexpected argument");
        if ((mode=="open-attachment" || mode=="open-section" || mode=="open-onenote-file" || mode=="open-onenote-offline" || mode=="open-onenote-alternate") && argc!=5) throw std::runtime_error("Expected ID and output file");
        if(mode=="inspect-onenote") {auto pages=memory_search::read_onenote_section(std::filesystem::path(argv[2]));size_t files=0;for(const auto& p:pages)files+=p.files.size();std::cout << "{\"pages\":" << pages.size() << ",\"files\":" << files << "}\n";return 0;}
        if(mode=="catalog-onenote" || mode=="catalog-attachments"){HANDLE h=CreateFileW(argv[2],GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);if(h==INVALID_HANDLE_VALUE)throw std::runtime_error("Choose a new index path");CloseHandle(h);}
        sqlite3* raw=nullptr;
        int flags=(mode=="import-history" || mode=="import-history-zip") ? SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE : (mode=="import-onenote" || mode=="import-onenote-offline" || mode=="import-onenote-offline-batch" || mode=="import-onenote-large" || mode=="import-onenote-batch" || mode=="catalog-onenote" || mode=="catalog-onenote-package" || mode=="catalog-attachments" || mode=="verify-onenote" || mode=="merge-attachment-text") ? SQLITE_OPEN_READWRITE : SQLITE_OPEN_READONLY;
        int status=sqlite3_open_v2(path.c_str(),&raw,flags,nullptr);
        std::unique_ptr<sqlite3,decltype(&sqlite3_close)> db(raw,sqlite3_close);
        if (status!=SQLITE_OK) throw std::runtime_error("Cannot open index for reading");
        if(mode=="find-onenote-alternate") {size_t pos=0;auto id=std::stoll(query,&pos);if(pos!=query.size() || id<=0)throw std::runtime_error("Invalid attachment ID");auto alternate=memory_search::find_native_onenote_alternate(db.get(),id);std::cout << "{\"source\":\"alternate-backup\",\"source_section_id\":" << alternate.section_id << ",\"source_file_id\":" << alternate.file_id << "}\n";return 0;}
        if(mode=="open-onenote-alternate") {size_t pos=0;auto id=std::stoll(query,&pos);if(pos!=query.size() || id<=0)throw std::runtime_error("Invalid attachment ID");auto alternate=memory_search::find_native_onenote_alternate(db.get(),id);memory_search::recover_offline_onenote_file(db.get(),alternate.file_id,std::filesystem::path(argv[4]));std::cout << "{\"status\":\"recovered\",\"source\":\"alternate-backup\",\"source_section_id\":" << alternate.section_id << ",\"source_file_id\":" << alternate.file_id << "}\n";return 0;}
        if(mode=="inspect-onenote-offline") {size_t pos=0;auto id=std::stoll(query,&pos);if(pos!=query.size() || id<=0)throw std::runtime_error("Invalid section ID");auto s=memory_search::inspect_offline_onenote_section(db.get(),id);std::cout << "{\"pages\":" << s.pages << ",\"files\":" << s.files << ",\"available\":" << s.available << ",\"invalid\":" << s.invalid << ",\"external\":" << s.external << "}\n";return 0;}
        if(mode=="merge-attachment-text") {sqlite3* other=nullptr;int rc=sqlite3_open_v2(query.c_str(),&other,SQLITE_OPEN_READONLY,nullptr);std::unique_ptr<sqlite3,decltype(&sqlite3_close)> reference(other,sqlite3_close);if(rc!=SQLITE_OK)throw std::runtime_error("Cannot open reference index");auto count=memory_search::merge_attachment_text(db.get(),reference.get());std::cout << "{\"merged\":" << count << "}\n";return 0;}
        if(mode=="open-attachment" || mode=="open-section" || mode=="open-onenote-file" || mode=="open-onenote-offline" || mode=="import-onenote" || mode=="import-onenote-offline" || mode=="import-onenote-large") {
            size_t pos=0;auto id=std::stoll(query,&pos);if(pos!=query.size() || id<=0)throw std::runtime_error("Invalid attachment ID");
            if(mode=="open-attachment")memory_search::recover_attachment(db.get(),id,std::filesystem::path(argv[4]));
            else if(mode=="open-section")memory_search::recover_onenote_section(db.get(),id,std::filesystem::path(argv[4]));
            else if(mode=="open-onenote-file")memory_search::recover_native_onenote_file(db.get(),id,std::filesystem::path(argv[4]));
            else if(mode=="open-onenote-offline")memory_search::recover_offline_onenote_file(db.get(),id,std::filesystem::path(argv[4]));
            else if(mode=="import-onenote-offline")memory_search::import_offline_onenote_section(db.get(),id);
            else if(mode=="import-onenote")memory_search::import_native_onenote_section(db.get(),id);
            else {memory_search::OneNoteSession session;memory_search::import_large_onenote_section(db.get(),id,session);}
            std::cout << ((mode=="import-onenote" || mode=="import-onenote-offline" || mode=="import-onenote-large")?"{\"status\":\"imported\"}\n":"{\"status\":\"recovered\"}\n");return 0;
        }
        if(mode=="catalog-onenote") {auto count=memory_search::catalog_onenote_archive(db.get(),std::filesystem::path(argv[3]));std::cout << "{\"sections\":" << count << "}\n";return 0;}
        if(mode=="catalog-attachments") {auto count=memory_search::catalog_chat_attachments(db.get(),std::filesystem::path(argv[3]));std::cout << "{\"files\":" << count << "}\n";return 0;}
        if(mode=="catalog-onenote-package") {size_t pos=0;auto id=std::stoll(query,&pos);if(pos!=query.size()||id<=0)throw std::runtime_error("Invalid package ID");auto count=memory_search::catalog_nested_onenote_package(db.get(),id);std::cout << "{\"sections\":" << count << "}\n";return 0;}
        if(mode=="import-onenote-batch") {size_t pos=0;auto limit=std::stoll(query,&pos);if(pos!=query.size()||limit<1||limit>10000)throw std::runtime_error("Invalid batch limit");std::unique_ptr<memory_search::OneNoteSession> session;auto result=memory_search::import_onenote_batch(db.get(),static_cast<int>(limit),[&](sqlite3* db,long long id){if(!session)session=std::make_unique<memory_search::OneNoteSession>();try{memory_search::import_native_onenote_section(db,id,*session);}catch(...){session.reset();throw;}},[](const memory_search::OneBatchResult& p){if((p.imported+p.failed)%10==0)std::cerr << "processed=" << p.imported+p.failed << " failed=" << p.failed << '\n';});std::cout << "{\"imported\":" << result.imported << ",\"failed\":" << result.failed << ",\"stopped_early\":" << (result.stopped_early?"true":"false") << "}\n";return 0;}
        if(mode=="import-onenote-offline-batch") {size_t pos=0;auto limit=std::stoll(query,&pos);if(pos!=query.size()||limit<1||limit>10000)throw std::runtime_error("Invalid batch limit");auto result=memory_search::import_onenote_batch(db.get(),static_cast<int>(limit),[](sqlite3* db,long long id){memory_search::import_offline_onenote_section(db,id);},[](const memory_search::OneBatchResult& p){if((p.imported+p.failed)%10==0)std::cerr << "processed=" << p.imported+p.failed << " failed=" << p.failed << '\n';},768ULL*1024*1024);std::cout << "{\"imported\":" << result.imported << ",\"failed\":" << result.failed << ",\"stopped_early\":" << (result.stopped_early?"true":"false") << "}\n";return 0;}
        if(mode=="status-onenote") {auto s=memory_search::onenote_native_status(db.get());std::cout << "{\"sections\":" << s.sections << ",\"imported\":" << s.imported << ",\"pages\":" << s.pages << ",\"files\":" << s.files << ",\"unavailable\":" << s.unavailable << ",\"failed\":" << s.failed << ",\"too_large\":" << s.too_large << ",\"pending_packages\":" << s.pending_packages << ",\"review_required\":" << s.review_required << "}\n";return 0;}
        if(mode=="verify-onenote") {sqlite3* raw_reference=nullptr;auto refpath=utf8(argv[3]);auto result=sqlite3_open_v2(refpath.c_str(),&raw_reference,SQLITE_OPEN_READONLY,nullptr);std::unique_ptr<sqlite3,decltype(&sqlite3_close)> reference(raw_reference,sqlite3_close);if(result!=SQLITE_OK)throw std::runtime_error("Cannot open reference index");auto review=memory_search::verify_native_onenote_reference(db.get(),reference.get());std::cout << "{\"checked\":" << review.checked << ",\"different_page_counts\":" << review.different << "}\n";return 0;}
        if(mode=="import-history-zip") {memory_search::import_history_archive(db.get(),std::filesystem::path(argv[3]));std::cout << "{\"status\":\"imported\"}\n";return 0;}
        if (mode=="import-history") {
            const std::filesystem::path source(argv[3]);
            if (std::filesystem::file_size(source)>64ULL*1024*1024) throw std::runtime_error("Conversation part exceeds 64 MiB");
            std::ifstream file(source,std::ios::binary);
            if (!file) throw std::runtime_error("Cannot open conversation part");
            std::string data((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
            memory_search::import_history(db.get(),data); std::cout << "{\"status\":\"imported\"}\n"; return 0;
        }
        std::cout << '[';
        if (mode=="native-onenote") {
            auto results=memory_search::search_native_onenote(db.get(),query,50);bool first=true;
            for(const auto& p:results){if(!first)std::cout << ',';first=false;std::cout << "{\"section_id\":" << p.section_id << ",\"page_id\":" << json(p.page_id) << ",\"title\":" << json(p.title) << ",\"text\":" << json(p.text) << ",\"files\":[";bool ff=true;for(const auto& f:p.files){if(!ff)std::cout << ',';ff=false;std::cout << "{\"id\":" << f.id << ",\"name\":" << json(f.name) << ",\"kind\":" << json(f.kind) << ",\"size\":" << f.size << ",\"available\":" << (f.has_data?"true":"false") << '}';}std::cout << "]}";}
        } else if (mode=="onenote") {
            auto results=memory_search::onenote(db.get(),query,50);
            bool first=true;
            for (const auto& p:results) {
                if (!first) std::cout << ','; first=false;
                std::cout << "{\"id\":" << p.id << ",\"section\":" << json(p.section) << ",\"title\":" << json(p.title) << ",\"text\":" << json(p.text) << ",\"files\":[";
                bool first_file=true;
                for (const auto& f:p.files) {if (!first_file) std::cout << ','; first_file=false; std::cout << "{\"id\":" << f.id << ",\"name\":" << json(f.name) << '}';}
                std::cout << "]}";
            }
        } else if (mode=="history") {
            std::vector<memory_search::MessageWithFiles> results;
            if(argc==5) {
                sqlite3* raw_files=nullptr;auto files_path=utf8(argv[4]);
                auto open_status=sqlite3_open_v2(files_path.c_str(),&raw_files,SQLITE_OPEN_READONLY,nullptr);
                std::unique_ptr<sqlite3,decltype(&sqlite3_close)> files_db(raw_files,sqlite3_close);
                if(open_status!=SQLITE_OK)throw std::runtime_error("Cannot open attachment index");
                results=memory_search::history_with_files(db.get(),files_db.get(),query,50);
            } else for(auto& m:memory_search::history(db.get(),query,50)) results.push_back({std::move(m),{},false});
            bool first=true;
            for (const auto& item:results) {
                const auto& m=item.message;
                if(!first)std::cout << ',';first=false;
                std::cout << "{\"conversation_id\":" << json(m.conversation_id) << ",\"message_id\":" << json(m.message_id) << ",\"title\":" << json(m.title) << ",\"role\":" << json(m.role) << ",\"text\":" << json(m.text) << ",\"message_time\":" << json(m.message_time) << ",\"files\":[";
                bool first_file=true;for(const auto& f:item.files){if(!first_file)std::cout << ',';first_file=false;std::cout << "{\"id\":" << f.id << ",\"name\":" << json(f.name) << '}';}
                std::cout << "],\"files_more\":" << (item.files_more?"true":"false") << '}';
            }
        } else if (mode=="attachments" || mode=="related") {
            auto results=mode=="related" ? memory_search::related(db.get(),query,200) : memory_search::attachments(db.get(),query,50);
            bool first=true;
            for (const auto& f:results) {if (!first) std::cout << ','; first=false; std::cout << "{\"id\":" << f.id << ",\"name\":" << json(f.name) << '}';}
        }
        std::cout << "]\n"; return 0;
    } catch (const std::exception& e) {std::cerr << e.what() << '\n';return 1;}
}
