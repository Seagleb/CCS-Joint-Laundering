from PIL import Image,ImageDraw
import sys
a=Image.new('RGB',(1550,1160),'#1b1b28')
def add(p,x,y,w,h):
 b=Image.open(p+'.png');b.thumbnail((w,h),Image.Resampling.LANCZOS);a.paste(b,(x,y))
add('tmp/line',0,0,1550,620);add('tmp/face',0,630,580,510);add('tmp/scale',590,630,544,510)
for i,key in enumerate(('hall_light','money_counter')):add('../ref/game_'+key,1144,630+244*i,406,240)
ImageDraw.Draw(a).text((1150,1118),'SPIN CYCLE   /   '+sys.argv[1]+'     •     2, 5, 15 m    |    Arm fit proxies',fill='white')
a.save('renders/'+sys.argv[1]+'.jpg',quality=94,subsampling=0)
a.thumbnail((1220,950));a.save('tmp/review.jpg',quality=92)
if sys.argv[1]=='comparison':
 import shutil
 for key in ['line','face','scale','palette','print','front']:
  shutil.copyfile('tmp/'+key+'.png','renders/'+key+'.png')
