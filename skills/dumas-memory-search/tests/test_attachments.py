import contextlib, io, json, os, sqlite3, subprocess, tempfile, unittest, zipfile, sys
from unittest.mock import patch
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'scripts'))
from attachments import build_index, search, search_conversations, related_files, materialize, index_images, index_pdfs, classify, status

def zipped(entries):
    stream=io.BytesIO()
    with zipfile.ZipFile(stream,'w',zipfile.ZIP_DEFLATED) as z:
        for name, data in entries.items(): z.writestr(name,data)
    return stream.getvalue()

class AttachmentTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory(); self.root=Path(self.temp.name)
        conversations=[{'id':'chat-1','title':'Bike repair','mapping':{'node-1':{'message':{'id':'message-1','author':{'role':'user'},'content':{'parts':['For the wheel diagram, see B39471.']},'metadata':{'attachments':[{'id':'file-bike','name':'notes.txt'}]}}}}}]
        inner=zipped({'conversations-000.json':json.dumps(conversations),'conversation_asset_file_names.json':json.dumps({'file-bike.dat':'notes.txt'}),'file-bike.dat':b'X'*400+b'Tire diameter 700 millimeters'})
        files=zipped({'personal/files/photo.png':b'not an image','personal/files/manual.pdf':b'%PDF-test'})
        self.archive=self.root/'export.zip'; self.archive.write_bytes(zipped({'Conversations/chatgpt.zip':inner,'Files/files.zip':files}))
        self.database=self.root/'index.sqlite'
    def tearDown(self): self.temp.cleanup()
    def test_index_search_provenance_and_open(self):
        summary=build_index(self.archive,self.database)
        self.assertEqual(summary['files'],3)
        hits=search(self.database,'diameter')
        self.assertEqual(len(hits),1); self.assertIn('diameter',hits[0]['preview']); self.assertEqual(hits[0]['conversation_title'],'Bike repair')
        self.assertEqual(hits[0]['conversation_id'],'chat-1')
        out=self.root/'opened.txt'; materialize(self.archive,self.database,hits[0]['id'],out)
        self.assertTrue(out.read_text().endswith('Tire diameter 700 millimeters'))
    def test_filename_search_includes_unread_images(self):
        build_index(self.archive,self.database)
        hits=search(self.database,'photo')
        self.assertEqual(len(hits),1);self.assertEqual(hits[0]['text_status'],'image-not-indexed')
    def test_search_includes_linked_conversation_title(self):
        build_index(self.archive,self.database)
        self.assertEqual(search(self.database,'Bike repair')[0]['conversation_id'],'chat-1')
    def test_search_original_messages_and_provenance(self):
        hits=search_conversations(self.archive,'b39471')
        self.assertEqual(len(hits),1)
        self.assertEqual(hits[0]['conversation_id'],'chat-1')
        self.assertEqual(hits[0]['message_id'],'message-1')
        self.assertEqual(hits[0]['role'],'user')
        self.assertIn('B39471',hits[0]['preview'])
    def test_search_conversations_accepts_reordered_words(self):
        hits=search_conversations(self.archive,'diagram wheel')
        self.assertEqual(len(hits),1)
    def test_related_files_includes_unsearchable_files_for_same_conversation(self):
        build_index(self.archive,self.database)
        with contextlib.closing(sqlite3.connect(self.database)) as db, db:
            image_id=db.execute("select id from files where name='photo.png'").fetchone()[0]
            db.execute('insert into links values (?,?,?)',(image_id,'chat-1','Bike repair'))
        matches=related_files(self.database,'chat-1')
        self.assertEqual({item['name'] for item in matches},{'notes.txt','photo.png'})
        self.assertEqual(next(item for item in matches if item['name']=='photo.png')['text_status'],'image-not-indexed')
        self.assertEqual(related_files(self.database,'unrelated-chat'),[])
    def test_conversation_search_can_attach_all_related_files(self):
        build_index(self.archive,self.database)
        with contextlib.closing(sqlite3.connect(self.database)) as db, db:
            image_id=db.execute("select id from files where name='photo.png'").fetchone()[0]
            db.execute('insert into links values (?,?,?)',(image_id,'chat-1','Bike repair'))
        hits=search_conversations(self.archive,'b39471',database=self.database)
        self.assertEqual({item['name'] for item in hits[0]['related_files']},{'notes.txt','photo.png'})
        self.assertEqual(hits[0]['related_files'][1]['text_status'],'image-not-indexed')
        out=self.root/'photo.png'
        materialize(self.archive,self.database,hits[0]['related_files'][1]['id'],out)
        self.assertEqual(out.read_bytes(),b'not an image')
    def test_conversation_links_reject_different_archives(self):
        build_index(self.archive,self.database)
        other=self.root/'other.zip';other.write_bytes(self.archive.read_bytes())
        with self.assertRaises(ValueError):
            search_conversations(other,'b39471',database=self.database)
    def test_search_matches_reordered_terms_across_filename_and_content(self):
        build_index(self.archive,self.database)
        self.assertEqual(search(self.database,'diameter notes')[0]['name'],'notes.txt')
    def test_search_ignores_punctuation_between_terms(self):
        build_index(self.archive,self.database)
        with contextlib.closing(sqlite3.connect(self.database)) as db, db:
            db.execute("update files set text='The flow-cell is downstream' where name='notes.txt'")
        self.assertEqual(search(self.database,'flow cell')[0]['name'],'notes.txt')
    def test_search_limits_files_not_conversation_links(self):
        build_index(self.archive,self.database)
        with contextlib.closing(sqlite3.connect(self.database)) as db, db:
            file_id=db.execute("select id from files where name='notes.txt'").fetchone()[0]
            db.executemany('insert into links values (?,?,?)',[(file_id, str(n), 'Other') for n in range(60)])
        hits=search(self.database,'notes')
        self.assertEqual(len(hits),1)
        self.assertEqual(len(hits[0]['sources']),61)
    def test_search_does_not_combine_unrelated_conversation_titles(self):
        build_index(self.archive,self.database)
        with contextlib.closing(sqlite3.connect(self.database)) as db, db:
            file_id=db.execute("select id from files where name='notes.txt'").fetchone()[0]
            db.execute('insert into links values (?,?,?)',(file_id,'chat-2','Kitchen oven'))
        self.assertEqual(search(self.database,'bike kitchen'),[])
        hit=search(self.database,'oven')[0]
        self.assertEqual(hit['conversation_title'],'Kitchen oven')
    def test_search_pages_results_without_repeating(self):
        build_index(self.archive,self.database)
        with contextlib.closing(sqlite3.connect(self.database)) as db, db:
            db.executemany("insert into files(outer_member,inner_member,name,text,text_status) values ('x','y',?,'pump','indexed')",[(f'part-{i}.txt',) for i in range(5)])
        first=search(self.database,'pump',limit=2,offset=0)
        second=search(self.database,'pump',limit=2,offset=2)
        self.assertEqual(len(first),2);self.assertEqual(len(second),2)
        self.assertTrue(set(x['id'] for x in first).isdisjoint(x['id'] for x in second))
    def test_search_filters_to_documents(self):
        build_index(self.archive,self.database)
        with contextlib.closing(sqlite3.connect(self.database)) as db, db:
            db.execute("update files set text='common pump' where name='manual.pdf'")
            db.execute("update files set text='common pump' where name='photo.png'")
        self.assertEqual([hit['name'] for hit in search(self.database,'common',kind='pdf')],['manual.pdf'])
        self.assertEqual([hit['name'] for hit in search(self.database,'common',kind='document')],['manual.pdf'])
    def test_empty_query_lists_only_requested_type(self):
        build_index(self.archive,self.database)
        self.assertEqual([hit['name'] for hit in search(self.database,'',kind='pdf')],['manual.pdf'])
        self.assertEqual(search(self.database,''),[])
    def test_cli_writes_unicode_when_console_encoding_is_limited(self):
        build_index(self.archive,self.database)
        with contextlib.closing(sqlite3.connect(self.database)) as db, db:
            db.execute("update files set name='notes-🛠.txt' where name='notes.txt'")
        script=Path(__file__).resolve().parents[1]/'scripts'/'attachments.py'
        result=subprocess.run([sys.executable,str(script),'search','--db',str(self.database),'--query','diameter'],
                              env={**os.environ,'PYTHONIOENCODING':'cp1252'},capture_output=True,check=True)
        self.assertIn('🛠',json.loads(result.stdout.decode('utf-8'))[0]['name'])
    def test_rebuild_is_idempotent(self):
        build_index(self.archive,self.database)
        other=self.root/'second.sqlite';build_index(self.archive,other)
        self.assertEqual(search(self.database,'diameter'),search(other,'diameter'))
    def test_ocr_indexes_image_text_and_can_resume(self):
        build_index(self.archive,self.database)
        with patch('attachments.classify',return_value=('wheel schematic','ocr-indexed')):
            self.assertEqual(index_images(self.archive,self.database,'fake-ocr')['indexed'],1)
            self.assertEqual(index_images(self.archive,self.database,'fake-ocr')['processed'],0)
        self.assertEqual(search(self.database,'schematic')[0]['name'],'photo.png')
    def test_pdf_extraction_can_resume(self):
        build_index(self.archive,self.database)
        with patch('attachments.subprocess.run') as run:
            run.side_effect=lambda args,**kwargs: Path(args[-1]).write_text('manual wheel instructions')
            self.assertEqual(index_pdfs(self.archive,self.database,'fake-pdf')['indexed'],1)
            self.assertEqual(index_pdfs(self.archive,self.database,'fake-pdf')['processed'],0)
        self.assertEqual(search(self.database,'instructions')[0]['name'],'manual.pdf')
    def test_status_counts_report_coverage(self):
        build_index(self.archive,self.database)
        counts=status(self.database)
        self.assertEqual(counts['total'],3)
        self.assertEqual(counts['linked_files'],1)
        self.assertEqual(counts['by_status']['image-not-indexed'],1)
    def test_empty_ocr_is_reported(self):
        with patch('attachments.subprocess.run') as run:
            run.return_value.stdout=b'{"text":""}'
            self.assertEqual(classify('photo.png',b'image','fake-ocr')[1], 'ocr-empty')
    def test_changed_archive_cannot_open_wrong_attachment(self):
        build_index(self.archive,self.database);hit=search(self.database,'diameter')[0]
        self.archive.write_bytes(self.archive.read_bytes()+b'changed')
        with self.assertRaises(ValueError):materialize(self.archive,self.database,hit['id'],self.root/'wrong.txt')
    def test_unknown_filename_match_is_not_fabricated_provenance(self):
        build_index(self.archive,self.database)
        self.assertIsNone(search(self.database,'photo')[0]['conversation_id'])
    def test_refuses_overwrite_when_opening(self):
        build_index(self.archive,self.database);hit=search(self.database,'diameter')[0]
        out=self.root/'existing';out.write_text('keep')
        with self.assertRaises(FileExistsError):materialize(self.archive,self.database,hit['id'],out)
        self.assertEqual(out.read_text(),'keep')

if __name__=='__main__':unittest.main()
