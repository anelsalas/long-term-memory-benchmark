import io, json, sqlite3, tempfile, unittest, zipfile, sys
from unittest.mock import patch
from pathlib import Path
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'scripts'))
from attachments import build_index, search, materialize, index_images, index_pdfs, classify, status

def zipped(entries):
    stream=io.BytesIO()
    with zipfile.ZipFile(stream,'w',zipfile.ZIP_DEFLATED) as z:
        for name, data in entries.items(): z.writestr(name,data)
    return stream.getvalue()

class AttachmentTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory(); self.root=Path(self.temp.name)
        conversations=[{'id':'chat-1','title':'Bike repair','mapping':{'node-1':{'message':{'metadata':{'attachments':[{'id':'file-bike','name':'notes.txt'}]}}}}}]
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
