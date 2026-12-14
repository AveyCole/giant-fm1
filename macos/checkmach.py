import glob,struct,re,os
def check(f):
 data=open(f,'rb').read()
 assert data[:8]==bytes.fromhex('cffaedfe0c000001'),f
 o=32;deps=[];sign=False;symbols=set()
 for i in range(struct.unpack_from('<I',data,16)[0]):
  kind,l=struct.unpack_from('<II',data,o)
  if kind==2:
   start,count,st,size=struct.unpack_from('<4I',data,o+8)
   for j in range(count):
    loc,t=struct.unpack_from('<IB',data,start+j*16)
    if t&1 and t&14:symbols.add(data[st+loc:data.index(b'\0',st+loc)].decode())
  if kind==12:deps.append(data[o+24:data.index(b'\0',o+24)].decode())
  if kind==29:sign=True
  o+=l
 if not sign:print('Unsigned',f)
 if 'fwsc' not in f and 'cart_' in f:
  missing=set('_'+a for a in re.findall(r'SYM\(\w+, "(cart_\w+)"',open('src/fw_open.c').read()))-symbols
  if missing:print(f,missing)
 if 'fwsc' in f:print('fwsc',sorted(x for x in symbols if x.startswith('_cart_')))
 return tuple(deps)
print(set(check(p) for p in sorted(glob.glob('banks/*.so'))))
if os.stat('GiantFM1').st_size:print(check('GiantFM1'))
