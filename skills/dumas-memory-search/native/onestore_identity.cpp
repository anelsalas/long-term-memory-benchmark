#include "onestore_identity.hpp"
#include "onestore_property.hpp"
#include <stdexcept>
#include <objbase.h>
#include <cstring>
namespace memory_search {
void OneStoreIdTable::apply(const std::vector<std::uint8_t>& data,OneStoreNode node,const OneStoreIdTable* dependency){
    if(node.offset>data.size() || node.size>data.size()-node.offset || node.size<4)throw std::runtime_error("Invalid OneStore ID node");
    auto value=[&](unsigned offset){if(offset>node.size || node.size-offset<4)throw std::runtime_error("Truncated OneStore ID entry");std::uint32_t n=0;for(unsigned i=0;i<4;++i)n|=std::uint32_t(data[static_cast<std::size_t>(node.offset+offset+i)])<<(8*i);return n;};
    auto add=[&](std::uint32_t index,const std::array<std::uint8_t,16>& guid){if(index>=0xffffff || !entries_.emplace(index,guid).second)throw std::runtime_error("Duplicate or invalid OneStore ID index");};
    if(node.id==0x24){if(node.size<24)throw std::runtime_error("Truncated OneStore GUID");auto index=value(4);std::array<std::uint8_t,16> guid{};for(unsigned i=0;i<16;++i)guid[i]=data[static_cast<std::size_t>(node.offset+8+i)];add(index,guid);}
    else if(node.id==0x25){if(!dependency)throw std::runtime_error("Missing dependency ID table");auto source=value(4),target=value(8);auto it=dependency->entries_.find(source);if(it==dependency->entries_.end())throw std::runtime_error("Missing dependency ID");add(target,it->second);}
    else if(node.id==0x26){if(!dependency)throw std::runtime_error("Missing dependency ID table");auto source=value(4),count=value(8),target=value(12);if(source>=0xffffff || target>=0xffffff || count>0xffffff-source || count>0xffffff-target)throw std::runtime_error("Invalid OneStore ID range");for(std::uint32_t i=0;i<count;++i)if(dependency->entries_.find(source+i)==dependency->entries_.end() || entries_.count(target+i))throw std::runtime_error("Missing or duplicate dependency ID");for(std::uint32_t i=0;i<count;++i)add(target+i,dependency->entries_.at(source+i));}
    else throw std::runtime_error("Unsupported OneStore ID entry");
}
OneStoreIdentity OneStoreIdTable::resolve(std::uint32_t compact)const{auto it=entries_.find(compact>>8);if(it==entries_.end())throw std::runtime_error("Missing OneStore ID");return {it->second,compact&255};}
OneStoreFileReference read_onestore_file_reference(const std::vector<std::uint8_t>& data,OneStoreNode node){
    if(node.id!=0x94)throw std::runtime_error("Not a OneStore file reference");auto span=read_onestore_reference(data,node);std::uint32_t header=0;for(unsigned i=0;i<4;++i)header|=std::uint32_t(data[static_cast<std::size_t>(node.offset+i)])<<(8*i);
    const unsigned stp_sizes[]={8,4,2,4},cb_sizes[]={4,8,1,2};auto start=4+stp_sizes[(header>>23)&3]+cb_sizes[(header>>25)&3];if(start>node.size || node.size-start<16)throw std::runtime_error("Truncated OneStore file identity");std::array<std::uint8_t,16> guid{};for(unsigned i=0;i<16;++i)guid[i]=data[static_cast<std::size_t>(node.offset+start+i)];return {guid,span};
}
OneStoreSpaceReference read_onestore_space_reference(const std::vector<std::uint8_t>& data,OneStoreNode node){
    if(node.id!=8)throw std::runtime_error("Not a OneStore object-space reference");auto span=read_onestore_reference(data,node);std::uint32_t header=0;for(unsigned i=0;i<4;++i)header|=std::uint32_t(data[static_cast<std::size_t>(node.offset+i)])<<(8*i);const unsigned stp_sizes[]={8,4,2,4},cb_sizes[]={4,8,1,2};auto start=4+stp_sizes[(header>>23)&3]+cb_sizes[(header>>25)&3];if(start>node.size || node.size-start<20)throw std::runtime_error("Truncated OneStore object-space identity");OneStoreIdentity id{};for(unsigned i=0;i<16;++i)id.guid[i]=data[static_cast<std::size_t>(node.offset+start+i)];for(unsigned i=0;i<4;++i)id.number|=std::uint32_t(data[static_cast<std::size_t>(node.offset+start+16+i)])<<(8*i);return {id,span};
}
OneStoreFileDeclaration read_onestore_file_declaration(const std::vector<std::uint8_t>& data,OneStoreNode node){
    if((node.id!=0x72 && node.id!=0x73) || node.size<13 || node.offset>data.size() || node.size>data.size()-node.offset)throw std::runtime_error("Invalid OneStore file declaration");
    std::uint64_t pos=node.offset+4,end=node.offset+node.size;
    auto number=[&](unsigned count){if(pos>end || count>end-pos)throw std::runtime_error("Truncated OneStore file declaration");std::uint64_t value=0;for(unsigned i=0;i<count;++i)value|=std::uint64_t(data[static_cast<std::size_t>(pos++)])<<(8*i);return value;};
    auto id=static_cast<std::uint32_t>(number(4)),jcid=static_cast<std::uint32_t>(number(4));number(node.id==0x72?1:4);
    auto string=[&](){auto length=number(4);if(length>(end-pos)/2)throw std::runtime_error("Truncated OneStore file name");OneStoreProperty p{0x1c22,7,0,{},{}};p.bytes.assign(data.begin()+static_cast<std::size_t>(pos),data.begin()+static_cast<std::size_t>(pos+length*2));pos+=length*2;auto text=read_onestore_richtext(p);while(!text.empty() && text.back()=='\0')text.pop_back();return text;};
    auto reference=string(),extension=string();return {id,jcid,std::move(reference),std::move(extension)};
}
OneStoreSpan resolve_onestore_file(const OneStoreFileDeclaration& declaration,const std::vector<OneStoreFileReference>& files){
    constexpr char prefix[]="<ifndf>";const auto& reference=declaration.reference;if(reference.compare(0,sizeof(prefix)-1,prefix)!=0 || reference.size()!=sizeof(prefix)-1+38)throw std::runtime_error("Unsupported OneStore file reference");
    std::wstring text;for(std::size_t i=sizeof(prefix)-1;i<reference.size();++i){auto c=static_cast<unsigned char>(reference[i]);if(c>127)throw std::runtime_error("Invalid OneStore file identity");text.push_back(static_cast<wchar_t>(c));}
    GUID guid{};if(FAILED(CLSIDFromString(text.c_str(),&guid)))throw std::runtime_error("Invalid OneStore file identity");bool found=false;OneStoreSpan result{};
    for(const auto& file:files)if(std::memcmp(file.guid.data(),&guid,16)==0){if(found)throw std::runtime_error("Ambiguous OneStore file identity");found=true;result=file.span;}
    if(!found)throw std::runtime_error("Missing OneStore file identity");return result;
}
}
