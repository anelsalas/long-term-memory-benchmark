#include "onenote.hpp"
#include <cassert>
#include <objbase.h>
#include <iostream>
#include <winsqlite/winsqlite3.h>
#include <fstream>
#include <chrono>
int main(){
    try {
    assert(SUCCEEDED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)));
    const std::wstring xml=LR"(<one:Page xmlns:one="http://schemas.microsoft.com/office/onenote/2013/onenote" ID="page1" name="Bike"><one:Outline><one:T><![CDATA[<span>Wheel size 700</span>]]></one:T></one:Outline><one:Image objectID="image1" format="png"><one:Data>aGVsbG8=</one:Data></one:Image><one:InsertedFile objectID="file1" preferredName="manual.pdf"><one:Data>d29ybGQ=</one:Data></one:InsertedFile></one:Page>)";
    auto page=memory_search::parse_onenote_page(xml);
    assert(page.id=="page1" && page.title=="Bike");
    assert(page.text.find("Wheel size 700")!=std::string::npos);
    assert(page.files.size()==2 && page.files[0].object_id=="image1" && page.files[1].name=="manual.pdf");
    assert(page.files[0].bytes=="hello" && page.files[1].bytes=="world");
    auto ids=memory_search::parse_onenote_hierarchy(LR"(<one:Section xmlns:one="urn:onenote"><one:Page ID="page1"/><one:Page ID="page2"/></one:Section>)");
    assert(ids.size()==2 && ids[0]==L"page1" && ids[1]==L"page2");
    auto inspect_page=page;memory_search::OneFile unavailable_file;unavailable_file.unavailable_reason="invalid-reference";inspect_page.files.push_back(unavailable_file);unavailable_file.unavailable_reason="external-reference";inspect_page.files.push_back(unavailable_file);
    auto inspection=memory_search::inspect_offline_onenote_pages({inspect_page});assert(inspection.pages==1 && inspection.files==4 && inspection.available==2 && inspection.invalid==1 && inspection.external==1);
    bool not_ready=false;try{memory_search::parse_onenote_hierarchy(LR"(<one:Section xmlns:one="urn:onenote" areAllPagesAvailable="false"/>)");}catch(const memory_search::OneNoteNotReady&){not_ready=true;}assert(not_ready);
    sqlite3* db=nullptr;assert(sqlite3_open(":memory:",&db)==SQLITE_OK);
    memory_search::store_onenote_section(db,17,{page});
    auto hits=memory_search::search_native_onenote(db,"wheel",10);
    assert(hits.size()==1 && hits[0].section_id==17 && hits[0].page_id=="page1");
    assert(hits[0].files.size()==2 && hits[0].files[1].name=="manual.pdf");
    if(!hits[0].files[1].has_data)throw std::runtime_error("Available file was marked unavailable");
    memory_search::store_onenote_section(db,17,{page});assert(memory_search::search_native_onenote(db,"wheel",10).size()==1);
    bool stream_failed=false;try{memory_search::store_onenote_stream(db,19,[&](const memory_search::OnePageSink& sink){sink(page);throw std::runtime_error("incomplete section");});}catch(...){stream_failed=true;}assert(stream_failed && memory_search::search_native_onenote(db,"wheel",10).size()==1);
    auto bytes=memory_search::find_onenote_file({page},"page1","file1");assert(bytes=="world");
    assert(memory_search::resolve_native_onenote_file(db,hits[0].files[1].id,{page})=="world");
    auto reopened=page;reopened.id="different-session-page";reopened.files[1].object_id="different-session-file";
    assert(memory_search::resolve_native_onenote_file(db,hits[0].files[1].id,{reopened})=="world");
    reopened.files[1].bytes="other";bool changed_refused=false;try{memory_search::resolve_native_onenote_file(db,hits[0].files[1].id,{reopened});}catch(...){changed_refused=true;}assert(changed_refused);
    auto repeated=page;auto duplicate=page.files[1];duplicate.object_id="another-object";repeated.files.push_back(duplicate);memory_search::store_onenote_section(db,18,{repeated});
    auto all=memory_search::search_native_onenote(db,"wheel",10);assert(all.size()==2 && all[1].files.size()==3);
    assert(memory_search::resolve_native_onenote_file(db,all[1].files[1].id,{repeated})=="world");
    auto accent=page;accent.id="accent";accent.title="Caf\xC3\xA9";accent.text="informaci\xC3\xB3n";accent.files.clear();memory_search::store_onenote_section(db,20,{accent});
    assert(memory_search::search_native_onenote(db,"CAF\xC3\x89, INFORMACI\xC3\x93N!",10).size()==1);
    assert(sqlite3_exec(db,"CREATE TABLE sections(id INTEGER PRIMARY KEY,path TEXT);INSERT INTO sections VALUES(17,'Notebooks/Astronomy.one');INSERT INTO sections VALUES(18,'Notebooks/Travel.one');INSERT INTO sections VALUES(20,'Notebooks/Food.one');",nullptr,nullptr,nullptr)==SQLITE_OK);
    auto section_hits=memory_search::search_native_onenote(db,"astronomy wheel",10);
    assert(section_hits.size()==1 && section_hits[0].section_id==17 && section_hits[0].files.size()==2);
    assert(memory_search::search_native_onenote(db,"astronomy manual",10).size()==1);
    assert(memory_search::search_native_onenote(db,"astronomy travel",10).empty());
    sqlite3* alternates=nullptr;assert(sqlite3_open(":memory:",&alternates)==SQLITE_OK);
    memory_search::OnePage missing_page;missing_page.id=std::string(32,'a')+"-4";missing_page.title="provenance";
    memory_search::OneFile original;original.object_id=std::string(32,'b')+"-7-0";original.name="source.pdf";original.kind="InsertedFile";missing_page.files.push_back(original);
    auto earlier=missing_page;earlier.files[0].object_id=std::string(32,'b')+"-7-3";earlier.files[0].bytes="verified bytes";earlier.files[0].has_data=true;
    memory_search::store_onenote_section(alternates,100,{missing_page});memory_search::store_onenote_section(alternates,101,{earlier});
    auto versions=memory_search::search_native_onenote(alternates,"provenance",10);assert(versions.size()==2);
    auto alternate=memory_search::find_native_onenote_alternate(alternates,versions[0].files[0].id);assert(alternate.file_id==versions[1].files[0].id && alternate.section_id==101);
    bool available_refused=false;try{memory_search::find_native_onenote_alternate(alternates,versions[1].files[0].id);}catch(const std::runtime_error&){available_refused=true;}assert(available_refused);
    memory_search::store_onenote_section(alternates,102,{earlier});assert(memory_search::find_native_onenote_alternate(alternates,versions[0].files[0].id).file_id==alternate.file_id);
    auto conflict=earlier;conflict.files[0].bytes="different bytes";memory_search::store_onenote_section(alternates,103,{conflict});bool ambiguous=false;try{memory_search::find_native_onenote_alternate(alternates,versions[0].files[0].id);}catch(const std::runtime_error&){ambiguous=true;}assert(ambiguous);sqlite3_close(alternates);
    sqlite3* no_alternate=nullptr;assert(sqlite3_open(":memory:",&no_alternate)==SQLITE_OK);memory_search::store_onenote_section(no_alternate,110,{missing_page});auto other_page=earlier;other_page.id=std::string(32,'c')+"-4";memory_search::store_onenote_section(no_alternate,111,{other_page});auto other_object=earlier;other_object.files[0].object_id=std::string(32,'c')+"-7-3";memory_search::store_onenote_section(no_alternate,112,{other_object});auto empty_candidate=earlier;empty_candidate.files[0].bytes.clear();memory_search::store_onenote_section(no_alternate,113,{empty_candidate});auto unavailable_hit=memory_search::search_native_onenote(no_alternate,"provenance",10);bool unrelated_refused=false;try{memory_search::find_native_onenote_alternate(no_alternate,unavailable_hit[0].files[0].id);}catch(const std::runtime_error&){unrelated_refused=true;}assert(unrelated_refused);memory_search::store_onenote_section(no_alternate,114,{earlier});bool empty_conflict=false;try{memory_search::find_native_onenote_alternate(no_alternate,unavailable_hit[0].files[0].id);}catch(const std::runtime_error&){empty_conflict=true;}assert(empty_conflict);sqlite3_close(no_alternate);
    sqlite3* jobs=nullptr;assert(sqlite3_open(":memory:",&jobs)==SQLITE_OK);
    assert(sqlite3_exec(jobs,"CREATE TABLE sections(id INTEGER PRIMARY KEY,path TEXT,size INTEGER,status TEXT); INSERT INTO sections VALUES(1,'one.one',100,'pending'); INSERT INTO sections VALUES(2,'two.one',100,'pending'); INSERT INTO sections VALUES(3,'big.one',70000000,'too-large');",nullptr,nullptr,nullptr)==SQLITE_OK);
    auto first=memory_search::import_onenote_batch(jobs,10,[&](sqlite3* target,long long id){if(id==2)throw std::runtime_error("test failure");memory_search::store_onenote_section(target,id,{page});});
    assert(first.imported==1 && first.failed==1);
    auto second=memory_search::import_onenote_batch(jobs,10,[&](sqlite3* target,long long id){memory_search::store_onenote_section(target,id,{page});});
    assert(second.imported==1 && second.failed==0);auto status=memory_search::onenote_native_status(jobs);assert(status.imported==2 && status.pages==2 && status.files==4 && status.too_large==1 && status.failed==0);
    auto large=memory_search::import_onenote_batch(jobs,10,[&](sqlite3* target,long long id){memory_search::store_onenote_section(target,id,{page});},{},768ULL*1024*1024);assert(large.imported==1 && large.failed==0);
    assert(sqlite3_exec(jobs,"CREATE TABLE meta(key TEXT,value TEXT);INSERT INTO meta VALUES('archive','same');INSERT INTO meta VALUES('archive_size','10');INSERT INTO meta VALUES('archive_mtime_ns','20');",nullptr,nullptr,nullptr)==SQLITE_OK);
    sqlite3* reference=nullptr;assert(sqlite3_open(":memory:",&reference)==SQLITE_OK);
    assert(sqlite3_exec(reference,"CREATE TABLE meta(key TEXT,value TEXT);INSERT INTO meta VALUES('archive','same');INSERT INTO meta VALUES('archive_size','10');INSERT INTO meta VALUES('archive_mtime_ns','20');CREATE TABLE sections(id INTEGER,path TEXT,status TEXT);INSERT INTO sections VALUES(11,'one.one','parsed');INSERT INTO sections VALUES(12,'two.one','parsed');CREATE TABLE pages(section_id INTEGER);INSERT INTO pages VALUES(11);INSERT INTO pages VALUES(12);INSERT INTO pages VALUES(12);",nullptr,nullptr,nullptr)==SQLITE_OK);
    auto verified=memory_search::verify_native_onenote_reference(jobs,reference);assert(verified.checked==2 && verified.different==1);assert(memory_search::onenote_native_status(jobs).review_required==1);
    sqlite3_close(reference);sqlite3_close(jobs);
    sqlite3* broken=nullptr;assert(sqlite3_open(":memory:",&broken)==SQLITE_OK);assert(sqlite3_exec(broken,"CREATE TABLE sections(id INTEGER PRIMARY KEY,path TEXT,size INTEGER,status TEXT);INSERT INTO sections VALUES(1,'1.one',1,'pending');INSERT INTO sections VALUES(2,'2.one',1,'pending');INSERT INTO sections VALUES(3,'3.one',1,'pending');INSERT INTO sections VALUES(4,'4.one',1,'pending');",nullptr,nullptr,nullptr)==SQLITE_OK);
    auto stopped=memory_search::import_onenote_batch(broken,10,[](sqlite3*,long long){throw std::runtime_error("unavailable");});assert(stopped.failed==3 && stopped.stopped_early);sqlite3_close(broken);
    bool missing=false;try{memory_search::find_onenote_file({page},"page1","other");}catch(...){missing=true;}assert(missing);
    sqlite3_close(db);
    bool refused=false;try{memory_search::parse_onenote_page(L"<broken>");}catch(...){refused=true;}assert(refused);
    auto cache=std::filesystem::temp_directory_path()/(L"dumas-cache-test-"+std::to_wstring(std::chrono::steady_clock::now().time_since_epoch().count()));assert(std::filesystem::create_directory(cache));
    auto cache_file=cache/L"sample.bin";{std::ofstream out(cache_file,std::ios::binary);out << "cached file";}
    assert(memory_search::read_onenote_cache(cache_file,cache,0)=="cached file");
    refused=false;try{memory_search::read_onenote_cache(cache_file,cache/L"other",0);}catch(...){refused=true;}assert(refused);
    std::filesystem::remove(cache_file);std::filesystem::remove(cache);
    refused=false;try{memory_search::read_onenote_section(std::filesystem::temp_directory_path()/L"dumas-missing-test-section.one");}catch(...){refused=true;}assert(refused);
    CoUninitialize();std::cout << "OneNote page XML: passed\n";
    }catch(const std::exception& e){std::cerr << "Unexpected test error: " << e.what() << '\n';return 1;}
}
