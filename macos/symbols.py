import glob,struct
def syms(data):
 o=32
 for i in range(struct.unpack_from('<I',data,16)[0]):
  kind,l=struct.unpack_from('<II',data,o)
  if kind==2:
   start,count,st,size=struct.unpack_from('<4I',data,o+8)
   for j in range(count):
    loc,t=struct.unpack_from('<IB',data,start+j*16)
    if t==1:yield data[st+loc:data.index(b'\0',st+loc)].decode()
  o+=l
def stub(name,lib,symbols):
 open('lib'+name+'.tbd','w').write("""--- !tapi-tbd
tbd-version: 4
targets: [ arm64-macos ]
install-name: '"""+lib+"""'
exports:
  - targets: [ arm64-macos ]
    symbols: [ """+', '.join(sorted(symbols))+""" ]
...
""")
u={x for f in glob.glob('obj/*.o') for x in syms(open(f,'rb').read())}
stub('SDL','@rpath/SDL2.framework/Versions/A/SDL2',[x for x in u if x.startswith('_SDL_')])
stub('GL','/System/Library/Frameworks/OpenGL.framework/Versions/A/OpenGL',[x for x in u if x.startswith('_gl') and x[3].isupper()])
stub('objc','/usr/lib/libobjc.A.dylib',[x for x in u if x.startswith(('_objc_','_class_addMethod'))])
stub('CoreGraphics','/System/Library/Frameworks/CoreGraphics.framework/Versions/A/CoreGraphics',[x for x in u if x.startswith('_CG')])
