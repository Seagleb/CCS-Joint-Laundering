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
art=artwork()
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
 if not key.endswith('End'):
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
 if key=='tail':
  seam((H-1-Y)-10,X)
  shade-=.11*hill(v,.29)
  ao-=.26*hill(v,.34)
 if key in ('vest','thigh','shin','cap','shaft','belt','collar','strap','pouch','bib','flap','cargo','sock'):
  seam(border-10,X)
 if key=='cap':
  seam(((u*6)%1-.5)*W/6,Y)
  # Embroidered pair of suds and a flash of reflected light
  xx=(u-.5)*75;yy=(v-.645)*17
  ring=np.sqrt((xx+.62)**2+(yy-.21)**2)
  logo=(abs(ring-1.42)<.37)|(abs(np.sqrt((xx-1.42)**2+(yy+1.38)**2)-.65)<.27)|((abs(xx-1.61)*1.2+abs(yy-.9))<1.03)
  col[logo]=[253,244,211];tint[logo]=0;hgt+=logo*.69
  shade*=.86+.14*np.clip((1-v)*3,0,1)
 if key in ('thigh','shin','vest'):
  seam((abs(u-.5)-.25)*W,Y)
  shade*=1-.082*hill(abs(u-.5)-.25,.064)
 if key=='vest':
  seam((v-.207+.056*np.cos(4*pi*u))*H,X,4.6)
  # Trace the fixed side of the rotating armhole with a shallow welt.
  # End the stitching at the transverse yoke seam.
  half=np.abs(u-.5)
  wrap=np.abs(half-.25)
  width=.057+.042*hill(v-.101,.112)
  d=(wrap-width+.005*np.tanh((half-.25)*22))*W
  fade=np.clip((.207-.056*np.cos(4*pi*u)-v)*44,0,1)
  thread=hill(d-6,1.96)*np.clip(.65+.64*np.sin(.45*Y),0,1)
  shade+=fade*(.066*thread-.106*hill(d,3.8)+.035*hill(d-5,3))
  hgt+=fade*(.76*thread-1.11*hill(d,3.8)+.47*hill(d-5,3))
  ao-=.15*hill(v-.917,.096)+.19*hill(v,.087)+.15*hill(u-.5,.019)
  shade-=.09*hill(v-.765,.021)*(1+.35*np.cos(27*u))+.039*hill(v-.86,.073)
  shade+=.04*hill(v-.729,.017)
  # Recess the slash pockets in the same cloth. Rounded welts follow
  # the curved surface without any shadow-casting floating geometry.
  along=(abs(u-.5)-.094)*101
  down=(v-.608)*75
  length=.72*along+.694*down
  gap=.72*down-.694*along
  tip=np.maximum(0,abs(length)-4.83)
  dist=np.hypot(tip,gap)
  lip=np.hypot(tip,gap-.89)
  cut=np.clip((.51-dist)*6+.5,0,1)
  shade+=.084*hill(lip,.61)-.24*hill(lip-.71,.18)-.08*hill(lip-1.04,.32)
  tint*=1-cut
  col+=cut[:,:,None]*([30,34,52]-col)
  hgt+=2.14*hill(lip,.61)-2.38*hill(dist,.39)
  ao-=.18*hill(dist,.81)
  a=(u+.5)%1-.5
  ix=(a/.262+.5)*479;iy=((v-.189)/.396)*479
  # Area filter in pattern space before transfer to the island.
  from scipy.ndimage import map_coordinates
  decal=np.stack([map_coordinates(channel,[iy,ix],order=1,mode='constant') for channel in art.transpose(2,0,1)],2)
  alpha=decal[:,:,3]/255*((ix>0)&(ix<479)&(iy>0)&(iy<479))
  tint*=1-alpha;col=col*(1-alpha[:,:,None])+decal[:,:,:3]*alpha[:,:,None];hgt+=.16*alpha
  rough-=alpha*26
 if key=='sleeve':
  # The top closes at a small polar chart. Keep the crown continuous.
  shade+=.11*hill(v,.067)
  hgt*=np.clip(v*13,0,1)
  # Dark rib knit wraps under the edge and into the facing.
  trim=np.clip((v-knit_start)*H+.5,0,1)
  inside=np.clip((v-knit_end)*22,0,1)
  rib=np.cos(2*pi*58*u)*trim*(1-inside)
  col+=trim[:,:,None]*([62,69,89]-col)
  tint*=1-trim
  rough+=trim*17
  hgt+=.32*rib
  shade+=.07*rib-.36*inside
  ao-=.32*inside
  seam((v-knit_start+.019)*H,X)
  # Broad drag fold below the deltoid, with a soft lit return.
  drag=(v-.49+.031*np.cos(4*pi*u+.7)+.034*np.cos(2*pi*u))
  hgt+=2.8*hill(drag,.047)-1.5*hill(drag-.052,.032)
  shade+=.033*hill(drag,.047)-.043*hill(drag-.052,.032)
 if key in ('thigh','shin'):
  ao-=.23*hill(v,.17)+.14*hill(v-1,.18)
  shade+=.08*hill(u-.5,.11)
  for i in range(4):
   f=(v-.63-.1*i+.065*np.sin(u*12+i*2.4))*H
   hgt+=1.65*hill(f,10)-1.2*hill(f-14,7)
   shade+=.045*hill(f,10)-.077*hill(f-14,8)
 if m=='leather':
  hgt+=.11*noise(1.4)
  rough+=noise(3)*7
 if m in ('rubber','slate','sole'):
  hgt*=.26
  shade=1+(shade-1)*.66
 if key=='seat':
  seam(np.minimum(u,1-u)*W,Y,2.45)
  shade-=.083*hill(v-.79,.33)
 # Use the same drill on the seat and the curved inside-leg panels.
 side=1 if owner.endswith('L') else -1
 if key=='thigh':
  across=side*(u-.5)
  cut=-.102-.089*np.clip((v-.23)*2.1,0,1)+.015*np.cos(9*v)
  rear=.461-.141*(.5+.5*np.tanh((.334-v)*13))
  # Wrap from the inner thigh, across the back, toward the pocket.
  panel=np.maximum(cut-across,across-rear)
  weight=np.clip((.85-v)*14,0,1)
  inset=np.clip(.5+panel*151,0,1)*weight
  shade-=.118*inset
  rough-=14*inset
  seam(panel*W,Y,2.15)
  # Folds radiating away from the fork and compressed above the knee.
  for y0,angle,reach in [(.36,.54,.21),(.415,.33,.17),(.66,-.44,.25),(.713,.31,.23)]:
   q=v-y0-angle*across+side*(.014+.039*across)*np.cos(14*y0)
   fade=.82*hill(across+.061,reach)
   shade+=fade*(.061*hill(q,.022)-.096*hill(q-.022,.013))
   hgt+=fade*(2.45*hill(q,.019)-1.9*hill(q-.02,.016))
  # Muted wipe marks just in front of the cargo pocket.
  wipe=hill(across-.115-.17*(v-.39),.041)*hill(v-.39+.036*side,.077)
  wipe*=np.clip(.58+.26*broad+.09*fine,0,1)
  shade-=.157*wipe
  rough-=33*wipe
 if key=='seat':
  shade-=.119+.052*hill(v-1,.4)
  rough-=14
 if key in ('thigh','shin'):
  rear=np.minimum(u,1-u)
  level=.762 if key=='thigh' else .351
  q=v-level+.051*np.cos(19*rear)
  press=hill(rear,.17)
  hgt+=press*(3*hill(q,.021)-1.8*hill(q-.028,.016))
  shade+=press*(.068*hill(q,.018)-.116*hill(q-.029,.016))
 # Edge polish follows the mouldings. Keep soft dust separate from rubs.
 if key in ('shoe','sole','tread','fox','plate','knee','belt','sleeve','cuff','bootlip'):
  broken=np.clip(.58+.27*broad+.12*fine,0,1)
  dust=rub=0
  if key=='shoe':
   toe=hill(u-.5,.126)
   dust=.135*hill(v-1,.206)+.13*toe*hill(v-.77,.14)
   rub=toe*(.21*hill(v-.775+.24*(u-.49)*side,.026)+.13*hill(v-.83,.053))
  if key in ('sole','tread','fox'):
   dust=(.15 if key!='fox' else .055)*(.53+.47*v)
   rub=.19*hill(v-.22,.087)
  if key in ('plate','knee'):
   rub=(.18*hill(v-.73,.065)+.11*hill(v-.45,.093))*hill(u-.47,.265)
   dust=.09*hill(v-.58,.3)*hill(u-.5,.2)
  if key=='belt':rub=.23*hill(border-7,4)
  if key=='sleeve':rub=.16*hill(v-knit_end+.022,.014)
  if key in ('bootlip','cuff'):rub=.12*hill(border-4,3)
  dust=dust*(.44+.56*broken)
  rub=rub*broken
  if m=='team' and key=='cuff':
   shade+=rub
  else:
   col+=np.asarray(dust)[...,None]*([155,144,128]-col)+np.asarray(rub)[...,None]*([181,186,194]-col)
  rough+=dust*180-rub*145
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
 # Roll the reinforced panel into the hidden thigh pole without
 # shrinking the seam and the edge highlight into a bright button.
 if key=='thigh':
  blend=np.clip(v/.112,0,1)
  blend=blend*blend*(3-2*blend)
  shade=.846+blend*(shade-.846)
  hgt*=blend
  ao=.84+blend*(ao-.84)
 if key in ('seatEnd','thighEnd'):
  ao*=.84
  col*=.846
  hgt*=.15
 def reduce(a):
  return np.clip(a.reshape(h,2,w,2,-1).mean((1,3)),0,255).astype('uint8')
 dy,dx=np.gradient(hgt)
 normal=np.stack([-dx,dy,np.ones_like(dy)],2);normal/=np.linalg.norm(normal,axis=2,keepdims=True)
 return [reduce(col*(shade*(.59+.41*ao))[:,:,None]),reduce(np.stack([255*ao,rough,X*0+b],2)),reduce(128+127*normal),reduce(255*tint)]
