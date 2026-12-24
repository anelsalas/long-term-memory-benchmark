#include "onestore.hpp"
#include <cassert>
#include <cstdint>
#include <stdexcept>
#include <vector>
#include <fstream>

void put(std::vector<std::uint8_t>& data, std::size_t pos, std::uint64_t value, int size) {
    for (int i=0;i<size;++i) data.at(pos+i)=static_cast<std::uint8_t>(value>>(8*i));
}
void fragment(std::vector<std::uint8_t>& b,std::size_t p,std::uint32_t seq,std::uint64_t next,std::uint32_t size) {
    put(b,p,0xA4567AB1F5F7F4C4ULL,8);put(b,p+8,16,4);put(b,p+12,seq,4);
    put(b,p+16,next,8);put(b,p+24,size,4);put(b,p+28,0x8BC215C38233BA4BULL,8);
}
int main(int argc,char** argv) {
    std::vector<std::uint8_t> b(72);fragment(b,0,0,36,36);fragment(b,36,1,UINT64_MAX,0);
    auto spans=memory_search::read_onestore_fragments(b,{0,36});assert(spans.size()==2 && spans[1].offset==36);
    fragment(b,36,1,0,36);bool rejected=false;try{memory_search::read_onestore_fragments(b,{0,36});}catch(const std::runtime_error&){rejected=true;}assert(rejected);
    fragment(b,36,2,UINT64_MAX,0);rejected=false;try{memory_search::read_onestore_fragments(b,{0,36});}catch(const std::runtime_error&){rejected=true;}assert(rejected);
    rejected=false;try{memory_search::read_onestore_fragments(b,{UINT64_MAX-3,36});}catch(const std::runtime_error&){rejected=true;}assert(rejected);
    fragment(b,36,1,UINT64_MAX,0);b[64]=0;rejected=false;try{memory_search::read_onestore_fragments(b,{0,36});}catch(const std::runtime_error&){rejected=true;}assert(rejected);
    std::vector<std::uint8_t> file(1060);const std::uint8_t sig[]={0xE4,0x52,0x5C,0x7B,0x8C,0xD8,0xA7,0x4D,0xAE,0xB1,0x53,0x78,0xD0,0x29,0x96,0xD3};for(int i=0;i<16;++i)file[i]=sig[i];put(file,0xAC,1024,8);put(file,0xB4,36,4);fragment(file,1024,0,UINT64_MAX,0);assert(memory_search::read_onestore_root(file).size()==1);file[0]=0;rejected=false;try{memory_search::read_onestore_root(file);}catch(const std::runtime_error&){rejected=true;}assert(rejected);
    std::vector<std::uint8_t> nodes(40);put(nodes,0,0xA4567AB1F5F7F4C4ULL,8);put(nodes,8,16,4);put(nodes,16,0x80000000U|(4U<<10)|4U,4);put(nodes,20,UINT64_MAX,8);put(nodes,28,0,4);put(nodes,32,0x8BC215C38233BA4BULL,8);auto parsed=memory_search::read_onestore_nodes(nodes,{0,40},1);assert(parsed.size()==1 && parsed[0].id==4 && parsed[0].size==4);put(nodes,16,0x80000000U|(20U<<10)|4U,4);rejected=false;try{memory_search::read_onestore_nodes(nodes,{0,40},1);}catch(const std::runtime_error&){rejected=true;}assert(rejected);
    put(nodes,16,0x80000000U|(4U<<10)|4U,4);put(nodes,20,999999,8);put(nodes,28,40,4);assert(memory_search::read_committed_onestore_nodes(nodes,{0,40},1).size()==1);rejected=false;try{memory_search::read_committed_onestore_nodes(nodes,{0,40},2);}catch(const std::runtime_error&){rejected=true;}assert(rejected);
    std::vector<std::uint8_t> linked(80);for(int i=0;i<2;++i){auto p=40*i;put(linked,p,0xA4567AB1F5F7F4C4ULL,8);put(linked,p+8,16,4);put(linked,p+12,i,4);put(linked,p+16,0x80000000U|(4U<<10)|(4U+i),4);put(linked,p+20,i==0?40:UINT64_MAX,8);put(linked,p+28,i==0?40:0,4);put(linked,p+32,0x8BC215C38233BA4BULL,8);}auto pair=memory_search::read_committed_onestore_nodes(linked,{0,40},2);assert(pair.size()==2 && pair[1].id==5);
    std::vector<std::uint8_t> log(44);put(log,0,16,4);put(log,4,2,4);put(log,8,1,4);put(log,16,16,4);put(log,20,5,4);put(log,24,1,4);auto first=memory_search::read_onestore_transactions(log,{0,44},1);assert(first.at(16)==2);auto second=memory_search::read_onestore_transactions(log,{0,44},2);assert(second.at(16)==5);rejected=false;try{memory_search::read_onestore_transactions(log,{0,44},3);}catch(const std::runtime_error&){rejected=true;}assert(rejected);
    std::vector<std::uint8_t> ref(256);put(ref,0,0x80000000U|(7U<<10)|(2U<<23)|(2U<<25)|(2U<<27)|8U,4);put(ref,4,10,2);put(ref,6,5,1);auto target=memory_search::read_onestore_reference(ref,{0,7,8});assert(target.offset==80 && target.size==40);put(ref,4,255,2);rejected=false;try{memory_search::read_onestore_reference(ref,{0,7,8});}catch(const std::runtime_error&){rejected=true;}assert(rejected);
    std::vector<std::uint8_t> tree(96);put(tree,0,0xA4567AB1F5F7F4C4ULL,8);put(tree,8,16,4);put(tree,16,0x80000000U|(7U<<10)|(2U<<23)|(2U<<25)|(2U<<27)|8U,4);put(tree,20,7,2);put(tree,22,5,1);put(tree,23,UINT64_MAX,8);put(tree,35,0x8BC215C38233BA4BULL,8);put(tree,56,0xA4567AB1F5F7F4C4ULL,8);put(tree,64,17,4);put(tree,72,0x80000000U|(4U<<10)|16U,4);put(tree,76,UINT64_MAX,8);put(tree,88,0x8BC215C38233BA4BULL,8);auto lists=memory_search::read_onestore_tree(tree,{0,43},{{16,1},{17,1}});assert(lists.size()==2 && lists[1].id==17 && lists[1].nodes[0].id==16);
    if(argc==2){std::ifstream input(argv[1],std::ios::binary);assert(input);std::vector<std::uint8_t> real((std::istreambuf_iterator<char>(input)),{});auto root=memory_search::read_onestore_root(real);assert(!root.empty());auto read=[&](std::size_t p,int n){std::uint64_t v=0;for(int i=0;i<n;++i)v|=std::uint64_t(real.at(p+i))<<(8*i);return v;};auto tx=memory_search::read_onestore_transactions(real,{read(0xa0,8),static_cast<std::uint32_t>(read(0xa8,4))},static_cast<std::uint32_t>(read(0x60,4)));auto id=static_cast<std::uint32_t>(read(root[0].offset+8,4));assert(tx.count(id));auto actual=memory_search::read_committed_onestore_nodes(real,root[0],tx.at(id));assert(actual.size()==tx.at(id));int checked=0;for(auto node:actual)if(node.id==8){auto ref=memory_search::read_onestore_reference(real,node);auto child=static_cast<std::uint32_t>(read(ref.offset+8,4));assert(tx.count(child));assert(memory_search::read_committed_onestore_nodes(real,ref,tx.at(child)).size()==tx.at(child));++checked;}assert(checked>0);auto tree_result=memory_search::read_onestore_tree(real,root[0],tx);assert(!tree_result.empty());}
}
