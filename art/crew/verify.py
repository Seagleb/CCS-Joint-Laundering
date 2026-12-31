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
origins['Hood']=origins['Head'];origins['Waist']=origins['Hips']
for s,sign in [('L',1),('R',-1)]:
 origins['Sleeve'+s]=(.191*sign,1.46,.007)
 for key,z in [('Thigh',.88),('Foot',.1)]:origins[key+s]=(.095*sign,z,0)
assert len(a['nodes'])==11 and set(origins)=={n['name'] for n in a['nodes']}
count=bad=0
data={}
for node in a['nodes']:
 name=node['name'];assert np.allclose(origins[name],node['translation']) and not {'scale','matrix','rotation','children'}.intersection(node)
 p,=a['meshes'][node['mesh']]['primitives']
 assert p['material']==0
 v,n,t,uv=[arr(p['attributes'][key]) for key in ('POSITION','NORMAL','TANGENT','TEXCOORD_0')]
 assert np.isfinite(np.column_stack((v,n,t,uv))).all() and uv.min()>=0 and uv.max()<=1
 f=arr(p['indices']).reshape(-1,3);count+=len(f)
 xyz=v+node['translation']
 assert xyz[:,1].min()>=-1e-6 and xyz[:,1].max()<=1.93
 follow=arr(p['attributes']['TEXCOORD_1'])[:,0] if 'TEXCOORD_1' in p['attributes'] else None
 if name.startswith(('Sleeve','Thigh','Hood','Waist')):
  assert follow is not None and follow.min()==0 and follow.max()==1 and len(v)<=2500
 data[name]=(xyz*100,n,f,follow)
 if name.startswith('Foot'):assert abs(xyz[:,1].min())<1e-6
 delta=uv[f[:,1:]]-uv[f[:,0,None]]
 det=np.linalg.det(delta)
 tri=v[f];area=np.linalg.norm(np.cross(tri[:,1]-tri[:,0],tri[:,2]-tri[:,0]),axis=1)
 nd=sum(abs(det)<1e-13);ng=sum(area<1e-12)
 nt=sum(abs(np.linalg.norm(t[:,:3],axis=1)-1)>.001)
 print(name,len(f),len(v),'degenerate uv / faces / bad tangents',nd,ng,nt)
 bad+=nd+ng+nt
print(count,'triangles. Issues',bad)
assert count<=36000 and bad==0


from scipy.spatial import cKDTree
from scipy.spatial.transform import Rotation
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
def largest_surface(edge,size):
 graph=coo_matrix((np.ones(len(edge)),edge.T),shape=(size,size))
 _,group=connected_components(graph,directed=False)
 return group==np.bincount(group).argmax()

for name,(pos,n,f,w) in data.items():
 if w is None:continue
 parent='Hips' if name.startswith('Thigh') else 'Torso'
 target,ns,faces,_=data[parent]
 edge=np.flatnonzero(w==0)
 dist,matches=cKDTree(target).query(pos[edge])
 error=np.linalg.norm(n[edge]-ns[matches],axis=1)
 print(name,'seam corners, worst mm / normal delta',len(edge),round(max(dist)*10,6),round(max(error),6))
 assert max(dist)<.0001 and max(error)<.001
 # Compare boundary segments too, including the duplicated atlas cut.
 a0,b0=f.ravel(),np.roll(f,1,axis=1).ravel()
 seg=(w[a0]==0)&(w[b0]==0)
 a0,b0=a0[seg],b0[seg]
 assert len(a0)=={'Hood':48,'Waist':48,'Sleeve':32,'Thigh':28}[name.rstrip('LR')]
 ea,eb=faces.ravel(),np.roll(faces,1,axis=1).ravel()
 for i,j in zip(a0,b0):
  hit=np.linalg.norm(target[ea]-pos[i],axis=1)<.0001
  assert np.min(np.linalg.norm(target[eb[hit]]-pos[j],axis=1))<.0001
 pivot=np.array(origins[name])*100
 angles={'Hood':[-55,55],'Waist':[-2,29],'Sleeve':[-35,35,80],'Thigh':[-40,110]}[name.rstrip('LR')]
 for pitch in angles:
  for roll in ([-5,5] if name=='Hood' else [-2,2] if name=='Waist' else [-10,9,13,30] if name.startswith('Sleeve') else [0]):
   for twist in ([-8,8] if name=='Waist' else [0]):
    rot=Rotation.from_euler('xzy',[pitch,roll,twist],degrees=True).as_rotvec()
    posed=Rotation.from_rotvec(rot*w[:,None]).apply(pos-pivot)+pivot
    assert np.max(np.linalg.norm(posed[edge]-target[matches],axis=1))<.0001
 if name.startswith(('Sleeve','Thigh')):
  sleeve=name.startswith('Sleeve')
  depth=pivot[1]-pos[:,1]
  assert (w[depth>=(20 if sleeve else 27)]==1).all()
  middle,reach,gap=(30.3,10,1.5) if sleeve else (40,13,2)
  run=depth[f]
  span=run[(run.min(1)<middle+reach-.0001)&(run.max(1)>middle-reach+.0001)]
  assert np.ptp(span,axis=1).max()<gap+.0001
  if sleeve:
   tri=(pos-pivot)[f]
   low,high=tri.reshape(-1,3),np.roll(tri,1,axis=1).reshape(-1,3)
   def radius(d):
    mask=(low[:,1]<=-d)&(high[:,1]>-d)
    p=low[mask];delta=high[mask]-p
    section=p+delta*((-d-p[:,1])/delta[:,1])[:,None]
    assert len(section)>=32
    return np.linalg.norm(section[:,[0,2]],axis=1).min()*np.cos(np.pi/32)
   r=min(radius(d) for d in np.linspace(47,49,41))
   print(name,'rim, upper wrist, cuff inside cm',np.round([r,radius(51),radius(53.95)],3))
   assert r>=5.9 and radius(51)>4.8 and 4.4<=radius(53.95)<=4.6
   assert max(depth)-49>=4
   # Inspect full cross sections, including the asymmetric drape.
   means=[]
   for level in (14.6,25.3,30.3,37.8,47.0):
    section=(low[:,1]<=-level)&(high[:,1]>-level)
    base=low[section]
    delta=high[section]-base
    hits=base+delta*((-level-base[:,1])/delta[:,1])[:,None]
    means.append(np.linalg.norm(hits[:,[0,2]],axis=1).mean())
   print(name,'mean section radii cm',np.round(means,2))
   assert np.allclose(means,[7.4,6.7,6.4,6.2,7],atol=.48)

# Include edge crossings at the top and bottom of the carrying envelope.
for name in ('Torso','Waist','Hips'):
 pos,_,f,_=data[name]
 points=[pos[(pos[:,1]>=90)&(pos[:,1]<=135)]]
 edges=pos[f]
 a0=edges.reshape(-1,3);b0=np.roll(edges,1,axis=1).reshape(-1,3)
 for z in [90,135]:
  mask=(a0[:,1]<z)&(b0[:,1]>=z)
  start=a0[mask];span=b0[mask]-start
  points.append(start+span*((z-start[:,1])/span[:,1])[:,None])
 points=np.vstack(points)
 print(name,'side, rear, front cm',np.round([abs(points[:,0]).max(),points[:,2].min(),points[:,2].max()],3))
 assert abs(points[:,0]).max()<=19.0001 and points[:,2].min()>=-17.0001 and points[:,2].max()<=18.0001

# Across each flexion zone, every edge has two incident triangles.
# Weld duplicated UV chart borders in position space. An open edge,
# detached end cap or divergent Follow value fails independently.
for name,(pos,n,f,w) in data.items():
 if w is None:continue
 _,ids=np.unique(pos,axis=0,return_inverse=True)
 ids=ids.reshape(-1)
 low=np.full(len(pos),2.);high=np.full(len(pos),-1.)
 np.minimum.at(low,ids,w);np.maximum.at(high,ids,w)
 assert (high-low).max()<1e-6
 ix=ids[f]
 edges=np.stack((ix,np.roll(ix,1,axis=1)),axis=2).reshape(-1,2)
 edge,counts=np.unique(np.sort(edges,axis=1),axis=0,return_counts=True)
 if name.startswith(('Thigh','Sleeve')):
  height=np.zeros(len(pos));height[ids]=pos[:,1]
  center,reach=(48,13) if name.startswith('Thigh') else (115.7,10)
  area=height[edge]
  within=(area.min(1)<center+reach)&(area.max(1)>center-reach)
  assert (counts[within]==2).all() and within.sum()>900
  print(name,'continuous bend edges',within.sum())
 if name=='Waist':assert (w[pos[:,1]<96]==1).all()
 if name=='Hood':
  extent=pos[:,2].min(),pos[:,2].max()
  print('Hood back and brow cm',np.round(extent,2))
  assert np.allclose(extent,[-14.5,15.6],atol=.4)
  rear=pos[:,2]<-4
  assert (w[(pos[:,1]>167)&~rear]==1).all() and (w[pos[:,1]>181]==1).all()
  assert (w[(pos[:,2]>12)&(pos[:,1]>162)]==1).all()
# Separate the continuous leg from all detached UV islands by
# welding positions. Every piece of the kit has rigid thigh motion.
for name in ('ThighL','ThighR'):
 pos,_,f,w=data[name]
 points,ix=np.unique(pos,axis=0,return_inverse=True)
 tri=ix.reshape(-1)[f]
 edges=np.stack((tri,np.roll(tri,1,axis=1)),axis=2).reshape(-1,2)
 kit=~largest_surface(edges,len(points))[ix.reshape(-1)]
 # Both panels meet on the centre line at the back of the seat.
 rise=pos[(w==0)&(abs(pos[:,0])<.01)]
 assert len(rise)>=6 and rise[:,2].min()<-11.5, name
 assert kit.sum()>200 and (w[kit]==1).all()
 limits=pos[kit,1].min(),pos[kit,1].max()
 print(name,'rigid kit range cm',np.round(limits,3))
 assert 61<limits[0]<62 and 70<limits[1]<73.7
 face=pos[f[kit[f].all(1)]]
 assert np.max(np.linalg.norm(face-np.roll(face,1,axis=1),axis=2))<15

# A welded edge stays closed at every sample of a circular flex and
# forearm twist, including the duplicated UV border. Angles are relative
# to the previous joint. This is a continuity test, not a collision solver.
for name,(pos,n,f,w) in data.items():
 if not name.startswith(('Thigh','Sleeve')):continue
 sleeve=name.startswith('Sleeve')
 pivot=np.array(origins[name])*100
 center,reach=(30.3,10.) if sleeve else (40.,13.)
 local=pos-pivot
 depth=-local[:,1]
 _,first,ids=np.unique(pos,axis=0,return_inverse=True,return_index=True)
 ids=ids.reshape(-1)
 for bend in ([15,35,70,90,110] if sleeve else [0,35,70,105,140]):
  for twist in ([-45,0,45] if sleeve else [0]):
   a=np.radians(twist)*np.clip((depth-center)/20,0,1)
   x=local[:,0]*np.cos(a)-local[:,2]*np.sin(a)
   y=local[:,2]*np.cos(a)+local[:,0]*np.sin(a)
   t=np.clip(depth-center+reach,0,2*reach)
   k=np.radians(bend)*(1 if sleeve else -1)/(2*reach)
   angle=k*t
   forward=(1-np.cos(angle))/k if k else 0.
   down=np.sin(angle)/k if k else t
   free=depth-center+reach-t
   xyz=np.c_[x,forward+free*np.sin(angle)+y*np.cos(angle),
             down+free*np.cos(angle)-y*np.sin(angle)]
   assert np.max(abs(xyz-xyz[first[ids]]))<1e-6
# At each ankle angle the shoe top must still reach inside the leg.
for side in 'LR':
 foot,_,_,_=data['Foot'+side]
 leg,_,_,_=data['Thigh'+side]
 pivot=np.array(origins['Foot'+side])*100
 # A continuous sole reaches the floor on both sides of the shoe.
 contact=foot[foot[:,1]<.01]-pivot
 assert np.ptp(contact[:,0])>13 and np.ptp(contact[:,2])>20
 top=foot[foot[:,1]>15.99]-pivot
 rim=leg[leg[:,1]<14.1]-pivot
 radius=np.linalg.norm(rim[:,[0,2]],axis=1).min()
 for ankle in np.arange(-26,21):
  turned=Rotation.from_euler('x',ankle,degrees=True).apply(top)
  inside=np.linalg.norm(turned[:,[0,2]],axis=1)<radius
  assert inside.any() and turned[inside,1].max()>rim[:,1].max()
print('Verified',count,'triangles and',sum(len(d[0]) for d in data.values()),'corners')

