#include "onenote.hpp"
#include <windows.h>
#include <objbase.h>
#include <oleauto.h>
#include <wrl/client.h>
#include <array>
#include <stdexcept>

using Microsoft::WRL::ComPtr;
namespace {
struct Bstr {BSTR p=nullptr;Bstr()=default;explicit Bstr(const wchar_t* s):p(SysAllocString(s)){if(!p)throw std::bad_alloc();}~Bstr(){SysFreeString(p);}Bstr(const Bstr&)=delete;};
struct ComInit {ComInit(){auto hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);if(FAILED(hr))throw std::runtime_error("Cannot initialize OneNote interface");}~ComInit(){CoUninitialize();}};
struct __declspec(uuid("452AC71A-B655-4967-A208-A4CC39DD7949")) IOneNote : IDispatch {
    virtual HRESULT STDMETHODCALLTYPE GetHierarchy(BSTR,long,BSTR*,long)=0;
    virtual HRESULT STDMETHODCALLTYPE UpdateHierarchy(BSTR,long)=0;
    virtual HRESULT STDMETHODCALLTYPE OpenHierarchy(BSTR,BSTR,BSTR*,long)=0;
    virtual HRESULT STDMETHODCALLTYPE DeleteHierarchy(BSTR,DATE,VARIANT_BOOL)=0;
    virtual HRESULT STDMETHODCALLTYPE CreateNewPage(BSTR,BSTR*,long)=0;
    virtual HRESULT STDMETHODCALLTYPE CloseNotebook(BSTR,VARIANT_BOOL)=0;
    virtual HRESULT STDMETHODCALLTYPE GetHierarchyParent(BSTR,BSTR*)=0;
    virtual HRESULT STDMETHODCALLTYPE GetPageContent(BSTR,BSTR*,long,long)=0;
};
struct TempNotebook {
    std::filesystem::path root,folder,section;
    explicit TempNotebook(const std::filesystem::path& source){
        wchar_t base[MAX_PATH+1]{},name[MAX_PATH+1]{};if(!GetTempPathW(MAX_PATH,base)||!GetTempFileNameW(base,L"dms",0,name))throw std::runtime_error("Cannot create temporary notebook");
        if(!DeleteFileW(name)||!CreateDirectoryW(name,nullptr))throw std::runtime_error("Cannot create temporary notebook");
        root=name;folder=root/L"Notebook";section=folder/L"Section.one";
        if(!CreateDirectoryW(folder.c_str(),nullptr)||!CopyFileW(source.c_str(),section.c_str(),TRUE)){cleanup();throw std::runtime_error("Cannot stage OneNote section");}
    }
    void cleanup(){std::error_code ec;auto parent=std::filesystem::weakly_canonical(root.parent_path(),ec);if(ec)return;auto temp=std::filesystem::weakly_canonical(std::filesystem::temp_directory_path(ec),ec);if(ec || parent!=temp || root.filename().wstring().rfind(L"dms",0)!=0)return;auto resolved=std::filesystem::weakly_canonical(root,ec);if(ec || resolved.parent_path()!=temp)return;std::filesystem::remove_all(resolved,ec);}
    ~TempNotebook(){cleanup();}
};
void require(HRESULT hr,const char* step){if(FAILED(hr))throw std::runtime_error(std::string("OneNote ")+step+" failed ("+std::to_string(hr)+")");}
struct NotebookClose {IOneNote* app;BSTR* id;~NotebookClose(){if(app&&id&&*id)app->CloseNotebook(*id,VARIANT_FALSE);}};
}
namespace memory_search {
struct OneNoteSession::Impl {ComInit init;ComPtr<IOneNote> app;Impl(){CLSID cls{};require(CLSIDFromProgID(L"OneNote.Application",&cls),"lookup");require(CoCreateInstance(cls,nullptr,CLSCTX_LOCAL_SERVER,IID_PPV_ARGS(&app)),"startup");}};
OneNoteSession::OneNoteSession():impl_(std::make_unique<Impl>()){}
OneNoteSession::~OneNoteSession()=default;
void OneNoteSession::visit(const std::filesystem::path& section,unsigned long long max_bytes,const OnePageSink& sink,long long only_page){
    if(!std::filesystem::is_regular_file(section))throw std::runtime_error("OneNote section is unavailable");
    if(!sink || max_bytes==0 || max_bytes>768ULL*1024*1024 || std::filesystem::file_size(section)>max_bytes)throw std::runtime_error("OneNote section exceeds limit");
    FILETIME started_file{};GetSystemTimeAsFileTime(&started_file);ULARGE_INTEGER started{};started.LowPart=started_file.dwLowDateTime;started.HighPart=started_file.dwHighDateTime;
    TempNotebook tmp(section);auto& app=impl_->app;
    Bstr book,part,bookpath(tmp.folder.c_str()),filepath(tmp.section.c_str()),empty(L"");NotebookClose close{app.Get(),&book.p};
    require(app->OpenHierarchy(bookpath.p,empty.p,&book.p,0),"open notebook");
    require(app->OpenHierarchy(filepath.p,empty.p,&part.p,0),"open section");
    Bstr parent;require(app->GetHierarchyParent(part.p,&parent.p),"check section source");if(!book.p || !parent.p || wcscmp(book.p,parent.p)!=0)throw std::runtime_error("OneNote opened a section outside the temporary notebook");
    Bstr hierarchy;HRESULT hr=E_FAIL;std::vector<std::wstring> ids;bool ready=false;
    for(int i=0;i<15;i++){SysFreeString(hierarchy.p);hierarchy.p=nullptr;hr=app->GetHierarchy(part.p,4,&hierarchy.p,2);if(hr==static_cast<HRESULT>(0x8004201d)){Sleep(1000);continue;}require(hr,"read hierarchy");try{ids=parse_onenote_hierarchy(std::wstring(hierarchy.p,SysStringLen(hierarchy.p)));ready=true;break;}catch(const OneNoteNotReady&){Sleep(1000);}}
    if(!ready)throw OneNoteNotReady();if(only_page>=0 && static_cast<size_t>(only_page)>=ids.size())throw std::runtime_error("OneNote page is unavailable");
    for(size_t index=0;index<ids.size();++index){if(only_page>=0 && index!=static_cast<size_t>(only_page))continue;Bstr page_id(ids[index].c_str()),xml;require(app->GetPageContent(page_id.p,&xml.p,7,2),"read page");auto page=parse_onenote_page(std::wstring(xml.p,SysStringLen(xml.p)));for(auto& file:page.files)if(!file.has_data && !file.cache_path.empty()){try{file.bytes=read_onenote_cache(std::filesystem::u8path(file.cache_path),std::filesystem::temp_directory_path(),started.QuadPart);file.has_data=true;}catch(const std::exception&){}}sink(page);}
}
std::vector<OnePage> OneNoteSession::read(const std::filesystem::path& section){std::vector<OnePage> pages;visit(section,64ULL*1024*1024,[&](const OnePage& page){pages.push_back(page);});return pages;}
std::vector<OnePage> read_onenote_section(const std::filesystem::path& section){if(!std::filesystem::is_regular_file(section))throw std::runtime_error("OneNote section is unavailable");OneNoteSession session;return session.read(section);}
}
