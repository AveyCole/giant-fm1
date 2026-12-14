from pathlib import Path
import numpy as np
d=Path(__file__).resolve().parents[2]/'src'
with (d/'feline_bake.inc').open('w') as h:
 h.write('// Blender portrait bake. Local XYZ at 0.7 units/mm, sRGB pigment and groom direction.\nstatic const unsigned char catBake[9][55][85*9]={\n')
 for f in range(3):
  for k in range(3):
   a=np.load('work/coat%d%d.npz'%(f,k))
   m,n=int(a['m']),int(a['w'])
   def sample(key):
    return a[key].reshape(m,n,3)[np.round(np.linspace(0,m-1,55)).astype(int)[:,None],np.round(np.linspace(0,n-1,85)).astype(int)[None,:]]
   p=sample('p')[:,:,[0,2,1]]*140
   p[:,:,0]*=-1
   if k==1:p-=[0,-174,34];p[:,:,0]*=1.09
   if k==2:
    p-=[-90,106,0]
    p[:,:,0]*=-1;p[:,:,0]-=.328*p[:,:,1]
   g=sample('d')[:,:,[0,2,1]]*140;g[:,:,0]*=-1
   col=np.clip(sample('c'),0,1)**(1/2.2)*255
   buf=np.clip(np.rint(np.concatenate([p*.70+128,col,g+128],axis=2)),0,255).astype('uint8')
   h.write('{\n')
   for line in buf:h.write('"'+''.join('\\%03o'%x for x in line.flatten())+'",\n')
   h.write('},\n')
 h.write('};\n')
