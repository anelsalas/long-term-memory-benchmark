#include "onestore_property.hpp"
#include <stdexcept>
#include <string>
#define NOMINMAX
#include <windows.h>
#include <limits>
namespace memory_search {
namespace {
std::uint64_t read(const std::vector<std::uint8_t>& data,std::uint64_t& pos,unsigned count){if(pos>data.size()||count>data.size()-pos)throw std::runtime_error("Truncated OneStore property");std::uint64_t v=0;for(unsigned i=0;i<count;++i)v|=std::uint64_t(data[static_cast<std::size_t>(pos++)])<<(8*i);return v;}
}
struct PropertyCursors{std::size_t objects=0,spaces=0,contexts=0;};
static std::vector<OneStoreProperty> read_property_set(const std::vector<std::uint8_t>& data,std::uint64_t& pos,const std::vector<std::uint32_t>& ids,const std::vector<std::uint32_t>& osids,const std::vector<std::uint32_t>& contexts,PropertyCursors& cursors,unsigned depth){
    if(depth>128)throw std::runtime_error("OneStore property nesting exceeds limit");
    auto count=read(data,pos,2);if(count>(data.size()-pos)/4)throw std::runtime_error("Truncated OneStore property IDs");std::vector<std::uint32_t> types;for(std::uint64_t i=0;i<count;++i)types.push_back(static_cast<std::uint32_t>(read(data,pos,4)));
    std::vector<OneStoreProperty> result;
    for(auto raw:types){auto type=static_cast<std::uint8_t>((raw>>26)&31);OneStoreProperty p{raw&0x03ffffff,type,0,{},{}};
        if(type==1){}
        else if(type==2)p.number=raw>>31;
        else if(type>=3 && type<=6)p.number=read(data,pos,1U<<(type-3));
        else if(type==7){auto size=read(data,pos,4);if(size>data.size()-pos)throw std::runtime_error("Truncated OneStore property blob");p.bytes.assign(data.begin()+static_cast<std::size_t>(pos),data.begin()+static_cast<std::size_t>(pos+size));pos+=size;}
        else if(type==8 || type==9){auto n=type==8?1:read(data,pos,4);if(n>ids.size()-cursors.objects)throw std::runtime_error("Missing OneStore object references");p.refs.assign(ids.begin()+cursors.objects,ids.begin()+cursors.objects+static_cast<std::size_t>(n));cursors.objects+=static_cast<std::size_t>(n);}
        else if(type>=10 && type<=13){auto& stream=type<=11?osids:contexts;auto& index=type<=11?cursors.spaces:cursors.contexts;auto n=(type==10 || type==12)?1:read(data,pos,4);if(n>stream.size()-index)throw std::runtime_error("Missing OneStore extended references");p.refs.assign(stream.begin()+index,stream.begin()+index+static_cast<std::size_t>(n));index+=static_cast<std::size_t>(n);}
        else if(type==17)p.children=read_property_set(data,pos,ids,osids,contexts,cursors,depth+1);
        else if(type==16){auto n=read(data,pos,4);if(n){auto child=read(data,pos,4);if(((child>>26)&31)!=17)throw std::runtime_error("Unsupported OneStore property array");if(n>(data.size()-pos)/2)throw std::runtime_error("Truncated OneStore property array");for(std::uint64_t i=0;i<n;++i){OneStoreProperty entry{0,17,0,{},{},{}};entry.children=read_property_set(data,pos,ids,osids,contexts,cursors,depth+1);p.children.push_back(std::move(entry));}}}
        else throw std::runtime_error("Unsupported OneStore property type "+std::to_string(type));
        result.push_back(std::move(p));
    }return result;
}
static std::vector<OneStoreProperty> read_properties(const std::vector<std::uint8_t>& data,std::uint64_t pos,const std::vector<std::uint32_t>& ids,const std::vector<std::uint32_t>& osids,const std::vector<std::uint32_t>& contexts){PropertyCursors cursors;return read_property_set(data,pos,ids,osids,contexts,cursors,0);}
std::vector<OneStoreProperty> read_onestore_properties(const std::vector<std::uint8_t>& data,std::uint64_t pos,const std::vector<std::uint32_t>& ids){return read_properties(data,pos,ids,{},{});}
std::vector<OneStoreProperty> read_onestore_object_properties(const std::vector<std::uint8_t>& data){
    std::uint64_t pos=0;auto header=read(data,pos,4);auto count=header&0xffffff;if(count>(data.size()-pos)/4)throw std::runtime_error("Truncated OneStore object IDs");
    std::vector<std::uint32_t> ids;for(std::uint64_t i=0;i<count;++i)ids.push_back(static_cast<std::uint32_t>(read(data,pos,4)));
    std::vector<std::uint32_t> osids,contexts;
    if(!(header&0x80000000ULL)){
        auto osid=read(data,pos,4);auto n=osid&0xffffff;if(n>(data.size()-pos)/4)throw std::runtime_error("Truncated OneStore object-space IDs");for(std::uint64_t i=0;i<n;++i)osids.push_back(static_cast<std::uint32_t>(read(data,pos,4)));
        if(osid&0x40000000ULL){auto context=read(data,pos,4);n=context&0xffffff;if(n>(data.size()-pos)/4)throw std::runtime_error("Truncated OneStore context IDs");for(std::uint64_t i=0;i<n;++i)contexts.push_back(static_cast<std::uint32_t>(read(data,pos,4)));}
    }
    return read_properties(data,pos,ids,osids,contexts);
}
OneStoreDeclaration read_onestore_declaration(const std::vector<std::uint8_t>& data,OneStoreNode node){
    if(node.id!=0xa4 && node.id!=0xa5 && node.id!=0xc4 && node.id!=0xc5)throw std::runtime_error("Unsupported OneStore object declaration");
    auto blob=read_onestore_reference(data,node);std::uint64_t p=node.offset;auto h=read(data,p,4);const unsigned stp_sizes[]={8,4,2,4},cb_sizes[]={4,8,1,2};auto stp=(h>>23)&3,cb=(h>>25)&3;auto skip=stp_sizes[stp]+cb_sizes[cb];if(node.size<4+skip+8)throw std::runtime_error("Truncated OneStore object declaration");p+=skip;
    auto id=static_cast<std::uint32_t>(read(data,p,4));auto jcid=static_cast<std::uint32_t>(read(data,p,4));std::vector<std::uint8_t> bytes(data.begin()+static_cast<std::size_t>(blob.offset),data.begin()+static_cast<std::size_t>(blob.offset+blob.size));return {id,jcid,read_onestore_object_properties(bytes)};
}
std::string read_onestore_richtext(const OneStoreProperty& property){
    if(property.id!=0x1c22 || property.type!=7)throw std::runtime_error("Not a OneStore rich-text property");
    if(property.bytes.size()%2 || property.bytes.size()/2>static_cast<std::size_t>(std::numeric_limits<int>::max()))throw std::runtime_error("Invalid OneStore UTF-16 text");
    std::wstring text;for(std::size_t i=0;i<property.bytes.size();i+=2)text.push_back(static_cast<wchar_t>(property.bytes[i]|(unsigned(property.bytes[i+1])<<8)));while(!text.empty() && text.back()==L'\0')text.pop_back();
    if(text.empty())return {};int size=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),static_cast<int>(text.size()),nullptr,0,nullptr,nullptr);if(!size)throw std::runtime_error("Invalid OneStore UTF-16 text");std::string result(static_cast<std::size_t>(size),'\0');if(!WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,text.data(),static_cast<int>(text.size()),result.data(),size,nullptr,nullptr))throw std::runtime_error("Cannot decode OneStore text");return result;
}
std::string read_onestore_extended_text(const OneStoreProperty& property){
    if(property.id!=0x3498 || property.type!=7 || property.bytes.size()>static_cast<std::size_t>(std::numeric_limits<int>::max()))throw std::runtime_error("Invalid OneStore extended text");if(property.bytes.empty())return {};
    auto data=reinterpret_cast<const char*>(property.bytes.data());int size=MultiByteToWideChar(1252,0,data,static_cast<int>(property.bytes.size()),nullptr,0);if(!size)throw std::runtime_error("Cannot decode OneStore extended text");std::wstring wide(static_cast<std::size_t>(size),'\0');if(!MultiByteToWideChar(1252,0,data,static_cast<int>(property.bytes.size()),wide.data(),size))throw std::runtime_error("Cannot decode OneStore extended text");OneStoreProperty unicode{0x1c22,7,0,{},{}};unicode.bytes.reserve(wide.size()*2);for(auto ch:wide){unicode.bytes.push_back(static_cast<std::uint8_t>(ch&255));unicode.bytes.push_back(static_cast<std::uint8_t>((ch>>8)&255));}return read_onestore_richtext(unicode);
}
}
