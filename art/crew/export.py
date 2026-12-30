import bpy,os,pickle
root=os.path.dirname(os.path.abspath(__file__))
building=os.getenv('CREW_BUILD')
if not building:os.chdir(root)
bpy.ops.wm.read_factory_settings(use_empty=True)
m=bpy.data.materials.new('Crew');m.use_nodes=True
n=m.node_tree.nodes;link=m.node_tree.links.new
p=n.get('Principled BSDF')
def tex(key):
 a=n.new('ShaderNodeTexImage');a.image=bpy.data.images.load(os.path.abspath('crew_'+key+'.png'))
 if key!='basecolor':a.image.colorspace_settings.name='Non-Color'
 return a.outputs[0]
link(tex('basecolor'),p.inputs['Base Color'])
sep=n.new('ShaderNodeSeparateColor');link(tex('orm'),sep.inputs[0])
group=bpy.data.node_groups.new('glTF Material Output','ShaderNodeTree')
group.interface.new_socket(name='Occlusion',in_out='INPUT',socket_type='NodeSocketFloat')
gr=n.new('ShaderNodeGroup');gr.node_tree=group
link(sep.outputs[0],gr.inputs[0]);link(sep.outputs[1],p.inputs['Roughness']);link(sep.outputs[2],p.inputs['Metallic'])
nm=n.new('ShaderNodeNormalMap');link(tex('normal'),nm.inputs['Color']);link(nm.outputs[0],p.inputs['Normal'])
for name,(o,v,f,uv) in pickle.load(open('model' if building else 'tmp/build/model','rb')).items():
 mesh=bpy.data.meshes.new(name)
 mesh.from_pydata([((x-o[0])/100,-(y-o[1])/100,(z-o[2])/100) for x,y,z in v],[],f)
 obj=bpy.data.objects.new(name,mesh);bpy.context.collection.objects.link(obj);obj.location=(o[0]/100,-o[1]/100,o[2]/100)
 mesh.materials.append(m)
 layer=mesh.uv_layers.new()
 for i,coord in enumerate(uv):layer.data[i].uv=coord
 for poly in mesh.polygons:poly.use_smooth=len(poly.vertices)==4
 import bmesh
 bm=bmesh.new();bm.from_mesh(mesh);bmesh.ops.triangulate(bm,faces=list(bm.faces));bm.to_mesh(mesh);bm.free()
 mesh.update()
def sewn_shoulders():
 # Sample both sides of the actual intersection curve. Give the two
 # independent meshes a common shading field along that curve, easing
 # back to their geometric normals away from the stitching.
 from mathutils import Vector
 from mathutils.bvhtree import BVHTree
 from mathutils.geometry import barycentric_transform
 import math
 surfaces=[]
 for key,first,end in [('Torso',0,24*56),('SleeveL',9*32,23*32),('SleeveR',9*32,23*32)]:
  ob=bpy.data.objects[key]
  me=ob.data
  points=[v.co+ob.location for v in me.vertices]
  normals=[v.normal.copy() for v in me.vertices]
  faces=[tuple(f.vertices) for f in me.polygons if all(first<=k<end for k in f.vertices)]
  tree=BVHTree.FromPolygons(points,faces,all_triangles=True)
  surfaces.append((me,points,normals,faces,tree,range(first,end)))
 samples=[]
 for sleeve in surfaces[1:]:
  for source,target in [(sleeve,surfaces[0]),(surfaces[0],sleeve)]:
   _,pts,ns,faces,_,_=source
   _,other,on,of,tree,_=target
   edges=sorted({tuple(sorted((a,b))) for f in faces for a,b in zip(f,f[1:]+f[:1])})
   for a,b in edges:
    if max(pts[a].z,pts[b].z)<1.35:continue
    d=pts[b]-pts[a]
    point,_,idx,dist=tree.ray_cast(pts[a],d.normalized(),d.length)
    if idx is None or point.z<1.327:continue
    n1=ns[a].lerp(ns[b],dist/d.length).normalized()
    n2=barycentric_transform(point,*[other[j] for j in of[idx]],*[on[j] for j in of[idx]]).normalized()
    if n1.dot(n2)>-.43:samples.append((point,(n1+n2).normalized()))
 assert len(samples)>60,len(samples)
 for me,points,normals,_,_,indices in surfaces:
  result=[Vector() for _ in normals]
  for j in indices:
   q=points[j]
   if q.z<1.321 or abs(q.x)<.095:continue
   near=[((q-pt).length_squared,nrm) for pt,nrm in samples if (q-pt).length_squared<.06**2]
   if not near:continue
   common=sum((nrm*math.exp(-d/.023**2) for d,nrm in near),Vector()).normalized()
   distance=math.sqrt(min(d for d,_ in near))
   ease=min(1,max(0,(.058-distance)/.044))
   influence=ease*ease*(3-2*ease)*min(1,max(0,(q.z-1.321)/.046))
   if common.dot(normals[j])>.12:
    result[j]=normals[j].lerp(common,influence).normalized()
  me.normals_split_custom_set_from_vertices(result)
  me.update()
sewn_shoulders()
if building:
 bpy.ops.export_scene.gltf(filepath=os.path.abspath('crew.glb'),export_format='GLB',export_tangents=True,export_normals=True,export_image_format='AUTO',export_yup=True)

if not building and (os.environ.get('CREW_RENDER') or os.environ.get('CREW_BENDS')):exec(open('preview.py',encoding='utf-8-sig').read())
