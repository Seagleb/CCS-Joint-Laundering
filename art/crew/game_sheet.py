"""Same game cameras, same scale and lighting, before and after."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import sys
renders=Path(__file__).resolve().parent/'renders'
last=sys.argv[1] if len(sys.argv)>1 else max(p.name[:2] for p in renders.glob('*_light_22.jpg'))
board=Image.new('RGB',(1600,1824),'#131924')
draw=ImageDraw.Draw(board)
def label(x,y,text,size,colour='#f7edd6'):
 draw.text((x,y),text,font=ImageFont.load_default(size),fill=colour)
def place(view,rect,x,y,w,h):
 with Image.open(renders/(number+'_'+view+'.jpg')) as source:
  crop=source.crop(rect)
  if crop.size!=(w,h):
   crop=crop.resize((w,h),Image.Resampling.LANCZOS)
  board.paste(crop,(x,y))
label(20,14,'JOINT LAUNDERING    /    AFTER HOURS',29)
label(1310,19,'IN-GAME COMPARISON',22,'#67e2d1')
for i,number in enumerate(('35',last)):
 x=20+i*788
 label(x,64,'ROUND '+number+'     /     '+('ORIGINAL CUT','FINAL CUT')[i],21,('#ffbb5a','#67e2d1')[i])
 for j,c in enumerate((311,773,1311)):
  place('light',(c-165,0,c+165,900),x+259*j,103,254,693)
 label(x,812,'HOOD PROFILE   /   SLEEVE IN CARRY',18)
 place('close',(1150,0,1557,456),x,846,407,456)
 place('backs',(337,89,698,545),x+411,846,361,456)
 label(x,1319,'SQUAT   /   SEAT, POCKET AND FOOTWEAR',18)
 place('bow',(555,470,945,900),x,1353,390,430)
 place('squat',(519,451,897,881),x+394,1353,378,430)
board.save(renders/(last+'_comparison.jpg'),quality=88,subsampling=0)
