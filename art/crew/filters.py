for s in [-1,1]:
 start_filter=len(part[1])
 for key,m,y,r,h in [('valve','ink',10.65,3.54,4),('filter','gold',14,3.28,1.2),('grill','rubber',15.1,2.57,.45)]:
  disc(key,m,s*6.22,y,162.45,r,h,24)
 for j in [-1,0,1]:pad('vent','slate',s*6.22,15.58,162.45+j*1.22,2.18-.4*abs(j),.22,.25,12,.42)
 for point in part[1][start_filter:]:
  a,b=point[0]-s*6.22,point[1]-13.5
  point[0]=s*6.22+cos(.22)*a+s*sin(.22)*b
  point[1]=13.5+cos(.22)*b-s*sin(.22)*a
