#include "cabinet.hpp"
#include <windows.h>
#include <fdi.h>
#include <io.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <cstdlib>
#include <algorithm>
#include <stdexcept>
#include <vector>

namespace {
thread_local std::string expected_cabinet;
FNALLOC(allocate){return std::malloc(cb);}
FNFREE(release){std::free(pv);}
FNOPEN(open_cabinet){if(!pszFile || _stricmp(pszFile,expected_cabinet.c_str())!=0)return -1;return _open(pszFile,_O_RDONLY|_O_BINARY);}
FNREAD(read_data){auto n=_read(static_cast<int>(hf),pv,cb);return n<0?static_cast<UINT>(-1):static_cast<UINT>(n);}
FNWRITE(write_data){auto n=_write(static_cast<int>(hf),pv,cb);return n<0?static_cast<UINT>(-1):static_cast<UINT>(n);}
FNCLOSE(close_file){return _close(static_cast<int>(hf));}
FNSEEK(seek_file){return _lseek(static_cast<int>(hf),dist,seektype);}
std::string ansi(const std::wstring& value){BOOL fallback=FALSE;int n=WideCharToMultiByte(CP_ACP,WC_NO_BEST_FIT_CHARS,value.c_str(),-1,nullptr,0,nullptr,&fallback);if(!n || fallback)throw std::runtime_error("Cabinet path requires a supported local temporary directory");std::string out(n,'\0');if(!WideCharToMultiByte(CP_ACP,WC_NO_BEST_FIT_CHARS,value.c_str(),-1,out.data(),n,nullptr,&fallback)||fallback)throw std::runtime_error("Cabinet path cannot be represented");out.pop_back();return out;}
std::string utf8(const char* name,bool is_utf){if(!name)throw std::runtime_error("Invalid cabinet member");if(is_utf)return name;int n=MultiByteToWideChar(CP_ACP,0,name,-1,nullptr,0);if(!n)throw std::runtime_error("Invalid cabinet member");std::wstring wide(n,'\0');if(!MultiByteToWideChar(CP_ACP,0,name,-1,wide.data(),n))throw std::runtime_error("Invalid cabinet member");int m=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide.c_str(),-1,nullptr,0,nullptr,nullptr);if(!m)throw std::runtime_error("Invalid cabinet member");std::string out(m,'\0');if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide.c_str(),-1,out.data(),m,nullptr,nullptr))throw std::runtime_error("Invalid cabinet member");out.pop_back();return out;}
std::string normalized(std::string s){std::replace(s.begin(),s.end(),'\\','/');return s;}
struct Context {std::string member;std::filesystem::path output;int matches=0;int fd=-1;bool created=false;bool closed=false;std::vector<memory_search::CabinetEntry>* listing=nullptr;};
FNFDINOTIFY(notify){auto& context=*static_cast<Context*>(pfdin->pv);try{
    if(fdint==fdintNEXT_CABINET || fdint==fdintPARTIAL_FILE)return -1;
    if(fdint==fdintCOPY_FILE){auto name=normalized(utf8(pfdin->psz1,(pfdin->attribs&_A_NAME_IS_UTF)!=0));if(context.listing){if(pfdin->cb<0)return -1;context.listing->push_back({name,pfdin->cb});return 0;}if(name!=context.member)return 0;if(++context.matches!=1 || pfdin->cb<0)return -1;context.fd=_wopen(context.output.c_str(),_O_CREAT|_O_EXCL|_O_WRONLY|_O_BINARY|_O_NOINHERIT,_S_IREAD|_S_IWRITE);if(context.fd<0)return -1;context.created=true;if(context.fd==0){auto other=_dup(context.fd);_close(context.fd);context.fd=other;if(other<=0)return -1;}return context.fd;}
    if(fdint==fdintCLOSE_FILE_INFO){if(_close(static_cast<int>(pfdin->hf))!=0)return FALSE;context.fd=-1;context.closed=true;return TRUE;}
    return 0;
}catch(...){return -1;}}
}
namespace memory_search {
std::vector<CabinetEntry> list_cabinet(const std::filesystem::path& cabinet){
    auto path=std::filesystem::absolute(cabinet).wstring();expected_cabinet=ansi(path);std::vector<CabinetEntry> entries;Context context{};context.listing=&entries;ERF error{};
    HFDI fdi=FDICreate(allocate,release,open_cabinet,read_data,write_data,close_file,seek_file,cpuUNKNOWN,&error);if(!fdi)throw std::runtime_error("Cannot initialize cabinet reader");auto name=expected_cabinet;char empty[]="";BOOL ok=FDICopy(fdi,name.data(),empty,0,notify,nullptr,&context);FDIDestroy(fdi);expected_cabinet.clear();if(!ok)throw std::runtime_error("Cannot enumerate notebook package");return entries;
}
void extract_cabinet(const std::filesystem::path& cabinet,const std::string& member,const std::filesystem::path& output){
    auto path=std::filesystem::absolute(cabinet).wstring();expected_cabinet=ansi(path);Context context{normalized(member),output};ERF error{};
    HFDI fdi=FDICreate(allocate,release,open_cabinet,read_data,write_data,close_file,seek_file,cpuUNKNOWN,&error);if(!fdi)throw std::runtime_error("Cannot initialize cabinet reader");
    auto name=expected_cabinet;char empty[]="";BOOL ok=FDICopy(fdi,name.data(),empty,0,notify,nullptr,&context);FDIDestroy(fdi);expected_cabinet.clear();
    if(context.fd>=0)_close(context.fd);if(!ok || context.matches!=1 || !context.closed){if(context.created)DeleteFileW(output.c_str());throw std::runtime_error("Cabinet member missing, ambiguous, or unavailable");}
}
}
