#pragma once
#include <cstdint>
#include <vector>
#include <map>
namespace memory_search {
struct OneStoreSpan { std::uint64_t offset; std::uint32_t size; };
struct OneStoreNode { std::uint64_t offset; std::uint32_t size; std::uint16_t id; };
struct OneStoreHeader {OneStoreSpan root;OneStoreSpan transaction_log;std::uint32_t transaction_count;};
struct OneStoreEdge {std::uint64_t parent_offset;std::uint64_t via_offset;};
struct OneStoreList { std::uint32_t id; OneStoreSpan fragment; std::vector<OneStoreNode> nodes; std::vector<OneStoreEdge> parents; };
std::vector<OneStoreSpan> read_onestore_fragments(const std::vector<std::uint8_t>& bytes, OneStoreSpan first);
std::vector<OneStoreSpan> read_onestore_root(const std::vector<std::uint8_t>& bytes);
OneStoreHeader read_onestore_header(const std::vector<std::uint8_t>& bytes);
std::vector<OneStoreNode> read_onestore_nodes(const std::vector<std::uint8_t>& bytes, OneStoreSpan fragment, std::uint32_t committed_count);
std::vector<OneStoreNode> read_committed_onestore_nodes(const std::vector<std::uint8_t>& bytes, OneStoreSpan first, std::uint32_t committed_count);
std::map<std::uint32_t,std::uint32_t> read_onestore_transactions(const std::vector<std::uint8_t>& bytes, OneStoreSpan first, std::uint32_t transaction_count);
OneStoreSpan read_onestore_reference(const std::vector<std::uint8_t>& bytes, OneStoreNode node);
std::vector<OneStoreList> read_onestore_tree(const std::vector<std::uint8_t>& bytes, OneStoreSpan first, const std::map<std::uint32_t,std::uint32_t>& committed);
std::vector<std::uint8_t> read_onestore_filedata(const std::vector<std::uint8_t>& bytes,OneStoreSpan span);
}
