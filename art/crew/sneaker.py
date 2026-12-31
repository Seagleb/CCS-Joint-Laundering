# Continuous cupsole. Roll the sidewall over the toe and curl up
# the edge of the contact patch, leaving the heel planted.
def bumper(u,v,z,t,i):
 u,v,h=toe(u,v,z,t,i)
 return u,v,h+1.66*smooth((v-14)/6)*smooth((z-2)/2.35)
loft('cup','cream',[(0,6.93,14.56),(.14,7.35,14.98),(.51,7.61,15.24),
 (1,7.67,15.31),(2.9,7.68,15.32),(3.28,7.65,15.28),(3.42,7.58,15.23),
 (3.61,7.65,15.29),(4.22,7.64,15.27),(4.5,7.48,15.09),(4.6,7.14,14.73)],32,x,5,.69,bumper)

# Flat cotton tapes swept across the tongue with an over-under crossing.
def lace(points,width=.388):
 path=np.asarray(points)
 tangent=np.gradient(path[:,:2],axis=0)
 tangent/=np.linalg.norm(tangent,axis=1)[:,None]
 grid=[]
 for (a,b,h),(dx,dy) in zip(path,tangent):
  ring=[]
  for t in angles(6):
   i=a-dy*width*sin(t)
   j=b+dx*width*sin(t)
   z=10.87-.51*(j-10.5)+h+.245*cos(t)
   ring.append([x+i+.065*s*j,j,z])
  grid.append(ring)
 gridpatch('lace','cream',np.array(grid),caps=(0,-1),rows=[(0,width,.245)]*2)
for k in range(3):
 for direction in [-1,1]:
  lace([(4.33*t,8.63+2.24*k+1.12*t*direction,
         .22+.42*(direction==(-1)**k)*(1-t*t)-.56*t**6)
         for t in np.linspace(-1,1,7)])
for sign in (-1,1):
 lace([(sign*a,8.11+b+.17*s*sign*a,h) for a,b,h in
       [(0,0,1.31),(1.9,-.69,1.51),(3.29,-.89,1.55),(4.21,-.63,1.42),
        (4.52,.09,1.24),(4,.81,1.06),(3.25,1,1.03),(1.47,.71,1.09),(0,.1,1.17)]],.325)
 lace([(sign*a,b,h) for a,b,h in [(0,8.21,1.18),(1.61,9.2,1.29),(3.23,10.37,1.16),
       (4.24,11.32,.77),(4.88,11.58,-.22)]],.302)
pad('tie','cream',x+.52*s,8.24,13.23,.85,.77,.64,10,.72)
