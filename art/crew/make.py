import numpy as np, math, json, pickle, subprocess,sys,os
from PIL import Image
from math import sin,cos,pi
os.chdir(os.path.dirname(os.path.abspath(__file__)))
os.makedirs('tmp',exist_ok=True);os.makedirs('renders',exist_ok=True)
palette=['#FF791E','#3987FF','#4DB967','#E82F42','#9953EE','#FFD22D','#16CBDB','#FF71C6']
from pathlib import Path
stage=Path('tmp/build')
stage.mkdir(exist_ok=True)
(stage/'palette.json').write_text(json.dumps(palette,indent=2))
materials=dict(team=('eeeeee',165,0),ink=('30374c',181,0),pants=('687694',203,0),sole=('171b2d',158,0),rubber=('343f50',97,0),slate=('708098',112,0),leather=('414352',142,0),elastic=('202336',178,0),nylon=('4b536c',165,0),black=('111524',75,0),glass=('299eb3',49,50),steel=('c4cbcb',99,196),gold=('ffbc26',123,0),cream=('f5e9cb',172,0))
parts_follow={};parts={}; patches=[]
def start(name,x,z,y=0):
 global part,o,current
 current=name;parts_follow[name]={}
 o=(x,y,z);part=parts[name]=[o,[],[],[]]
def signed(x,p):return math.copysign(abs(x)**p,x)
def loft(tag,m,rows,n=24,x=0,y=0,p=1,warp=None):
 # each horizontal pattern line specified by elevation, half-width, depth, forward and sideways translations
 grid=[]
 for i,row in enumerate(rows):
  z,a,b,*sh=row;dy,dx=(sh+[0,0])[:2];ring=[]
  for j in range(n):
   t=(2*j/n-1)*pi;u=x+dx+a*signed(sin(t),p);v=y+dy+b*signed(cos(t),p)
   ring.append((u,v,z) if not warp else warp(u,v,z,t,i))
  grid.append(ring)
 g=np.array(grid)
 return gridpatch(tag,m,g,caps=(0,-1),rows=rows,p=p)
def gridpatch(tag,m,g,weights=None,caps=(),rows=None,p=1,skip=None,levels=None):
 n=g.shape[1]
 offset=len(part[1])
 if weights is not None:
  parts_follow[current].update({offset+j:float(k) for j,k in enumerate(np.broadcast_to(weights,g.shape[:2]).flat)})
 def addpatch(points,faces,uv,w,h,key):
  # Bias density towards print, yoke and goggles, away from small
  # turning surfaces and mostly concealed end charts.
  weight={'body':1.56,'waist':1.22,'hood':1.32,'lens':1.48,'bib':1.16,'sleeve':1.07}.get(key,.55 if key.endswith('End') else .9)
  w*=weight;h*=weight
  offset=len(part[1]);part[1].extend(np.array(points,copy=True));part[2].extend([tuple(a+offset for a in face) for face in faces]);patches.append((w,h,key,m,part[3],uv))
 lengths=np.r_[0,np.cumsum(np.linalg.norm(np.diff(g,axis=0),axis=2).mean(1))]
 if levels is not None:lengths=lengths[-1]*np.asarray(levels)
 w=np.linalg.norm(np.roll(g,-1,1)-g,axis=2).sum(1).max()
 faces=[];uv=[]
 for i in range(len(g)-1):
  for j in range(n):
   if skip and skip(i,j):continue
   k=(j+1)%n;faces.append((i*n+j,i*n+k,i*n+k+n,i*n+j+n));uv.append([(s/n,1-lengths[r]/lengths[-1]) for s,r in [(j,i),(j+1,i),(j+1,i+1),(j,i+1)]])
 if tag=='lens':
  uv=[[(.5-g[k//n,k%n,0]/19,.5-(g[k//n,k%n,2]-169.9)/7.52) for k in face] for face in faces]
  w=27;lengths[-1]=11
 addpatch(g.reshape(-1,3),faces,uv,w,lengths[-1],tag)
 for i in caps:
  # Lay out both caps on the original cross section, before any spatial warp.
  a=g[i];dims=np.array(rows[i][1:3])*2
  coords=np.array([(.5+.5*signed(sin((2*j/n-1)*pi),p),.5+.5*signed(cos((2*j/n-1)*pi),p)) for j in range(n)])
  order=list(range(n)) if i else list(reversed(range(n)))
  if weights is not None:
   parts_follow[current].update({len(part[1])+j:float(k) for j,k in enumerate(np.broadcast_to(weights,g.shape[:2])[i])})
  addpatch(a,[order],[coords[order]],*dims,tag+'End')
 return g
def pad(tag,m,x,y,z,a,b,h,n=16,p=.4,warp=None):
 r=min(a,b,h)*.32
 loft(tag,m,[(z-h,a-r,b-r),(z-h+r,a,b),(z+h-r,a,b),(z+h,a-r,b-r)],n,x,y,p,warp)
def front(tag,m,x,y,z,rows,n=28,p=1,bend=0,nose=0):
 def curve(u,v,w,t,i):
  return x+u,y+w-bend*u*u,z-v+nose*math.exp(-.27*u*u)*max(v/4,0)
 loft(tag,m,rows,n,p=p,warp=curve)
def disc(tag,m,x,y,z,r,h=.6,n=20):
 front(tag,m,x,y,z,[(0,.92*r,.92*r),(.18*h,r,r),(.79*h,r,r),(h,.9*r,.9*r)],n)
exec(open('pattern.py',encoding='utf-8-sig').read())
start('Head',0,155)
loft('sock','nylon',[(155,4,5,3),(157,7,8,2),(162,8.6,10,1),(170,9.3,11),(178,9.3,10),(182,7,8),(184,3,4)],32)
pad('strap','elastic',0,-.6,170,9.85,11.2,2.12,36,.97)
front('rim','rubber',0,11,169.9,[(-3,9.5,3.9),(-2,10.45,4.74),(1.35,10.6,4.83),(2.05,10.32,4.57),(2.25,9.9,4.14)],40,.57,.047,1.85)
front('bezel','slate',0,13,169.9,[(-.45,9.93,4.17),(.56,9.86,4.09),(.75,9.59,3.79)],40,.56,.047,1.8)
front('lens','glass',0,13.5,169.9,[(0,9.5,3.76),(.38,9.47,3.74),(.69,9.19,3.52),(.85,8.6,3.28),(1,7.6,2.9),(1.14,5.3,2.18),(1.24,2.4,1.07),(1.25,.4,.2)],44,.59,.047,1.78)
for s in [-1,1]:
 pad('clasp','nylon',s*9.72,5.4,170,1.04,2.25,2.65,16,.56)
 pad('tab','gold',s*10.7,5.2,170,.23,.68,1.67,12,.48)
loft('mask','slate',[(156.8,3.4,3,6.8),(157.7,5.1,4.2,7.4),(158.9,6.41,4.95,7.54),
 (160.2,7.25,5.44,7.6),(162.42,8.26,6.36,7.44),(164,8.55,6.7,7.3),
 (165,8.4,6.76,7.24),(166,7.84,6.6,7.25),(167.9,3.2,3.7,10.3),(169,1.8,2.1,11.25)],32,p=.86)
exec(open('filters.py',encoding='utf-8-sig').read())
for s,side in [(1,'L'),(-1,'R')]:
 x=9.5*s
 start('Foot'+side,x,10)
 def toe(u,v,z,t,i):return u+.065*s*v,v,z+max(v-14,0)**2*.034
 exec(open('sneaker.py',encoding='utf-8-sig').read())
 loft('shoe','nylon',[(4,7.4,14.95,5),(5.8,7.36,14.92,5),(7.5,7.16,14.45,4.8),(8.8,6.82,13.3,4.2),(9.71,6.56,11,2.3),(11.86,6.5,8.36,.33),(12.88,6.76,7.89),(13.91,6.86,7.72),(14.67,6.71,7.47),(15.43,6.13,6.62),(16.05,4.4,4.83)],32,x,p=.76,warp=toe)
 pad('tongue','ink',x,10.5,10.28,4.56,4.45,.59,20,.55,lambda u,v,z,t,i:(u+.065*s*v,v,z-.51*(v-10.5)))
 pad('ankle','ink',x,0,14.31,7.16,8.09,1.59,24,.86)
 pad('heel','ink',x,-8.6,7.6,4.4,1.36,3.6,16,.72)
 pad('pulltab','team',x,-9.71,10.36,1.51,.56,3.16,12,.55)
 pad('trim','cream',x,-10.21,10.56,1.12,.19,.41,12,.52)
def pack(scale):
 x=y=row=0;out=[]
 for w,h,key,m,d,uv in sorted(patches,key=lambda a:-a[1]):
  W=max(4,int(w*scale));H=max(4,int(h*scale))
  if x+W+12>2048:x=0;y+=row;row=0
  if y+H+12>2048 or W>2036:return
  out.append((x+6,y+6,W,H,key,m,d,uv));x+=W+12;row=max(row,H+12)
 return out
scale=12
while not (packed:=pack(scale)):scale-=.1
maps=[np.zeros((2048,2048,3),np.uint8) for _ in range(4)]
maps[2][:]=[128,128,255]
exec(open('finish.py',encoding='utf-8-sig').read())
# Independent rectangular charts with six pixels of dilation on all sides.
used=np.zeros((2048,2048),dtype=bool)
for x,y,w,h,key,m,d,uv in packed:
 rect=used[y-6:y+h+6,x-6:x+w+6]
 assert not rect.any()
 rect[:]=True
 a=np.vstack(uv)
 assert a.min()>=-1e-6 and a.max()<=1.000001,key
 if key=='lens':
  faces=np.asarray(uv)
  for i,j,k in [(0,1,2),(0,2,3),(0,1,3),(1,2,3)]:
   area=np.linalg.det(faces[:,[i,j]]-faces[:,k,None])
   assert (area>0).all() or (area<0).all(),(key,area.min(),area.max())
 owner=next(k for k,v in parts.items() if v[3] is d)
 for atlas,patch in zip(maps,paint(w,h,key,m,owner)):
  if key.endswith('End') and atlas is maps[0]:
   expected=np.frombuffer(bytes.fromhex(materials[m][0]),dtype=np.uint8)
   if key in ('seatEnd','thighEnd'):expected=expected*.846*(.59+.41*.84)
   if m!='glass':assert np.allclose(patch.mean((0,1)),expected,atol=3),(key,patch.mean((0,1)),expected)
  atlas[y-6:y+h+6,x-6:x+w+6]=np.pad(patch,((6,6),(6,6),(0,0)),mode='edge')
for i,(w,h,key,m,d,uv) in enumerate(patches):
 x,y,W,H=next(a[:4] for a in packed if a[-1] is uv)
 for face in uv:d.extend([((x+.5+u*(W-1))/2048,1-(y+.5+v*(H-1))/2048) for u,v in face])
for a,name in zip(maps,['basecolor','orm','normal','tint']):Image.fromarray(a if name!='tint' else a[:,:,0]).save(stage/('crew_'+name+'.png'),compress_level=2)
print('px/cm',scale,'triangles',sum(len(face)-2 for p in parts.values() for face in p[2]))
pickle.dump((parts,parts_follow),open(stage/'model','wb'),protocol=4)
subprocess.run([os.environ.get('BLENDER',r'E:\Programs\Blender\blender.exe'),'-b','--factory-startup','--python-exit-code','1','-P',os.path.abspath('export.py')],cwd=stage,check=True,
               env=dict(os.environ,CREW_BUILD='1'))
subprocess.run([sys.executable,os.path.abspath('verify.py')],cwd=stage,check=True)
# Keep the previous set live through the bake, export and validation.
# Replace siblings on the same volume in one tight pass, GLB last.
names=['crew_'+k+'.png' for k in ('basecolor','normal','orm','tint')]+['palette.json','crew.glb']
for name in names:os.replace(stage/name,name)
