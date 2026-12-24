#pragma once
#include <cstdint>
#include <vector>
#include <string>
#include "onestore.hpp"
namespace memory_search {
struct OneStoreProperty {std::uint32_t id; std::uint8_t type; std::uint64_t number; std::vector<std::uint8_t> bytes; std::vector<std::uint32_t> refs;std::vector<OneStoreProperty> children;};
struct OneStoreDeclaration {std::uint32_t compact_id; std::uint32_t jcid; std::vector<OneStoreProperty> properties;};
std::vector<OneStoreProperty> read_onestore_properties(const std::vector<std::uint8_t>& data,std::uint64_t offset,const std::vector<std::uint32_t>& object_ids);
std::vector<OneStoreProperty> read_onestore_object_properties(const std::vector<std::uint8_t>& data);
OneStoreDeclaration read_onestore_declaration(const std::vector<std::uint8_t>& data,OneStoreNode node);
std::string read_onestore_richtext(const OneStoreProperty& property);
std::string read_onestore_extended_text(const OneStoreProperty& property);
}
