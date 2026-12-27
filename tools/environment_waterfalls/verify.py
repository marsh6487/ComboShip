from mesh import *
from pathlib import Path
import struct
d0=read('base.o2r')
d=read(name)
assert set(d0)==set(d)
assert {k for k in d if d[k]!=d0[k]}=={p+k for k in ['waterfall','waterfall_vtx','waterfall_tex','foam','foam_vtx']}
assert zipfile.ZipFile(name).testzip()==None
for k,v in d.items():
 if v.startswith(b'<'):E.fromstring(v)
for key,n0,n1 in [('waterfall',12,14),('foam',2,4)]:
 original=grid(unpack(d0,key),n0)
 f=unpack(d,key);a=grid(f,n1)
 assert len(a)==292
 assert np.abs(a[:,:,:5]).max()<=32767 and a[:,:,5:].min()>=0 and a[:,:,5:].max()<=255
 for j in [0,-1]:
  assert set(map(tuple,original[:,j,:3])).issubset(set(map(tuple,a[:,j,:3])))
 norms=[]
 for x,y,z in [(0,1,2),(0,2,3)]:
  u=np.cross(f[:,y,:3]-f[:,x,:3],f[:,z,:3]-f[:,x,:3]);assert np.all(np.linalg.norm(u,axis=1)>0)
  norms.append(u/np.linalg.norm(u,axis=1,keepdims=True))
 assert ((norms[0]*norms[1]).sum(axis=1)>0).all()
 print(key,len(f)*2,'triangles. Original outer boundary anchors verified. Index, grid, range, area and quad winding checks passed.')
 if key=='waterfall':
  normal=a[:,3,:3]-a[:,0,:3];normal[:,1]=0
  assert ((np.diff(a[:,:,:3],axis=1)*normal[:,None]).sum(axis=2)>=0).all()
  assert (np.diff(a[:,3:,1],axis=1)<0).all()
  print('Drop descends continuously and advances toward water at every sampled station.')
assert struct.unpack_from('<IIIIffI',d[p+'waterfall_tex'],64)==(1,512,512,1,32.,16.,1048576)
assert len(d[p+'waterfall_tex'])==1048576+92
print('All 17 other entries byte-identical including scene bindings and impact actor resources.' if len(d)==22 else str(len(d)-5)+' other entries unchanged.')
for path in ('base.o2r',name): print(hashlib.sha256(Path(path).read_bytes()).hexdigest(),path)
