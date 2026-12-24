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
    if(argc==2){std::ifstream input(argv[1],std::ios::binary);assert(input);std::vector<std::uint8_t> real((std::istreambuf_iterator<char>(input)),{});auto root=memory_search::read_onestore_root(real);assert(!root.empty());}
}
