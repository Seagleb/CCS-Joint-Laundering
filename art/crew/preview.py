# Approximate joint study with the game gloves omitted.
from mathutils import Matrix as M,Vector as V
from math import radians as rad
import json,sys
sc=bpy.context.scene;sc.render.engine='CYCLES';sc.cycles.samples=3;sc.cycles.max_bounces=2;sc.cycles.use_denoising=True
sc.render.resolution_percentage=100
sc.view_settings.view_transform='AgX';sc.view_settings.look='AgX - Medium High Contrast'
sc.world=bpy.data.worlds.new("Cool loft");sc.world.color=(.28,.36,.64)
sc.view_settings.exposure=.0
models=list(sc.objects);orig={a.name:a.location.copy() for a in models}
for a in models:a.hide_render=True
def color(s):return tuple((c/255)**2.2 for c in bytes.fromhex(s.strip('#')))+(1,)
mix=n.new('ShaderNodeMixRGB');mix.blend_type='MULTIPLY'
link(p.inputs[0].links[0].from_socket,mix.inputs[1]);link(tex('tint'),mix.inputs[0]);link(mix.outputs[0],p.inputs[0])
colors=json.load(open('palette.json'));mats=[];team=[]
def plain(s):
 mat=bpy.data.materials.new('gauge');mat.diffuse_color=color(s);mat.use_nodes=True;mat.node_tree.nodes.get("Principled BSDF").inputs[0].default_value=color(s);return mat
for s in colors:
 a=m.copy();a.node_tree.nodes[mix.name].inputs[2].default_value=color(s);mats.append(a);team.append(plain(s))
dark=plain('232637');blue=plain('2666ce')
bpy.ops.mesh.primitive_plane_add(size=200);floor=bpy.context.object;floor.data.materials.append(plain('757180'))
def point(obj,loc,at):
 obj.location=loc;obj.rotation_euler=(V(at)-V(loc)).to_track_quat('-Z','Y').to_euler()
for loc,col,power,size in [((-3,-4,5),(1,.76,.51),300,4),((3,2,4),(.51,.72,1),360,3)]:
 bpy.ops.object.light_add(type='AREA');l=bpy.context.object;point(l,loc,(0,0,1));l.data.energy=power;l.data.color=col;l.data.shape='DISK';l.data.size=size
bpy.ops.object.camera_add();cam=sc.camera=bpy.context.object
T=M.Translation
def R(d,a='X'):return M.Rotation(rad(d),4,a)
def pivot(o,angle):return T(o)@R(angle)@T(-o)
from math import sin,cos
def curve(point,axis,span,degrees):
 # Rotate the normal section about the tangent of a circular centreline.
 x,y,z=point
 depth=-z
 distance=max(0,min(2*span,depth-axis+span))
 k=rad(degrees)/(2*span)
 theta=k*distance
 forward=(1-cos(theta))/k if k else 0.
 down=sin(theta)/k if k else distance
 free=depth-axis+span-distance
 return V((x,y*cos(theta)-forward-free*sin(theta),-axis+span-down-free*cos(theta)-y*sin(theta)))
def study(x,yaw,slot,lean,nod,reach,elbow,thigh,knee,ankle):
 hip=orig['Hips']
 chest=pivot(hip,lean)
 placed=[]
 for o in models:
  ob=o.copy();ob.data=o.data.copy()
  bpy.context.collection.objects.link(ob)
  ob.hide_render=False
  ob.material_slots[0].link='OBJECT'
  ob.material_slots[0].material=mats[slot]
  key=o.name
  origin=orig[key]
  side=1 if key.endswith('L') else -1
  layer=weights[key]
  for vert in ob.data.vertices:
   f=layer.get(vert.index,1)
   v=vert.co.copy()
   if key.startswith('Sleeve'):
    arm=(R(-reach)@R(-side*12,'Y')).to_quaternion()
    rot=M.Identity(3).to_quaternion().slerp(arm,f)
    pnt=chest@(origin+rot@curve(v,.303,.1,elbow))
   elif key.startswith('Thigh'):
    pnt=origin+R(-thigh*f).to_3x3()@curve(v,.40,.13,-knee)
   elif key.startswith('Foot'):
    start=orig['Thigh'+key[-1]]
    centre=curve(origin-start,.40,.13,-knee)
    pnt=start+R(-thigh).to_3x3()@(centre+R(knee+ankle).to_3x3()@v)
   elif key in ('Head','Hood'):pnt=chest@(origin+R(nod*f).to_3x3()@v)
   elif key=='Waist':pnt=hip+R(lean*(1-f)).to_3x3()@v
   elif key=='Hips':pnt=origin+v
   else:pnt=chest@(origin+v)
   vert.co=pnt-origin
  ob.data.update()
  placed.append(ob)
 height=min((v.co+ob.location).z for ob in placed if ob.name.startswith('Foot') for v in ob.data.vertices)
 for ob in placed:ob.matrix_world=T((x,0,-height))@R(yaw,'Z')@ob.matrix_world
# Five extremes. No rigid forearm, shin or neck proxies.
for i,pose in enumerate([(28,0,0,0,0,15,0,0,0),(86,6,0,-55,65,95,0,0,0),
 (115,5,29,-22,50,80,110,140,-20),(-34,4,19,7,30,110,82,112,-20),(187,3,4,50,80,42,22,26,-4)]):
 study((-1.84,-1.04,-.27,.76,1.61)[i],*pose)
sc.render.resolution_x=1600;sc.render.resolution_y=795
cam.data.type='ORTHO';cam.data.ortho_scale=4.56
point(cam,(0,-10,1.7),(0,0,.95))
sc.render.filepath=os.path.abspath('tmp/study.png')
bpy.ops.render.render(write_still=True)

