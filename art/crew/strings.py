# Braided cords, seated through rolled eyelets. Let the ends hang unevenly.
part=parts['Torso']
for s in [-1,1]:
 x=s*4.35
 z=148.8
 y=depth(body,x,z)
 disc('socket','ink',x,y-.48,z,1.21,1.05)
 disc('eyelet','steel',x,y+.4,z,.94,.42)
 disc('hole','black',x,y+.78,z,.62,.14)
 zs=np.linspace(128.9+s*1.43,z,16)
 path=[]
 for i,h in enumerate(zs):
  a=x+s*(.81*sin(i*.36+.71*s)+(.036 if s==1 else .13)*(15-i))*(1-i/15)
  b=depth(body,a,h)+.77+.47*(i/15)**2
  path.append((h,.455,.455,b,a))
 loft('cord','cream',path,12)
 h,_,_,b,a=path[0]
 loft('tip','steel',[(h-2.24,.44,.44),(h-2.03,.52,.52),(h+.24,.52,.52),(h+.4,.48,.48)],12,a,b)
 pad('knot','cream',a,b,h+.91,.7,.72,.71,12,.85)

