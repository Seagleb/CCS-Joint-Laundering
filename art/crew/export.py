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
parts,weights=pickle.load(open('model' if building else 'tmp/build/model','rb'))
for name,(o,v,f,uv) in parts.items():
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

 if weights[name]:
  layer=mesh.uv_layers.new(name="Follow")
  for i,l in enumerate(mesh.loops):layer.data[i].uv=(weights[name].get(l.vertex_index,1),0)
  mesh.uv_layers.active_index=0
# Use identical corner normals on the two halves of each sewn edge.
from mathutils import Vector
from collections import defaultdict
shared=defaultdict(list)
for obj in bpy.context.scene.objects:
 for v in obj.data.vertices:
  key=tuple(round(float(a),5) for a in parts[obj.name][1][v.index])
  shared[key].append((obj.name,v.index,v.normal.copy()))
updates={}
for group in shared.values():
 if len({name for name,i,n in group})<2:continue
 normal=sum((n for name,i,n in group),Vector()).normalized()
 if any((n-normal).length<.006 for name,i,n in group):
  normal=(normal+normal.orthogonal().normalized()*.009).normalized()
 for name,i,n in group:
  if name not in updates:updates[name]=[Vector() for _ in bpy.data.objects[name].data.vertices]
  updates[name][i]=normal
for name,ns in updates.items():
 mesh=bpy.data.objects[name].data
 mesh.normals_split_custom_set_from_vertices(ns)
 mesh.update()
if building:
 bpy.ops.export_scene.gltf(filepath=os.path.abspath('crew.glb'),export_format='GLB',export_tangents=True,export_normals=True,export_image_format='AUTO',export_yup=True)

elif os.getenv('CREW_RENDER'):
 n=m.node_tree.nodes
 exec(open('preview.py',encoding='utf-8-sig').read())

