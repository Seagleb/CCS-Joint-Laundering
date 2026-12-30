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
parts={}; patches=[]
def start(name,x,z,y=0):
 global part,o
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
 if part is parts.get('Torso') or part is parts['Hips']:
  limit=17.45+np.maximum(g[:,:,2]-140,0)*7
  g[:,:,0]=np.clip(g[:,:,0],-limit,limit)
  g[:,:,1]=np.clip(g[:,:,1],-15.94,16.94)
 def addpatch(points,faces,uv,w,h,key):
  # Bias density towards print, yoke and goggles, away from small
  # turning surfaces and mostly concealed end charts.
  weight={'vest':1.94,'tail':1.42,'cap':1.4,'lens':1.48,'bib':1.16,'sleeve':1.07}.get(key,.55 if key.endswith('End') else .9)
  w*=weight;h*=weight
  offset=len(part[1]);part[1].extend(points);part[2].extend([tuple(a+offset for a in face) for face in faces]);patches.append((w,h,key,m,part[3],uv))
 lengths=np.r_[0,np.cumsum(np.linalg.norm(np.diff(g,axis=0),axis=2).mean(1))]
 if tag=='sleeve':
  # Share the folded edge location with the material bake.
  cuff_v=1-lengths/lengths[-1]
  global knit_start,knit_end
  knit_start,knit_end=cuff_v[9],cuff_v[5]
 if tag=='vest':
  # Pin print and pockets to their garment landmarks as ease changes.
  lengths=lengths[-1]*(1-np.array([1,.932,.887,.833,.767,.741,.715,
   .701,.678,.657,.621,.58,.533,.474,.397,.321,.261,.201,.165,.131,.084,.055,.029,0]))
 w=np.linalg.norm(np.roll(g,-1,1)-g,axis=2).sum(1).max()
 faces=[];uv=[]
 for i in range(len(g)-1):
  for j in range(n):
   k=(j+1)%n;faces.append((i*n+j,i*n+k,i*n+k+n,i*n+j+n));uv.append([(s/n,1-lengths[r]/lengths[-1]) for s,r in [(j,i),(j+1,i),(j+1,i+1),(j,i+1)]])
 if tag=='lens':
  uv=[[(.5-g[k//n,k%n,0]/19,.5-(g[k//n,k%n,2]-169.9)/7.52) for k in face] for face in faces]
  w=27;lengths[-1]=11
 addpatch(g.reshape(-1,3),faces,uv,w,lengths[-1],tag)
 for i in ([0] if tag=='vest' else [-1] if tag=='collar' else [0,-1]):
  # Lay out both caps on the original cross section, before any spatial warp.
  a=g[i];dims=np.array(rows[i][1:3])*2
  coords=np.array([(.5+.5*signed(sin((2*j/n-1)*pi),p),.5+.5*signed(cos((2*j/n-1)*pi),p)) for j in range(n)])
  order=list(range(n)) if i else list(reversed(range(n)))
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
start('Hips',0,102.5)
def gusset(x,y,z,t,i):
 # Pinch the rear centre fold into the trouser seam. Leave a bridge
 # inside the leg sockets instead of a round volume outside both legs.
 rear=max(0,-cos(t))
 middle=math.exp(-(x/3.96)**2)
 y+=rear*(1.72+1.58*middle)-max(0,cos(t))*(2.12-.74*middle)
 return x*(1-.072*sin(t)**6),y,z+rear*(.8+1.16*middle)
loft('seat','pants',[(79.17,2.22,1.97,-3.21),(79.98,6.93,5.1,-3.43),(81.18,11.72,8.23,-3.15),
 (82.87,14.59,10.87,-2.76),(85.2,16.04,11.94,-1.78),(88.6,16.15,12.06,-1.02),
 (92,15.52,11.04,-.58),(95,14.17,10.4)],28,p=.91,warp=gusset)
def collar_lift(t):
 return sin(t)**4*(1.87-.36*sin(3*t))
def jacket(x,y,z,t,i):
 a,c=sin(t),cos(t)
 def soft(d,w):return math.exp(-(d/w)**2)
 # A shallow valley along the spine and two broad shoulder blades.
 y+=soft(z-138,10)*min(c,0)*(.64-1.26*soft(x,4.7))
 # Pull from the zipper fades into diagonal gathers over the cinch.
 f=soft(z-110,7)
 d=z-108.2-2.2*sin(3*t+.7)-.9*sin(t*5)
 fold=(.66*soft(d,2.25)-.51*soft(d-2.5,1.7)+.48*soft(d-5,2.35))
 fold*=.4+.6*abs(a)
 fold+=f*(.39*sin(6*t+.21*z)+.23*sin(t*9-.34*z))
 fold+=soft(z-117,14)*(.31*cos(4*t+.2*z)-.48*soft(x,1.8)*max(0,c))
 fold+=soft(z-134,9)*.49*max(0,c)*(1-1.7*soft(x,2.8))
 # Short front, long back. A round-ended vent rises to the belt at
 # either side. Grade the fabric above it without folding the rows over.
 if i<4:
  side=abs(t)-pi/2
  tail=83.55+4.12*a*a+1.34*soft(side-.19,.171)+.22*sin(3*t+.4)
  front=92.63+3.54*a*a+.18*sin(3*t)
  hem=front if side<0 else tail
  hem+=(96.49-hem)*soft(side,.42 if side<0 else .139)
  z=[hem,hem+.48,hem+.48+(97.04-hem)*.43,97.18][i]
  tuck=soft(side+.155,.316)
  x-=a*tuck*1.38
  y-=c*(1.12-.23*i)*max(0,c)
 z+=f*(.81*sin(3*t+.5)+.68*cos(5*t))
 # Carry the final panel row into the exact foot of the raised collar.
 if z>=152.5:
  return 12.82*signed(a,.89),-1.25+11.9*signed(c,.89),151.6-1.8*c-.8*cos(2*t)+.46*sin(3*t)+collar_lift(t)
 # Fan the yoke out to a rounded socket around the shoulder pivot.
 x+=fold*a
 y+=fold*c
 if z>140.01:
  # Keep the zipper and centre back on the original pattern.
  reach,rise={142:(1.8,0),144:(3.7,0),147:(4.76,0),
              148.64:(6.65,.72),150:(5.56,2.08)}[round(z,2)]
  x+=reach*a**3
  z+=rise*a*a-1.13*max(c,0)**4*(z>149)
  y+=1.06*a**4
 return x,y,z
jrows=[(88.8,17.16,13.56,-.63),(89.38,17.43,13.94,-.65),(91.95,17.18,13.42,-.6),(95,16.5,12.5,-.6),
 (100,15.1,11),(103.4,14.5,11.1),(104.9,15.1,11.88),(106.3,15.94,12.64,.48),
 (107.2,15.93,12.86,.62),(108.7,15.92,12.88,.81),(110,15.62,12.46,1),(112.3,15.18,12.03,1.02),(115,14.76,11.64,1),
 (118.1,14.9,11.96,1.03),(122,15.47,12.62,1.1),(127,16.32,13.66,1.21),
 (132,16.93,14.35,1.01),(136,17.28,14.75,.86),(140,17.36,14.58,.5),
 (142,18.1,14.15,.22),(144,18.52,13.24,-.1),(147,18.9,12,-.2),
 (148.64,16.71,11.34,-.3),(150,15.17,11.12,-.66),(152.5,12.82,11.9,-1.25)]
# Belt and shirttail follow the pelvis. Close the upper edge inside
# the belt. The short zip below the buckle stays with this panel.
body=loft('tail','team',jrows[:5],40,p=.9,warp=jacket)
def waist(x,y,z,t,i):
 # A rounded underlap at the small of the back, rolled in tightly
 # under the front so the jacket can turn inside the short hem.
 if i<4:
  a,c=sin(t),cos(t)
  if c>0:
   y*=(.49,.68,.86,.97)[i]
   z+=c*c*(3.1,2.05,1.2,.46)[i]
  return x,y,z
 x,y,z=jacket(x,y,z,t,i+1)
 if i in (8,9,10,11) and cos(t)>0:
  z+=(.04,.71,.65,.24)[i-8]*cos(t)**2
 if z<115 and y>0:
  # Restrict the gathered front to the inside of the belt's upper
  # bevel over its swept arc. Allow for twist, sideways lean and teeth.
  # Above the arc the eased cloth can roll over the belt again.
  rise=z-102.5
  tape=math.exp(-(x/2.65)**2)
  y-=tape*(.43*math.exp(-((z-106)/2.1)**2)+.39*math.exp(-((z-111.5)/1.65)**2))
  # The centre seam has little stretch. Distribute take-up over
  # several rows instead of bending it sharply at the pocket ends.
  center=np.interp(z,[103.4,105.6,107.1,108.1,109.8,111.8,114,115],
                     [10.85,11.06,10.89,10.54,10.23,11.12,11.87,11.9])
  y+=(center-y)*tape
  y-=.95*math.exp(-((z-111.25)/1.63)**2)*(1-tape)*cos(t)**2
  # Gather the sides towards the waist. At the pockets use depth
  # rather than width, so the slanted welts retain their cut.
  mix=min(1,max(0,(abs(x)-9)/6))
  mix=.09+.91*mix*mix*(3-2*mix)
  lo,hi=0.,1.
  for _ in range(14):
   k=(lo+hi)*.5
   u=abs(x)*(1-(1-k)*mix)
   v=y*k+.54*tape
   clear=rise*.87462-v*.48481-u*.036-.97
   forward=math.hypot(v,rise) if clear<0 else rise*.48481+v*.87462
   flare=max(0,clear)*.82
   fits=True
   for ang in (-.14,0,.14):
    a=u*cos(ang)-forward*sin(ang)
    b=u*sin(ang)+forward*cos(ang)
    if (abs(a)/(15.18+flare))**2.46+(abs(b-.42)/(12.27+flare))**2.46>1:
     fits=False
   if fits:lo=k
   else:hi=k
  x*=1-(1-lo)*mix
  y*=lo
 return x,y,z
bowl=[(93.35,8.7,6.05),(95.54,12.44,9.22),(97.52,14.02,10.75),(100.27,14.61,11.55)]
# Project fittings onto the actual deformed front panels. A single
# parabolic approximation left their outside ends hanging in space.
def chest(u,v,z,t,i):
 n=body.shape[1]
 k=body[:,n//4:3*n//4+1]
 depths=[np.interp(u,r[:,0],r[:,1]) for r in k]
 heights=[np.interp(u,r[:,0],r[:,2]) for r in k]
 return u,v+np.interp(z,heights,depths),z
path=body[:,20]
def piping(label,m,a,b,v=0):
 loft(label,m,[(r[2],a,b,v) for r in path[1:]],8,p=.5,warp=chest)
piping('tape','ink',1,.25,.018)
piping('zip','slate',.34,.17,.299)
start('Torso',0,92)
body=loft('vest','team',bowl+jrows[5:],56,p=.9,warp=waist)
path=body[2:,28]
piping('tape','ink',1,.25,.018)
piping('zip','slate',.34,.17,.299)
pad('pull','steel',0,0.75,147,.75,.45,1,12,.5,chest)
pad('toggle','ink',0,1.13,144.8,.52,.33,1.8,12,.42,chest)
pad('pulltip','gold',0,1.16,143.61,.53,.33,.49,12,.45,chest)
pad('bib','team',-7.37,.04,132,4.44,.54,5.88,20,.54,chest)
pad('welt','ink',-7.37,.61,136.55,4.51,.35,.87,16,.46,chest)
pad('label','cream',-9.05,.93,136.59,1.74,.23,.61,12,.42,chest)
pad('chesttab','gold',-4.12,.99,136.5,.51,.24,1,12,.45,chest)
part=parts['Hips']
loft('belt','leather',[(96.6,15.68,12.8),(97.29,16.3,13.42),
 (102.7,16.3,13.42),(103.4,15.68,12.8)],32,y=.42,p=.81)
pad('buckle','gold',-1,13.84,100,3.75,1.03,2.24)
pad('inset','ink',-1,14.84,100,2.63,.37,1.38)
for i in range(2):pad('bar','gold',-1.9+1.72*i,15.15,100,.42,.26,1.1,10,.55,lambda x,y,z,t,j:(x+.48*(z-100),y,z))
for s in [-1,1]:
 pad('loop','slate',s*15,0,100,2.22,2.1,3.88)
 pad('rearLoop','rubber',s*8,-11.1,100,1.51,1.2,3.74,12,.42,lambda x,y,z,t,i:(x,y+.34*(s*x-8),z))
def hip(u,v,z,t,i):return u, v-.53*(u-9),z-.08*(u-9)
pad('pouch','leather',9.2,11.65,97.1,5.65,2.52,6.7,20,.46,hip)
pad('flap','ink',9.2,12.72,100,5.76,1.81,3.18,20,.48,hip)
pad('snap','rubber',9.2,14.77,97.4,1.27,.44,2.62,12,.46,hip)
disc('stud','steel',9.2,15.1,96.2,.69,.34,16)
part=parts['Torso']
def collar(u,v,z,t,i):
 return u,v,z-1.8*cos(t)-.8*cos(2*t)+.46*sin(3*t)+collar_lift(t)
loft('collar','nylon',[(151.6,12.82,11.9),(152,13.22,12.21),(153.13,13.28,12.11),
 (154.33,13.01,11.66),(155,12.7,11.16),(157,12.6,10.57),(158,11.55,9.9),
 (158.35,10.7,9),(157,9.5,8.1)],56,y=-1.25,p=.89,warp=collar)
loft('binding','team',[(151.54,12.79,11.87),(151.94,13.36,12.38),(152.62,13.47,12.32),
 (152.88,13.21,12.09)],56,y=-1.25,p=.89,warp=collar)
pad('neck','ink',0,0,155,7.7,7.4,7,24,1)
# Turn the cuff back into the sleeve. The return is a true inside wall
# with inward normals and a closed crown. Local -Z follows the upper arm.
for s,side in [(1,'L'),(-1,'R')]:
 sx=19.1*s
 start('Sleeve'+side,sx,146,.7)
 def shoulder(u,v,z,t,i):
  t*=s
  edge=.43*min(1,max(0,(138.8-z)/7.8))
  out=max(0,min(1,(i-6)/2))
  f=out*(.26*sin(3*t+.28*z)+.16*cos(5*t-.21*z))*max(0,min(1,(147-z)/6))
  # Concentric crown. The fall below its equator follows the upper arm.
  a=z-140.7-1.27*sin(2*t+.7)-1.52*cos(t)
  f+=out*(.36*math.exp(-(a/1.68)**2)-.27*math.exp(-((a-1.94)/1.36)**2))*(.48+.52*cos(t-.4)**2)
  f*=.42*min(1,max(0,(z-132.8)/4.3))
  # Fill the outside more than the front or back below the shoulder.
  u+=s*.44*sin(t)*math.exp(-((z-146)/4.15)**2)*out
  z-=2
  return u+s*f*sin(t),v+f*cos(t),z+edge*(.36*sin(t)+.26*cos(2*t-.6)+.23*sin(3*t))
 cuff=[(139.5,8.84),(135,8.82),(132.72,8.8),(130.39,7.22),(129.78,7.05),
       (129.49,7.22),(129.57,7.61),(129.95,7.81),(131.6,8.64),(132.18,8.99),
       (132.81,9.13),(134.6,9.29),(137.6,9.4),(139,9.18),(141,8.92),(144.7,8.04),
       (148,7.14),(149.6,6.69),(151.1,5.91),(152.41,4.82),(153.47,3.34),
       (154.09,1.66),(154.29,.34)]
 loft('sleeve','team',[(z,r,r) for z,r in cuff],32,sx,.7,1,shoulder)
 # Shadowed facing behind the turned hem masks the open end of the game arm.
 pad('lining','ink',sx,.7,129.61,8.06,8.06,.12,16,1)
start('Head',0,155)
loft('sock','nylon',[(155,4,5,3),(157,7,8,2),(162,8.6,10,1),(170,9.3,11),(178,9.3,10),(182,7,8),(184,3,4)],32)
def crown(x,y,z,t,i):
 return x,y,z-.09*y+.42*cos(6*t)*sin((z-174.5)*.25)*.35
loft('cap','team',[(174.6,10,11.5),(174.9,10.65,12.1),(176,10.75,12.3),(179.6,10.5,12.1,.3),(181.8,10,11.45,.45),(183.5,8.84,10.2,.35),(185,6.8,7.6),(186,4,4.2),(186.34,1.4,1.6)],40,p=.94,warp=crown)
pad('button','ink',0,0,186.3,1.24,1.24,.46,16,1)
def brim(x,y,z,t,i):return x,y,z-.018*x*x-.092*(y-10)
pad('bill','team',0,11.2,175.66,10.15,7.95,.52,48,.76,brim)
pad('under','ink',0,11.2,175.25,9.93,7.73,.23,36,.76,brim)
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
disc('valve','ink',0,12.45,162,3.92,2.6,28)
disc('filter','gold',0,14.96,162,3.26,.76,28)
disc('grill','rubber',0,15.63,162,2.52,.38,24)
for j in [-1,0,1]:pad('vent','slate',0,16.03,162+1.18*j,2.35-.4*abs(j),.22,.24,12,.42)
for s,side in [(1,'L'),(-1,'R')]:
 x=9.5*s
 start('Thigh'+side,x,88)
 def fabric(u,v,z,t,i):
  f=(.31*sin(5*t+.22*z)+.24*cos(9*t+.13*z))
  # Keep the seat and knee overlaps round when the parts rotate.
  around_knee=math.exp(-((z-48)/5.4)**4)
  end=max(0,min(1,(88-z)/10))
  f*=end*(1-.94*around_knee)
  weight=end*(1-.93*around_knee)
  return u+f*sin(t),v+f*cos(t),z+weight*(sin(t+.3*z)*1.5+sin(t*3+.16*z)*.5)*(1 if z<62 else .48)
 loft('thigh','pants',[(40.7,1.28,1.39),(41.5,3.54,3.9),(43.35,5.55,5.95),(45.8,6.75,7.1),(48,7.09,7.46),
 (51.1,7.27,7.64),(53,7.55,7.83),(54.4,7.42,7.83),(56,8.23,8.71),(59,8.35,8.78),(62,8.05,8.73),
 (68,8.73,10.11),(75.5,9.18,11.09,-.25),(80,9.28,11.51,-.58,-.52*s),
 (84,9.28,11.71,-.54,-1.03*s),(87.8,8.9,11.24,-.36,-1.37*s),(91.28,8.15,10.33,-.39,-1.89*s),
 (94.48,6.62,8.63,-.38,-2.19*s),(96.78,4.98,6.12,-.26,-2.5*s),(98.45,2.61,3.27,0,-2.6*s),(98.98,.26,.31,0,-2.7*s)],28,x,p=.89,warp=fabric)
 def cargo(u,v,z,t,i):
  return x+u-s*.039*v*v,v,z-.13*v
 pad('cargo','nylon',s*8.88,0,69.7,1.66,6.65,7.28,20,.52,cargo)
 pad('flap','ink',s*9.46,0,74.76,1.55,6.81,2.7,20,.56,cargo)
 pad('cargoTab','team',s*10.88,3.53,74.1,.27,1.03,2.69,12,.57,cargo)
 start('Shin'+side,x,48)
 loft('shin','pants',[(9,5,5),(26,6.6,7),(31,7.4,7.7,-.8),(33,8.1,8.4,-.9),(35,8.4,8.6,-1),(37,7.5,8,-.8),(39,7.9,8.2,-.6),(43,7.16,7.43),(46,7.23,7.68),(48,7.29,7.64),(51,6.71,7.12),(53.55,4.86,5.06),(54.89,3.06,3.17),(55.49,1.13,1.22)],28,x,p=.91,warp=fabric)
 pad('kneeband','elastic',x,0,47.6,8.33,8.95,3.18,32,.91)
 front('knee','rubber',x,7.6,48,[(-3.6,4.21,5.22),(-2.6,6.1,7.19),(-1.48,7.11,8.03),(.2,7.33,8.25),(1.55,7.19,7.92),(2,6.35,7.13)],28,.72,.057)
 front('plate','slate',x,9.31,48,[(0,6.15,6.83),(1,6,6.52),(1.7,5.4,5.7),(2,4.4,4.87),(2.1,3.1,3.5),(2.17,1.37,1.49),(2.2,.26,.27)],28,.68,.057)
 for dz in [-3.8,-1.6]:
  pad('crease','rubber',x,11.39,48+dz,4.35,.29,.36,16,.53,lambda u,v,z,t,i:(u,v-.061*(u-x)**2,z+.031*(u-x)**2))
 loft('shaft','rubber',[(6.5,3.45,3.74),(8.4,5.77,6.02),(11,6.48,7.08),(14,6.74,7.46),(18,6.61,7.33,-.25),(20,7.26,7.8,-.72),(26,7.67,8.4,-1),(31.6,7.83,8.72,-1),(32,7.35,8.4,-1)],28,x,p=.93)
 pad('bootlip','sole',x,-1,31.72,8.49,9.18,1.51,24,.9)
 pad('cuff','team',x,-1,29.56,8.04,8.98,.91,28,.9)
 pad('tab','rubber',x,-9.9,30,1.96,.84,4.81,12,.5)
 start('Foot'+side,x,10)
 def toe(u,v,z,t,i):return u+.065*s*v,v,z+max(v-14,0)**2*.034
 pad('sole','sole',x,5,2.55,7.56,15.16,1.51,32,.68,toe)
 pad('fox','slate',x,5,3.79,7.62,15.21,.65,32,.7,toe)
 for k in range(7):
  pad('tread','sole',x,-7.85+k*4.18,.87,6.97 if k in (0,6) else 7.34,1.83,.87,8,.58,toe)
 loft('shoe','rubber',[(4,7.4,14.95,5),(5.8,7.36,14.92,5),(7.5,7.16,14.45,4.8),(8.8,6.82,13.3,4.2),(9.71,6.56,11,2.3),(11.86,6.5,8.36,.33),(12.88,6.76,7.89),(13.91,6.86,7.72),(14.67,6.71,7.47),(15.43,6.13,6.62),(16.05,4.4,4.83)],32,x,p=.76,warp=toe)
 pad('heel','sole',x,-8.6,7.6,4.4,1.36,3.6,16,.72)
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
pickle.dump(parts,open(stage/'model','wb'),protocol=4)
subprocess.run([r'E:\Programs\Blender\blender.exe','-b','--factory-startup','--python-exit-code','1','-P',os.path.abspath('export.py')],cwd=stage,check=True,
               env=dict(os.environ,CREW_BUILD='1'))
subprocess.run([sys.executable,os.path.abspath('verify.py')],cwd=stage,check=True)
# Keep the previous set live through the bake, export and validation.
# Replace siblings on the same volume in one tight pass, GLB last.
names=['crew_'+k+'.png' for k in ('basecolor','normal','orm','tint')]+['palette.json','crew.glb']
for name in names:os.replace(stage/name,name)
