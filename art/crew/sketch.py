from PIL import Image, ImageDraw
im=Image.new('RGB',(1000,440),'#98949b')
d=ImageDraw.Draw(im)
ink='#1f2334'; trouser='#373954'; gold='#ffd252'; white='#ffeecc'
for i,c in enumerate(['#fd7220','#14bbab','#ae54ce']):
 x=110+i*213
 def r(a,b,w,h,k,R=5): d.rounded_rectangle((x+a-w,b-h,x+a+w,b+h),R,k)
 def p(points,k): d.polygon([(x+a,b) for a,b in points],k)
 for s in [-1,1]:
  r(20*s,292,18,90,trouser,14)
  r(21*s,320,16,19,ink if i!=2 else c)
  r(22*s,367,15,24,ink)
  r(25*s,394,20,12,ink)
  r(25*s,401,20,4,gold if i==1 else trouser)
  r(53*s,174,12,43,ink,10);r(54*s,220,13,23,'#2256b5',10)
  r(44*s,133,17,26,c if i!=1 else ink,15)
 r(0,169,39,66,c if i!=1 else ink,18)
 r(0,80,26,33,ink,23)
 if i==0:
  r(0,110,32,12,'#cf4c1c');r(0,52,28,18,c,17);r(-7,64,36,4,c)
  r(0,81,24,12,trouser);r(0,79,21,8,'#7fdde4');r(-5,97,12,8,trouser)
  r(0,201,39,9,ink);r(-3,201,10,6,gold);r(21,213,13,15,trouser)
  r(0,157,2,34,ink);r(-19,142,10,4,white)
 if i==1:
  r(0,80,34,42,c,28);r(0,84,24,30,ink,22)
  r(0,80,17,5,gold);r(0,200,34,68,c)
  for s in [-1,1]:r(s*23,132,5,24,c)
  r(0,196,23,16,ink)
 if i==2:
  r(0,59,27,17,trouser,17);r(0,69,30,7,gold)
  for s in [-1,1]:r(s*11,85,9,8,white,8)
  p([(-36,110),(28,110),(6,156)],ink);p([(-40,135),(39,189),(38,209),(-40,154)],trouser)
 d.text((x-47,414),['A   Spin cycle','B   Dip tank','C   Courier'][i],ink)
for j,name in enumerate(['hall_light','money_counter']):
 a=Image.open('../ref/game_'+name+'.png');a.thumbnail((360,220));im.paste(a,(640,6+214*j))
im.save('renders/concepts.png')
