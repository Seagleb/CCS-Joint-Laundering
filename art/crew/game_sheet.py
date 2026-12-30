"""Arrange crops from the retained game captures without recolouring them."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import os,sys
os.chdir(Path(__file__).resolve().parent)
renders=Path("renders")
current=sys.argv[1] if len(sys.argv)>1 else max(p.stem.split('_')[0] for p in renders.glob('[0-9][0-9]_row.jpg'))
def panel(key,rect,box):
 im=Image.open(renders/(key+".jpg")).convert("RGB")
 if rect:im=im.crop(rect)
 x,y,w,h=box
 im.thumbnail((w,h),Image.Resampling.LANCZOS)
 board.paste(im,(x+(w-im.width)//2,y+(h-im.height)//2))
def label(text,x,y,size=20,color="#e2e8ea"):
 ImageDraw.Draw(board).text((x,y),text,font=ImageFont.load_default(size),fill=color)
def save(key):
 board.save(renders/(key+".jpg"),quality=88,subsampling=0)
if int(current)>20:
 board=Image.new("RGB",(1600,1064),"#131922")
 label("SPIN CYCLE    /    CASH CLEANER SIMULATOR",20,14,24)
 label("IN-GAME FIT STUDY",1382,18,18,"#e2ba74")
 for pos,(num,desc) in enumerate([("20","RIGID WAIST"),(current,"BENDING WAIST")]):
  x=18+790*pos
  label(num+"    "+desc,x,65,19,"#e2ba74")
  panel(num+"_squat",(505,276,895,704),(x,102,390,428))
  panel(num+"_squat",(1072,170,1454,598),(x+394,102,382,428))
  panel(num+"_run",(83,284,667,534),(x,536,584,250))
  panel(num+"_squat",(159,379,347,629),(x+588,536,188,250))
  panel(num+"_close",(0,385,664,715),(x,792,514,256))
  panel(num+"_back",(345,512,603,768),(x+518,792,258,256))
 save(current+"_comparison")
 sys.exit(0)
board=Image.new('RGB',(1600,1188),'#151b24')
label("SPIN CYCLE    /    CASH CLEANER SIMULATOR",20,13,26)
label("IN-GAME FIT STUDY",1380,20,18,"#e2ba74")
for i,(name,desc,box) in enumerate([
 ("14_close","14    ORIGINAL SHOULDER",(0,0,727,780)),
 (current+"_close",current+"    SET-IN SLEEVES",(0,0,727,780)),
 (current+"_back",current+"    REAR PRINT",(92,90,819,870))]):
 x=16+522*i
 panel(name,box,(x,60,516,554))
 label(desc,x+4,625,17)
panel(current+"_squat",(444,115,1044,900),(16,667,376,493))
panel(current+"_light",(95,0,543,900),(400,667,246,493))
panel(current+"_far",None,(659,667,903,493))
save(current+"_comparison")
board=Image.new("RGB",(1600,1054),"#151b24")
label("EIGHT INKS    /    HALL, DARK ROOM AND DISTANCE",16,11,23)
for i,(name,source,side) in enumerate([
 ("ORANGE",current+"_dark",0),("BLUE",current+"_blue_dark",0),("GREEN",current+"_cool_dark",0),
 ("RED",current+"_warm_dark",0),("PURPLE",current+"_dark",1),("YELLOW",current+"_blue_dark",1),
 ("TEAL",current+"_cool_dark",1),("PINK",current+"_warm_dark",1)]):
 x=8+198*i
 mid=1306 if side else 306
 panel(source,(mid-173,36,mid+173,504),(x,413,194,263))
 label(name,x+3,687,16)
 center=[130,317,506,692,881,1073,1261,1454][i]
 panel(current+"_row",(center-96,174,center+96,520),(x,51,194,350))
for i,key in enumerate((current+"_far",current+"_cool_far",current+"_warm_far",current+"_blue_far")):
 panel(key,(491,318,958,625),(8+396*i,738,390,280))
save(current+"_inks")
