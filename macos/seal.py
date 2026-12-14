import struct
import zipfile,os,stat,plistlib,subprocess,hashlib,shutil,tempfile
from pathlib import Path
folder=Path(tempfile.mkdtemp(dir='.'))
app=folder/'Giant FM-1.app'
with zipfile.ZipFile('mac-dist.zip') as z:
 for i in z.infolist():
  f=folder/i.filename
  f.parent.mkdir(parents=True,exist_ok=True)
  if stat.S_ISLNK(i.external_attr>>16):f.symlink_to(z.read(i).decode())
  else:f.write_bytes(z.read(i));f.chmod((i.external_attr>>16)&0o777)
info=app/'Contents/Info.plist'
p=plistlib.loads(info.read_bytes())
p['CFBundleVersion']='11023'
p['CFBundleShortVersionString']='1.10.13'
info.write_bytes(plistlib.dumps(p))
print(app,flush=True)
subprocess.run(['./rcodesign','sign','--config-file','/dev/null',str(app)],check=True)
result=Path(os.environ['O'])/'GiantFM1-Apple-Silicon-11023.zip'
with zipfile.ZipFile(result,'w',compression=zipfile.ZIP_DEFLATED) as z:
 for file in sorted(folder.rglob('*')):
  name=file.relative_to(folder).as_posix()
  if file.is_symlink():
   entry=zipfile.ZipInfo(name)
   entry.create_system=3
   entry.external_attr=0o120777<<16
   z.writestr(entry,os.readlink(file))
  elif file.is_file():z.write(file,name)
def check(data,info=None,resources=None):
 if data[:4]==bytes.fromhex('cafebabe'):
  for i in range(struct.unpack_from('>I',data,4)[0]):
   arch,sub,off,size,align=struct.unpack_from('>5I',data,8+i*20)
   if arch==0x100000c:return check(data[off:off+size],info,resources)
 assert data[:8]==bytes.fromhex('cffaedfe0c000001')
 pos=32
 for i in range(struct.unpack_from('<I',data,16)[0]):
  cmd,length=struct.unpack_from('<II',data,pos)
  if cmd==29:base=struct.unpack_from('<I',data,pos+8)[0]
  pos+=length
 slots=dict(struct.unpack_from('>II',data,base+12+8*i) for i in range(struct.unpack_from('>I',data,base+8)[0]))
 hashes=[]
 for slot,offset in slots.items():
  if slot!=0 and not 4096<=slot<4101:continue
  d=data[base+offset:]
  magic,size,version,flags,ht,ident,special,np,limit=struct.unpack_from('>9I',d,0)
  width,typ,platform,shift=d[36:40]
  assert flags&2 and magic==0xfade0c02
  H={1:hashlib.sha1,2:hashlib.sha256}[typ]
  page=1<<shift
  assert np==(limit+page-1)//page and limit==base
  for n in range(np):
   assert H(data[n*page:min(limit,(n+1)*page)]).digest()==d[ht+n*width:ht+(n+1)*width],n
  for i,b in [(1,info),(3,resources)]:
   if b:assert special>=i and H(b).digest()==d[ht-i*width:ht-(i-1)*width],(i,slot)
  hashes.append(H(d[:size]).digest()[:20])
 assert hashes
 return hashes
with zipfile.ZipFile(result) as z:
 assert z.testzip() is None
 root='Giant FM-1.app/Contents/'
 def verifybundle(root,exe,info):
  resources=z.read(root+'_CodeSignature/CodeResources')
  hashes=check(z.read(root+exe),z.read(root+info),resources)
  for n,attr in plistlib.loads(resources)['files2'].items():
   path=root+n
   if 'hash2' in attr:assert hashlib.sha256(z.read(path)).digest()==attr['hash2'],path
   if 'cdhash' in attr:
    sub=verifybundle(path+'/Versions/A/','SDL2','Resources/Info.plist') if path.endswith('.framework') else check(z.read(path))
    assert any(h.hex() in attr['requirement'] for h in sub),path
  return hashes
 verifybundle(root,'MacOS/GiantFM1','Info.plist')
 print('ARM64 page and resource hashes verified',hashlib.sha256(result.read_bytes()).hexdigest())
