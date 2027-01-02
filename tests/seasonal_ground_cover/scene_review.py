#!/usr/bin/env python3
"""Offline archive replay: supplied Lake Hylia XML triangle batches, archive textures,
actual production FieldGrass emitted on IsGround-approved terrain, and a wetness
concept shader. This is not a booted game: actor animation, native display-list
effects, N64 lighting/combiner, alternate weather packs, collision and audio are not replayed.
"""
import argparse, ctypes as C, math, re, struct, subprocess, zipfile
from pathlib import Path
from functools import lru_cache
import xml.etree.ElementTree as ET
import numpy as np
from PIL import Image, ImageDraw, ImageFont
ROOT=Path(__file__).resolve().parents[2]
PREFIX='scenes/shared/spot06_scene/'

# User-provided archive can contain both binary stock and XML authored lists.
# Only render explicit authored XML resources; never synthesize missing geometry.
def archive_mesh(archive):
    z=zipfile.ZipFile(archive);paths=set(z.namelist())
    @lru_cache(None)
    def xml(path):return ET.fromstring(z.read(path))
    @lru_cache(None)
    def vertices(path):
        a=np.array([[int(v.attrib[k]) for k in ('X','Y','Z','S','T','R','G','B','A')] for v in xml(path)],dtype=np.float32)
        return a
    @lru_cache(None)
    def material(path):
        node=xml(path)
        refs=[e.attrib['Path'] for e in node if e.tag=='SetTextureImage']
        if not refs or refs[0] not in paths:return None
        tex=refs[0]
        sz=next((e.attrib for e in node if e.tag=='SetTileSize' and e.attrib['T']=='0'),None)
        if sz is None:return None
        du=(int(sz['Lrs'])-int(sz['Uls']))/4+1
        dv=(int(sz['Lrt'])-int(sz['Ult']))/4+1
        color=next((e.attrib for e in node if e.tag=='SetPrimColor'),{})
        rgba=np.array([int(color.get(k,255)) for k in 'RGBA'])/255
        tree=tex.rsplit('/',1)[-1]
        # Wetness trial classification is material-specific, not a blanket tint.
        turf=tree in ('s06_yuka_01_60F80','s06_yama_01_55780','spot06_sceneTex_0184B8','spot06_sceneTex_018CB8')
        water='water' in tree.lower() or 'LakeHyliaWater' in tree
        stem=('ki_' in tree or 'enki' in tree or 'kusa' in tree or 'tuta' in tree)
        stone=('kabe' in tree or 'iseki' in tree or 'hasi' in tree)
        soil=('yuka_' in tree or 'hatake' in tree)
        wettype=0 if water else 1 if turf else 4 if soil else 2 if stone else 3 if stem else 0
        lit=any(e.tag=='SetGeometryMode' and 'G_LIGHTING' in e.attrib for e in node)
        return tex,du,dv,rgba,wettype,lit
    @lru_cache(None)
    def readtex(path):
        raw=z.read(path);ty,w,h=struct.unpack_from('<III',raw,64)
        if not 0<w<=16384 or not 0<h<=16384:raise ValueError(path)
        # OTR texture versions 0 and 1 have different headers.
        version=struct.unpack_from('<I',raw,8)[0]
        if len(raw)==92+w*h*4:data=raw[92:]
        elif len(raw) in (80+w*h*2,92+w*h*2):
            packed=np.frombuffer(raw[-w*h*2:],dtype='>u2')
            rgba=np.empty((w*h,4),np.uint8)
            rgba[:,0]=((packed>>11)&31)*255//31
            rgba[:,1]=((packed>>6)&31)*255//31
            rgba[:,2]=((packed>>1)&31)*255//31
            rgba[:,3]=(packed&1)*255
            data=rgba.tobytes()
        else:
            raise ValueError(f'{path}: unsupported texture {ty} {w}x{h}, length {len(raw)}')
        return w,h,data
    draws=[]
    for root in sorted(paths):
        if not re.fullmatch(PREFIX+r'spot06_room_0DL_[0-9A-Fa-f]+',root):continue
        if not z.read(root).startswith(b'<DisplayList'):continue
        mat=None
        for cmd in xml(root):
            if cmd.tag!='CallDisplayList':continue
            path=cmd.attrib['Path']
            if '/mat_' in path:
                mat=material(path)
            elif '_tri_' in path and mat is not None:
                loads={}
                output=[]
                for t in xml(path):
                    if t.tag=='LoadVertices':
                        info=t.attrib; arr=vertices(info['Path']);start=int(info['VertexOffset']);count=int(info['Count']);slot=int(info['VertexBufferIndex'])
                        for i,row in enumerate(arr[start:start+count]):loads[slot+i]=row
                    elif t.tag=='Triangle1' or t.tag=='Triangles1':
                        ix=[int(t.attrib[k]) for k in ('V00','V01','V02')]
                        output.extend(loads[i] for i in ix)
                    elif t.tag=='Triangles2':
                        ix=[int(t.attrib[k]) for k in ('V00','V01','V02','V10','V11','V12')]
                        output.extend(loads[i] for i in ix)
                if not output:continue
                tex,du,dv,rgba,wettype,lit=mat
                a=np.array(output)
                pos=a[:,:3]/60
                uv=a[:,3:5]/32/np.array([du,dv])
                # Derive face normals from submitted geometry; source color channels
                # in lit batches are signed vertex normals, not literal vertex RGB.
                v=pos.reshape(-1,3,3)
                n=np.cross(v[:,1]-v[:,0],v[:,2]-v[:,0])
                n=n/np.maximum(np.linalg.norm(n,axis=1,keepdims=True),1e-8)
                n=np.repeat(n,3,axis=0)
                if lit:
                    norm=a[:,5:8].copy(); norm[norm>=128]-=256
                    norm/=np.maximum(np.linalg.norm(norm,axis=1,keepdims=True),1e-8)
                    valid=np.linalg.norm(norm,axis=1)>.5
                    n[valid]=norm[valid]
                    col=np.full((len(pos),3),1.)
                else:col=a[:,5:8]/255
                col=col*rgba[:3]
                try:td=readtex(tex)
                except ValueError as e:print('skip',e);continue
                val=np.column_stack((pos,n,uv,col)).astype(np.float32)
                draws.append((root,path,tex,val,td,wettype,lit))
    print('Archive rendered sections:',len(draws),'triangles:',sum(len(v)//3 for _,_,_,v,_,_,_ in draws),flush=True)
    return draws

# GLES3/Mesa EGL pbuffer, no display/window required.
U,I,P,F,S=C.c_uint,C.c_int,C.c_void_p,C.c_float,C.c_char_p
egl=C.CDLL('libEGL.so.1');gl=C.CDLL('libGLESv2.so.2')
def bind(lib,name,rest,*args):
    fn=getattr(lib,name);fn.restype=rest;fn.argtypes=list(args);return fn
def E(n,r,*a):return bind(egl,'egl'+n,r,*a)
def G(n,r,*a):return bind(gl,'gl'+n,r,*a)
def ints(*a):return (I*len(a))(*a)
def setup(w,h):
    disp=E('GetPlatformDisplay',P,U,P,P)(0x31DD,None,None)
    assert disp and E('Initialize',U,P,P,P)(disp,None,None)
    assert E('BindAPI',U,U)(0x30A0)
    cfg=P();cnt=I()
    assert E('ChooseConfig',U,P,P,P,I,P)(disp,ints(0x3033,1,0x3040,0x40,0x3024,8,0x3023,8,0x3022,8,0x3021,8,0x3025,24,0x3038),C.byref(cfg),1,C.byref(cnt)) and cnt.value
    surf=E('CreatePbufferSurface',P,P,P,P)(disp,cfg,ints(0x3057,w,0x3056,h,0x3038))
    ctx=E('CreateContext',P,P,P,P,P)(disp,cfg,None,ints(0x3098,3,0x3038))
    assert surf and ctx and E('MakeCurrent',U,P,P,P,P)(disp,surf,surf,ctx)
    print('GL',G('GetString',S,U)(0x1F01).decode(),flush=True)
def program(v,f):
    sh=[]
    for kind,source in [(0x8B31,v),(0x8B30,f)]:
        s=G('CreateShader',U,U)(kind);b=source.encode()
        G('ShaderSource',None,U,I,P,P)(s,1,(S*1)(b),(I*1)(len(b)));G('CompileShader',None,U)(s)
        ok=I();G('GetShaderiv',None,U,U,P)(s,0x8B81,C.byref(ok))
        if not ok.value:
            log=C.create_string_buffer(16384);G('GetShaderInfoLog',None,U,I,P,P)(s,len(log),None,log);raise RuntimeError(log.value.decode())
        sh.append(s)
    p=G('CreateProgram',U)()
    for s in sh:G('AttachShader',None,U,U)(p,s)
    G('LinkProgram',None,U)(p);ok=I();G('GetProgramiv',None,U,U,P)(p,0x8B82,C.byref(ok))
    if not ok.value:raise RuntimeError('program link failed')
    return p
def loc(p,name):return G('GetUniformLocation',I,U,S)(p,name.encode())
def uf(p,n,v):G('Uniform1f',None,I,F)(loc(p,n),v)
def ui(p,n,v):G('Uniform1i',None,I,I)(loc(p,n),v)
def u3(p,n,v):G('Uniform3f',None,I,F,F,F)(loc(p,n),*map(float,v))
def um(p,n,v):
    a=np.ascontiguousarray(v.T,dtype=np.float32)
    G('UniformMatrix4fv',None,I,I,U,P)(loc(p,n),1,0,a.ctypes.data)
def texture(w,h,b):
    t=U();G('GenTextures',None,I,P)(1,C.byref(t));G('BindTexture',None,U,U)(0x0DE1,t.value)
    for k,v in ((0x2801,0x2703),(0x2800,0x2601),(0x2802,0x2901),(0x2803,0x2901)):G('TexParameteri',None,U,U,I)(0x0DE1,k,v)
    G('TexImage2D',None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,0x8058,w,h,0,0x1908,0x1401,C.cast(C.c_char_p(b),P));G('GenerateMipmap',None,U)(0x0DE1)
    return t.value
def buffer(data):
    b=U();G('GenBuffers',None,I,P)(1,C.byref(b));G('BindBuffer',None,U,U)(0x8892,b.value)
    data=np.ascontiguousarray(data,dtype=np.float32)
    G('BufferData',None,U,C.c_ssize_t,P,U)(0x8892,data.nbytes,data.ctypes.data,0x88E4)
    return b.value,len(data)
def attrs(b,layout,stride):
    G('BindBuffer',None,U,U)(0x8892,b)
    for i,n,off in layout:
        G('EnableVertexAttribArray',None,U)(i);G('VertexAttribPointer',None,U,I,U,U,I,P)(i,n,0x1406,0,stride,P(off))

V='''#version 300 es
precision highp float;
layout(location=0) in vec3 p;layout(location=1) in vec3 n;layout(location=2) in vec2 uv;layout(location=3) in vec3 color;
uniform mat4 VP;out vec3 world,normal,tint;out vec2 tx;
void main(){world=p;normal=n;tx=uv;tint=color;gl_Position=VP*vec4(p,1.);}
'''
# Wetness approximates the per-material WetnessReview::Shade concept.
COMMON='''
float sat(float x){return clamp(x,0.,1.);}
vec3 wetShade(vec3 dry,float wet,float absorb,float facing,float pool,float micro){
float pooled=smoothstep(.0,1.,sat((wet-.55)/.45))*sat(pool);
vec3 diffuse=dry*(1.-wet*(.15+.31*absorb));
float f=.022+.978*pow(1.-sat(facing),5.);
float film=wet*(f*(.28+.72*pooled)+.40*pooled*(.68+.32*micro));
vec3 sky=vec3(.66,.76,.83)*(.79+.21*micro);
vec3 result=mix(diffuse,sky,sat(film));
float glint=pooled*.12*pow(sat(micro),5.)*(1.-.55*sat(facing));
return result+vec3(.82,.9,.95)*glint;
}
'''
FRAG='''#version 300 es
precision highp float;
uniform sampler2D tex;uniform int wettype,season;uniform float wet,lit;
uniform vec3 eye,sky;
in vec3 world,normal,tint;in vec2 tx;out vec4 outColor;
'''+COMMON+'''
void main(){
vec4 t=texture(tex,tx);
if(t.a<.38)discard;
vec3 n=normalize(normal); if(length(normal)<.1)n=vec3(0,1,0);
vec3 sun=normalize(vec3(.34,.86,-.34));
float light=mix(1.,.70+.30*max(.0,dot(n,sun)),lit);
vec3 dry=t.rgb*tint*light;
if(season==1 && wettype==1) dry*=vec3(1.13,.89,.72);
if(season==1 && wettype==3)dry*=vec3(1.15,.93,.74);
float facing=abs(dot(normalize(eye-world),n));
float pool=(wettype==2?1.:wettype==4?.70:.20)*smoothstep(.25,.68,.55+.25*sin(world.x*3.2+sin(world.z*2.3))+.20*cos(world.z*5.3+world.x*4.));
pool*=smoothstep(.65,.94,abs(n.y));
float micro=sat(.55+.22*sin(world.z*7.+world.x*2.+sin(world.x*4.3))+.17*cos(world.z*14.-world.x*8.+sin(world.z*5.2))+.06*sin(world.x*35.+world.z*24.));
if(wettype>0) dry=wetShade(dry,wet,wettype==1?.91:wettype==2?.25:wettype==4?.86:.67,facing,pool,micro);
float fog=smoothstep(22.,120.,distance(eye,world))*.85;
outColor=vec4(mix(dry,sky,fog),1.);
}
'''
GV='''#version 300 es
precision highp float;
layout(location=0) in vec3 p;layout(location=1) in vec3 color;
uniform mat4 VP;out vec3 world,tint;
void main(){world=p;tint=color;gl_Position=VP*vec4(p,1.);}
'''
GF='''#version 300 es
precision highp float;
uniform vec3 eye,sky;uniform float wet;
in vec3 world,tint;out vec4 outColor;
'''+COMMON+'''
void main(){vec3 rgb=wetShade(tint,wet,.67,.45,0.,0.);
float fog=smoothstep(22.,120.,distance(eye,world))*.85;
outColor=vec4(mix(rgb,sky,fog),1.);}
'''
# Original sky proxy only, not a missing game skybox reconstructed from memory.
SV='''#version 300 es
precision highp float;out vec2 uv;
void main(){vec2 p=vec2(float((gl_VertexID<<1)&2),float(gl_VertexID&2));uv=p;gl_Position=vec4(p*2.-1.,.9999,1.);}
'''
SF='''#version 300 es
precision highp float;
in vec2 uv;uniform float wet;uniform vec3 sky;out vec4 frag;
void main(){frag=vec4(mix(sky,mix(vec3(.35,.65,.81),vec3(.43,.54,.60),wet),smoothstep(.15,.9,uv.y)),1.);}
'''
def unit(v):return v/max(1e-8,np.linalg.norm(v))
def basis(eye,target,w,h,fov=58):
    f=unit(np.array(target)-eye);r=unit(np.cross(f,[0,1,0]));u=unit(np.cross(r,f))
    tx=math.tan(math.radians(fov/2))*w/h;ty=math.tan(math.radians(fov/2))
    view=np.eye(4);view[:3,:3]=np.array([r,u,-f]);view[:3,3]= -view[:3,:3]@eye
    near=.035; far=350.
    proj=np.array([[1/tx,0,0,0],[0,1/ty,0,0],[0,0,-(far+near)/(far-near),-2*far*near/(far-near)],[0,0,-1,0]])
    return r,u,f,tx,ty,proj@view

def height(tris,x,z):
    # Find elevation from the uploaded archive's terrain, not an estimated plane.
    a=tris[:,0];u=tris[:,1]-a;v=tris[:,2]-a
    den=u[:,0]*v[:,2]-u[:,2]*v[:,0];delta=np.array([x,0,z])-a
    with np.errstate(divide='ignore',invalid='ignore'):
        p=(delta[:,0]*v[:,2]-delta[:,2]*v[:,0])/den
        q=(u[:,0]*delta[:,2]-u[:,2]*delta[:,0])/den
        valid=(p>=0)&(q>=0)&(p+q<=1)&(np.abs(den)>.000001)
    values=a[valid,1]+p[valid]*u[valid,1]+q[valid]*v[valid,1]
    return float(max(values)) if len(values) else None

def main(args):
    out=Path(args.out);out.mkdir(parents=True,exist_ok=True)
    draws=archive_mesh(args.archive);w,h=args.width,args.height
    grass_tris=np.concatenate([v[:,:3].reshape(-1,3,3) for _,_,t,v,_,_,_ in draws if any(k in t for k in ('s06_yuka_01_60F80','s06_yama_01_55780'))])
    all_ground=np.concatenate([v[:,:3].reshape(-1,3,3) for _,_,t,v,_,wettype,_ in draws if wettype in (1,2,4) and 'kabe' not in t])
    # Camera input units are world tiles (60 game units).
    cameras=[]
    for item in args.camera:
        x,z,heading,pitch,elev=map(float,item.split(','))
        y=height(grass_tris,x,z)
        if y is None:y=height(all_ground,x,z)
        if y is None:print('camera not on archived terrain',item);continue
        eye=np.array([x,y+elev,z])
        yaw=math.radians(heading);p=math.radians(pitch)
        f=np.array([math.sin(yaw)*math.cos(p),math.sin(p),math.cos(yaw)*math.cos(p)])
        cameras.append((eye,eye+f*10,np.array([x,y,z]),item))
    if not cameras:raise RuntimeError('no valid camera')
    setup(w,h);p=program(V,FRAG);gp=program(GV,GF);sp=program(SV,SF)
    G('Viewport',None,I,I,I,I)(0,0,w,h)
    vao=U();G('GenVertexArrays',None,I,P)(1,C.byref(vao));G('BindVertexArray',None,U)(vao.value)
    textures={};loaded=[]
    for root,path,tex,v,td,wettype,lit in draws:
        if tex not in textures:textures[tex]=texture(*td)
        b,n=buffer(v);loaded.append((b,n,textures[tex],wettype,lit))
    exe=out/'scene_review_cover'
    subprocess.run(['c++','-O2','-std=c++20','-I'+str(ROOT/'libultraship/include'),str(Path(__file__).with_name('scene_review_cover.cpp')),'-o',str(exe)],check=True)
    def cover(cam,season,tick=84):
        eye,target,player,_=cam;r,u,f,tx,ty,vp=basis(eye,target,w,h,args.fov)
        infile=out/'cover-input.txt';outfile=out/'cover.bin'
        with infile.open('w') as file:
            file.write(' '.join(map(str,np.r_[eye,player,r,u,f,tx,ty]))+'\n')
            for _,_,tex,v,_,_,_ in draws:
                for tri in v[:,:3].reshape(-1,9):
                    file.write(tex+' '+' '.join(map(str,tri))+'\n')
        subprocess.run([str(exe),str(season),str(tick),str(infile),str(outfile)],check=True)
        raw=np.fromfile(outfile,np.float32).reshape(-1,6)
        return buffer(raw)
    read=np.zeros((h,w,4),np.uint8)
    def frame(cam,season,wet,mesh):
        eye,target,_,_=cam;r,u,f,tx,ty,vp=basis(eye,target,w,h,args.fov)
        # Preserve comparable lighting; only sky proxy fades slightly during rain.
        sky=np.array([.70,.79,.82])*(1.-.18*wet)
        G('Disable',None,U)(0x0B71);G('ClearColor',None,F,F,F,F)(*map(float,sky),1.);G('Clear',None,U)(0x4100)
        G('UseProgram',None,U)(sp);uf(sp,'wet',wet);u3(sp,'sky',sky);G('DrawArrays',None,U,I,I)(0x0004,0,3)
        G('Enable',None,U)(0x0B71);G('DepthFunc',None,U)(0x0203);G('UseProgram',None,U)(p)
        um(p,'VP',vp);u3(p,'eye',eye);u3(p,'sky',sky);ui(p,'tex',0);ui(p,'season',season);uf(p,'wet',wet)
        for b,n,t,wt,lit in loaded:
            G('BindTexture',None,U,U)(0x0DE1,t);ui(p,'wettype',wt);uf(p,'lit',float(lit))
            attrs(b,[(0,3,0),(1,3,12),(2,2,24),(3,3,32)],44)
            G('DrawArrays',None,U,I,I)(0x0004,0,n)
        if mesh and mesh[1]:
            G('UseProgram',None,U)(gp);um(gp,'VP',vp);u3(gp,'eye',eye);u3(gp,'sky',sky);uf(gp,'wet',wet)
            attrs(mesh[0],[(0,3,0),(1,3,12)],24);G('DrawArrays',None,U,I,I)(0x0004,0,mesh[1])
        G('ReadPixels',None,I,I,I,I,U,U,P)(0,0,w,h,0x1908,0x1401,read.ctypes.data)
        return Image.fromarray(read[::-1,:,:3].copy())
    font=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',22)
    small=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf',15)
    if args.scout:
        for i,cam in enumerate(cameras):
            mesh=cover(cam,3);im=frame(cam,3,0,mesh);im.save(out/f'scout-{i}.png')
            print('camera',i,cam[3],cam[0],flush=True)
        return
    for i,cam in enumerate(cameras):
        ims=[]
        for season in (3,1):
            mesh=cover(cam,season)
            for wet in (0.,.94):
                im=frame(cam,season,wet,mesh)
                im.save(out/f'cam-{i}-{season}-{wet:.2f}.png')
                ims.append(im)
        sheet=Image.new('RGB',(2*w+8,2*(h+38)+38),(16,22,25))
        d=ImageDraw.Draw(sheet)
        labels=('SPRING / DRY','SPRING / WETNESS CONCEPT','AUTUMN / DRY','AUTUMN / WETNESS CONCEPT')
        for k,im in enumerate(ims):
            x=(k%2)*(w+8);y=(k//2)*(h+38)
            sheet.paste(im,(x,y+36));d.text((x+15,y+7),labels[k],font=font,fill=(231,239,230))
        d.text((16,2*(h+38)+9),'LAKE HYLIA • ARCHIVED AUTHORED MESH + TEXTURES • OFFLINE REVIEW, NOT GAME RUNTIME',font=small,fill=(176,191,192))
        suffix=args.name[i] if i<len(args.name) else str(i)
        sheet.save(out/f'Lake_Hylia_Seasonal_Wetness_R2_{suffix}.png')
if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('archive');p.add_argument('--out',required=True);p.add_argument('--camera',action='append',required=True,help='x,z,heading,pitch,elevation in 60-unit world tiles/degrees');p.add_argument('--scout',action='store_true')
    p.add_argument('--name',action='append',default=[],help='output comparison suffix in camera order');p.add_argument('--width',type=int,default=1000);p.add_argument('--height',type=int,default=600);p.add_argument('--fov',type=float,default=58)
    main(p.parse_args())
