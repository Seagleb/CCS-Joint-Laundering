# Stitch the two top edges lower and shorten the bags to end
# before the first knee ring. Every accessory keeps Follow = 1.
materials.update(aqua=('31d6d1',116,0),berry=('f33689',117,0))
def pocket_bend(x,y,z,t,i):
 return x-s*(.044*(y+.4)**2-.051*(z-66)),y,z-.044*y
if s<0:
 # Pressed edges, a hollow under the lip and one soft bellows.
 loft('cargo','nylon',[(61.56,.51,5.38),(61.91,.91,6.01),(62.5,1.24,6.14),
      (63.25,1.34,6.16),(64.9,1.18,5.98),(66.8,1.31,6.09),
      (68.32,1.13,6.02),(69.85,.76,5.75)],20,-18.56,-.23,.59,pocket_bend)
 loft('flap','ink',[(67.22,.65,5.61),(67.56,1.08,6.1),(68.08,1.13,6.21),
      (70.27,.91,6.19),(71.17,.66,5.99),(71.5,.41,5.7)],20,-19.06,-.23,.53,pocket_bend)
 pad('tab','team',-20.08,2.36,68.54,.32,1.01,2.13,12,.56,pocket_bend)
else:
 pad('sling','ink',18.35,-.35,66.22,1.14,5.27,4.54,16,.55,pocket_bend)
 tools=len(part[1])
 # Aluminium can with a rolled shoulder, valve collar and a fat cap.
 loft('can','cream',[(63.8,2.75,2.75),(64.2,3.05,3.05),(77,3.05,3.05),(77.4,3,3)],20,20.2,1.92)
 loft('dome','berry',[(77,3.11,3.11),(77.42,3.18,3.18),(77.79,3.01,3.01),(78.83,2.39,2.39),(79.52,1.49,1.49)],20,20.2,1.92)
 loft('collar','steel',[(79.23,1.47,1.47),(79.43,1.63,1.63),(79.8,1.56,1.56)],16,20.2,1.92)
 pad('cap','gold',20.2,1.92,80.53,.97,.98,.82,12,.85)
 disc('jet','black',20.2,2.85,80.64,.32,.11,12)
 pad('marker','cream',20.5,-3,70.64,1.34,1.34,6.26,12,.86)
 pad('lid','aqua',20.5,-3,77.31,1.44,1.44,1.91,12,.85)
 pad('wrap','nylon',20.02,.24,67.18,3.86,5.89,4.03,20,.58)
 pad('stripe','ink',20.02,.24,70.52,3.95,6,.85,20,.56)


 # Lean the whole kit around the outside of the thigh, drawing the
 # upper strap in against the cloth. Caps and walls move together.
 for pt in part[1][tools:]:
  u,v,z=pt
  a,b=(u-20.2)*.77,(v-.24)*.76
  pt[0]=19.74+.947*a+.322*b+.041*(z-70)
  pt[1]=-3.08-.322*a+.947*b
  pt[2]=61.49+.655*(z-63.15)
