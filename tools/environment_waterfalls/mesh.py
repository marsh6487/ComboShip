import numpy as np,zipfile,xml.etree.ElementTree as E,hashlib
p='custom/cor/lake_hylia_continuous_cliff/'
def read(path):
 with zipfile.ZipFile(path) as z:return {n:z.read(n) for n in z.namelist()}
def unpack(data,name='waterfall'):
 v=np.array([[int(x.get(k)) for k in 'XYZSTRGBA'] for x in E.fromstring(data[p+name+'_vtx'])])
 f=[]
 for x in E.fromstring(data[p+name]):
  if x.tag=='LoadVertices':
   o=int(x.get('VertexOffset')); c=int(x.get('Count'));assert c<=32 and o+c<=len(v) and int(x.get('VertexBufferIndex'))==0
  if x.tag=='Triangles2':
   a=[int(x.get('V'+k)) for k in ['00','01','02','12']]; assert max(a)<c and min(a)>=0 and int(x.get('V10'))==a[0] and int(x.get('V11'))==a[2]
   f.append(v[o+np.array(a)])
 return np.array(f)
def grid(f,n):
 q=f.reshape(-1,n,4,9)
 assert (q[:,:-1,3]==q[:,1:,0]).all() and (q[:,:-1,2]==q[:,1:,1]).all()
 a=np.concatenate([q[:,:,0],q[:, -1:,3]],axis=1)
 b=np.concatenate([q[:,:,1],q[:, -1:,2]],axis=1)
 assert (a[1:]==b[:-1]).all()
 return np.concatenate([a,b[-1:]])

name='zzzzzzzz_Lake_Hylia_Waterfall_and_Splash.unbound.o2r'
def pack(data,key,a,speed):
 # Retain the original display state and texture binding. No changes to the actor.
 dl=data[p+key].decode().split('  <LoadVertices')[0]
 import re
 dl=re.sub(r'<ScrollTexture [^>]+>',f'<ScrollTexture Tile="0" SpeedX="0" SpeedY="{speed}" />',dl)
 verts=[];batch={};commands=[]
 def flush():
  if not batch:return
  commands.append(f'  <LoadVertices Path="{p+key}_vtx" VertexBufferIndex="0" VertexOffset="{len(verts)}" Count="{len(batch)}" />')
  verts.extend(batch);commands.extend(tris);batch.clear();tris.clear()
 tris=[]
 for i in range(len(a)-1):
  for j in range(a.shape[1]-1):
   face=[tuple(a[x,y]) for x,y in [(i,j),(i+1,j),(i+1,j+1),(i,j+1)]]
   if len(set(batch).union(face))>30:flush()
   x,y,z,w=[batch.setdefault(v,len(batch)) for v in face]
   tris.append(f'  <Triangles2 V00="{x}" V01="{y}" V02="{z}" V10="{x}" V11="{z}" V12="{w}" Flag0="0" Flag1="0" />')
 flush()
 data[p+key]=(dl+'\n'.join(commands)+'\n  <EndDisplayList />\n</DisplayList>').encode()
 data[p+key+'_vtx']=('<Vertex Version="0">\n'+''.join('  <Vtx '+' '.join(f'{k}="{v}"' for k,v in zip('XYZSTRGBA',row))+' />\n' for row in verts)+'</Vertex>').encode()
 assert (grid(unpack(data,key),a.shape[1]-1)==a).all()
def save(fn,d):
 with zipfile.ZipFile(fn,'w') as z:
  for k,v in sorted(d.items()):z.writestr(zipfile.ZipInfo(k,(2026,12,26,0,0,0)),v,compress_type=8,compresslevel=9)
def build():
 from pathlib import Path
 assert hashlib.sha256(Path('base.o2r').read_bytes()).hexdigest()=='ef78ab57af8dcb74ad380b9f8f63f50a1a30a847eabc37d42c96b52910103a6d'
 d=read('base.o2r')
 orig=grid(unpack(d),12);foam=grid(unpack(d,'foam'),2)
 leng=np.linalg.norm(np.diff(orig[:,6,:3],axis=0),axis=1)
 dist=np.r_[0,leng.cumsum()]
 # Preserve all original stations, even the five very short joins.
 ss=np.r_[np.concatenate([np.linspace(dist[i],dist[i+1],max(1,round(l/47)),endpoint=False) for i,l in enumerate(leng)]),dist[-1]]
 def resample(m):return np.stack([np.interp(ss,dist,col) for col in m.T],axis=1)
 rear=resample(orig[:,0,:3]);lip=resample(orig[:,6,:3]);foot=resample(orig[:,-1,:3])
 # Normal over the cliff edge, positive toward the lake.
 normal=lip-rear;normal[:,1]=0;normal/=np.linalg.norm(normal,axis=1)[:,None]
 span=np.sum((foot-lip)*normal,axis=1)
 s=ss; fade=np.clip(np.minimum(s,s[-1]-s)/290,0,1)
 def noise(a,b,c):return .5*np.sin(s/a+.6)+.32*np.cos(s/b+1.9)+.18*np.sin(s/c+2.5)
 fold=noise(82,32,17); chop=noise(31,23,16); broad=noise(243,122,51)
 mass=np.clip(.59+.49*fold+.25*chop+.18*broad,.04,1)
 H=lip[:,1]-foot[:,1]
 # The lip retreats most in the thinner channels. The downstream edge stays fixed.
 crest=lip+normal*((-67+36*fold+20*chop+17*broad)*fade)[:,None]
 crest[:,1]+=fade*(9*fold+6*chop)
 # A smooth transition over the rim, then near-vertical, spreading into the foot.
 rows=[]; phase=144*noise(152,85,38)+32*chop
 def add(xyz,uv,rgb,alpha):
  rows.append(np.column_stack([xyz,(s-s[-1]*.5)*1.79+44*fold+36*broad,uv+phase,rgb,alpha*fade]))
 for f,a,col in [(0,10,[91,150,161]),(.48,166,[54,136,151]),(.8,226,[43,134,132]),(1,244,[54,155,142])]:
  x=rear*(1-f)+crest*f
  x[:,1]+=np.sin(f*np.pi)*(3+9*chop)
  color=col+np.clip(.24+.31*chop+.19*fold,0,.75)[:,None]*[96,70,60]
  add(x,-(1-f)*560,color,a)
 for t,base,lit in [
 (.006,[69,170,153],.12),(.022,[95,186,164],.18),(.052,[113,197,177],.30),(.102,[141,204,187],.44),
 (.18,[160,213,205],.61),(.295,[175,218,218],.69),(.44,[196,226,224],.77),(.61,[209,231,230],.83),(.77,[224,241,239],.87),(.89,[235,246,244],.9),(1,[233,247,248],.95)]:
  # Parabolic launch with bounded forward displacement. Vary the amount of
  # aeration and bow from channel to channel. No separate overlapping curtains.
  u=(1-np.exp(-1.75*np.sqrt(t)))/(1-np.exp(-1.75))
  x=crest*(1-u)+foot*u
  x[:,1]=crest[:,1]*(1-t)+foot[:,1]*t
  x+=normal*(np.clip((125*fold+66*chop+44*broad),-span*.64,span*.64)*u*(1-u)*fade)[:,None]
  white=np.clip((mass-.50)*1.32+.15*np.sin(s/27+6*t)+lit*.28,0,.94)
  color=base+white[:,None]*(np.array([255,255,253])-base)
  add(x,(crest[:,1]-x[:,1])*1.86+226*u,color,248 if t<1 else 212)
 a=np.rint(np.stack(rows,axis=1)).astype(int)
 pack(d,'waterfall',a,2)
 # Keep anchors of the underlying foam apron; raise an uneven, rounded roll over the join.
 fr=[]; anchor=resample(foam[:,1,:3]);start=resample(foam[:,0,:3]);end=resample(foam[:,2,:3])
 for t,al in [(0,0),(.26,128),(.48,198),(.70,141),(1,32)]:
  x=(start*(1-t*2)+anchor*t*2 if t<=.5 else anchor*(2-2*t)+end*(2*t-1))
  x[:,1]+=np.sin(np.pi*t)*(24+17*chop+11*fold)
  x+=normal*((14+14*mass)*np.sin(np.pi*t))[:,None]
  fr.append(np.column_stack([x,(s-s[-1]/2)*2.44,t*735+phase,np.tile([239,251,250],(len(s),1)),fade*al]))
 b=np.rint(np.stack(fr,axis=1)).astype(int)
 pack(d,'foam',b,1)
 tex=Path('froth.rgba').read_bytes();assert len(tex)==512*512*4
 import struct
 hdr=bytearray(d[p+'waterfall_tex'][:92]);struct.pack_into('<II',hdr,68,512,512);struct.pack_into('<ffI',hdr,80,32.,16.,len(tex))
 d[p+'waterfall_tex']=bytes(hdr)+tex
 save(name,d)
 print(len(s),span.min(),span.max(),a.shape,b.shape)
 print(a[np.searchsorted(s,dist[25]),:,:3])
if __name__=='__main__':build()
