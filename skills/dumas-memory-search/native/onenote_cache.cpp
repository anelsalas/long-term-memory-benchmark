#include "onenote.hpp"
#include <windows.h>
#include <vector>
#include <stdexcept>
#include <algorithm>

namespace {
struct Handle {HANDLE h=INVALID_HANDLE_VALUE;explicit Handle(HANDLE v):h(v){}~Handle(){if(h!=INVALID_HANDLE_VALUE)CloseHandle(h);}Handle(const Handle&)=delete;};
std::wstring final_path(HANDLE h){DWORD n=GetFinalPathNameByHandleW(h,nullptr,0,FILE_NAME_NORMALIZED);if(!n)throw std::runtime_error("Cannot validate OneNote cache path");std::vector<wchar_t> v(n+1);DWORD used=GetFinalPathNameByHandleW(h,v.data(),static_cast<DWORD>(v.size()),FILE_NAME_NORMALIZED);if(!used||used>=v.size())throw std::runtime_error("Cannot validate OneNote cache path");return std::wstring(v.data(),used);}
}
namespace memory_search {
std::string read_onenote_cache(const std::filesystem::path& file,const std::filesystem::path& temp_root,unsigned long long not_before){
    if(!file.is_absolute() || !temp_root.is_absolute() || _wcsicmp(file.extension().c_str(),L".bin")!=0)throw std::runtime_error("Unsupported OneNote cache location");
    Handle root(CreateFileW(temp_root.c_str(),0,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_BACKUP_SEMANTICS|FILE_FLAG_OPEN_REPARSE_POINT,nullptr));
    if(root.h==INVALID_HANDLE_VALUE)throw std::runtime_error("Cannot open temporary directory");
    Handle input(CreateFileW(file.c_str(),GENERIC_READ,FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,nullptr,OPEN_EXISTING,FILE_FLAG_OPEN_REPARSE_POINT|FILE_FLAG_SEQUENTIAL_SCAN,nullptr));
    if(input.h==INVALID_HANDLE_VALUE)throw std::runtime_error("OneNote cached file is unavailable");
    BY_HANDLE_FILE_INFORMATION before{};if(!GetFileInformationByHandle(input.h,&before) || (before.dwFileAttributes&(FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_REPARSE_POINT)))throw std::runtime_error("Invalid OneNote cache file");
    auto root_final=std::filesystem::path(final_path(root.h));auto file_final=std::filesystem::path(final_path(input.h));auto actual_parent=file_final.parent_path().wstring(),expected_parent=root_final.wstring();
    if(CompareStringOrdinal(actual_parent.c_str(),-1,expected_parent.c_str(),-1,TRUE)!=CSTR_EQUAL)throw std::runtime_error("OneNote cache file is outside temporary directory");
    ULARGE_INTEGER created{},size{};created.LowPart=before.ftCreationTime.dwLowDateTime;created.HighPart=before.ftCreationTime.dwHighDateTime;size.LowPart=before.nFileSizeLow;size.HighPart=before.nFileSizeHigh;
    if(created.QuadPart<not_before || size.QuadPart>64ULL*1024*1024)throw std::runtime_error("OneNote cached file cannot be verified");
    std::string bytes(static_cast<size_t>(size.QuadPart),'\0');size_t offset=0;while(offset<bytes.size()){DWORD got=0;DWORD requested=static_cast<DWORD>((std::min)(bytes.size()-offset,static_cast<size_t>(1024*1024)));if(!ReadFile(input.h,bytes.data()+offset,requested,&got,nullptr)||got!=requested)throw std::runtime_error("Cannot read OneNote cached file");offset+=got;}
    BY_HANDLE_FILE_INFORMATION after{};if(!GetFileInformationByHandle(input.h,&after) || before.nFileSizeLow!=after.nFileSizeLow || before.nFileSizeHigh!=after.nFileSizeHigh || before.ftLastWriteTime.dwLowDateTime!=after.ftLastWriteTime.dwLowDateTime || before.ftLastWriteTime.dwHighDateTime!=after.ftLastWriteTime.dwHighDateTime)throw std::runtime_error("OneNote cached file changed during reading");return bytes;
}
}
