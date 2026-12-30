"""Check the actual packed GLB and PNG handoff."""
import json,struct,io
from PIL import Image
import numpy as np
with open('crew.glb','rb') as f:
 magic,version,size,n,j=struct.unpack('<4sIIII',f.read(20))
 assert (magic,version)==(b'glTF',2)
 a=json.loads(f.read(n));length,kind=struct.unpack('<II',f.read(8));buf=f.read(length)
 assert f.tell()==size
def view(i):
 v=a['bufferViews'][i];k=v.get('byteOffset',0)
 return buf[k:k+v['byteLength']]
def arr(i):
 ac=a['accessors'][i];d={5126:'<f4',5125:'<u4',5123:'<u2'}[ac['componentType']]
 return np.frombuffer(view(ac['bufferView']),d,offset=ac.get('byteOffset',0)).reshape(ac['count'],-1)
mat,=a['materials'];assert mat['name']=='Crew'
pbr=mat['pbrMetallicRoughness']
assert mat['occlusionTexture']==pbr['metallicRoughnessTexture']
for name,ref in [('basecolor',pbr['baseColorTexture']),('orm',mat['occlusionTexture']),('normal',mat['normalTexture']),('tint',None)]:
 original=Image.open('crew_'+name+'.png')
 assert original.size==(2048,2048)
 if ref:
  embedded=Image.open(io.BytesIO(view(a['images'][a['textures'][ref['index']]['source']]['bufferView'])))
  assert np.array_equal(np.array(original.convert('RGB')),np.array(embedded.convert('RGB'))),name
assert len(json.load(open('palette.json')))==8
origins={'Hips':(0,1.025,0),'Torso':(0,.92,0),'Head':(0,1.55,0)}
for s,sign in [('L',1),('R',-1)]:
 origins['Sleeve'+s]=(.191*sign,1.46,.007)
 for key,z in [('Thigh',.88),('Shin',.48),('Foot',.1)]:origins[key+s]=(.095*sign,z,0)
assert len(a['nodes'])==11 and set(origins)=={n['name'] for n in a['nodes']}
from scipy.spatial.transform import Rotation
def belt_clearance(xyz,f):
 # Work in centimetres with +Y up and +Z forward, just as exported.
 # Intersect every crossing mesh edge with the actual 32-sided top rim.
 hip=np.array(origins['Hips'])*100
 q=xyz*100-hip
 faces=f[(q[f,1].min(1)<12)]
 edges=np.unique(np.sort(np.c_[faces.ravel(),np.roll(faces,1,1).ravel()],1),axis=0)
 t=np.arange(32)*np.pi/16
 ring=np.column_stack([np.sin(t),np.cos(t)])
 ring=np.sign(ring)*abs(ring)**.81*[15.68,12.8]+[0,.42]
 d=np.roll(ring,-1,0)-ring
 norm=np.column_stack([-d[:,1],d[:,0]])/np.linalg.norm(d,axis=1)[:,None]
 bound=(ring*norm).sum(1)
 worst=(-1000,)
 for pitch in range(-2,30):
  for roll in (-2,0,2):
   for twist in (-8,0,8):
    pts=Rotation.from_euler('xzy',[pitch,-roll,twist],degrees=True).apply(q)
    a,b=pts[edges].transpose(1,0,2)
    use=(a[:,1]>.9)!=(b[:,1]>.9)
    a=a[use];d=b[use]-a
    outline=a+d*((.9-a[:,1])/d[:,1])[:,None]
    assert len(outline)>40
    gaps=outline[:,[0,2]]@norm.T-bound
    i,j=np.unravel_index(gaps.argmax(),gaps.shape)
    worst=max(worst,(gaps[i,j],pitch,roll,twist,*outline[i]))
 print('Belt minimum margin cm and pose',np.round((-worst[0],*worst[1:4]),3))
 return worst[0]

count=0;bad=0
for node in a['nodes']:
 name=node['name'];assert np.allclose(origins[name],node['translation']) and not {'scale','matrix','rotation','children'}.intersection(node)
 p,=a['meshes'][node['mesh']]['primitives']
 assert p['material']==0
 v,n,t,uv=[arr(p['attributes'][key]) for key in ('POSITION','NORMAL','TANGENT','TEXCOORD_0')]
 assert np.isfinite(np.column_stack((v,n,t,uv))).all() and uv.min()>=0 and uv.max()<=1
 f=arr(p['indices']).reshape(-1,3);count+=len(f)
 xyz=v+node['translation']
 assert xyz[:,1].min()>=-1e-6 and xyz[:,1].max()<=1.93
 if name.startswith('Sleeve'):
  # Sample the actual inner wall segments and allow for the
  # chord between adjacent samples. This catches any lining breakthrough.
  tri=v[f]*100
  lo=tri.reshape(-1,3);hi=np.roll(tri,1,axis=1).reshape(-1,3)
  assert 17 < -v[:,1].min()*100 < 19
  def wall_radius(depth):
   use=(lo[:,1]<-depth)&(hi[:,1]>=-depth)
   a0=lo[use];d0=hi[use]-a0
   pts=a0+((-depth-a0[:,1])/d0[:,1])[:,None]*d0
   assert len(pts)>=64
   # Conservative allowance for a chord of the 32-sided inner ring.
   return np.linalg.norm(pts[:,[0,2]],axis=1).min()*np.cos(np.pi/32)
  clear=[wall_radius(depth) for depth in np.linspace(9,15,61)]
  opening=wall_radius(18)
  print(name,'radius at 13 / 18 cm',round(wall_radius(13),3),round(opening,3))
  assert opening>=6.9
  print(name,'conservative wall radius cm',round(min(clear),3))
  assert min(clear)>=8.6
 if name.startswith('Thigh'):
  sign=1 if name.endswith('L') else -1
  outside=sign*xyz[(xyz[:,1]>.64)&(xyz[:,1]<.77),0]
  assert outside.min()>=-.005 and outside.max()>.20
 if name.startswith('Foot'):assert abs(xyz[:,1].min())<1e-6
 if name=='Torso':assert belt_clearance(xyz,f)<0
 if name in ('Torso','Hips'):
  # Also measure where triangles cross the boundary planes.
  points=[xyz[(xyz[:,1]>=.95)&(xyz[:,1]<=1.4)]]
  e=xyz[f].reshape(-1,3);q=xyz[np.roll(f,1,1)].reshape(-1,3)
  for z in [.95,1.4]:
   k=(e[:,1]<z)&(q[:,1]>=z);s=e[k];d=q[k]-s
   points.append(s+d*((z-s[:,1])/d[:,1])[:,None])
  r=np.vstack(points)
  print(name,'extrema in cm',r.min(0)*100,r.max(0)*100)
  bad+=int((abs(r[:,0])>.17501).sum()+(r[:,2]>.17001).sum()+(r[:,2]<-.16001).sum())
 delta=uv[f[:,1:]]-uv[f[:,0,None]]
 det=np.linalg.det(delta)
 tri=v[f];area=np.linalg.norm(np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]),axis=1)
 nd=sum(abs(det)<1e-13);ng=sum(area<1e-12)
 nt=sum(abs(np.linalg.norm(t[:,:3],axis=1)-1)>.001)
 print(name,len(f),'degenerate uv / faces / bad tangents',nd,ng,nt)
 bad+=nd+ng+nt
print(count,'triangles. Issues',bad)
assert count<=30000 and bad==0


# Compare the interpolated normals at actual edge/triangle crossings
# along both upper armholes. The interval excludes the inside facing.
def surface(name):
 node=next(k for k in a['nodes'] if k['name']==name)
 prim=a['meshes'][node['mesh']]['primitives'][0]
 v=arr(prim['attributes']['POSITION'])+node['translation']
 n=arr(prim['attributes']['NORMAL'])
 f=arr(prim['indices']).reshape(-1,3)
 f=f[(v[f,1].max(1)>1.39)&(abs(v[f,0]).max(1)>.128)]
 return v,n,f
def jump(aa,bb):
 v,n,f=aa
 u,m,g=bb
 edges=np.unique(np.sort(np.c_[f.ravel(),np.roll(f,1,axis=1).ravel()],axis=1),axis=0)
 low=u[g].min(1);high=u[g].max(1)
 for i,j in edges:
  p,q=v[[i,j]]
  hit=g[((low<=np.maximum(p,q))&(high>=np.minimum(p,q))).all(1)]
  if not len(hit):continue
  o=u[hit[:,0]]
  lhs=np.stack((u[hit[:,1]]-o,u[hit[:,2]]-o,np.broadcast_to(p-q,o.shape)),2)
  good=abs(np.linalg.det(lhs))>1e-11
  for (r,s,t),tri in zip(np.linalg.solve(lhs[good],(p-o)[good,:,None])[:,:,0],hit[good]):
   if r<0 or s<0 or r+s>1 or not 0<=t<=1:continue
   x,y,z=p+(q-p)*t
   if y<1.39 or abs(x)<.135:continue
   n1=n[i]*(1-t)+n[j]*t
   n2=np.array([1-r-s,r,s])@m[tri]
   yield np.degrees(np.arccos(np.clip(n1@n2/np.linalg.norm(n1)/np.linalg.norm(n2),-1,1)))

chest=surface('Torso')
for side in ['SleeveL','SleeveR']:
 arm=surface(side)
 jumps=[*jump(chest,arm),*jump(arm,chest)]
 print(side,'rest seam angles in degrees, median / max',np.percentile(jumps,[50,100]).round(2))
 assert len(jumps)>60 and max(jumps)<3
