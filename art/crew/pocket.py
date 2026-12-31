# Cut a trapezoid with curved hand entries, pinch down along the seams.
def depth(panel,x,z):
 front=panel[:,12:37]
 return np.interp(z,[np.interp(x,q[:,0],q[:,2]) for q in front],
                  [np.interp(x,q[:,0],q[:,1]) for q in front])
pocket=[]
for z,w,bulge in [(97.45,13,.22),(97.95,13.7,.52),(99,13.9,.93),(101,13.95,1.46),(103.5,13.7,1.74),(104,13.57,1.77),(106,11.48,1.82),(108,10,1.86),(110,9,1.8),(112,8.46,1.61),(114,8.1,1.24),(115,8,.88),(116,7.6,.49),(116.38,7,.14)]:
 ring=oval(40,z,w,bulge*.65,bulge*.36,p=.55)
 for pt in ring:
  pt[1]+=depth(waist,pt[0],z)-.22
 pocket.append(ring)
pocket=np.array(pocket)
gridpatch('pocket','team',pocket,smooth((118-pocket[:,:,2])/20),caps=(0,-1),rows=[(97,13,.2),(116,7,.14)])

