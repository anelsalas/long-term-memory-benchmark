#include "search.hpp"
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
        if (mode!="onenote" && mode!="attachments" && mode!="related" && mode!="history" && mode!="import-history") throw std::runtime_error("Unknown search mode");
        if (argc==5 && mode!="history") throw std::runtime_error("Attachment index is supported only for history search");
        sqlite3* raw=nullptr;
        int status=sqlite3_open_v2(path.c_str(),&raw,mode=="import-history" ? SQLITE_OPEN_READWRITE|SQLITE_OPEN_CREATE : SQLITE_OPEN_READONLY,nullptr);
        std::unique_ptr<sqlite3,decltype(&sqlite3_close)> db(raw,sqlite3_close);
        if (status!=SQLITE_OK) throw std::runtime_error("Cannot open index for reading");
        if (mode=="import-history") {
            const std::filesystem::path source(argv[3]);
            if (std::filesystem::file_size(source)>64ULL*1024*1024) throw std::runtime_error("Conversation part exceeds 64 MiB");
            std::ifstream file(source,std::ios::binary);
            if (!file) throw std::runtime_error("Cannot open conversation part");
            std::string data((std::istreambuf_iterator<char>(file)),std::istreambuf_iterator<char>());
            memory_search::import_history(db.get(),data); std::cout << "{\"status\":\"imported\"}\n"; return 0;
        }
        std::cout << '[';
        if (mode=="onenote") {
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
