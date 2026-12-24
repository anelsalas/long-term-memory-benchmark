#include "onenote.hpp"
#include <windows.h>
#include <wincrypt.h>
#include <msxml6.h>
#include <wrl/client.h>
#include <stdexcept>

using Microsoft::WRL::ComPtr;
namespace {
struct Bstr { BSTR p=nullptr; explicit Bstr(const wchar_t* s):p(SysAllocString(s)){if(!p)throw std::bad_alloc();} Bstr()=default;~Bstr(){SysFreeString(p);} Bstr(const Bstr&)=delete;Bstr& operator=(const Bstr&)=delete;};
void check(HRESULT r){if(FAILED(r))throw std::runtime_error("Cannot parse OneNote XML");}
std::string utf8(BSTR text){if(!text)return {};auto len=SysStringLen(text);if(!len)return {};int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text,len,nullptr,0,nullptr,nullptr);if(!n)throw std::runtime_error("Invalid OneNote text");std::string result(n,'\0');if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text,len,result.data(),n,nullptr,nullptr))throw std::runtime_error("Invalid OneNote text");return result;}
std::string attr(IXMLDOMNode* node,const wchar_t* key){ComPtr<IXMLDOMNamedNodeMap> attrs;check(node->get_attributes(&attrs));if(!attrs)return {};Bstr name(key);ComPtr<IXMLDOMNode> found;check(attrs->getNamedItem(name.p,&found));if(!found)return {};Bstr text;check(found->get_text(&text.p));return utf8(text.p);}
ComPtr<IXMLDOMNodeList> select(IXMLDOMNode* root,const wchar_t* path){Bstr query(path);ComPtr<IXMLDOMNodeList> list;check(root->selectNodes(query.p,&list));return list;}
std::string decode(BSTR input){if(!input || !SysStringLen(input))return {};DWORD size=0;if(!CryptStringToBinaryW(input,SysStringLen(input),CRYPT_STRING_BASE64|CRYPT_STRING_STRICT,nullptr,&size,nullptr,nullptr))throw std::runtime_error("Invalid embedded file encoding");std::string out(size,'\0');if(!CryptStringToBinaryW(input,SysStringLen(input),CRYPT_STRING_BASE64|CRYPT_STRING_STRICT,reinterpret_cast<BYTE*>(out.data()),&size,nullptr,nullptr))throw std::runtime_error("Invalid embedded file encoding");out.resize(size);return out;}
ComPtr<IXMLDOMDocument2> load(const std::wstring& xml){
    if(xml.size()>128ULL*1024*1024)throw std::runtime_error("OneNote page XML exceeds limit");
    CLSID clsid{};check(CLSIDFromProgID(L"Msxml2.DOMDocument.6.0",&clsid));ComPtr<IXMLDOMDocument2> doc;check(CoCreateInstance(clsid,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&doc)));
    check(doc->put_async(VARIANT_FALSE));check(doc->put_validateOnParse(VARIANT_FALSE));check(doc->put_resolveExternals(VARIANT_FALSE));
    VARIANT setting;VariantInit(&setting);setting.vt=VT_BOOL;setting.boolVal=VARIANT_TRUE;Bstr property(L"ProhibitDTD");check(doc->setProperty(property.p,setting));
    Bstr input(xml.c_str());VARIANT_BOOL loaded=VARIANT_FALSE;check(doc->loadXML(input.p,&loaded));if(loaded!=VARIANT_TRUE)throw std::runtime_error("Invalid OneNote XML");return doc;
}
}
namespace memory_search {
OnePage parse_onenote_page(const std::wstring& xml){
    auto doc=load(xml);
    ComPtr<IXMLDOMElement> root;check(doc->get_documentElement(&root));if(!root)throw std::runtime_error("Missing OneNote page");
    OnePage page;page.id=attr(root.Get(),L"ID");page.title=attr(root.Get(),L"name");if(page.id.empty())throw std::runtime_error("Missing OneNote page ID");
    auto texts=select(root.Get(),L".//*[local-name()='T']");long count=0;check(texts->get_length(&count));
    for(long i=0;i<count;++i){ComPtr<IXMLDOMNode> node;check(texts->get_item(i,&node));Bstr value;check(node->get_text(&value.p));if(!page.text.empty())page.text+='\n';page.text+=utf8(value.p);}
    auto files=select(root.Get(),L".//*[local-name()='Image' or local-name()='InsertedFile']");check(files->get_length(&count));
    for(long i=0;i<count;++i){ComPtr<IXMLDOMNode> node;check(files->get_item(i,&node));Bstr local;check(node->get_baseName(&local.p));auto kind=utf8(local.p);OneFile file;file.kind=kind;file.object_id=attr(node.Get(),L"objectID");file.name=attr(node.Get(),L"preferredName");file.cache_path=attr(node.Get(),L"pathCache");if(file.name.empty()){auto format=attr(node.Get(),L"format");file.name="image"+(format.empty()?std::string():"."+format);}auto data=select(node.Get(),L"./*[local-name()='Data']");long n=0;check(data->get_length(&n));if(n){ComPtr<IXMLDOMNode> child;check(data->get_item(0,&child));Bstr encoded;check(child->get_text(&encoded.p));file.bytes=decode(encoded.p);file.has_data=true;}page.files.push_back(std::move(file));}
    return page;
}
std::vector<std::wstring> parse_onenote_hierarchy(const std::wstring& xml){
    auto doc=load(xml);auto sections=select(doc.Get(),L"//*[local-name()='Section']");long section_count=0;check(sections->get_length(&section_count));if(section_count!=1)throw std::runtime_error("Invalid OneNote section hierarchy");ComPtr<IXMLDOMNode> section;check(sections->get_item(0,&section));auto availability=attr(section.Get(),L"areAllPagesAvailable");if(availability=="false" || availability=="0")throw OneNoteNotReady();
    auto nodes=select(doc.Get(),L"//*[local-name()='Page']");long count=0;check(nodes->get_length(&count));std::vector<std::wstring> ids;
    for(long i=0;i<count;++i){ComPtr<IXMLDOMNode> node;check(nodes->get_item(i,&node));ComPtr<IXMLDOMNamedNodeMap> attrs;check(node->get_attributes(&attrs));Bstr name(L"ID");ComPtr<IXMLDOMNode> id;check(attrs->getNamedItem(name.p,&id));if(!id)throw std::runtime_error("Missing page ID");Bstr value;check(id->get_text(&value.p));ids.emplace_back(value.p,SysStringLen(value.p));}
    return ids;
}
}
