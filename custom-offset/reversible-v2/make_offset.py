import struct,math,collections,pathlib,sys
root=pathlib.Path(__file__).resolve().parents[2]
out=pathlib.Path(__file__).resolve().parent
bases={"FrontCassette":"OPTIONAL_Front_Plate_FrontCassette_Filter_x5.stl","BehindFan":"OPTIONAL_Front_Plate_BehindFan_Filter_x5.stl","LinearSlots":"SHARED_Front_Fan_LockPlate_LinearSlots_x5.stl"}
planes=[15.,30.,224.,239.]
def sub(a,b):return tuple(x-y for x,y in zip(a,b))
def cross(a,b):return(a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
def dot(a,b):return sum(x*y for x,y in zip(a,b))
def norm(t):return cross(sub(t[1],t[0]),sub(t[2],t[0]))
def clip(poly,p,k):
 r=[]
 for a,b in zip(poly,poly[1:]+poly[:1]):
  ia=(a[0]-p)*k>=0;ib=(b[0]-p)*k>=0
  if ia:r.append(a)
  if ia!=ib:
   lo,hi=sorted((a,b));u=(p-lo[0])/(hi[0]-lo[0]);r.append((p,lo[1]+u*(hi[1]-lo[1]),lo[2]+u*(hi[2]-lo[2])))
 return r
def f32(x):return struct.unpack("<f",struct.pack("<f",x))[0]
def warp(p):
 x,y,z=p
 if x<=15 or x>=239:dx=0
 elif x<30:dx=-9*(x-15)/15
 elif x<=224:dx=-9
 else:dx=-9*(239-x)/15
 return(f32(x+dx),f32(y),f32(z))
for key,name in bases.items():
 raw=(root/"stls"/name).read_bytes();n=struct.unpack_from("<I",raw,80)[0]
 old=[];new=[]
 for i in range(n):
  f=struct.unpack_from("<12fH",raw,84+50*i);tri=[tuple(f[j:j+3]) for j in (3,6,9)];old.append(tri)
  for lo,hi in zip([-1e9]+planes,planes+[1e9]):
   if max(p[0] for p in tri)<lo or min(p[0] for p in tri)>hi:continue
   pp=clip(clip(tri,lo,1),hi,-1);pp=[p for j,p in enumerate(pp) if j==0 or p!=pp[j-1]]
   if len(pp)>1 and pp[0]==pp[-1]:pp.pop()
   if len(pp)<3 or all(p[0]==hi for p in pp):continue
   for j in range(1,len(pp)-1):
    t=[warp(p) for p in (pp[0],pp[j],pp[j+1])];nn=norm(t)
    if dot(nn,nn)<1e-16:continue
    assert dot(nn,norm(tri))>0
    new.append(t)
 es=collections.Counter(tuple(sorted((a,b))) for t in new for a,b in zip(t,t[1:]+t[:1]))
 assert set(es.values())=={2}, collections.Counter(es.values())
 vol=lambda ts:sum(dot(t[0],cross(t[1],t[2]))/6 for t in ts)
 assert abs(vol(old)-vol(new))<.3
 ov={p for t in old for p in t};nv={p for t in new for p in t}
 assert {p for p in ov if p[0]<14 or p[0]>240}=={p for p in nv if p[0]<14 or p[0]>240}
 assert {warp(p) for p in ov if 30<p[0]<224}<=nv
 buf=bytearray(b"DGX Tower 9 mm Offset; outer rack mounts unchanged".ljust(80,b" "))+struct.pack("<I",len(new))
 for t in new:
  r=norm(t);m=math.sqrt(dot(r,r));buf+=struct.pack("<12fH",*(v/m for v in r),*(v for p in t for v in p),0)
 dst=out/(key+"_Offset9_base.stl");dst.write_bytes(buf)
 print(key,"base",len(new),"triangles; rack and central features verified")
