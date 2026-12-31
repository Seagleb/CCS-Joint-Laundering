"""Hand-cut splash silhouettes and the softer cone of paint around them."""
def ink(u,v,key,owner,col,tint,shade,hgt,rough,fine,broad):
 cyan=[36,237,221];pink=[255,53,140];white=[255,246,217];yellow=[255,208,37]
 def spray(color,x,y,rx,ry,angle=0,drips=(),spots=(),strength=1):
  dx=(u-x)/rx;dy=(v-y)/ry
  a=dx+angle*dy
  b=dy
  theta=np.arctan2(b,a)
  dist=np.hypot(a,b)
  edge=.83+.17*np.cos(3*theta+1.6)+.12*np.cos(7*theta)+.097*np.sin(13*theta+1)+.069*broad
  wet=np.clip((edge-dist)*10,0,1)
  for i,j,r in spots:
   drop=np.hypot((a-i),(b-j))
   wet=np.maximum(wet,np.clip((r-drop+.016*broad)*17,0,1))
  for x0,length,width in drips:
   d=dx-x0-.023*np.sin(4*dy)
   D=np.maximum(abs(d)-width*(.74+.28*np.cos(3*dy)),np.maximum(dy-length,.11-dy))
   D=np.minimum(D,np.hypot(d,dy-length)-width*1.38)
   wet=np.maximum(wet,np.clip(.48-D*26,0,1))
  mist=np.exp(-.63*dist**2)*np.clip(.81+.51*fine+.16*broad,0,1)
  alpha=strength*np.maximum(wet,.79*mist)
  col[:]+=alpha[:,:,None]*(color-col)
  tint[:]*=1-alpha
  hgt[:]+=.52*alpha
  rough[:]-=42*alpha
 spots=[(-1.22,.27,.18),(-.84,-.93,.14),(.55,-1.37,.23),(1.28,-.4,.15),(1.54,.18,.09),(.93,1.14,.12),(-.62,1.21,.16)]
 if key=='body':
  spray(cyan,.584,.579,.043,.076,.66,[(.29,3.24,.071),(-.35,1.93,.11)],spots)
  spray(white,.626,.475,.011,.021,.34,spots=spots[:3])
  spray(pink,.547,.687,.016,.028,-.25,spots=spots)
 if key=='sleeve' and owner=='SleeveR':
  spray(pink,.354,.655,.106,.053,.82,spots=spots)
  spray(yellow,.421,.686,.048,.027,.86,spots=spots)
  spray(white,.298,.701,.025,.015,spots=spots)
 if key=='leg' and owner=='ThighR':
  for i in range(4):
   spray([cyan,cyan,white,cyan][i],.411+.022*i,.265+.009*i,.01,.054-.006*i,-1.4, strength=.77)
  spray(white,.401,.229,.058,.042,-.4,spots=spots[:3],strength=.7)
 if key=='shoe':
  if owner=='FootL':
   spray(pink,.58,.69,.078,.127,.52,spots=spots)
   spray(white,.49,.77,.021,.056,spots=spots)
  else:spray(cyan,.391,.695,.035,.085,.25,spots=spots)

