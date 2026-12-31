"""Pattern coordinates in centimetres, lateral (+left), forward, height."""
def smooth(a):
 a=np.clip(a,0,1)
 return a*a*(3-2*a)
def angles(n):return np.arange(n)*2*pi/n-pi
def oval(n,z,w,d,y=0,x=0,p=.9):
 return np.array([(x+w*signed(sin(t),p),y+d*signed(cos(t),p),z) for t in angles(n)])
def cover(r,inside):
 return r+(inside-r)*1.5/np.linalg.norm(inside-r,axis=1)[:,None]
start('Torso',0,92)
# Pattern the armhole as a rounded diamond in a square cutout.
rows=[(118,17.6,13.8,.6),(123,17.7,14,.8),(128,17.9,14.6,.7),(131,18,14.8,.6)]
rows+=[(133+2*i,18.4,15-.036*i*i,.4) for i in range(9)]
rows+=[(151.6,16,12,0),(152,12.6,11.8,0)]
body=np.array([oval(48,*row) for row in rows])
arms={}
for s in [1,-1]:
 edge=[]
 for j,t in enumerate(angles(32)):
  k=(s*j-4)%32
  i,h=[(3,40-k),(3+k-8,32),(11,32+k-16),(11-(k-24),40)][k//8]
  h=(s*h)%48
  edge.append((s*(17.6+2.93*s*sin(t)),.7+9.45*cos(t),141.6+8.38*s*sin(t)))
  body[i+1,h]=edge[-1]
 arms[s]=np.array(edge)
for j,t in enumerate(angles(48)):
 body[-1,j,2]=152-2.8*cos(t)+1.1*sin(t)**2
 body[-2,j]=(body[-1,j]+body[-3,j])*.5+[0,0,.92]
# Shape the two remaining panels from the arm opening into the chest.
for i in range(4,13):
 for mid in [0,24]:
  for side in [-1,1]:
   a,b,c=body[i,(mid+8*side)%48]
   for j in range(1,8):
    u=j*pi/24
    body[i,(mid+side*j)%48]=a*sin(u)/sin(pi/3),b+(body[i,mid,1]-b)*(cos(u)-.5)*2,body[i,mid,2]+(c-body[i,mid,2])*(j/8)**3
gridpatch('body','team',body,skip=lambda i,j:4<=i<12 and (8<=j<16 or 32<=j<40))
gridpatch('under','team',np.array([body[0]*[.96,.96,1]-[0,0,1.6],body[0]]))
gridpatch('under','team',np.array([body[-1],body[-1]*[.95,.95,1]+[0,0,1.6]]))
for s,ar in arms.items():
 gridpatch('under','team',np.array([ar*.91+np.array([19*s,.7,142])*.09-[0,0,1.35],ar]))
start('Waist',0,102.5)
waist=np.array([oval(48,*row) for row in [(92,15,11.4),(91.5,17.05,13.4),(91.8,17.55,13.7),(96,17.45,13.6),(96.6,17,13),(97,17.9,14),(98,18.5,14.6),(100,18.65,14.9),(103,18.2,14.3),(106,18.5,14.6,.4),(110,18.2,14.1,.7),(114,17.8,13.9,.7),rows[0]]])
for i,r in enumerate(waist[:-1]):
 for j,t in enumerate(angles(48)):
  x,y,z=r[j]
  a,c=sin(t),cos(t)
  f=smooth((z-95)/4)*smooth((118-z)/6)
  gather=(.47*sin(5*t+.22*z)+.39*cos(7*t-.48*z)+.23*sin(10*t+.31*z))
  r[j]+=f*(.96-.78*max(0,c)**2)*np.array([a*gather,c*gather,1.1*sin(3*t+.09*z)+.67*cos(5*t)])
  r[j,0]=np.clip(r[j,0],-18.96,18.96)
gridpatch('waist','team',waist,smooth((118-waist[:,:,2])/20))
exec(open('pocket.py',encoding='utf-8-sig').read())
exec(open('strings.py',encoding='utf-8-sig').read())
start('Hood',0,155)
hood=[body[-1]]
for z,w,d,y,h in [(154,13.6,12.8,0,3.1),(156,14,13.7,0,3.4),(159,13.7,14.4,-.1,4.6),(162,13.4,14.75,0,6.3),(166,13.45,14.6,.7,9),(170,13.45,14,1.6,11.8),(173,13.2,13,2.6,14),(174,13,11,4.5,14.4),(174,12.85,9,6.7,14),(173,12.8,6.9,9,13.2),(172,12.65,4.75,11.4,13),(171,12.5,3,13.4,13),(170,12.35,1,15.1,13),(169.8,12.15,0,16.35,13.1),(169.8,11.65,0,16.6,12.6),(169.8,11.25,0,16.25,12.2),(169.8,11.05,0,15,12),(169.8,10.9,0,11,11.9),(169.8,9,0,5,10)]:
 ring=oval(48,z,w,d,y)
 ring[:,2]-=h*np.cos(angles(48))
 hood.append(ring)
hood=np.array(hood)
# Rake the rim towards the brow, draw the lower arc into a V at the throat.
for i,r in enumerate(hood[1:],1):
 for j,t in enumerate(angles(48)):
  a,c=sin(t),cos(t)
  cheek=max(0,c)
  edge=smooth((i-4)/8)
  r[j,0]*=1+edge*(.035+.31*cheek)
  r[j,1]-=edge*(3.8+2*c)
  r[j,1]-=3.2*cheek**5*math.exp(-((i-5)/3.5)**2)
  r[j,1]-=2.7*max(-c,0)**2*math.exp(-((i-5)/2.65)**2)
  r[j,1]+=2.8*edge*max(0,-c)**3
  r[j,2]-=edge*(3.1*cheek**6+1.65*max(0,-c))
  r[j,2]-=.92*max(0,-c)*math.exp(-((i-8)/1.3)**2)
  pull=math.exp(-((i-3.3)/2.2)**2)
  r[j,0]*=1-.084*pull
  r[j,1]+=.73*pull*c
  r[j,2]+=pull*(.89*sin(3*t+.8*i)+.37*cos(5*t))
  if c>0 and i>=5:
   z0=[154,154.5,155,155.1,155,154.7,154.2,153.8,153.4,153,153.4,154,154.5,155,156][i-5]
   r[j,2]+=(z0-r[j,2])*c**8
# Smooth the sewn panels before turning the opening.
for _ in range(2):
 hood[1:13]=.25*(hood[:12]+2*hood[1:13]+hood[2:14])
# Add longitudinal samples through the crown, retaining the cut edges.
from scipy.interpolate import CubicSpline
path=np.r_[np.arange(0,13,.5),np.arange(13,20)]
hood=CubicSpline(np.arange(20),hood,axis=0)(path)
hood[:,:,1]+=1.38*smooth((hood[:,:,2]-158)/24)
# Draw in the loose back, then turn the brow around a soft cord.
# Work in pattern space so the side scoops back clear of the lens
# while the width of the opening and the crossed throat stay put.
hood[:,:,1]+=1.94*smooth((-hood[:,:,1]-5)/11.4)*smooth(path[:,None]/3.5)
from scipy.interpolate import PchipInterpolator
arc_t=np.abs(angles(48))/pi*24
lip=PchipInterpolator([0,2,4,6,9,12,15,18,21,24],
                     [10.55,10.48,10.18,9.68,9.02,9.28,10.83,13.55,15.14,15.58])(arc_t)
recede=hood[27,:,1]-lip
hood[:,:,1]-=smooth((path[:,None]-7.5)/6.5)*recede
brow=smooth((arc_t-14)/10)
for k,y,z in [(23,9.92,183.35),(24,11.77,182.86),(25,13.45,182.25),
              (26,14.81,181.2),(27,15.58,179.62),(28,15.46,179.08),
              (29,14.98,178.88),(30,13.78,179.1),(31,10.38,179.5)]:
 hood[k,:,1]+=(y-hood[k,0,1])*brow
 hood[k,:,2]+=(z-hood[k,0,2])*brow
hw=np.maximum(smooth(path[:,None]/6),smooth((hood[:,:,2]-155)/11))
# At the nape a 55 degree rotation consumes nearly the whole arc.
# Give the back more travel than the cheeks, which travel with the mask.
back=smooth((-hood[:,:,1]-4)/8)
arc=np.arctan2(hood[:,:,2]-155,np.maximum(.01,-hood[:,:,1]))
hw=hw*(1-back)+back*np.clip(arc/1.005,0,1)
hw=np.maximum(hw,smooth(path[:,None]/7))
hw[0]=0
gridpatch('hood','team',hood[:30],hw[:30])
gridpatch('lining','ink',np.concatenate((hood[29:], [oval(48,170,6,0,-1)-np.cos(angles(48))[:,None]*[0,0,8]])),caps=(-1,),rows=[(170,6,8)])
# Overlaid diagonal folds at the foot of the opening.
for s in [1,-1]:
 folds=[]
 for t in np.linspace(0,1,16):
  x=s*(3.3+7.4*t)
  z=149.6+11*t
  y=12.16-.95*t-2*t*t-4.3*math.exp(-(t/.105)**2)-4.65*math.exp(-((t-1)/.22)**2)
  ring=oval(16,z,2.85-1.18*t,1.32,y,x)
  ring[:,0]-=s*4.8*(1-t)**3
  ring[:,1]+=s*.45-(ring[:,0]-s*(3.3+7.4*t-4.8*(1-t)**3))*s*.49
  folds.append(ring)
 gridpatch('gather','team',np.array(folds),(.025+.975*smooth(np.linspace(0,1,16)))[:,None])
for s,side in [(1,'L'),(-1,'R')]:
 start('Sleeve'+side,19.1*s,146,.7)
 # Inside return, lower rim, wrist ribbing, compression at wrist and elbow.
 rings=[(49,6.12),(50,5.08),(51,4.92),(52.6,4.67),(53.75,4.49),(54,4.53),(54.18,4.98),(54,5.42),(53.6,5.56),(50,5.75),(49.6,6.04),(49.3,6.55),(48.8,7.35),(48,7.67),(47,7.61),(45.4,7.1),(44,7.85),(42.6,7.9),(41.1,7.44)]
 rings+=[(d,7.48+(41-d)*.048) for d in np.linspace(40.3,20.3,17)]
 rings+=[(18,8.61),(16,8.84),(14.6,8.7)]
 arm=[oval(32,146-d,r,r,.7,19.1*s,1) for d,r in rings]
 w=[np.ones(32)]*len(arm)
 for k in np.linspace(.125,1,8):
  t=np.sin(angles(32))*s
  a=arm[len(rings)-1]*(1-k)+arms[s]*k
  a[:,0]+=s*(1.14+.86*t)*sin(k*pi)
  a[:,1]+=.44*np.cos(angles(32))*sin(k*pi)
  arm.append(a);w.append(np.full(32,1-smooth(k)))
 arm=np.array(arm)
 for i,r in enumerate(arm[11:-1],11):
  for j,t in enumerate(angles(32)):
   a,c=sin(t),cos(t)
   z=r[j,2]
   f=smooth((i-11)/2)*smooth((len(arm)-1-i)/6)
   d=146-z
   stack=.46+.36*cos(.36*d)
   bump=f*stack*(.48*sin(4*t+.31*d+s)+.32*cos(6*t-.48*d)+.26*sin(3*t+.72*d))
   r[j]+=[a*bump,c*bump,0]
   if 42<d<49.5:r[j,2]+=.82*sin(2*t+s+.11*d)+.41*cos(4*t+.2*d)
 # Keep every point through 12 cm and the entire ribbed return.
 # Ease into a narrower arm below the yoke, with a little extra
 # cloth hanging inside and behind the forearm.
 for i,r in enumerate(arm[12:-1],12):
  d=146-r[:,2]
  taper=np.interp(d,[12,13.32,14.6,16,18,20.3,25.3,30.3,38,41.1,42.6,44,45.4,47,48,48.8,49.3],
                    [0,.6,1.32,1.65,1.49,1.42,1.54,1.61,1.43,1.1,.96,.88,.61,.51,.52,.28,0])
  taper*=smooth((len(arm)-1-i)/6)
  r[:,0]-=taper*(np.sin(angles(32))+.13*s)
  r[:,1]-=taper*(np.cos(angles(32))+.18)
 # Ease the change of slope into the unaltered shoulder.
 for _ in range(4):
  panel=arm[34:41]
  mix=smooth((146-panel[:,:,2]-12)/2)[:,:,None]
  panel[:,:,:2]+=.27*mix*(arm[33:40,:,:2]+arm[35:42,:,:2]-2*panel[:,:,:2])
 # Two shallow diagonals fan out from the elbow, with a separate
 # tuck where the surplus fleece stacks over the wrist ribbing.
 t=angles(32)
 a,c=s*np.sin(t),np.cos(t)
 for i,r in enumerate(arm[12:36],12):
  d=146-r[:,2]
  def tuck(q,width):
   return .56*np.exp(-((q+1.65*width)/(1.4*width))**2)-np.exp(-(q/width)**2)
  push=.48*tuck(d-27.1-.48*s-3.34*a,1.16)*smooth((c+.7)/1.5)*(.84+.28*a)
  push+=.39*tuck(d-33.5+.59*s+2.92*a,1.24)*smooth((c+.65)/1.46)
  push+=.46*tuck(d-45.53-1.21*a,1.05)*(.72+.24*c+.24*a)
  r[:,0]+=s*a*push
  r[:,1]+=c*push
 knit=1-np.r_[0,np.cumsum(np.linalg.norm(np.diff(arm,axis=0),axis=2).mean(1))]/np.linalg.norm(np.diff(arm,axis=0),axis=2).mean(1).sum()
 knit_start,knit_end=knit[11],knit[5]
 gridpatch('sleeve','team',arm,np.array(w))
# Seat split into two legs with a common central inseam.
start('Hips',0,102.5)
legs={}
for s in [1,-1]:
 r=oval(28,88,9.15,11.75,-.45,8.7*s)
 inner=np.sin(angles(28))*s
 r[:,2]-=8*np.maximum(0,-inner)**3
 r[inner<-.77,0]=0
 # Spread the rear rise across both legs. The centre back seam
 # continues into the inseam below the most visible part of the seat.
 rear=(s*np.arange(7))%28
 r[rear,1]=[-11.88,-12.01,-12.07,-12.09,-12.06,-9.61,-5.59]
 r[rear,2]=[88,88,88,87.95,87.86,84.18,81.28]
 legs[s]=r
 seat=[r]
 for z,a,b,x in [(92,7.7,9.65,7.45),(96,7.6,9.3,7.35),(100,7.2,9,7)]:
  q=oval(28,z,a,b,-.4,x*s)
  q[inner<-.77,0]=0
  q[rear[:5],1]=-.4-b*np.array([1,1.025,1.042,1.048,1.029])
  seat.append(q)
 gridpatch('seat','pants',np.array(seat))
 gridpatch('under','pants',np.array([r*[.96,.94,1]-[0,0,1.35],r]))
for s,side in [(1,'L'),(-1,'R')]:
 start('Thigh'+side,9.5*s,88)
 legrows=[(14,6.8,7.2),(13.6,7.7,8.1),(14.3,8.3,8.6),(16,8.4,8.7),(19,7.85,8.03),(21,8.55,8.93),(23,8.3,8.84),(26,7.91,8.4),(30,8.36,8.7),(33,8.58,8.84)]
 legrows+=[(z,8.2+.022*(z-35),8.61+.035*(z-35)) for z in np.linspace(35,61,15)]
 legrows+=[(64,9,10),(68,9.23,10.43),(72,9.36,10.65),(75,9.38,11)]
 leg=[oval(28,z,a,b,-.4,9.5*s) for z,a,b in legrows]
 leg.extend([leg[-1]*(1-t)+legs[s]*t for t in np.linspace(.2,1,5)])
 leg=np.array(leg)
 for i,r in enumerate(leg[2:-1],2):
  for j,t in enumerate(angles(28)):
   a,c=sin(t),cos(t)
   z=r[j,2]
   f=smooth((i-1)/3)*smooth((len(leg)-1-i)/4)
   bump=f*(.47*sin(4*t+.27*z+s)+.27*cos(7*t-.44*z)+.28*cos(3*t+.68*z))
   bump*=.36+.41*math.exp(-((z-21)/8)**2)+.31*math.exp(-((z-48)/9)**2)
   bump*=1-.69*max(0,-a*s)**4
   r[j]+=[a*bump,c*bump,0]
   if 15<z<33:r[j,2]+=f*(1.31*sin(2*t+s+.09*z)+.48*cos(4*t+.2*z))
 # A loose trouser break over the sneaker. Compress the front
 # and outside while the inside falls straight into the shoe.
 t=angles(28)
 for row in leg[3:9]:
  a,c=s*np.sin(t),np.cos(t)
  q=row[:,2]-19.1-2.2*a-.73*c
  amount=(.65*np.exp(-((q-2.68)/2.01)**2)-.61*np.exp(-(q/1.45)**2))*smooth((a+.9)/1.23)
  row[:,0]+=amount*s*a
  row[:,1]+=amount*c
 # Hold the centre seam close under tension, easing out along
 # both inside legs before the knee. Keep the two darts shallow.
 rear=(s*np.arange(5))%28
 for row in leg[24:-1]:
  z=row[0,2]
  pull=smooth((z-68)/11.5)
  r=row[rear].copy()
  r[:,1]+=pull*(row[0,1]-np.array([0,.13,.19,.21,.18])-r[:,1])
  r[:,0]+=pull*(s*np.array([abs(row[0,0]),6.52,4.49,2.42,.025])-r[:,0])
  r[:,2]+=pull*(z-np.array([0,0,0,.05,.14])-r[:,2])
  row[rear]=r
 # Subdivide where the seat rolls underneath in the low squat.
 # Interpolate the pattern before applying the nonlinear hip rotation.
 arc=np.arange(24,len(leg))
 leg=np.concatenate((leg[:24],CubicSpline(arc,leg[24:],axis=0)(np.linspace(24,len(leg)-1,22))))
 leg[-1]=legs[s]
 # Add ease in the side panel at the bend, above the pocket.
 outside=smooth((s*np.sin(angles(28))-.53)/.46)
 leg[:,:,0]+=s*outside*.63*smooth((leg[:,:,2]-73.7)/7)*smooth((88-leg[:,:,2])/5)
 # The outside panel travels fully with the thigh from the strap down.
 stop=69+4.7*smooth((s*np.sin(angles(28))-.23)/.45)
 gridpatch('leg','pants',leg,smooth((legs[s][None,:,2]-leg[:,:,2])/(legs[s][None,:,2]-stop)))
 exec(open('cargo.py',encoding='utf-8-sig').read())
