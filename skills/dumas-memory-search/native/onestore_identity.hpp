#pragma once
#include "onestore.hpp"
#include <array>
#include <map>
#include <string>
namespace memory_search {
struct OneStoreIdentity {std::array<std::uint8_t,16> guid;std::uint32_t number;bool operator<(const OneStoreIdentity& other)const{return guid<other.guid || (guid==other.guid && number<other.number);}bool operator==(const OneStoreIdentity& other)const{return guid==other.guid && number==other.number;}};
struct OneStoreFileReference {std::array<std::uint8_t,16> guid;OneStoreSpan span;};
struct OneStoreSpaceReference {OneStoreIdentity id;OneStoreSpan span;};
struct OneStoreFileDeclaration {std::uint32_t compact_id;std::uint32_t jcid;std::string reference;std::string extension;};
OneStoreFileReference read_onestore_file_reference(const std::vector<std::uint8_t>& data,OneStoreNode node);
OneStoreSpaceReference read_onestore_space_reference(const std::vector<std::uint8_t>& data,OneStoreNode node);
OneStoreFileDeclaration read_onestore_file_declaration(const std::vector<std::uint8_t>& data,OneStoreNode node);
OneStoreSpan resolve_onestore_file(const OneStoreFileDeclaration& declaration,const std::vector<OneStoreFileReference>& files);
class OneStoreIdTable {
    std::map<std::uint32_t,std::array<std::uint8_t,16>> entries_;
public:
    void apply(const std::vector<std::uint8_t>& data,OneStoreNode node,const OneStoreIdTable* dependency=nullptr);
    OneStoreIdentity resolve(std::uint32_t compact) const;
};
}
