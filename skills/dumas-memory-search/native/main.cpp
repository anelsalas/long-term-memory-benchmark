#include "search.hpp"
#include <winsqlite/winsqlite3.h>
#include <windows.h>
#include <iostream>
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
        if (argc!=4) throw std::runtime_error("Usage: dumas-memory-search <onenote|attachments|related> <index.sqlite> <query>");
        auto mode=utf8(argv[1]), path=utf8(argv[2]), query=utf8(argv[3]);
        if (mode!="onenote" && mode!="attachments" && mode!="related") throw std::runtime_error("Unknown search mode");
        sqlite3* raw=nullptr;
        int status=sqlite3_open_v2(path.c_str(),&raw,SQLITE_OPEN_READONLY,nullptr);
        std::unique_ptr<sqlite3,decltype(&sqlite3_close)> db(raw,sqlite3_close);
        if (status!=SQLITE_OK) throw std::runtime_error("Cannot open index for reading");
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
        } else if (mode=="attachments" || mode=="related") {
            auto results=mode=="related" ? memory_search::related(db.get(),query,200) : memory_search::attachments(db.get(),query,50);
            bool first=true;
            for (const auto& f:results) {if (!first) std::cout << ','; first=false; std::cout << "{\"id\":" << f.id << ",\"name\":" << json(f.name) << '}';}
        }
        std::cout << "]\n"; return 0;
    } catch (const std::exception& e) {std::cerr << e.what() << '\n';return 1;}
}
