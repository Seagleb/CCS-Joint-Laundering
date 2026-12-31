"""Pattern-space relief bake. Two samples per axis, reduced after normal reconstruction."""
from PIL import ImageDraw
from scipy.ndimage import gaussian_filter
import numpy as np
rng=np.random.default_rng(811)
def artwork():
 im=Image.new('RGBA',(480,480))
 d=ImageDraw.Draw(im)
 ink='#191c34';paper='#fff2cc';mint='#44e3b5';sea='#168784';blue='#4ebbed';yellow='#ffbf28'
 def disk(x,y,r,c):
  d.ellipse((x-r,y-r,x+r,y+r),c)
 def bubble(x,y,r):
  for f,c in [(1,ink),(.78,paper),(.56,blue)]:disk(x,y,f*r,c)
  disk(x-.27*r,y-.28*r,.23*r,paper)
 def sparkle(x,y,r):
  d.polygon([(x,y-r),(x+r*.23,y-.25*r),(x+r,y),(x+.23*r,y+.25*r),(x,y+r),(x-r*.23,y+.25*r),(x-r,y),(x-r*.23,y-.25*r)],paper)
 for x,y,r in [(90,98,34),(145,51,18),(394,365,34),(385,76,24)]:bubble(x,y,r)
 d.rounded_rectangle((72,88,388,431),48,ink)
 d.rounded_rectangle((93,109,367,408),31,paper)
 d.rounded_rectangle((110,128,212,153),11,ink)
 disk(331,141,18,ink);disk(331,141,10,yellow);disk(286,141,11,ink)
 for c,r in [(ink,113),(blue,92),(ink,77)]:disk(231,275,r,c)
 d.polygon([(37,242),(144,246),(286,202),(410,214),(394,347),(301,335),(157,381),(42,365)],ink)
 d.polygon([(54,260),(148,263),(289,220),(394,232),(380,329),(295,317),(154,363),(58,348)],mint)
 d.polygon([(60,273),(148,278),(151,345),(64,333)],sea)
 d.polygon([(301,237),(378,246),(370,311),(301,301)],sea)
 disk(104,305,18,mint);disk(337,272,18,mint)
 for x,y in [(198,298),(253,280)]:
  disk(x,y,27,ink);disk(x,y,17,paper);disk(x+7,y-5,11,ink)
 d.line([(220,328),(235,330),(256,314)],ink,9)
 bubble(374,188,35);bubble(433,144,21);sparkle(40,176,44);sparkle(438,291,39);sparkle(302,50,34)
 return np.array(im.rotate(8,Image.Resampling.BICUBIC))
exec(open('ink.py',encoding='utf-8-sig').read())
art=artwork()
# Mist is independent of the crisp stencil. Drips run under gravity.
from scipy.ndimage import maximum_filter
mask=art[:,:,3].astype('f')/255
halo=gaussian_filter(maximum_filter(mask,23),10)
draw=Image.fromarray(art)
d=ImageDraw.Draw(draw)
for x,y,k,r in [(142,397,66,5),(162,397,42,3),(355,370,57,6),(75,332,59,3),(406,293,82,4)]:
 d.line((x,y,x,y+k),fill='#191c34',width=2*r)
 d.ellipse((x-r-1,y+k-r,x+r+1,y+k+r+2),fill='#191c34')
art=np.array(draw)
def paint(w,h,key,m,owner):
 W,H=2*w,2*h
 c,r,b=materials[m]
 Y,X=np.mgrid[:H,:W].astype('f');u=X/(W-1);v=Y/(H-1)
 def hill(a,s):return np.exp(-(a/s)**2)
 def noise(size):
  a=rng.standard_normal((H,W),dtype='f')
  if size:a=gaussian_filter(a,size,mode='wrap')
  # A blur wider than a tiny end chart can leave almost constant
  # values. Centre before normalising so the mean cannot blow up.
  a-=a.mean()
  return a/max(a.std(),.002)
 col=np.empty((H,W,3),'f');col[:]=list(bytes.fromhex(c))
 cloth=m in ('team','ink','pants','nylon') and key not in ['cuff','bill','binding','edge']
 tint=np.full((H,W),float(m=='team'),'f')
 fine=noise(0);broad=noise(10)
 hgt=fine*.042+broad*.075
 rough=r+broad*4+fine*2
 ao=np.ones_like(X)
 shade=1+.011*broad+.006*fine
 if cloth:
  hgt+=.078*np.sin(1.49*(X+Y))+.055*np.cos(1.67*(X-Y))+.11*noise(1)
  rough+=12
 if not key.endswith('End') and key not in ('body','waist','seat','leg','hood'): 
  border=np.minimum(Y,H-1-Y)
  shade*=.97+.052*(.5-v)+.053*hill(border-4,3)
  ao-=.081*hill(border,3)
 def seam(distance,along,width=2.9):
  nonlocal hgt,shade,ao
  line=hill(distance,width)
  stitch=hill(abs(distance)-width*2.4,width*.56)*np.clip(.68+np.sin(along*.46),0,1)
  hgt+=.81*stitch-1.22*line+.58*hill(abs(distance)-width*1.53,width)
  shade+=.084*stitch-.137*line+.046*hill(abs(distance)-width*1.5,width)
  ao-=.08*line
 def crease(d,width,amount):
  nonlocal shade,hgt,ao
  valley=hill(d,width)
  roll=hill(d+1.68*width,1.34*width)
  shade+=amount*(.062*roll-.112*valley)
  hgt+=amount*(2.47*roll-2.55*valley)
  ao-=.057*amount*valley
 side=1 if owner.endswith('L') else -1
 if key=='seat':ao-=.22
 if key=='leg':
  seam((abs(u-.5)-.25)*W,Y,2.9*np.clip(v/.09,.09,1))
  seam((v-.946)*H,X)
  ao-=.22*hill(v,.13)+.14*hill(v-1,.078)
  shade-=.093*hill((u-.5)*side+.238,.116)
  shade+=.054*hill(u-.54,.135)
  for i,(z,rate,size) in enumerate([(.25,.34,.014),(.344,-.35,.012),(.427,.39,.013),(.532,-.21,.014),(.68,.32,.016),(.763,-.41,.013),(.827,.21,.011),(.907,-.16,.012)]):
   t=(u-.5)*side
   a=t+.128*np.cos(i*1.84+side)
   crease(v-z-a*rate*side+.019*np.sin(13*a+i*2.13+side),size,hill(a,.106)*.72)
  # Two oblique drag folds from the rear seam towards the legs.
  rear=((u+.5)%1-.5)*side
  crease(v-.093+.022*side+.29*rear+.012*np.cos(14*rear+side),.015,hill(rear-.014,.103)*(.58-.14*side)*smooth(v/.03))
  crease(v-.163-.021*side+.16*rear+.018*np.sin(15*rear+side),.014,hill(rear+.062,.103)*.45)
  t=(u-.5)*2*pi
  crease(v-.911+.029*side*np.sin(t)+.009*np.cos(t),.014,1.12*smooth((side*np.sin(t)+.85)/1.12))
  for i in range(4):
   crease(v-.416-.052*i+.037*np.cos(u*13+1.12*i),.012,hill(np.minimum(u,1-u),.14)*.94)
 if key=='sleeve':
  seam((u-.5+.25*side)*W,Y)
  seam(v*H-11,X,3.1)
  t=(u-.5)*2*pi
  a=side*np.sin(t)
  c=np.cos(t)
  # Match broad troughs in the pattern to the sculpted elbow rings.
  crease(v-.403-.008*side-.057*a,.018,smooth((c+.70)/1.49)*(.93+.29*a))
  crease(v-.518+.01*side+.051*a,.019,smooth((c+.65)/1.46)*(.69-.28*a))
  crease(v-.724-.021*a,.015,.72+.22*a+.20*c)
  crease(v-.673+.029*a,.014,.74*hill(a-.72,.53)*hill(c,.89))
 if key=='body':
  # Pull from the armholes inwards, fading well before the ties.
  dist=abs(u-.5)
  reach=hill(dist-.124,.053)*smooth((.17-dist)/.023)
  crease(v-.604-1.74*(dist-.135),.023,reach*1.04)
  crease(v-.685+.77*(dist-.135),.019,reach*.61)
 if key=='hood':
  for i in range(3):
   crease(v-.67-.096*i+.09*np.cos(2*pi*u+i*.32)+.037*np.sin(13*u+2*i),.021,hill(abs(u-.5)-.233,.132))
 if key=='waist':
  for i in range(3):
   crease(v-.49-.107*i+.077*np.sin(4*pi*u+1.41*i)+.053*np.cos(6*pi*u+2.1*i),.034,.67*(1-hill(u-.5,.178)))
 if key in ('cargo','flap','wrap','sling'):
  seam(border-8,X,2)
 if key=='cup':
  # Recessed stripe on the sidewall, bleached by wear near the floor.
  stripe=np.clip((.054-abs(v-.306))*52,0,1)
  col+=stripe[:,:,None]*([218,218,218]-col)
  tint[:]=stripe
  shade-=.19*hill(v-1,.23)
  hgt-=.6*hill(v-.306,.047)
  rough-=16
 if key=='shoe':
  seam((abs(u-.5)-.148+.065*np.sin(4*v))*W,Y,2)
  panel=hill(abs(u-.5)-.255,.082)
  stripe=(v-.6-.15*np.cos(4*pi*u))
  wear=panel*np.clip((.074-abs(stripe))*39,0,1)
  col+=wear[:,:,None]*([158,170,185]-col)
  hgt+=.83*wear
  shade-=.23*hill(v,.24)
  shade+=.094*hill(v-.715,.08)
 if key=='can':
  stripe=np.cos(u*pi*8+v*9)>0
  col[stripe]=[232,36,117]
  col[abs(v-.17)<.086]=[36,43,65]

 if key=='body':
  a=(u+.5)%1-.5
  ix=(a/.294+.5)*479;iy=((v-.176)/.80)*479
  # Area filter in pattern space before transfer to the island.
  from scipy.ndimage import map_coordinates
  mist=map_coordinates(halo,[iy,ix],order=1)*np.clip(.53+.24*fine+.14*broad,0,1)
  tint*=1-mist
  col+=mist[:,:,None]*([249,51,146]-col)
  decal=np.stack([map_coordinates(channel,[iy,ix],order=1,mode='constant') for channel in art.transpose(2,0,1)],2)
  alpha=decal[:,:,3]/255*((ix>0)&(ix<479)&(iy>0)&(iy<479))
  tint*=1-alpha;col=col*(1-alpha[:,:,None])+decal[:,:,:3]*alpha[:,:,None];hgt+=.16*alpha
  rough-=alpha*26
 if key=='hood':
  fade=1+4*hill(u-.5,.133)
  seam((v-.099)*H*fade,X,3.4)
  seam((v-.135)*H*fade,X,2.2)
  seam((np.minimum(u,1-u)-.057)*W,Y,3.1)
  shade-=.19*hill(v-1,.14)
 if key=='sleeve':
  shade*=1-.27*(v>knit_start)-.21*(v>knit_end)
 if key=='waist':
  shade*=1-.25*(v>.786)
  rib=np.cos(2*pi*116*u)*(v>.786)
  hgt+=.53*rib;shade+=.073*rib
  seam((v-.775)*H,X)
 if key=='pocket':
  seam(border-11,X)
  seam((abs(u-.5)-.204)*W,Y)
  shade*=.969
 if key=='cord':hgt+=.45*np.sin(.76*X+.84*Y)
 if key=='sleeve':
  rib=np.cos(2*pi*49*u)*(v>knit_start)*(v<knit_end)
  hgt+=.59*rib;shade+=.084*rib
  seam((v-knit_start+.013)*H,X)
 if key=='mask':
  # The soft respirator seal turns under the harder cheek panels.
  dist=abs(u-.5)-.284-.035*np.cos((v-.51)*6.28)
  shade*=1-.42*np.clip(.5+dist*41,0,1)
  hgt+=1.7*hill(dist,.011)
  rough+=21*np.clip(.5+dist*41,0,1)
 if key=='zip':
  steps=np.sin(Y*.82+4*u);shade+=.28*steps;hgt+=.52*steps
 if m=='glass':
  # Wrap a cool, broken skylight reflection over the polar pattern of the lens.
  x=u*2-1;y=v*2-1
  if key.endswith('End'):x=x*.04;y=y*.05
  sky=np.clip(.56-.65*y,0,1)*(1-.9*hill(y+.91,.54))
  col[:]=[16,42,76];col+=sky[:,:,None]*[26,158,164]
  bar=hill(y+.19-.125*x,.089)*hill(x+.42,.38)+.41*hill(y+.42-.125*x,.063)*hill(x-.61,.2)
  col+=bar[:,:,None]*[109,69,51]
  shade=1-.21*hill(abs(y)-1,.16)+fine*.003
  hgt*=.12
  rough=48+broad*3
 if key in ('body','sleeve','leg','shoe'):
  ink(u,v,key,owner,col,tint,shade,hgt,rough,fine,broad)
 def reduce(a):
  return np.clip(a.reshape(h,2,w,2,-1).mean((1,3)),0,255).astype('uint8')
 dy,dx=np.gradient(hgt)
 normal=np.stack([-dx,dy,np.ones_like(dy)],2);normal/=np.linalg.norm(normal,axis=2,keepdims=True)
 return [reduce(col*(shade*(.59+.41*ao))[:,:,None]),reduce(np.stack([255*ao,rough,X*0+b],2)),reduce(128+127*normal),reduce(255*tint)]
