"""Private, source-linked OneNote page catalog for a local ZIP backup."""
import argparse, collections, contextlib, io, json, re, shutil, sqlite3, subprocess, sys, tempfile, zipfile
from pathlib import Path

MAX_SECTION=64*1024*1024
MAX_PACKAGE=2*1024*1024*1024
MAX_PAGE_TEXT=2_000_000

def read_connection(database):
    return sqlite3.connect(f'file:{Path(database).resolve().as_posix()}?mode=ro',uri=True)

def verify_archive(database,archive):
    archive=Path(archive).resolve(strict=True);st=archive.stat()
    with contextlib.closing(read_connection(database)) as db:meta=dict(db.execute('select key,value from meta'))
    if str(archive)!=meta['archive'] or str(st.st_size)!=meta['archive_size'] or str(st.st_mtime_ns)!=meta['archive_mtime_ns']:
        raise ValueError('The original archive has changed; create a new catalog.')

def package_entries(archive,sevenzip):
    result=subprocess.run([str(sevenzip),'l','-slt','-ba','-sccUTF-8',str(archive)],stdin=subprocess.DEVNULL,capture_output=True,timeout=120,check=True)
    entries=[];record={}
    for line in result.stdout.decode('utf-8',errors='strict').splitlines():
        if line.startswith('Path = '):
            if record:entries.append(record)
            record={'Path':line[7:]}
        elif ' = ' in line:
            key,value=line.split(' = ',1);record[key]=value
    if record:entries.append(record)
    return [(item['Path'],int(item['Size']),item.get('Encrypted')=='+') for item in entries
            if 'Path' in item and 'Size' in item and Path(item['Path']).suffix.casefold() in ('.one','.onepkg')]

def read_package_entry(archive,sevenzip,name,expected_size):
    if expected_size>MAX_SECTION:raise ValueError('Section exceeds processing limit.')
    with tempfile.TemporaryFile() as output:
        subprocess.run([str(sevenzip),'e','-so','-bd','-spd',str(archive),'--',name],stdin=subprocess.DEVNULL,stdout=output,stderr=subprocess.DEVNULL,timeout=120,check=True)
        if output.tell()!=expected_size:raise ValueError('Package entry length mismatch.')
        output.seek(0);return output.read()

def copy_package_entry(archive,sevenzip,name,expected_size,output):
    target=Path(output)
    with target.open('xb') as out:
        try:
            subprocess.run([str(sevenzip),'e','-so','-bd','-spd',str(archive),'--',name],stdin=subprocess.DEVNULL,stdout=out,stderr=subprocess.DEVNULL,timeout=120,check=True)
            if out.tell()!=expected_size:raise ValueError('Package entry length mismatch.')
        except Exception:
            out.close();target.unlink();raise

@contextlib.contextmanager
def staged_package(archive,member_index):
    with tempfile.TemporaryDirectory() as folder:
        package=Path(folder)/'notebook.onepkg'
        with zipfile.ZipFile(archive) as z, z.open(z.infolist()[member_index]) as source, package.open('xb') as target:
            shutil.copyfileobj(source,target,1024*1024)
        yield package

def create_catalog(archive,database,sevenzip=None):
    archive=Path(archive).resolve(strict=True);database=Path(database)
    if database.exists():raise FileExistsError('Choose a new index path; existing data is preserved.')
    database.parent.mkdir(parents=True,exist_ok=True)
    try:
        with contextlib.closing(sqlite3.connect(database)) as db, db:
            db.executescript('CREATE TABLE meta(key TEXT PRIMARY KEY,value TEXT); CREATE TABLE sections(id INTEGER PRIMARY KEY,member_index INTEGER,path TEXT,size INTEGER,status TEXT,error_type TEXT); CREATE TABLE pages(id INTEGER PRIMARY KEY,section_id INTEGER,page_index INTEGER,title TEXT,text TEXT,truncated INTEGER); CREATE TABLE attachments(id INTEGER PRIMARY KEY,page_id INTEGER,kind TEXT,name TEXT,ordinal INTEGER);')
            st=archive.stat();db.executemany('insert into meta values (?,?)',[('archive',str(archive)),('archive_size',str(st.st_size)),('archive_mtime_ns',str(st.st_mtime_ns))])
            if zipfile.is_zipfile(archive):
                with zipfile.ZipFile(archive) as z:entries=[(i,info.filename,info.file_size,False) for i,info in enumerate(z.infolist()) if not info.is_dir()]
                db.execute('insert into meta values (?,?)',('format','zip'))
            else:
                if not sevenzip:raise ValueError('An installed 7-Zip executable is required for this notebook package.')
                entries=[(i,name,size,protected) for i,(name,size,protected) in enumerate(package_entries(archive,sevenzip))]
                db.executemany('insert into meta values (?,?)',[('format','7z'),('sevenzip',str(sevenzip))])
            counts=collections.Counter(name for _,name,_,_ in entries)
            for index,name,size,protected in entries:
                ext=Path(name).suffix.casefold()
                if ext not in ('.one','.onepkg'):continue
                state=('protected' if protected else 'ambiguous-name' if counts[name]>1 else 'package-not-indexed' if ext=='.onepkg' else 'too-large' if size>MAX_SECTION else 'pending')
                db.execute('insert into sections(member_index,path,size,status) values (?,?,?,?)',(index,name,size,state))
        return status(database)
    except Exception:
        if database.exists():database.unlink()
        raise

def extract_section(data,include_bytes=False):
    from aspose.note import Document,RichText,AttachedFile,Image
    document=Document(io.BytesIO(data));pages=[]
    for page in document:
        try:title=str(page.Title.TitleText.Text or '')
        except (AttributeError,TypeError):title=''
        text='\n'.join(str(item.Text or '') for item in page.GetChildNodes(RichText))
        files=[]
        for kind,cls in [('file',AttachedFile),('image',Image)]:
            for ordinal,item in enumerate(page.GetChildNodes(cls)):
                item_data={'kind':kind,'name':str(item.FileName or f'{kind}-{ordinal+1}'),'ordinal':ordinal}
                if include_bytes:item_data['data']=bytes(item.Bytes)
                files.append(item_data)
        pages.append({'title':title,'text':text,'attachments':files})
    return pages

def read_section(archive,database,member_index,path,size):
    with contextlib.closing(read_connection(database)) as db:meta=dict(db.execute('select key,value from meta'))
    if meta.get('format','zip')=='7z':return read_package_entry(archive,meta['sevenzip'],path,size)
    with contextlib.closing(read_connection(database)) as db:
        has_table=db.execute("select 1 from sqlite_master where type='table' and name='package_members'").fetchone()
        nested=db.execute('select entry_name from package_members pm join sections s on s.id=pm.section_id where s.member_index=? and s.path=?',(member_index,path)).fetchone() if has_table else None
    if nested:
        with staged_package(archive,member_index) as package:return read_package_entry(package,meta['package_sevenzip'],nested[0],size)
    with zipfile.ZipFile(archive) as z:return z.read(z.infolist()[member_index])

def process_nested_packages(archive,database,sevenzip,limit=None,extractor=extract_section):
    verify_archive(database,archive)
    if limit is not None and limit<1:raise ValueError('Limit must be positive.')
    summary={'packages':0,'processed':0,'parsed':0,'empty':0,'failed':0}
    with contextlib.closing(sqlite3.connect(database)) as db:
        with db:
            db.execute('create table if not exists package_members(section_id integer primary key,parent_id integer,entry_name text,unique(parent_id,entry_name))')
            db.execute('insert or replace into meta values (?,?)',('package_sevenzip',str(sevenzip)))
        parents=db.execute("select s.id,s.member_index,s.path,s.size from sections s left join package_members pm on pm.section_id=s.id where s.status='package-not-indexed' and pm.section_id is null order by s.size,s.id").fetchall()
        if limit is not None:parents=parents[:limit]
        for parent_id,member_index,parent_path,parent_size in parents:
            if parent_size>MAX_PACKAGE:
                with db:db.execute("update sections set status='package-too-large' where id=?",(parent_id,))
                summary['packages']+=1
                continue
            try:
                with staged_package(archive,member_index) as package:
                    entries=package_entries(package,sevenzip);counts=collections.Counter(name for name,_,_ in entries)
                    for name,size,protected in entries:
                        ext=Path(name).suffix.casefold()
                        state=('protected' if protected else 'ambiguous-name' if counts[name]>1 else 'package-not-indexed' if ext=='.onepkg' else 'too-large' if size>MAX_SECTION else 'pending')
                        with db:
                            row=db.execute('select section_id from package_members where parent_id=? and entry_name=?',(parent_id,name)).fetchone()
                            if row:section_id=row[0]
                            else:
                                section_id=db.execute('insert into sections(member_index,path,size,status) values (?,?,?,?)',(member_index,parent_path+'::'+name,size,state)).lastrowid
                                db.execute('insert into package_members values (?,?,?)',(section_id,parent_id,name))
                        if db.execute('select status from sections where id=?',(section_id,)).fetchone()[0]!='pending':continue
                        try:
                            pages=extractor(read_package_entry(package,sevenzip,name,size))
                            with db:
                                for page_index,page in enumerate(pages):
                                    text=page.get('text','');cur=db.execute('insert into pages(section_id,page_index,title,text,truncated) values (?,?,?,?,?)',(section_id,page_index,page.get('title',''),text[:MAX_PAGE_TEXT],int(len(text)>MAX_PAGE_TEXT)))
                                    for item in page.get('attachments',[]):db.execute('insert into attachments(page_id,kind,name,ordinal) values (?,?,?,?)',(cur.lastrowid,item['kind'],item['name'],item['ordinal']))
                                db.execute('update sections set status=? where id=?',('parsed' if pages else 'empty',section_id))
                            summary['parsed' if pages else 'empty']+=1
                        except Exception as error:
                            with db:db.execute("update sections set status='failed',error_type=? where id=?",(type(error).__name__,section_id))
                            summary['failed']+=1
                        summary['processed']+=1
                with db:db.execute("update sections set status='package-expanded' where id=?",(parent_id,))
            except Exception as error:
                with db:db.execute("update sections set status='package-failed',error_type=? where id=?",(type(error).__name__,parent_id))
                summary['failed']+=1
            summary['packages']+=1
    return summary

def process_sections(archive,database,limit=None,extractor=extract_section):
    verify_archive(database,archive)
    if limit is not None and limit<1:raise ValueError('Limit must be positive.')
    summary={'processed':0,'parsed':0,'empty':0,'failed':0}
    with contextlib.closing(sqlite3.connect(database)) as db:
        rows=db.execute("select id,member_index,path,size from sections where status='pending' order by id").fetchall()
        if limit is not None:rows=rows[:limit]
        for section_id,member_index,path,size in rows:
            try:
                pages=extractor(read_section(archive,database,member_index,path,size))
                with db:
                    for page_index,page in enumerate(pages):
                        text=page.get('text','');cur=db.execute('insert into pages(section_id,page_index,title,text,truncated) values (?,?,?,?,?)',
                            (section_id,page_index,page.get('title',''),text[:MAX_PAGE_TEXT],int(len(text)>MAX_PAGE_TEXT)))
                        for item in page.get('attachments',[]):
                            db.execute('insert into attachments(page_id,kind,name,ordinal) values (?,?,?,?)',(cur.lastrowid,item['kind'],item['name'],item['ordinal']))
                    db.execute('update sections set status=? where id=?',('parsed' if pages else 'empty',section_id))
                summary['parsed' if pages else 'empty']+=1
            except Exception as error:
                with db:db.execute("update sections set status='failed',error_type=? where id=?",(type(error).__name__,section_id))
                summary['failed']+=1
            summary['processed']+=1
    return summary

def related_page_files(database,page_id):
    with contextlib.closing(read_connection(database)) as db:
        db.row_factory=sqlite3.Row
        return [dict(x) for x in db.execute('select id,kind,name from attachments where page_id=? order by id',(page_id,))]

def search_pages(database,query,limit=50,offset=0):
    if not 1<=limit<=200 or offset<0:raise ValueError('Invalid pagination.')
    terms=re.findall(r'[^\W_]+',query.casefold(),flags=re.UNICODE)
    if not terms:return []
    with contextlib.closing(read_connection(database)) as db:
        db.row_factory=sqlite3.Row;results=[];attachments={}
        for item in db.execute('select id,page_id,kind,name from attachments order by id'):
            attachments.setdefault(item['page_id'],[]).append({'id':item['id'],'kind':item['kind'],'name':item['name']})
        rows=db.execute('select p.id,p.section_id,p.title,p.text,p.truncated,s.path from pages p join sections s on s.id=p.section_id')
        for row in rows:
            files=attachments.get(row['id'],[]);names=' '.join(x['name'] for x in files)
            combined=' '.join((row['title'],row['text'],row['path'],names)).casefold()
            if not all(t in combined for t in terms):continue
            text=row['text'];lower=text.casefold();positions=[lower.find(t) for t in terms if t in lower]
            start=max(0,min(positions)-100) if positions else 0
            results.append({'id':row['id'],'section_id':row['section_id'],'section_path':row['path'],'title':row['title'], 'preview':text[start:start+300], 'text_truncated':bool(row['truncated']),'related_files':files})
        return results[offset:offset+limit]

def status(database):
    with contextlib.closing(read_connection(database)) as db:
        return {'sections':dict(db.execute('select status,count(*) from sections group by status')),'pages':db.execute('select count(*) from pages').fetchone()[0], 'attachments':db.execute('select count(*) from attachments').fetchone()[0]}

def list_sections(database,query='',limit=200,offset=0):
    if not 1<=limit<=200 or offset<0:raise ValueError('Invalid pagination.')
    with contextlib.closing(read_connection(database)) as db:
        db.row_factory=sqlite3.Row
        return [dict(r) for r in db.execute('select id,path,size,status,error_type from sections where instr(lower(path),lower(?))>0 order by id limit ? offset ?',(query,limit,offset))]

def open_section(archive,database,section_id,output):
    verify_archive(database,archive)
    with contextlib.closing(read_connection(database)) as db:
        row=db.execute('select member_index,path,size,status from sections where id=?',(section_id,)).fetchone()
        meta=dict(db.execute('select key,value from meta'))
    if not row:raise ValueError('Section not found.')
    if row[3] in ('protected','ambiguous-name'):raise ValueError('This entry cannot be retrieved safely.')
    with contextlib.closing(read_connection(database)) as db:
        has_table=db.execute("select 1 from sqlite_master where type='table' and name='package_members'").fetchone()
        nested=db.execute('select entry_name from package_members where section_id=?',(section_id,)).fetchone() if has_table else None
    if nested:
        with staged_package(archive,row[0]) as package:copy_package_entry(package,meta['package_sevenzip'],nested[0],row[2],output)
    elif meta.get('format','zip')=='7z':
        copy_package_entry(archive,meta['sevenzip'],row[1],row[2],output)
    else:
        with zipfile.ZipFile(archive) as z, z.open(z.infolist()[row[0]]) as source, Path(output).open('xb') as target:shutil.copyfileobj(source,target,1024*1024)

def open_embedded(archive,database,attachment_id,output,extractor=extract_section):
    verify_archive(database,archive)
    with contextlib.closing(read_connection(database)) as db:
        row=db.execute('select s.member_index,s.size,p.page_index,a.kind,a.ordinal,s.path from attachments a join pages p on p.id=a.page_id join sections s on s.id=p.section_id where a.id=?',(attachment_id,)).fetchone()
    if not row:raise ValueError('Attachment not found.')
    if row[1]>MAX_SECTION:raise ValueError('Section exceeds processing limit.')
    pages=extractor(read_section(archive,database,row[0],row[5],row[1]),include_bytes=True)
    items=pages[row[2]]['attachments'];item=next(x for x in items if x['kind']==row[3] and x['ordinal']==row[4])
    with Path(output).open('xb') as target:target.write(item['data'])

def main():
    if hasattr(sys.stdout,'reconfigure'):sys.stdout.reconfigure(encoding='utf-8')
    parser=argparse.ArgumentParser();sub=parser.add_subparsers(dest='op',required=True)
    for command in ('catalog','process','packages'):
        p=sub.add_parser(command);p.add_argument('--archive',required=True);p.add_argument('--db',required=True)
        if command=='catalog':p.add_argument('--sevenzip')
        if command in ('process','packages'):p.add_argument('--deps',required=True);p.add_argument('--limit',type=int)
        if command=='packages':p.add_argument('--sevenzip',required=True)
    p=sub.add_parser('status');p.add_argument('--db',required=True)
    p=sub.add_parser('sections');p.add_argument('--db',required=True);p.add_argument('--query',default='');p.add_argument('--limit',type=int,default=200);p.add_argument('--offset',type=int,default=0)
    p=sub.add_parser('search');p.add_argument('--db',required=True);p.add_argument('--query',required=True);p.add_argument('--limit',type=int,default=50);p.add_argument('--offset',type=int,default=0)
    for command in ('open-section','open-file'):
        p=sub.add_parser(command);p.add_argument('--archive',required=True);p.add_argument('--db',required=True);p.add_argument('--id',required=True,type=int);p.add_argument('--output',required=True)
        if command=='open-file':p.add_argument('--deps',required=True)
    args=parser.parse_args()
    if args.op in ('process','packages','open-file'):sys.path.insert(0,str(Path(args.deps).resolve(strict=True)))
    if args.op=='catalog':result=create_catalog(args.archive,args.db,args.sevenzip)
    elif args.op=='process':result=process_sections(args.archive,args.db,args.limit)
    elif args.op=='packages':result=process_nested_packages(args.archive,args.db,args.sevenzip,args.limit)
    elif args.op=='status':result=status(args.db)
    elif args.op=='sections':result=list_sections(args.db,args.query,args.limit,args.offset)
    elif args.op=='search':result=search_pages(args.db,args.query,args.limit,args.offset)
    elif args.op=='open-section':open_section(args.archive,args.db,args.id,args.output);result={'saved':args.output}
    else:open_embedded(args.archive,args.db,args.id,args.output);result={'saved':args.output}
    print(json.dumps(result,ensure_ascii=False))

if __name__=='__main__':main()
