#pragma once
#include "onestore_identity.hpp"
#include "onestore_property.hpp"
#include "onenote.hpp"
namespace memory_search {
struct OneStoreRevision {OneStoreIdentity id;OneStoreIdentity dependency;std::map<OneStoreIdentity,OneStoreDeclaration> objects;std::map<std::uint32_t,OneStoreIdentity> roots;};
struct OneStoreSnapshot {std::map<OneStoreIdentity,OneStoreDeclaration> objects;std::map<std::uint32_t,OneStoreIdentity> roots;};
struct OneStoreResolvedDeclaration {OneStoreIdentity id;OneStoreDeclaration declaration;std::vector<std::vector<OneStoreIdentity>> references;};
struct OneStoreGroup {std::map<OneStoreIdentity,OneStoreResolvedDeclaration> objects;std::map<OneStoreIdentity,OneStoreFileDeclaration> files;};
struct OneStoreResolvedRevision {OneStoreIdentity id;OneStoreIdentity dependency;OneStoreGroup group;std::map<std::uint32_t,OneStoreIdentity> roots;};
struct OneStoreResolvedSnapshot {std::map<OneStoreIdentity,OneStoreResolvedDeclaration> objects;std::map<OneStoreIdentity,OneStoreFileDeclaration> files;std::map<std::uint32_t,OneStoreIdentity> roots;};
using OneStoreSpaces=std::map<OneStoreIdentity,OneStoreResolvedSnapshot>;
struct OneStorePageFile {OneStoreIdentity id;OneStoreFileDeclaration declaration;std::string name;std::string kind;};
struct OneStoreManifest {OneStoreRevision revision;std::uint32_t role=0;bool has_context=false;OneStoreIdentity context{};std::vector<OneStoreNode> nodes;};
OneStoreSnapshot materialize_onestore_revision(const std::vector<OneStoreRevision>& revisions,OneStoreIdentity id);
std::vector<OneStoreManifest> read_onestore_revision_manifest(const std::vector<std::uint8_t>& data,const std::vector<OneStoreNode>& nodes);
OneStoreResolvedDeclaration resolve_onestore_declaration(const OneStoreDeclaration& declaration,const OneStoreIdTable& ids);
OneStoreIdentity select_onestore_revision(const std::vector<std::uint8_t>& data,const std::vector<OneStoreNode>& nodes,std::uint32_t role);
OneStoreGroup read_onestore_group(const std::vector<std::uint8_t>& data,const std::vector<OneStoreNode>& nodes,OneStoreIdTable initial);
OneStoreResolvedSnapshot materialize_onestore_resolved_revision(const std::vector<OneStoreResolvedRevision>& revisions,OneStoreIdentity id);
OneStoreResolvedRevision read_onestore_revision_groups(const std::vector<std::uint8_t>& data,const OneStoreManifest& manifest,const std::vector<OneStoreList>& lists);
std::vector<std::string> read_onestore_page_text(const OneStoreResolvedSnapshot& snapshot,OneStoreIdentity root,const OneStoreSpaces* spaces=nullptr);
std::vector<OneStorePageFile> read_onestore_page_files(const OneStoreResolvedSnapshot& snapshot,OneStoreIdentity root,const OneStoreSpaces* spaces=nullptr);
OnePage make_onestore_page(const std::vector<std::uint8_t>& data,const OneStoreResolvedSnapshot& snapshot,OneStoreIdentity root,const std::vector<OneStoreFileReference>& files,const OneStoreSpaces* spaces=nullptr);
std::vector<OnePage> assemble_onestore_pages(const std::vector<std::uint8_t>& data,OneStoreSpan root,const std::vector<OneStoreList>& lists);
std::vector<OnePage> read_onestore_document(const std::vector<std::uint8_t>& data);
}
