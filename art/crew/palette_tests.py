"""Reorder only scratch copies to see all eight inks in the fixed game cameras."""
from pathlib import Path
import shutil,json
colors=json.loads(Path("palette.json").read_text())
for name,order in [("cool",[2,5,0,1,6,4,7,3]),("warm",[3,6,1,0,7,2,5,4]),("blue",[1,2,4,6,5,7,3,0])]:
 root=Path("tmp")/name
 (root/'shots').mkdir(exist_ok=True,parents=True)
 for item in [Path("crew.glb"),*Path(".").glob("crew_*.png")]:
  shutil.copyfile(item,root/item.name)
 (root/"palette.json").write_text(json.dumps([colors[k] for k in order]))
