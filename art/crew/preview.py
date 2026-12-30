# Used after export. These arm volumes are fit gauges only.
from mathutils import Matrix as M,Vector as V
from math import radians as rad
import json,sys
sc=bpy.context.scene;sc.render.engine='CYCLES';sc.cycles.samples=4;sc.cycles.max_bounces=2;sc.cycles.use_denoising=True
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
def arm(matrix,start,end,r,mat):
 a=V(start);b=V(end);d=b-a
 bpy.ops.mesh.primitive_uv_sphere_add(segments=16,ring_count=12)
 ob=bpy.context.object;ob.matrix_world=matrix@T((a+b)/2)@d.to_track_quat('Z','Y').to_matrix().to_4x4()@M.Diagonal((r,r,d.length/2+r*.6,1))
 ob.data.materials.append(mat)
 for f in ob.data.polygons:f.use_smooth=True
def figure(x,y,yaw,pal=0,pose='',arms=False):
 bend=pose if isinstance(pose,int) else 0
 squat=pose=='low';walk=pose=='walk'
 lean=20 if bend else 34 if squat else 6 if walk else 0
 body=pivot(orig['Torso'],lean)
 hips=body@pivot(orig['Hips'],-.7*lean)
 transforms={'Torso':body,'Head':body@pivot(orig['Head'],-lean)@T(orig['Head'])@R(28 if walk else 0,'Z')@T(-orig['Head'])}
 for s,side in [(1,'L'),(-1,'R')]:
  reach=arms=='reach'
  shoulder=orig['Sleeve'+side]
  direction=V((.08*s,-.248 if reach else .17*s if walk else 0,-.04 if reach else -.26))
  if bend:
   angle=rad({90:-35,110:35,130:80}[bend])
   from math import sin,cos
   direction=V((s*(-.17 if bend==130 else .22),-sin(angle),-cos(angle)))
  rot=V((0,0,-1)).rotation_difference(direction).to_matrix().to_4x4()
  transforms['Sleeve'+side]=body@T(shoulder)@rot@T(-shoulder)
  a=93 if squat else 25*s if walk else 0;b=-123 if squat else (-9 if s>0 else -38) if walk else 0
  if bend:a=bend-lean;b=-bend
  transforms['Hips']=hips
  thigh=hips@pivot(orig['Thigh'+side],a);shin=thigh@pivot(orig['Shin'+side],b)
  transforms.update({'Thigh'+side:thigh,'Shin'+side:shin,'Foot'+side:shin@pivot(orig['Foot'+side],-a-b if squat or bend or s>0 else 30 if walk else 0)})
 z=min((transforms[o.name]@(v.co+o.location)).z for o in models if 'Foot' in o.name for v in o.data.vertices)
 base=T((x,y,-z))@R(yaw,'Z')
 for o in models:
  a=o.copy();bpy.context.collection.objects.link(a);a.hide_render=False;a.matrix_world=base@transforms[o.name]@T(o.location)
  a.material_slots[0].link='OBJECT';a.material_slots[0].material=mats[pal]
 if arms:
  for s in [1,-1]:
   up=arms=='reach';swing=.17*s if walk else 0
   shoulder=orig["Sleeve"+("L" if s>0 else "R")];elbow=(.28*s,-.255 if up else swing,1.46 if up else 1.22)
   hand=(.25*s,-.5 if up else 1.6*swing-.08,1.46 if up else .95)
   arm(base@body,shoulder,elbow,.059,team[pal]);arm(base@body,elbow,hand,.047,dark)
   arm(base@body,hand,V(hand)+V((0,-.125,-.01 if up else -.12)),.05,blue)
def shot(name,w,h,width,loc,at):
 sc.render.resolution_x=w;sc.render.resolution_y=h
 cam.data.type='ORTHO' if width else 'PERSP';cam.data.ortho_scale=width or 1;cam.data.lens=32
 point(cam,loc,at);sc.render.filepath=os.path.abspath('tmp/'+name+'.png')
 bpy.ops.render.render(write_still=True)
 for ob in list(sc.objects):
  if ob.type=='MESH' and ob!=floor and not ob.hide_render:bpy.data.objects.remove(ob,do_unlink=True)
if os.environ.get('CREW_BENDS'):
 # Close-ups in pelvis space. Positive flexion brings the thighs
 # forward and the chest forward about the higher joint.
 floor.hide_render=True
 sc.world.color=(.51,.57,.68)
 sc.cycles.samples=4
 bpy.ops.object.light_add(type='AREA')
 fill=bpy.context.object
 point(fill,(0,-2,-1),(0,0,.9))
 fill.data.energy=112
 fill.data.size=3
 for view,yaw,elev in [('side',90,0),('back',175,1),('below',149,-13),('front',-18,-2)]:
  for i,(bend,twist,roll,leg) in enumerate([(-2,0,0,0),(0,8,2,35),(29,0,0,90),(29,8,2,110),(29,-8,-2,130)]):
   root=T(((i-2)*.65,0,0))@R(yaw,'Z')
   hip=orig['Hips']
   body=T(hip)@R(twist,'Z')@R(roll,'Y')@R(bend)@T(-hip)
   for o in models:
    if o.name not in ['Hips','Torso','ThighL','ThighR']:continue
    motion=body if o.name=='Torso' else M.Identity(4) if o.name=='Hips' else pivot(o.location,-leg)
    a=o.copy();bpy.context.collection.objects.link(a);a.hide_render=False
    a.matrix_world=root@motion@T(o.location)
    a.material_slots[0].link='OBJECT';a.material_slots[0].material=mats[0]
  shot(view,1600,404,3.25,(0,-10,.97+elev),(0,0,.97))
 sys.exit(0)
for i,(angle,pose,arms) in enumerate([(0,'',True),(180,'',False),(90,'',False),(-90,'',False),(39,'',False),(-51,'walk',True),(70,'low','reach')]):
 figure([-2.47,-1.77,-1.23,-.72,-.15,.73,1.93][i],0,angle,[0,0,1,2,3,4,5][i],pose,arms)
shot('line',1550,620,5.85,(0,-10,2.3),(0,0,.94))
figure(0,0,-30,0,'',True)
shot('face',580,510,.66,(0,-10,2.75),(0,0,1.62))
bpy.ops.object.light_add(type='SUN',location=(1,1,5));sun=bpy.context.object;sun.rotation_euler=(.48,-.4,-.2);sun.data.energy=1.55;sun.data.angle=.85
for x,y,pal in [(-.54,0,6),(.74,3,7),(5,13,0)]:figure(x,y,-18,pal,'','reach' if pal==7 else True)
shot('scale',960,900,0,(0,-2,1.7),(0,0,1.12))
if os.environ.get('CREW_FINAL'):
 for i in range(8):figure((i-3.5)*.81,0,-14 if i%2==0 else 162,i,'',True)
 shot('palette',1600,535,6.65,(0,-10,2.27),(0,0,.92))
 figure(0,0,159,0,'',True)
 shot('print',650,710,.82,(0,-10,2.35),(0,0,1.395))
 figure(0,0,29,0,'',True)
 shot('front',760,1400,2.10,(0,-10,2.22),(0,0,.946))
