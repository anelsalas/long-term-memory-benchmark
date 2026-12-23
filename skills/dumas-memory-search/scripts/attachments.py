"""Private, local attachment index for OpenAI nested ZIP exports."""
import argparse, contextlib, json, os, re, shutil, sqlite3, subprocess, tempfile, zipfile
from pathlib import Path

TEXT={'.txt','.md','.csv','.json','.xml','.html','.htm','.log','.py','.cpp','.hpp'}
IMAGES={'.png','.jpg','.jpeg','.webp','.bmp','.gif'}
MAX_MEMBER=32*1024*1024
MAX_JSON=128*1024*1024

@contextlib.contextmanager
def nested(outer, member):
    with tempfile.TemporaryFile() as tmp:
        with outer.open(member) as source: shutil.copyfileobj(source,tmp,1024*1024)
        tmp.seek(0)
        with zipfile.ZipFile(tmp) as result: yield result

def extract_refs(value, known, found):
    if isinstance(value,dict):
        for v in value.values(): extract_refs(v,known,found)
    elif isinstance(value,list):
        for v in value: extract_refs(v,known,found)
    elif isinstance(value,str):
        for token in re.findall(r'file[-_][A-Za-z0-9_-]+',value):
            if token in known: found.add(token)

def parse_chat_archive(z):
    mapping={}; links={}
    for info in z.infolist():
        if info.filename.endswith('conversation_asset_file_names.json') and info.file_size<=MAX_JSON:
            data=json.loads(z.read(info)); mapping.update({(str(k)[:-4] if str(k).endswith('.dat') else str(k)):str(v) for k,v in data.items() if isinstance(v,str)})
    for info in z.infolist():
        name=Path(info.filename).name
        if not re.fullmatch(r'conversations(?:-\d+)?\.json',name) or info.file_size>MAX_JSON: continue
        for conversation in json.loads(z.read(info)):
            if not isinstance(conversation,dict):continue
            found=set();extract_refs(conversation.get('mapping',{}),mapping,found)
            for key in found: links.setdefault(key,[]).append((str(conversation.get('id') or conversation.get('conversation_id') or ''), str(conversation.get('title') or 'Untitled')))
    return mapping,links

def classify(name,data,ocr):
    ext=Path(name).suffix.lower()
    if ext in TEXT:
        try:return data.decode('utf-8-sig'),'indexed'
        except UnicodeDecodeError:return '', 'unsupported-encoding'
    if ext in IMAGES:
        if not ocr:return '', 'image-not-indexed'
        with tempfile.TemporaryDirectory() as folder:
            p=Path(folder)/('image'+ext);p.write_bytes(data)
            try:
                result=subprocess.run([str(ocr),'--ocr',str(p)],capture_output=True,timeout=30,check=True)
                parsed=json.loads(result.stdout); text=str(parsed.get('text','')); return text, ('ocr-indexed' if text.strip() else 'ocr-empty')
            except (OSError,subprocess.SubprocessError,ValueError):return '', 'ocr-failed'
    return '', 'format-not-indexed'

def build_index(archive,database,ocr=None):
    archive=Path(archive).resolve(strict=True);database=Path(database)
    if database.exists(): raise FileExistsError('Choose a new index path; existing data is preserved.')
    database.parent.mkdir(parents=True,exist_ok=True)
    summary={'files':0,'linked':0,'indexed':0,'unindexed':0}
    try:
        db=sqlite3.connect(database)
        with db:
            db.executescript('CREATE TABLE files(id INTEGER PRIMARY KEY,outer_member TEXT,inner_member TEXT,name TEXT,text TEXT,text_status TEXT); CREATE TABLE links(file_id INTEGER,conversation_id TEXT,conversation_title TEXT); CREATE TABLE meta(key TEXT PRIMARY KEY,value TEXT);')
            db.execute('INSERT INTO meta VALUES (?,?)',('archive',str(archive)))
            st=archive.stat();db.execute('INSERT INTO meta VALUES (?,?)',('archive_size',str(st.st_size)));db.execute('INSERT INTO meta VALUES (?,?)',('archive_mtime_ns',str(st.st_mtime_ns)))
            with zipfile.ZipFile(archive) as outer:
                members=[i for i in outer.infolist() if i.filename.endswith('.zip') and i.filename.startswith(('Conversations/','Files/'))]
                mapping={};links={}
                for member in members:
                    if member.filename.startswith('Conversations/'):
                        with nested(outer,member) as z:
                            m,l=parse_chat_archive(z);mapping.update(m)
                            for k,v in l.items():links.setdefault(k,[]).extend(v)
                reverse={}
                for key,value in mapping.items():reverse.setdefault(Path(value).name,[]).append(key)
                for member in members:
                    with nested(outer,member) as z:
                        for info in z.infolist():
                            if info.is_dir():continue
                            basename=Path(info.filename).name
                            asset_key=basename[:-4] if basename.endswith('.dat') else basename
                            if member.filename.startswith('Conversations/') and asset_key not in mapping:continue
                            keys=[asset_key] if asset_key in mapping else []
                            display=Path(mapping[keys[0]]).name if keys and keys[0] in mapping else basename
                            if info.file_size>MAX_MEMBER: text,status='', 'too-large'
                            else:text,status=classify(display,z.read(info),ocr)
                            cur=db.execute('INSERT INTO files(outer_member,inner_member,name,text,text_status) VALUES (?,?,?,?,?)',(member.filename,info.filename,display,text,status))
                            attached=set()
                            for key in keys:
                                for item in links.get(key,[]):attached.add(item)
                            for item in attached:db.execute('INSERT INTO links VALUES (?,?,?)',(cur.lastrowid,*item))
                            summary['files']+=1; summary['linked']+=bool(attached); summary['indexed']+=status in ('indexed','ocr-indexed');summary['unindexed']+=status not in ('indexed','ocr-indexed')
        db.close();return summary
    except Exception:
        try:db.close()
        except UnboundLocalError:pass
        if database.exists():database.unlink()
        raise

def search(database,query):
    if not query.strip():return []
    with contextlib.closing(sqlite3.connect(f'file:{Path(database).resolve().as_posix()}?mode=ro',uri=True)) as db:
        db.row_factory=sqlite3.Row
        rows=db.execute("SELECT f.id,f.name,f.text_status,substr(f.text,max(1,instr(lower(f.text),lower(?))-100),300) AS preview,l.conversation_id,l.conversation_title FROM files f LEFT JOIN links l ON l.file_id=f.id WHERE instr(lower(f.name),lower(?))>0 OR instr(lower(f.text),lower(?))>0 ORDER BY f.id LIMIT 50",(query,query,query)).fetchall()
        return [dict(r) for r in rows]

def materialize(archive,database,file_id,output):
    archive=Path(archive).resolve(strict=True);output=Path(output)
    with contextlib.closing(sqlite3.connect(f'file:{Path(database).resolve().as_posix()}?mode=ro',uri=True)) as db:
        meta=dict(db.execute('SELECT key,value FROM meta'))
        stat=archive.stat()
        if str(archive)!=meta['archive'] or str(stat.st_size)!=meta['archive_size'] or str(stat.st_mtime_ns)!=meta['archive_mtime_ns']:raise ValueError('The original archive has changed; rebuild the index.')
        row=db.execute('SELECT outer_member,inner_member FROM files WHERE id=?',(file_id,)).fetchone()
        if not row:raise ValueError('Attachment not found.')
    with zipfile.ZipFile(archive) as outer, nested(outer,row[0]) as z:
        info=z.getinfo(row[1])
        if info.file_size>MAX_MEMBER:raise ValueError('Attachment exceeds opening limit.')
        with output.open('xb') as destination, z.open(info) as source:shutil.copyfileobj(source,destination,1024*1024)

def index_images(archive,database,ocr,limit=None):
    archive=Path(archive).resolve(strict=True)
    summary={'processed':0,'indexed':0,'failed':0}
    with contextlib.closing(sqlite3.connect(database)) as db:
        meta=dict(db.execute('SELECT key,value FROM meta'));st=archive.stat()
        if str(archive)!=meta['archive'] or str(st.st_size)!=meta['archive_size'] or str(st.st_mtime_ns)!=meta['archive_mtime_ns']:raise ValueError('The original archive has changed; rebuild the index.')
        rows=db.execute("SELECT id,outer_member,inner_member,name FROM files WHERE text_status='image-not-indexed' ORDER BY outer_member,id").fetchall()
        if limit is not None:rows=rows[:limit]
        with zipfile.ZipFile(archive) as outer:
            for outer_name in dict.fromkeys(row[1] for row in rows):
                group=[r for r in rows if r[1]==outer_name]
                with nested(outer,outer_name) as z:
                    for file_id,_,inner,name in group:
                        info=z.getinfo(inner)
                        text,status=classify(name,z.read(info),ocr) if info.file_size<=MAX_MEMBER else ('','too-large')
                        db.execute('UPDATE files SET text=?,text_status=? WHERE id=?',(text,status,file_id));db.commit()
                        summary['processed']+=1;summary['indexed']+=status=='ocr-indexed';summary['failed']+=status!='ocr-indexed'
    return summary

def index_pdfs(archive,database,engine,limit=None):
    archive=Path(archive).resolve(strict=True)
    summary={'processed':0,'indexed':0,'failed':0}
    with contextlib.closing(sqlite3.connect(database)) as db:
        meta=dict(db.execute('SELECT key,value FROM meta'));st=archive.stat()
        if str(archive)!=meta['archive'] or str(st.st_size)!=meta['archive_size'] or str(st.st_mtime_ns)!=meta['archive_mtime_ns']:raise ValueError('The original archive has changed; rebuild the index.')
        rows=db.execute("SELECT id,outer_member,inner_member,name FROM files WHERE text_status IN ('format-not-indexed','pdf-failed') AND lower(name) LIKE '%.pdf' ORDER BY outer_member,id").fetchall()
        if limit is not None:rows=rows[:limit]
        with zipfile.ZipFile(archive) as outer:
            for outer_name in dict.fromkeys(row[1] for row in rows):
                with nested(outer,outer_name) as z:
                    for file_id,_,inner,name in (r for r in rows if r[1]==outer_name):
                        info=z.getinfo(inner); text='';status='pdf-failed'
                        if info.file_size<=MAX_MEMBER:
                            try:
                                with tempfile.TemporaryDirectory() as folder:
                                    source=Path(folder)/'input.pdf'; target=Path(folder)/'output.txt'; source.write_bytes(z.read(info))
                                    subprocess.run([str(engine),'-enc','UTF-8',str(source),str(target)],capture_output=True,timeout=30,check=True)
                                    text=target.read_text(encoding='utf-8',errors='replace'); status='pdf-indexed' if text.strip() else 'pdf-empty'
                            except (OSError,subprocess.SubprocessError):pass
                        else:status='too-large'
                        db.execute('UPDATE files SET text=?,text_status=? WHERE id=?',(text,status,file_id));db.commit()
                        summary['processed']+=1;summary['indexed']+=status=='pdf-indexed';summary['failed']+=status!='pdf-indexed'
    return summary

def status(database):
    with contextlib.closing(sqlite3.connect(f'file:{Path(database).resolve().as_posix()}?mode=ro',uri=True)) as db:
        by_status=dict(db.execute('SELECT text_status,count(*) FROM files GROUP BY text_status'))
        return {'total':sum(by_status.values()),'linked_files':db.execute('SELECT count(DISTINCT file_id) FROM links').fetchone()[0], 'by_status':by_status}

def main():
    p=argparse.ArgumentParser();sub=p.add_subparsers(dest='op',required=True)
    b=sub.add_parser('index');b.add_argument('--archive',required=True);b.add_argument('--db',required=True);b.add_argument('--ocr')
    d=sub.add_parser('pdf');d.add_argument('--archive',required=True);d.add_argument('--db',required=True);d.add_argument('--engine',required=True);d.add_argument('--limit',type=int)
    i=sub.add_parser('ocr');i.add_argument('--archive',required=True);i.add_argument('--db',required=True);i.add_argument('--engine',required=True);i.add_argument('--limit',type=int)
    t=sub.add_parser('status');t.add_argument('--db',required=True)
    s=sub.add_parser('search');s.add_argument('--db',required=True);s.add_argument('--query',required=True)
    o=sub.add_parser('open');o.add_argument('--archive',required=True);o.add_argument('--db',required=True);o.add_argument('--id',type=int,required=True);o.add_argument('--output',required=True)
    a=p.parse_args()
    if a.op=='index':result=build_index(a.archive,a.db,a.ocr)
    elif a.op=='pdf':result=index_pdfs(a.archive,a.db,a.engine,a.limit)
    elif a.op=='ocr':result=index_images(a.archive,a.db,a.engine,a.limit)
    elif a.op=='status':result=status(a.db)
    elif a.op=='search':result=search(a.db,a.query)
    else:materialize(a.archive,a.db,a.id,a.output);result={'saved':str(a.output)}
    print(json.dumps(result,ensure_ascii=False))
if __name__=='__main__':main()
