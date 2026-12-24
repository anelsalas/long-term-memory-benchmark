#include "onestore.hpp"
#include <limits>
#include <set>
#include <stdexcept>
namespace memory_search {
namespace {
std::uint64_t get(const std::vector<std::uint8_t>& data,std::uint64_t pos,unsigned count) {
    if(pos>data.size() || count>data.size()-pos)throw std::runtime_error("Truncated OneStore data");
    std::uint64_t value=0;for(unsigned i=0;i<count;++i)value|=std::uint64_t(data[static_cast<std::size_t>(pos+i)])<<(i*8);return value;
}
}
std::vector<OneStoreSpan> read_onestore_fragments(const std::vector<std::uint8_t>& data,OneStoreSpan current) {
    std::vector<OneStoreSpan> result;std::set<std::uint64_t> seen;std::uint64_t list=0;
    while(true) {
        if(current.size<36 || current.offset>data.size() || current.size>data.size()-current.offset)throw std::runtime_error("Invalid OneStore fragment bounds");
        if(!seen.insert(current.offset).second)throw std::runtime_error("Cyclic OneStore fragment chain");
        if(get(data,current.offset,8)!=0xA4567AB1F5F7F4C4ULL)throw std::runtime_error("Invalid OneStore fragment header");
        auto id=get(data,current.offset+8,4),seq=get(data,current.offset+12,4);
        if(id<16 || (!result.empty() && id!=list) || seq!=result.size())throw std::runtime_error("Invalid OneStore fragment sequence");
        list=id;auto tail=current.offset+current.size-20;
        if(get(data,tail+12,8)!=0x8BC215C38233BA4BULL)throw std::runtime_error("Invalid OneStore fragment footer");
        result.push_back(current);auto next=get(data,tail,8);auto size=get(data,tail+8,4);
        if(next==std::numeric_limits<std::uint64_t>::max() && size==0)break;
        current={next,static_cast<std::uint32_t>(size)};
    }
    return result;
}
std::vector<OneStoreSpan> read_onestore_root(const std::vector<std::uint8_t>& data) {
    constexpr std::uint8_t signature[]={0xE4,0x52,0x5C,0x7B,0x8C,0xD8,0xA7,0x4D,0xAE,0xB1,0x53,0x78,0xD0,0x29,0x96,0xD3};
    if(data.size()<1024)throw std::runtime_error("Truncated OneNote header");
    for(std::size_t i=0;i<sizeof(signature);++i)if(data[i]!=signature[i])throw std::runtime_error("Unsupported OneNote file type");
    return read_onestore_fragments(data,{get(data,0xAC,8),static_cast<std::uint32_t>(get(data,0xB4,4))});
}
std::vector<OneStoreNode> read_onestore_nodes(const std::vector<std::uint8_t>& data,OneStoreSpan fragment,std::uint32_t committed_count) {
    if(fragment.size<36 || fragment.offset>data.size() || fragment.size>data.size()-fragment.offset)throw std::runtime_error("Invalid OneStore fragment bounds");
    if(get(data,fragment.offset,8)!=0xA4567AB1F5F7F4C4ULL || get(data,fragment.offset+fragment.size-8,8)!=0x8BC215C38233BA4BULL)throw std::runtime_error("Invalid OneStore fragment");
    std::vector<OneStoreNode> nodes;auto pos=fragment.offset+16;const auto end=fragment.offset+fragment.size-20;
    while(nodes.size()<committed_count && end-pos>=4) {
        auto header=static_cast<std::uint32_t>(get(data,pos,4));auto id=static_cast<std::uint16_t>(header&0x3ff);auto size=(header>>10)&0x1fff;
        if(size<4 || size>end-pos)throw std::runtime_error("Invalid OneStore node size");
        if(id==0xff)break;nodes.push_back({pos,size,id});pos+=size;
    }
    return nodes;
}
}
