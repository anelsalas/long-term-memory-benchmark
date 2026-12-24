#pragma once
#include <cstdint>
#include <vector>
namespace memory_search {
struct OneStoreSpan { std::uint64_t offset; std::uint32_t size; };
struct OneStoreNode { std::uint64_t offset; std::uint32_t size; std::uint16_t id; };
std::vector<OneStoreSpan> read_onestore_fragments(const std::vector<std::uint8_t>& bytes, OneStoreSpan first);
std::vector<OneStoreSpan> read_onestore_root(const std::vector<std::uint8_t>& bytes);
std::vector<OneStoreNode> read_onestore_nodes(const std::vector<std::uint8_t>& bytes, OneStoreSpan fragment, std::uint32_t committed_count);
}
