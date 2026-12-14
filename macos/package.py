from pathlib import Path
import struct,plistlib,os,zipfile,stat,shutil
out=Path(os.environ['O'])
work=out.parent/'work'
fw=work/'sdlmac/SDL2/SDL2.framework/Versions/A'
app='Giant FM-1.app/Contents/'
lib=app+'Frameworks/'
sdl=lib+'SDL2.framework/'
res=app+'Resources/'
info=dict(CFBundleName='Giant FM-1',CFBundleDisplayName='Giant FM-1',CFBundleIdentifier='com.aveycole.giantfm1.mac',CFBundleShortVersionString='1.10.13',CFBundleVersion='11023',CFBundleExecutable='GiantFM1',CFBundleIconFile='FM1.icns',CFBundlePackageType='APPL',NSHighResolutionCapable=True,LSMinimumSystemVersion='12.0',NSLocalNetworkUsageDescription='Find and join Giant FM-1 multiplayer music rooms on your local network.',NSPrincipalClass='NSApplication')
result=out/'GiantFM1-Apple-Silicon-Chaos-Jam.zip'
path=Path('mac-dist.zip')
def write(n,data,mode=0o100644):
 i=zipfile.ZipInfo(n,(2026,12,13,18,40,0));i.create_system=3;i.external_attr=mode<<16;i.compress_type=zipfile.ZIP_DEFLATED;z.writestr(i,data)
with zipfile.ZipFile(path,'w') as z:
 write(app+'Info.plist',plistlib.dumps(info))
 write(app+'MacOS/GiantFM1',Path('GiantFM1').read_bytes(),0o100755)
 write(res+'FM1.icns',(work/'FM1.icns').read_bytes())
 for name in Path('want').read_text().splitlines()+['libcart_fwsc.so']:
  b=Path('banks',name).read_bytes()
  assert b[:8]==bytes.fromhex('cffaedfe0c000001'),name
  write(lib+name,b,0o100755)
 for file in fw.rglob('*'):
  if file.is_file():write(sdl+'Versions/A/'+file.relative_to(fw).as_posix(),file.read_bytes(),0o100755 if file.name=='SDL2' else 0o100644)
 for name in ['SDL2','Resources','Headers']:write(sdl+name,'Versions/Current/'+name,0o120777)
 write(sdl+'Versions/Current','A',0o120777)
 notice=work/'chaos-test/GiantFM1-Chaos-Jam/Notices'
 for file in notice.rglob('*'):
  if file.is_file() and 'WebView2' not in file.name:write(res+'Notices/'+file.relative_to(notice).as_posix(),file.read_bytes())
 write(res+'Notices/Monocypher.md',Path('src/monocypher/LICENCE.md').read_bytes())
 write('Read Me.txt',Path('Mac-Controls.txt').read_bytes())
with zipfile.ZipFile(path) as z:
 assert z.testzip()==None
 print(len(z.namelist()),'entries',path.stat().st_size)
 assert plistlib.loads(z.read(app+'Info.plist'))['CFBundleExecutable']=='GiantFM1'
 assert z.read(app+'MacOS/GiantFM1')[:8]==bytes.fromhex('cffaedfe0c000001')
 assert z.getinfo(app+'MacOS/GiantFM1').external_attr>>16&0o111
 assert b'PREVIEW' in z.read(app+'MacOS/GiantFM1')
# seal.py creates the final signed ZIP.
