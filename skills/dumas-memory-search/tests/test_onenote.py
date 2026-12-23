import contextlib, io, sqlite3, tempfile, unittest, zipfile, sys
from pathlib import Path
from unittest.mock import patch
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'scripts'))
from onenote import create_catalog, process_sections, process_nested_packages, search_pages, related_page_files, open_section, open_embedded, list_sections

def fake_extract(data, include_bytes=False):
    assert data==b'section'
    attachment={'kind':'file','name':'pump-diagram.bin','ordinal':0}
    if include_bytes: attachment['data']=b'original diagram'
    return [{'title':'Pump notes','text':'Injector connects to the sample line.', 'attachments':[attachment]}]

class OneNoteTests(unittest.TestCase):
    def setUp(self):
        self.temp=tempfile.TemporaryDirectory();self.root=Path(self.temp.name)
        self.archive=self.root/'notes.zip';self.db=self.root/'index.sqlite'
        with zipfile.ZipFile(self.archive,'w') as z:
            z.writestr('Notebook/Section.one',b'section')
            z.writestr('Notebook/Archive.onepkg',b'package')
    def tearDown(self):self.temp.cleanup()
    def test_index_page_and_related_unsearchable_file(self):
        create_catalog(self.archive,self.db)
        result=process_sections(self.archive,self.db,extractor=fake_extract)
        self.assertEqual(result['parsed'],1)
        hit=search_pages(self.db,'injector sample')[0]
        self.assertEqual(hit['title'],'Pump notes')
        files=related_page_files(self.db,hit['id'])
        self.assertEqual(files[0]['name'],'pump-diagram.bin')
        self.assertEqual(files[0]['kind'],'file')
        self.assertEqual(process_sections(self.archive,self.db,extractor=fake_extract)['processed'],0)
    def test_find_page_by_attachment_name(self):
        create_catalog(self.archive,self.db);process_sections(self.archive,self.db,extractor=fake_extract)
        self.assertEqual(search_pages(self.db,'pump diagram')[0]['title'],'Pump notes')
    def test_open_original_section_and_embedded_file(self):
        create_catalog(self.archive,self.db);process_sections(self.archive,self.db,extractor=fake_extract)
        hit=search_pages(self.db,'injector')[0];attachment=related_page_files(self.db,hit['id'])[0]
        section=self.root/'original.one';out=self.root/'original.bin'
        open_section(self.archive,self.db,hit['section_id'],section)
        open_embedded(self.archive,self.db,attachment['id'],out,extractor=fake_extract)
        self.assertEqual(section.read_bytes(),b'section');self.assertEqual(out.read_bytes(),b'original diagram')
        with self.assertRaises(FileExistsError):open_embedded(self.archive,self.db,attachment['id'],out,extractor=fake_extract)
    def test_changed_archive_fails_before_open(self):
        create_catalog(self.archive,self.db);process_sections(self.archive,self.db,extractor=fake_extract)
        hit=search_pages(self.db,'injector')[0];self.archive.write_bytes(self.archive.read_bytes()+b'changed')
        with self.assertRaises(ValueError):open_section(self.archive,self.db,hit['section_id'],self.root/'changed.one')
    def test_unparsed_large_sections_and_packages_remain_accessible(self):
        with patch('onenote.MAX_SECTION',5):
            counts=create_catalog(self.archive,self.db)
        self.assertEqual(counts['sections']['too-large'],1)
        self.assertEqual(counts['sections']['package-not-indexed'],1)
        for section in list_sections(self.db):
            output=self.root/Path(section['path']).name
            open_section(self.archive,self.db,section['id'],output)
            self.assertTrue(output.is_file())
    def test_failed_section_does_not_prevent_other_sections(self):
        with zipfile.ZipFile(self.archive,'a') as z:z.writestr('Notebook/Second.one',b'second')
        create_catalog(self.archive,self.db)
        def extract(data,include_bytes=False):
            if data==b'second':raise ValueError('not stored')
            return fake_extract(data,include_bytes)
        result=process_sections(self.archive,self.db,extractor=extract)
        self.assertEqual(result['parsed'],1);self.assertEqual(result['failed'],1)
        self.assertEqual(len(search_pages(self.db,'injector')),1)
    def test_notebook_package_preserves_section_and_file_relationships(self):
        package=self.root/'backup.onepkg';package.write_bytes(b'cabinet')
        with patch('onenote.package_entries',return_value=[('Notebook/Section.one',7,False)]), \
             patch('onenote.read_package_entry',return_value=b'section'):
            counts=create_catalog(package,self.db,sevenzip='fake-7z')
            self.assertEqual(counts['sections']['pending'],1)
            process_sections(package,self.db,extractor=fake_extract)
            page=search_pages(self.db,'injector')[0]
            attachment=related_page_files(self.db,page['id'])[0]
            out=self.root/'package-original.bin'
            open_embedded(package,self.db,attachment['id'],out,extractor=fake_extract)
            self.assertEqual(out.read_bytes(),b'original diagram')
    def test_nested_package_sections_keep_original_container_and_files(self):
        create_catalog(self.archive,self.db)
        with patch('onenote.package_entries',return_value=[('Section.one',7,False)]), \
             patch('onenote.read_package_entry',return_value=b'section'):
            report=process_nested_packages(self.archive,self.db,'fake-7z',extractor=fake_extract)
            self.assertEqual(report['parsed'],1)
            self.assertEqual(process_nested_packages(self.archive,self.db,'fake-7z',extractor=fake_extract)['processed'],0)
            hits=search_pages(self.db,'injector')
            self.assertEqual(len(hits),1)
            self.assertIn('Archive.onepkg',hits[0]['section_path'])
            file=related_page_files(self.db,hits[0]['id'])[0]
            out=self.root/'nested-original.bin'
            open_embedded(self.archive,self.db,file['id'],out,extractor=fake_extract)
            self.assertEqual(out.read_bytes(),b'original diagram')
            section=self.root/'nested-section.one'
            def fake_7z(*args,**kwargs):kwargs['stdout'].write(b'section')
            with patch('onenote.MAX_SECTION',4),patch('onenote.subprocess.run',side_effect=fake_7z):
                open_section(self.archive,self.db,hits[0]['section_id'],section)
            self.assertEqual(section.read_bytes(),b'section')
    def test_oversized_nested_package_is_cataloged_without_expansion(self):
        create_catalog(self.archive,self.db)
        with patch('onenote.MAX_PACKAGE',4):
            report=process_nested_packages(self.archive,self.db,'fake-7z',extractor=fake_extract)
        self.assertEqual(report['packages'],1)
        package=next(s for s in list_sections(self.db) if s['path'].endswith('.onepkg'))
        self.assertEqual(package['status'],'package-too-large')
        out=self.root/'backup.onepkg';open_section(self.archive,self.db,package['id'],out)
        self.assertEqual(out.read_bytes(),b'package')
    def test_duplicate_or_protected_package_members_are_not_read(self):
        create_catalog(self.archive,self.db)
        entries=[('same.one',7,False),('same.one',7,False),('protected.one',7,True)]
        with patch('onenote.package_entries',return_value=entries),patch('onenote.read_package_entry') as read:
            report=process_nested_packages(self.archive,self.db,'fake-7z',extractor=fake_extract)
            self.assertEqual(report['processed'],0);read.assert_not_called()
        statuses={s['status'] for s in list_sections(self.db)}
        self.assertIn('ambiguous-name',statuses);self.assertIn('protected',statuses)

if __name__=='__main__':unittest.main()
