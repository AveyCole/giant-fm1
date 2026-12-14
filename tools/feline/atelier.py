import bpy as b,numpy as np, math,os
from mathutils import Vector
from numpy import sin,cos,exp,pi,sqrt,clip
os.makedirs('work',exist_ok=True)
os.makedirs('outputs',exist_ok=True)
b.ops.wm.read_factory_settings(use_empty=True)
sc=b.context.scene
sc.render.engine='CYCLES'
sc.cycles.samples=14
sc.cycles.use_denoising=True
sc.render.resolution_x=1680;sc.render.resolution_y=860;sc.render.resolution_percentage=100
try:
 p=b.context.preferences.addons['cycles'].preferences;p.compute_device_type='CUDA';p.get_devices()
 for dev in p.devices:dev.use=dev.type=='CUDA'
 if any(dev.use for dev in p.devices):sc.cycles.device='GPU'
except Exception:pass
sc.world=b.data.worlds.new('Dusk');sc.world.color=(.023,.031,.047)
sc.view_settings.view_transform='AgX'
sc.view_settings.look='AgX - Medium High Contrast'
rng=np.random.default_rng(79)
def rgb(s):return (np.array(list(bytes.fromhex(s)))/255.)**2.2
def mix(c,d,w):return c+(d-c)*clip(w,0,1)[...,None]
def mat(name,color=None,rough=.54):
 m=b.data.materials.new(name);m.use_nodes=True;tree=m.node_tree;bs=tree.nodes.get('Principled BSDF')
 bs.inputs['Roughness'].default_value=rough
 if color:bs.inputs[0].default_value=(*rgb(color),1)
 else:
  at=tree.nodes.new('ShaderNodeVertexColor');at.layer_name='Pigment';tree.links.new(at.outputs[0],bs.inputs[0])
 return m
fur=mat('Melanin - mixed guard hair',None,.69);iris=mat('Iris fibres',None,.22);black=mat('Pupil','08090e',.115);nose=mat('Rose','d78080');spot=mat('Freckle','39252b');wht=mat('Ivory','e3dacf');dark=mat('Sable','4c4042')
def mesh(name,v,faces,c,ma=fur):
 me=b.data.meshes.new(name);ob=b.data.objects.new(name,me);sc.collection.objects.link(ob);ob.parent=root
 me.from_pydata(v.tolist(),[],faces.tolist());me.update();me.materials.append(ma)
 ca=me.color_attributes.new(name='Pigment',type='FLOAT_COLOR',domain='POINT')
 ca.data.foreach_set('color',np.ascontiguousarray(np.column_stack([c,np.ones(len(c))]),np.float32).ravel())
 me.polygons.foreach_set('use_smooth',np.ones(len(me.polygons),bool))
 return ob
def ball(name,xyz,size,m):
 b.ops.mesh.primitive_uv_sphere_add(segments=40,ring_count=24,location=xyz);ob=b.context.object;ob.name=name;ob.parent=root;ob.scale=size;ob.data.materials.append(m)
 for poly in ob.data.polygons:poly.use_smooth=True
 return ob
def spline(points,w,ma):
 cu=b.data.curves.new('Vibrissa','CURVE');cu.dimensions='3D';cu.bevel_depth=w;cu.bevel_resolution=2
 sp=cu.splines.new('BEZIER');sp.bezier_points.add(len(points)-1)
 for i,(pt,p) in enumerate(zip(sp.bezier_points,points)):
  pt.co=p;pt.handle_left_type=pt.handle_right_type='AUTO';pt.radius=1-.87*i/(len(points)-1)
 ob=b.data.objects.new('Filament',cu);sc.collection.objects.link(ob);ob.parent=root;cu.materials.append(ma)
def grid(m,n):
 k=(np.arange(m-1)[:,None]*n+np.arange(n-1)).ravel()
 return np.column_stack((k,k+n,k+n+1,k+1))
def sq(x):return x*x
def norm(a):return a/np.maximum(np.linalg.norm(a,axis=1,keepdims=True),1e-8)
def develop(a,beta,kind):
 x=sin(a)*cos(beta);z=sin(beta);y=-cos(a)*cos(beta);u=abs(x)
 front=clip(-y*3,0,1)
 n=sin(17*x+11*z+3*sin(12*z))+sin(31*z-6*y+5*sin(x*8))*.55+.34*sin(86*x+61*z)+.16*cos(235*x+171*z)
 X=x*(.94+.105*z-.14*z*z);Z=.89*z;Y=.813*y
 mu=exp(-sq((u-.17)*4.3)-sq((z+.41)*4.6))
 bridge=exp(-sq(x*4.1)-sq((z+.22)*2.8))
 lids=exp(-sq((u-.376)*5.8)-sq((z-.079)*6.4))
 Y+=front*(-.305*bridge-.242*mu+.078*lids-.09*exp(-sq(z+.68)*44-sq(x*3))-.046*exp(-sq((z-.305)*9)-sq((u-.4)*4)))
 if kind==1:X=x*(.86+.11*z);Y=.69*y+.14;Z=z*1.06-1.12
 if kind>=2:
  side=1 if kind==2 else -1
  X=side*(.643+.164*z)+x*(.263-.144*z);Z=.755+.50*z;Y=.185*y+.071*z+.108*exp(-sq(x*1.9)-sq(z*1.7))*front
 base=rgb(['68636a','292328','d3c5b7'][f]);c=np.tile(base,(len(x),1))
 if f==1:
  # Continuous tortie pigment fields in coat space, fixed across frame and LOD.
  field=np.random.default_rng(12491+kind).standard_normal((64,64,64))
  def clouds(x,y,z):
   xyz=np.stack([x,y,z],axis=0)
   cell=np.floor(xyz).astype(int)
   w=xyz-cell;w=w*w*(3-2*w)
   val=0
   for i in range(8):
    corner=np.array([i&1,i>>1&1,i>>2&1])[:,None]
    val+=field[tuple((cell+corner)%64)]*np.prod(np.where(corner,w,1-w),axis=0)
   return val
  U=x+.18*clouds(x*3,y*3,z*3)+.044*clouds(x*13,y*13,z*13)
  V=z+.13*clouds(5*x+6,y,4*z)+.05*clouds(x*11,y*14,z*11)
  m=sum(gain*clouds(U*scale+9,y*scale+7,V*scale*.73+3) for scale,gain in [(2.3,.66),(5,.48),(12,.30),(25,.25),(58,.18),(130,.11)])
  if kind==0:
   m+=front*(1.18*exp(-sq((x+.22+.11*z)*11)-sq((z-.38)*4.1))+.79*exp(-sq((x-.72)*4)-sq((z+.035)*3.9))-.98*exp(-sq(x*1.95)-sq((z+.36)*2.55)))
   m-=.2
  elif kind==1:
   m+=.9*front*exp(-sq((x+.09+.18*z)*6)-sq((z-.24)*2.55))+.38*clip(y+.3,0,1)-.11
  else:m-=.5
  c=mix(c,rgb('694737'),(m+.21)*1.6)
  c=mix(c,rgb('b57643'),(m-.34)*1.67)
  c=mix(c,rgb('e4ba84'),(m-.88)*1.5)
 elif kind==1:c=mix(c,rgb('f8f4eb'),(1.1-u+.05*n)*3)
 elif kind>=2:c[:]=rgb('554c50')
 else:
  if f==2:c=mix(c,rgb('645b60'),np.maximum(front*(1.08-.57*u+.08*n)*1.5,clip((z-.08-.54*y+.026*n)*3.6,0,1)))
  edge=(.132 if f==0 else .087)-.17*z+1.07*np.maximum(-z-.07,0)+.014*n-abs(x-.025*z)
  c=mix(c,rgb('fff9f3'),front*clip(np.maximum(edge,-z-.47+.05*n)*48,0,1))
  c*=1-.34*lids[:,None]
 if kind>=2:c=mix(c,rgb('a77974'),front*clip((-y-.49)*5,0,1)*clip((z+.64)*5,0,1))
 if f!=1:c*=np.maximum(.4,1+.061*n+.045*z)[:,None]
 P=np.column_stack((X,Y,Z));N=np.column_stack((x,y,z))
 if kind==0:
  fluff=exp(-sq((z+.37)*1.68))*clip((u-.34)*2.6+np.maximum(0,-z-.52)*3,0,1)
  D=np.column_stack((x*(.12+.195*fluff),y*.08+.125*fluff,z*.075-.38*fluff+.055*n*fluff))
  D[:,2]+=.06*front*(z>.24)
  D*=clip(1-.8*lids,0,1)[:,None]
 elif kind==1:D=np.column_stack((.27*x+.055*n,.20*y,-.35+.11*n))
 else:D=np.column_stack((.068*x,.045*y,.12+.09*z))
 if f==2:D*=.33;D[:,2]+=.036*clip(z,0,1) if kind==0 else 0
 if kind==0:D*=np.where((u<.4)&(y<0)&(z<0),.22,1.)[:,None]
 return P,c,D,N
for f,label in enumerate(['Cheddar Butt','Captain','Mallory Grapes']):
 root=b.data.objects.new(label,None);sc.collection.objects.link(root);root.location=((f-1)*2.76,0,0);root.rotation_euler.z=(1-f)*.19
 for kind in range(4):
  m,n=(97,161) if kind==0 else (60,91)
  a,z=np.meshgrid(np.linspace(-pi,pi,n),np.linspace(-pi/2,pi/2,m))
  P,c,D,N=develop(a.ravel(),z.ravel(),kind)
  mesh(['Face','Ruff','Ear L','Ear R'][kind],P,grid(m,n),c)
  np.savez('work/coat%d%d.npz'%(f,kind),p=P,c=c,d=D,n=N,m=m,w=n)
  count=[76000,46000,6800,6800][kind]
  P,c,D,N=develop(rng.uniform(-pi,pi,count),np.arcsin(rng.uniform(-1,1,count)),kind)
  D*=rng.uniform(.47,1.16,(count,1))
  D+=rng.normal(size=P.shape)*np.linalg.norm(D,axis=1,keepdims=True)*.091
  w=norm(np.cross(D,rng.normal(size=D.shape)))*rng.uniform(.001,.004,(count,1))
  c*=rng.uniform(.46,1.39,(count,1))
  B=P+.55*D+N*np.linalg.norm(D,axis=1,keepdims=True)*.15
  v=np.stack((P-w,P+w,B-w*.62,B+w*.62,P+D),axis=1).reshape(-1,3)
  faces=(np.arange(count)[:,None,None]*5+np.array([[0,1,2],[1,3,2],[2,3,4]])).reshape(-1,3)
  mesh('Guard hairs',v,faces,(c[:,None,:]*np.array([.51,.51,.93,.93,1.29])[None,:,None]).reshape(-1,3))
 for s in [-1,1]:
  x=s*.358
  ball('Lid',(x,-.722,.079),(.174,.104,.127),black)
  k,r=np.meshgrid(np.linspace(0,pi*2,121),np.linspace(.001,1,28));k=k.ravel();r=r.ravel()
  U=cos(k)*r;V=sin(k)*r
  vals=rgb(['aec17e','98cf86','80a4b6'][f])*((1.05-.39*V-.40*r**5+.14*sin(k*61)+.091*sin(k*87+4*r))[:,None])
  vals=mix(vals,rgb('111014'),(r-.86)*9)
  vals=mix(vals,rgb('08080b'),(1-sq(U/[.32,.225,.46][f])-sq(V/.86))*16)
  mesh('Iris',np.column_stack((x+.166*U,-.854+.075*r*r,.078+.128*V*(1-.30*U*U)+.026*s*U)),grid(28,121),vals,iris)
  for i in range(8):
   t=(i-3.5)/4
   spline([(s*.20,-1.015,-.381+.092*t),(s*.56,-1.003,-.371+.19*t),(s*1.02,-.906,-.42+.27*t),(s*(1.44-.15*t*t),-.71,-.55+.42*t)],.0041,wht if f!=1 else dark)
  spline([(0,-1.03,-.471),(s*.079,-1.058,-.502),(s*.208,-.983,-.481)],.012,spot)
 ball('Nose',(0,-1.187,-.251),(.131,.073,.078),nose if f!=1 else black)
 for s in [-1,1]:ball('Nostril',(s*.065,-1.244,-.267),(.019,.013,.012),spot)
 if f==0:ball('Freckle',(.024,-1.261,-.247),(.028,.009,.026),spot)
def point(o,target):o.rotation_euler=(Vector(target)-o.location).to_track_quat('-Z','Y').to_euler()
for pos,energy,size,c in [((-4,-5,5),670,4,(1,.92,.81)),((4,-4,1),340,3,(.68,.8,1)),((0,2,3),1080,4,(1,.8,.61))]:
 b.ops.object.light_add(type='AREA',location=pos);o=b.context.object;o.data.energy=energy;o.data.size=size;o.data.color=c;point(o,(0,0,0))
b.ops.object.camera_add(location=(0,-14,.48));sc.camera=b.context.object;point(sc.camera,(0,0,-.41));sc.camera.data.lens=54
sc.render.filepath=os.path.abspath('outputs/Atelier.png')
b.ops.wm.save_as_mainfile(filepath=os.path.abspath('outputs/GiantFM1-Cats.blend'))
b.ops.render.render(write_still=True)


