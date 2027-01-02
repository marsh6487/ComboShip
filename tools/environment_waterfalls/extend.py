import mesh as m
from mesh import read,save,pack,grid,unpack,np,E
import re,hashlib,zipfile
from pathlib import Path
texture=read(m.name)[m.p+'waterfall_tex']
K='custom/cor/kokiri_graveyard_passage/'
B='custom/cor/lake_hylia_great_bay_curtain/'
def inputfile(pattern,sha):
 f=next(Path('inputs').glob(pattern))
 assert hashlib.sha256(f.read_bytes()).hexdigest()==sha
 return f
def interp(x,arr,n):
 coords=np.r_[np.concatenate([np.linspace(i,i+1,max(1,int(np.ceil((b-a)/n))),endpoint=False) for i,(a,b) in enumerate(zip(x,x[1:]))]),len(x)-1]
 return np.stack([np.interp(coords,np.arange(len(x)),v) for v in arr.T],axis=1)
def curtain(top,foot,bridge):
 ids=2 if bridge else 0
 x=top[:,ids];s=x-x[0];phase=np.sin(s*.14)*.55+np.sin(s*.34)*.29+.16*np.cos(s*.46)
 a=[]
 for t in [0,.009,.024,.052,.095,.155,.24,.36,.51,.68,.84,1.]:
  u=(1-np.exp(-1.55*np.sqrt(t)))/(1-np.exp(-1.55))
  pos=top*(1-u)+foot*u
  pos[:,1]=top[:,1]*(1-t)+foot[:,1]*t
  if bridge:
   pos[:,0]+=(7+2.3*phase)*u+3*phase*u*(1-u)
  else:
   pos[:,2]+=phase*26*u*(1-u)
  rgb=np.array([np.interp(t,[0,.04,.18,.48,1],v) for v in [[55,105,169,209,244],[160,194,218,236,251],[145,178,208,230,251]]]).reshape(1,3)
  col=rgb+(255-rgb)*np.clip(.18+.48*phase+.09*np.cos(.19*s+t*6),0,.83)[:,None]
  alpha=136 if bridge else (182-55*t**4)
  a.append(np.column_stack([pos,s*(6.9 if bridge else 5.4),120*u+4.3*(top[:,1]-pos[:,1])+53*phase,col,alpha+phase*11]))
 return np.rint(np.stack(a,axis=1)).astype(int)
def check(f):
 assert np.max(np.abs(f[:,:,:5]))<=32767 and f[:,:,5:].min()>=0 and f[:,:,5:].max()<=255
 n=[]
 for x,y,z in [(0,1,2),(0,2,3)]:
  n.append(np.cross(f[:,y,:3]-f[:,x,:3],f[:,z,:3]-f[:,x,:3]))
 assert ((n[0]*n[1]).sum(axis=1)>0).all()
def output(f,d,changed):
 o=Path('addons')/f.name
 save(o,d);z=read(o);src=read(f)
 assert set(z)==set(src) and set(k for k in z if z[k]!=src[k])=={m.p+k for k in changed}
 for k in changed:
  v=z[m.p+k]
  if v.startswith(b'<'):E.fromstring(v)
 assert zipfile.ZipFile(o).testzip() is None
 print(o,hashlib.sha256(o.read_bytes()).hexdigest(),len(d)-len(changed),'entries unchanged')
def kokiri():
 f=inputfile('*Irene*','8a310b2a6714e1fa0bdc1f5cb43deada623edfdfb9cb0284d1ecffc1c51648f2')
 m.p=K;d=read(f);old=grid(unpack(d),12)
 edges=interp(old[:,0,0],np.column_stack([old[:,0,:3],old[:,-1,:3]]),7)
 a=curtain(edges[:,:3],edges[:,3:],False)
 pack(d,'waterfall',a,2)
 check(unpack(d));d[K+'waterfall_tex']=texture
 for k in ['spray','whitewater']:
  d[K+k]=re.sub(b'SpeedX="-1" SpeedY="[35]"',b'SpeedX="0" SpeedY="2"',d[K+k])
  check(unpack(d,k))
 for i in [0,-1]:assert set(map(tuple,old[:,i,:3])).issubset(set(map(tuple,a[:,i,:3])))
 output(f,d,['waterfall','waterfall_tex','waterfall_vtx','spray','whitewater'])
def split(d):
 dl=d[B+'draw'].decode()
 a,b=dl.split('  <PipeSync />\n  <LoadTextureBlock Path="'+B+'impact_tex"')
 return a,'  <PipeSync />\n  <LoadTextureBlock Path="'+B+'impact_tex"'+b
def bridge():
 f=inputfile('*Curtain*','ac909b9aa01be7afe91a964fce2d8faa71975c6203e9add0dd08ded4d5d1d7cc')
 m.p=B;d=read(f);a,b=split(d)
 def vtx(k):return np.array([[int(v.get(c)) for c in 'XYZSTRGBA'] for v in E.fromstring(d[B+k+'_vtx'])])
 v=vtx('curtain').reshape(-1,3,4,9)
 top=np.vstack([v[:,2,1,:3],v[-1,2,2,:3]])
 bottom=np.vstack([v[:,0,0,:3],v[-1,0,3,:3]])
 edges=interp(top[:,2],np.column_stack([top,bottom]),5)
 sheet=curtain(edges[:,:3],edges[:,3:],True)
 assert set(map(tuple,top)).issubset(set(map(tuple,sheet[:,0,:3])))
 d[B+'curtain']=a.encode()
 pack(d,'curtain',sheet,2)
 check(unpack(d,'curtain'))
 dl=d.pop(B+'curtain').decode().split('  <EndDisplayList')[0]
 # Maintain both strips and the deliberate opening. The central ridge
 # projects to meet the new foot without changing either outer edge.
 v=vtx('impact')
 mask=v[:,0]==-1933
 v[mask,0]=-1927
 v[mask,1]+=np.rint(4+2*np.sin(.13*v[mask,2])).astype(int)
 v[mask,8]=185
 root=E.fromstring(d[B+'impact_vtx'])
 for node,row in zip(root,v):
  for key,val in zip('XYZSTRGBA',row):node.set(key,str(val))
 d[B+'impact_vtx']=E.tostring(root)
 b=b.replace('SpeedX="2"','SpeedX="1"')
 d[B+'draw']=(dl+b).encode();d[B+'curtain_tex']=texture
 check(v.reshape(-1,4,9))
 output(f,d,['draw','curtain_vtx','curtain_tex','impact_vtx'])
if __name__=='__main__':kokiri();bridge()
