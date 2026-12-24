#include "onestore_revision.hpp"
#include <set>
#include <stdexcept>
#include <functional>
namespace memory_search {
OneStoreSnapshot materialize_onestore_revision(const std::vector<OneStoreRevision>& revisions,OneStoreIdentity id){
    std::map<OneStoreIdentity,const OneStoreRevision*> lookup;for(const auto& revision:revisions)if(!lookup.emplace(revision.id,&revision).second)throw std::runtime_error("Duplicate OneStore revision");
    std::set<OneStoreIdentity> seen;std::vector<const OneStoreRevision*> chain;OneStoreIdentity zero{};
    while(!(id==zero)){if(!seen.insert(id).second)throw std::runtime_error("Cyclic OneStore revision");auto found=lookup.find(id);if(found==lookup.end())throw std::runtime_error("Missing OneStore revision");chain.push_back(found->second);id=found->second->dependency;}
    OneStoreSnapshot result;for(auto i=chain.rbegin();i!=chain.rend();++i){for(const auto& entry:(*i)->objects)result.objects.insert_or_assign(entry.first,entry.second);for(const auto& entry:(*i)->roots)result.roots.insert_or_assign(entry.first,entry.second);}return result;
}
std::vector<OneStoreManifest> read_onestore_revision_manifest(const std::vector<std::uint8_t>& data,const std::vector<OneStoreNode>& nodes){
    std::vector<OneStoreManifest> result;OneStoreManifest current;bool active=false;
    for(auto node:nodes){
        if(node.size<4 || node.offset>data.size() || node.size>data.size()-node.offset)throw std::runtime_error("Invalid OneStore revision node");
        auto number=[&](unsigned offset,unsigned length){if(offset>node.size || length>node.size-offset)throw std::runtime_error("Truncated OneStore revision node");std::uint64_t v=0;for(unsigned i=0;i<length;++i)v|=std::uint64_t(data[static_cast<std::size_t>(node.offset+offset+i)])<<(8*i);return v;};
        auto identity=[&](unsigned offset){if(offset>node.size || 20>node.size-offset)throw std::runtime_error("Truncated OneStore revision identity");OneStoreIdentity value{};for(unsigned i=0;i<16;++i)value.guid[i]=data[static_cast<std::size_t>(node.offset+offset+i)];value.number=static_cast<std::uint32_t>(number(offset+16,4));return value;};
        if(node.id==0x1e || node.id==0x1f){if(active)throw std::runtime_error("Incomplete OneStore revision");current={};current.revision.id=identity(4);current.revision.dependency=identity(24);current.role=static_cast<std::uint32_t>(number(44,4));if(number(48,2)!=0)throw std::runtime_error("Protected OneNote content is unavailable");if(node.id==0x1f){current.has_context=true;current.context=identity(50);}active=true;}
        else if(node.id==0x1b)throw std::runtime_error("Unsupported OneStore revision format");
        else if(node.id==0x1c){if(!active)throw std::runtime_error("Unexpected OneStore revision end");result.push_back(std::move(current));active=false;}
        else if(active){if(node.id==0x7c)throw std::runtime_error("Protected OneNote content is unavailable");if(node.id==0x5a){auto id=identity(4);auto role=static_cast<std::uint32_t>(number(24,4));if(!current.revision.roots.emplace(role,id).second)throw std::runtime_error("Duplicate OneStore revision root");}current.nodes.push_back(node);}
    }
    if(active)throw std::runtime_error("Incomplete OneStore revision");return result;
}
OneStoreResolvedDeclaration resolve_onestore_declaration(const OneStoreDeclaration& declaration,const OneStoreIdTable& ids){
    OneStoreResolvedDeclaration result{ids.resolve(declaration.compact_id),declaration,{}};result.references.reserve(declaration.properties.size());
    for(const auto& property:declaration.properties){std::vector<OneStoreIdentity> references;std::function<void(const OneStoreProperty&,unsigned)> collect=[&](const OneStoreProperty& value,unsigned depth){if(depth>128)throw std::runtime_error("OneStore property nesting exceeds limit");for(auto compact:value.refs)references.push_back(ids.resolve(compact));for(const auto& child:value.children)collect(child,depth+1);};collect(property,0);result.references.push_back(std::move(references));}return result;
}
OneStoreIdentity select_onestore_revision(const std::vector<std::uint8_t>& data,const std::vector<OneStoreNode>& nodes,std::uint32_t role){
    auto manifests=read_onestore_revision_manifest(data,nodes);std::set<OneStoreIdentity> known;std::size_t index=0;bool found=false;OneStoreIdentity selected{};
    for(auto node:nodes){
        if(node.id==0x1c){if(index>=manifests.size())throw std::runtime_error("Invalid OneStore revision event");const auto& manifest=manifests[index++];if(!known.insert(manifest.revision.id).second)throw std::runtime_error("Duplicate OneStore revision");if(!manifest.has_context && manifest.role==role){selected=manifest.revision.id;found=true;}}
        else if(node.id==0x5c){if(node.size<28 || node.offset>data.size() || node.size>data.size()-node.offset)throw std::runtime_error("Truncated OneStore role binding");OneStoreIdentity id{};for(unsigned i=0;i<16;++i)id.guid[i]=data[static_cast<std::size_t>(node.offset+4+i)];for(unsigned i=0;i<4;++i)id.number|=std::uint32_t(data[static_cast<std::size_t>(node.offset+20+i)])<<(8*i);std::uint32_t bound=0;for(unsigned i=0;i<4;++i)bound|=std::uint32_t(data[static_cast<std::size_t>(node.offset+24+i)])<<(8*i);if(!known.count(id))throw std::runtime_error("Missing OneStore bound revision");if(bound==role){selected=id;found=true;}}
    }
    if(!found)throw std::runtime_error("Missing OneStore active revision");return selected;
}
OneStoreGroup read_onestore_group(const std::vector<std::uint8_t>& data,const std::vector<OneStoreNode>& nodes,OneStoreIdTable initial){
    OneStoreGroup result;auto ids=initial;
    for(auto node:nodes){
        if(node.id==0x21 || node.id==0x22)ids=OneStoreIdTable{};
        else if(node.id==0x24 || node.id==0x25 || node.id==0x26)ids.apply(data,node,&initial);
        else if(node.id==0xa4 || node.id==0xa5 || node.id==0xc4 || node.id==0xc5){auto object=resolve_onestore_declaration(read_onestore_declaration(data,node),ids);auto key=object.id;if(!result.objects.emplace(key,std::move(object)).second)throw std::runtime_error("Duplicate OneStore object in group");}
        else if(node.id==0x72 || node.id==0x73){auto file=read_onestore_file_declaration(data,node);auto key=ids.resolve(file.compact_id);if(!result.files.emplace(key,std::move(file)).second)throw std::runtime_error("Duplicate OneStore file in group");}
    }return result;
}
OneStoreResolvedSnapshot materialize_onestore_resolved_revision(const std::vector<OneStoreResolvedRevision>& revisions,OneStoreIdentity id){
    std::map<OneStoreIdentity,const OneStoreResolvedRevision*> lookup;for(const auto& revision:revisions)if(!lookup.emplace(revision.id,&revision).second)throw std::runtime_error("Duplicate OneStore revision");
    std::set<OneStoreIdentity> seen;std::vector<const OneStoreResolvedRevision*> chain;OneStoreIdentity zero{};while(!(id==zero)){if(!seen.insert(id).second)throw std::runtime_error("Cyclic OneStore revision");auto found=lookup.find(id);if(found==lookup.end())throw std::runtime_error("Missing OneStore revision");chain.push_back(found->second);id=found->second->dependency;}
    OneStoreResolvedSnapshot result;for(auto i=chain.rbegin();i!=chain.rend();++i){for(const auto& entry:(*i)->group.objects)result.objects.insert_or_assign(entry.first,entry.second);for(const auto& entry:(*i)->group.files)result.files.insert_or_assign(entry.first,entry.second);for(const auto& entry:(*i)->roots)result.roots.insert_or_assign(entry.first,entry.second);}return result;
}
OneStoreResolvedRevision read_onestore_revision_groups(const std::vector<std::uint8_t>& data,const OneStoreManifest& manifest,const std::vector<OneStoreList>& lists){
    OneStoreResolvedRevision result{manifest.revision.id,manifest.revision.dependency,{},manifest.revision.roots};OneStoreIdTable ids;
    for(auto node:manifest.nodes){
        if(node.id==0x21 || node.id==0x22)ids=OneStoreIdTable{};
        else if(node.id==0x24)ids.apply(data,node);
        else if(node.id==0x25 || node.id==0x26)throw std::runtime_error("OneStore dependency ID table is required");
        else if(node.id==0x59)throw std::runtime_error("Compact OneStore revision root is unsupported");
        else if(node.id==0xb0){auto ref=read_onestore_reference(data,node);const OneStoreList* group=nullptr;for(const auto& list:lists)if(list.fragment.offset==ref.offset && list.fragment.size==ref.size){if(group)throw std::runtime_error("Ambiguous OneStore group");group=&list;}if(!group)throw std::runtime_error("Missing OneStore group");auto parsed=read_onestore_group(data,group->nodes,ids);for(auto& entry:parsed.objects)if(!result.group.objects.emplace(entry.first,std::move(entry.second)).second)throw std::runtime_error("Duplicate OneStore revision object");for(auto& entry:parsed.files)if(!result.group.files.emplace(entry.first,std::move(entry.second)).second)throw std::runtime_error("Duplicate OneStore revision file");}
    }return result;
}
std::vector<std::string> read_onestore_page_text(const OneStoreResolvedSnapshot& snapshot,OneStoreIdentity root,const OneStoreSpaces* spaces){
    std::vector<std::string> result;std::set<std::pair<const OneStoreResolvedSnapshot*,OneStoreIdentity>> visiting;std::size_t steps=0;
    std::function<void(const OneStoreResolvedSnapshot&,OneStoreIdentity,unsigned)> visit=[&](const OneStoreResolvedSnapshot& current,OneStoreIdentity id,unsigned depth){
        auto key=std::make_pair(&current,id);if(depth>512 || ++steps>1000000 || !visiting.insert(key).second)throw std::runtime_error("Invalid OneStore page graph");
        auto found=current.objects.find(id);if(found==current.objects.end())throw std::runtime_error("Missing OneStore page object");const auto& object=found->second;const auto& props=object.declaration.properties;if(props.size()!=object.references.size())throw std::runtime_error("Invalid OneStore property links");
        bool has_unicode=false;for(const auto& p:props)if(p.id==0x1c22 && p.type==7)has_unicode=true;
        for(std::size_t i=0;i<props.size();++i){const auto& p=props[i];if(p.id==0x1c22 && p.type==7)result.push_back(read_onestore_richtext(p));else if(!has_unicode && p.id==0x3498 && p.type==7)result.push_back(read_onestore_extended_text(p));
            if(p.id==0x1c1f || p.id==0x1c20 || p.id==0x1c26 || p.id==0x1d5f || p.id==0x1d63 || p.id==0x3458){for(const auto& ref:object.references[i]){if(p.type==8 || p.type==9)visit(current,ref,depth+1);else if(p.type==10 || p.type==11){if(!spaces)throw std::runtime_error("Missing OneStore object spaces");auto space=spaces->find(ref);if(space==spaces->end())throw std::runtime_error("Missing OneStore referenced space");auto content=space->second.roots.find(1);if(content==space->second.roots.end())throw std::runtime_error("Missing OneStore referenced space root");visit(space->second,content->second,depth+1);}else throw std::runtime_error("Unsupported OneStore page link property "+std::to_string(p.id)+" type "+std::to_string(p.type));}}}
        visiting.erase(key);
    };visit(snapshot,root,0);return result;
}
std::vector<OneStorePageFile> read_onestore_page_files(const OneStoreResolvedSnapshot& snapshot,OneStoreIdentity root,const OneStoreSpaces* spaces){
    std::vector<OneStorePageFile> result;std::set<std::pair<const OneStoreResolvedSnapshot*,OneStoreIdentity>> visiting;std::size_t steps=0;
    std::function<void(const OneStoreResolvedSnapshot&,OneStoreIdentity,unsigned)> visit=[&](const OneStoreResolvedSnapshot& current,OneStoreIdentity id,unsigned depth){
        auto key=std::make_pair(&current,id);if(depth>512 || ++steps>1000000 || !visiting.insert(key).second)throw std::runtime_error("Invalid OneStore page graph");auto found=current.objects.find(id);if(found==current.objects.end())throw std::runtime_error("Missing OneStore page object");const auto& object=found->second;const auto& props=object.declaration.properties;if(props.size()!=object.references.size())throw std::runtime_error("Invalid OneStore property links");
        std::string name;for(const auto& p:props)if((p.id==0x1d9c || p.id==0x1dd7) && p.type==7){auto copy=p;copy.id=0x1c22;name=read_onestore_richtext(copy);}
        for(std::size_t i=0;i<props.size();++i){const auto& p=props[i];if(p.id==0x1c3f || p.id==0x1d9b){if(p.type!=8 && p.type!=9)throw std::runtime_error("Unsupported OneStore file link");for(const auto& ref:object.references[i]){auto file=current.files.find(ref);if(file==current.files.end())throw std::runtime_error("Missing OneStore file declaration");result.push_back({ref,file->second,name,p.id==0x1c3f?"Image":"InsertedFile"});}}
            if(p.id==0x1c1f || p.id==0x1c20 || p.id==0x1c26 || p.id==0x1d5f || p.id==0x1d63 || p.id==0x3458){for(const auto& ref:object.references[i]){if(p.type==8 || p.type==9)visit(current,ref,depth+1);else if(p.type==10 || p.type==11){if(!spaces)throw std::runtime_error("Missing OneStore object spaces");auto space=spaces->find(ref);if(space==spaces->end())throw std::runtime_error("Missing OneStore referenced space");auto content=space->second.roots.find(1);if(content==space->second.roots.end())throw std::runtime_error("Missing OneStore referenced space root");visit(space->second,content->second,depth+1);}else throw std::runtime_error("Unsupported OneStore page link property "+std::to_string(p.id)+" type "+std::to_string(p.type));}}}
        visiting.erase(key);
    };visit(snapshot,root,0);return result;
}
OnePage make_onestore_page(const std::vector<std::uint8_t>& data,const OneStoreResolvedSnapshot& snapshot,OneStoreIdentity root,const std::vector<OneStoreFileReference>& files,const OneStoreSpaces* spaces){
    auto label=[](OneStoreIdentity value){const char* hex="0123456789abcdef";std::string out;for(auto b:value.guid){out+=hex[b>>4];out+=hex[b&15];}return out+"-"+std::to_string(value.number);};
    OnePage page;page.id=label(root);auto metadata=snapshot.roots.find(2);if(metadata!=snapshot.roots.end()){auto object=snapshot.objects.find(metadata->second);if(object==snapshot.objects.end())throw std::runtime_error("Missing OneStore page metadata");for(const auto& property:object->second.declaration.properties)if((property.id==0x1cf3 || property.id==0x1d3c) && property.type==7){auto title=property;title.id=0x1c22;page.title=read_onestore_richtext(title);if(!page.title.empty())break;}}for(const auto& part:read_onestore_page_text(snapshot,root,spaces)){if(!page.text.empty())page.text+='\n';page.text+=part;}
    auto linked=read_onestore_page_files(snapshot,root,spaces);for(std::size_t i=0;i<linked.size();++i){const auto& item=linked[i];OneFile file;file.object_id=label(item.id)+"-"+std::to_string(i);file.name=item.name.empty()?(item.kind=="Image"?"image":"attachment")+item.declaration.extension:item.name;file.kind=item.kind;
        if(item.declaration.reference.rfind("<ifndf>",0)==0){auto span=resolve_onestore_file(item.declaration,files);auto bytes=read_onestore_filedata(data,span);file.bytes.assign(bytes.begin(),bytes.end());file.has_data=true;}
        else if(item.declaration.reference=="<invfdo>")file.unavailable_reason="invalid-reference";
        else if(item.declaration.reference.rfind("<file>",0)==0)file.unavailable_reason="external-reference";
        else throw std::runtime_error("Unsupported OneStore file reference");
        page.files.push_back(std::move(file));}
    return page;
}
std::vector<OnePage> assemble_onestore_pages(const std::vector<std::uint8_t>& data,OneStoreSpan root,const std::vector<OneStoreList>& lists){
    auto find=[&](OneStoreSpan span)->const OneStoreList&{const OneStoreList* found=nullptr;for(const auto& list:lists)if(list.fragment.offset==span.offset && list.fragment.size==span.size){if(found)throw std::runtime_error("Ambiguous OneStore list");found=&list;}if(!found)throw std::runtime_error("Missing OneStore list");return *found;};
    const auto& root_list=find(root);std::vector<OneStoreFileReference> files;for(auto node:root_list.nodes)if(node.id==0x90){const auto& store=find(read_onestore_reference(data,node));for(auto entry:store.nodes)if(entry.id==0x94)files.push_back(read_onestore_file_reference(data,entry));}
    std::vector<OnePage> pages;std::set<std::string> ids;OneStoreSpaces spaces;std::vector<OneStoreIdentity> order;
    for(auto node:root_list.nodes)if(node.id==8){auto ref=read_onestore_space_reference(data,node);const auto& space=find(ref.span);const OneStoreNode* last=nullptr;for(const auto& item:space.nodes)if(item.id==0x10)last=&item;if(!last)throw std::runtime_error("Missing OneStore revision list");const auto& list=find(read_onestore_reference(data,*last));auto manifests=read_onestore_revision_manifest(data,list.nodes);auto active=select_onestore_revision(data,list.nodes,1);std::vector<OneStoreResolvedRevision> revisions;for(const auto& manifest:manifests)revisions.push_back(read_onestore_revision_groups(data,manifest,lists));auto snapshot=materialize_onestore_resolved_revision(revisions,active);if(!spaces.emplace(ref.id,std::move(snapshot)).second)throw std::runtime_error("Duplicate OneStore object space");order.push_back(ref.id);}
    if(spaces.empty())throw std::runtime_error("Missing OneStore object spaces");
    for(const auto& id:order){const auto& snapshot=spaces.at(id);auto root_id=snapshot.roots.find(1);if(root_id==snapshot.roots.end())throw std::runtime_error("Missing OneStore content root");auto object=snapshot.objects.find(root_id->second);if(object==snapshot.objects.end())throw std::runtime_error("Missing OneStore root object");auto kind=object->second.declaration.jcid&0xffff;if(kind==7)continue;if(kind!=55 && kind!=11)throw std::runtime_error("Unsupported OneStore content root");auto page=make_onestore_page(data,snapshot,root_id->second,files,&spaces);if(!ids.insert(page.id).second)throw std::runtime_error("Duplicate OneStore page");pages.push_back(std::move(page));}return pages;
}
std::vector<OnePage> read_onestore_document(const std::vector<std::uint8_t>& data){auto header=read_onestore_header(data);auto transactions=read_onestore_transactions(data,header.transaction_log,header.transaction_count);auto lists=read_onestore_tree(data,header.root,transactions);return assemble_onestore_pages(data,header.root,lists);}
}
