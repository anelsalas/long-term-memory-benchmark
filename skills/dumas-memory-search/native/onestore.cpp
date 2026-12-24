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
OneStoreHeader read_onestore_header(const std::vector<std::uint8_t>& data) {
    constexpr std::uint8_t signature[]={0xE4,0x52,0x5C,0x7B,0x8C,0xD8,0xA7,0x4D,0xAE,0xB1,0x53,0x78,0xD0,0x29,0x96,0xD3};
    if(data.size()<1024)throw std::runtime_error("Truncated OneNote header");
    for(std::size_t i=0;i<sizeof(signature);++i)if(data[i]!=signature[i])throw std::runtime_error("Unsupported OneNote file type");
    return {{get(data,0xAC,8),static_cast<std::uint32_t>(get(data,0xB4,4))},{get(data,0xA0,8),static_cast<std::uint32_t>(get(data,0xA8,4))},static_cast<std::uint32_t>(get(data,0x60,4))};
}
std::vector<OneStoreSpan> read_onestore_root(const std::vector<std::uint8_t>& data) {return read_onestore_fragments(data,read_onestore_header(data).root);}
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
std::vector<OneStoreNode> read_committed_onestore_nodes(const std::vector<std::uint8_t>& data,OneStoreSpan current,std::uint32_t committed_count) {
    std::vector<OneStoreNode> result;std::set<std::uint64_t> seen;std::uint64_t list=0;std::uint32_t sequence=0;
    while(result.size()<committed_count) {
        if(current.size<36 || current.offset>data.size() || current.size>data.size()-current.offset || !seen.insert(current.offset).second)throw std::runtime_error("Invalid OneStore fragment chain");
        auto id=get(data,current.offset+8,4);if(id<16 || (sequence && id!=list) || get(data,current.offset+12,4)!=sequence)throw std::runtime_error("Invalid OneStore fragment sequence");list=id;++sequence;
        auto nodes=read_onestore_nodes(data,current,committed_count-static_cast<std::uint32_t>(result.size()));result.insert(result.end(),nodes.begin(),nodes.end());
        if(result.size()==committed_count)break;
        const auto tail=current.offset+current.size-20;auto next=get(data,tail,8),size=get(data,tail+8,4);
        if(next==std::numeric_limits<std::uint64_t>::max() && size==0)throw std::runtime_error("Missing committed OneStore nodes");
        current={next,static_cast<std::uint32_t>(size)};
    }
    return result;
}
std::map<std::uint32_t,std::uint32_t> read_onestore_transactions(const std::vector<std::uint8_t>& data,OneStoreSpan current,std::uint32_t count) {
    std::map<std::uint32_t,std::uint32_t> committed,pending;std::set<std::uint64_t> seen;std::uint32_t completed=0;
    while(completed<count) {
        if(current.size<12 || current.offset>data.size() || current.size>data.size()-current.offset || !seen.insert(current.offset).second)throw std::runtime_error("Invalid OneStore transaction log");
        const auto end=current.offset+current.size-12;
        for(auto pos=current.offset;pos<=end && end-pos>=8;pos+=8) {
            auto id=static_cast<std::uint32_t>(get(data,pos,4)),value=static_cast<std::uint32_t>(get(data,pos+4,4));
            if(id==1){for(const auto& entry:pending)committed[entry.first]=entry.second;pending.clear();if(++completed==count)return committed;}
            else {if(id<16)throw std::runtime_error("Invalid OneStore transaction entry");pending[id]=value;}
        }
        auto next=get(data,end,8),size=get(data,end+8,4);
        auto valid=[&](std::uint64_t offset,std::uint64_t bytes){return bytes>=12 && bytes<=std::numeric_limits<std::uint32_t>::max() && offset<=data.size() && bytes<=data.size()-offset;};
        if(!valid(next,size) && current.size>=16 && get(data,current.offset+current.size-4,4)==0){auto padded=end-4;auto alt=get(data,padded,8),alt_size=get(data,padded+8,4);if(valid(alt,alt_size)){next=alt;size=alt_size;}}
        current={next,static_cast<std::uint32_t>(size)};
    }
    return committed;
}
OneStoreSpan read_onestore_reference(const std::vector<std::uint8_t>& data,OneStoreNode node) {
    if(node.size<4 || node.offset>data.size() || node.size>data.size()-node.offset)throw std::runtime_error("Invalid OneStore node bounds");
    auto header=static_cast<std::uint32_t>(get(data,node.offset,4));auto base=(header>>27)&15,stp=(header>>23)&3,cb=(header>>25)&3;
    if((header&0x3ff)!=node.id || ((header>>10)&0x1fff)!=node.size || (base!=1 && base!=2))throw std::runtime_error("OneStore node has no reference");
    const unsigned stp_bytes[]={8,4,2,4},cb_bytes[]={4,8,1,2};auto needed=4+stp_bytes[stp]+cb_bytes[cb];if(needed>node.size)throw std::runtime_error("Truncated OneStore node reference");
    auto offset=get(data,node.offset+4,stp_bytes[stp]),size=get(data,node.offset+4+stp_bytes[stp],cb_bytes[cb]);
    if(stp>=2)offset*=8;if(cb>=2)size*=8;
    if(offset>data.size() || size>data.size()-offset || size>std::numeric_limits<std::uint32_t>::max())throw std::runtime_error("OneStore reference out of bounds");
    return {offset,static_cast<std::uint32_t>(size)};
}
std::vector<OneStoreList> read_onestore_tree(const std::vector<std::uint8_t>& data,OneStoreSpan first,const std::map<std::uint32_t,std::uint32_t>& committed) {
    struct Pending{OneStoreSpan span;OneStoreEdge parent;bool has_parent;};std::vector<OneStoreList> result;std::vector<Pending> todo{{first,{},false}};std::map<std::uint64_t,std::size_t> seen;
    while(!todo.empty()) {
        auto pending=todo.back();todo.pop_back();auto current=pending.span;auto it=seen.find(current.offset);if(it!=seen.end()){auto& known=result.at(it->second);if(known.fragment.size!=current.size)throw std::runtime_error("Conflicting OneStore list references");if(pending.has_parent)known.parents.push_back(pending.parent);continue;}seen[current.offset]=result.size();
        if(current.size<36 || current.offset>data.size() || current.size>data.size()-current.offset)throw std::runtime_error("Invalid OneStore list reference");
        auto id=static_cast<std::uint32_t>(get(data,current.offset+8,4));auto count=committed.find(id);if(count==committed.end())throw std::runtime_error("Missing OneStore committed count");
        auto nodes=read_committed_onestore_nodes(data,current,count->second);
        for(auto node:nodes){auto header=get(data,node.offset,4);if(((header>>27)&15)==2)todo.push_back({read_onestore_reference(data,node),{current.offset,node.offset},true});}
        result.push_back({id,current,std::move(nodes),{}});if(pending.has_parent)result.back().parents.push_back(pending.parent);
    }
    return result;
}
std::vector<std::uint8_t> read_onestore_filedata(const std::vector<std::uint8_t>& data,OneStoreSpan span){
    static constexpr std::uint8_t head[]={0xe7,0x16,0xe3,0xbd,0x65,0x26,0x11,0x45,0xa4,0xc4,0x8d,0x4d,0x0b,0x7a,0x9e,0xac};
    static constexpr std::uint8_t foot[]={0x22,0xa7,0xfb,0x71,0x79,0x0f,0x0b,0x4a,0xbb,0x13,0x89,0x92,0x56,0x42,0x6b,0x24};
    if(span.size<52 || span.offset>data.size() || span.size>data.size()-span.offset)throw std::runtime_error("Invalid OneStore file data bounds");
    for(unsigned i=0;i<16;++i)if(data[static_cast<std::size_t>(span.offset+i)]!=head[i] || data[static_cast<std::size_t>(span.offset+span.size-16+i)]!=foot[i])throw std::runtime_error("Invalid OneStore file data marker");
    auto length=get(data,span.offset+16,8);if(length>span.size-52 || span.size-52-length>7)throw std::runtime_error("Invalid OneStore file data length");auto begin=data.begin()+static_cast<std::size_t>(span.offset+36);return {begin,begin+static_cast<std::size_t>(length)};
}
}
