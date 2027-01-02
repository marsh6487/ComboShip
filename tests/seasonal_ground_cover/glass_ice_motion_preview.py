#!/usr/bin/env python3
"""Original optical demonstration scene. Render actual production GLSL from
two revisions over the same native-like color and depth buffers, using plain
water for seasonal lakes and the approved base texture only for opaque ice. Scene geometry is diagnostic, not gameplay.
"""
from pathlib import Path
import ctypes as C
import math
import subprocess
import sys
import tempfile
import zipfile
import numpy as np
from PIL import Image, ImageDraw, ImageFont
import wet_shader_check as shader
P,I,U,S,B=shader.P,shader.I,shader.U,shader.S,shader.B

ROOT=shader.ROOT
def scene(w,h,t,ice,opaque=False):
    # A gentle third-person-height glide around an original frozen reflecting
    # pool. Same camera/geometry for both production revisions.
    pan=math.sin(t*math.pi*2)*.52
    eye=np.array([pan,-4.7+.25*math.cos(t*math.pi*2),1.68+.15*math.sin(t*math.pi*2)],np.float32)
    target=np.array([-.35*pan,2.7,-.2-3.4*(1-math.cos(t*math.pi*2))],np.float32)
    forward=target-eye; forward/=np.linalg.norm(forward)
    right=np.cross(forward,np.array([0,0,1],np.float32)); right/=np.linalg.norm(right)
    up=np.cross(right,forward)
    sy=1.40; sx=sy*h/w
    xx,yy=np.meshgrid(np.linspace(-1+1/w,1-1/w,w,dtype=np.float32),np.linspace(-1+1/h,1-1/h,h,dtype=np.float32))
    ray=forward+xx[...,None]*right/sx+yy[...,None]*up/sy
    safe=np.where(abs(ray)>1e-7,ray,1e-7)
    far=90.; near=.1; A=(far+near)/(far-near); Bz=-2*near*far/(far-near)
    # The room's stone-bed material under a transparent frozen pool.
    floor=np.where(ray[...,2]<-.0001,(-.48-eye[2])/safe[...,2],far).clip(.1,far)
    xyz=eye+ray*floor[...,None]
    x,y=xyz[...,0],xyz[...,1]
    # Original rounded stone tessellation and natural color variation. No
    # stock game textures other than the user-supplied ice material itself.
    qx=x*1.9+.18*np.sin(y*3.1); qy=y*1.9+.15*np.sin(x*3.4)
    seams=np.minimum(abs(np.sin(qx*math.pi)),abs(np.sin(qy*math.pi)))
    grit=.5+.20*np.sin(x*9.4+y*3.2)+.13*np.sin(x*31.4-y*22.0)+.09*np.sin(x*52.0+y*51.0)
    cell=.5+.5*np.sin(np.floor(qx)*127.1+np.floor(qy)*38.2)
    tone=(.57+.34*grit+.23*cell)*(.53+.47*np.clip(seams*5.,0,1))
    rgb=np.tile(np.array([59.,78.,82.],np.float32),(h,w,1))*tone[...,None]
    distant=floor>55
    rgb[distant]=[18,25,34]
    depths=floor.copy()
    # Native-style ice draw: a translucent sheet already blended over the
    # bed (class 4). In opaque mode the authored texture is the native draw
    # and depth is at the top surface (class 6). These are fixture choices.
    surface=np.where(ray[...,2]<-.0001,-eye[2]/safe[...,2],far).clip(.1,far)
    plane=eye+ray*surface[...,None]
    ix,iy=plane[...,0],plane[...,1]
    mask=(abs(ix)<5.9)&(iy>-5.8)&(iy<6.15)&(surface<depths)
    if opaque:
        th,tw=ice.shape[:2]
        u=ix*.23*tw; v=iy*.23*th
        i=np.floor(u).astype(np.int32); j=np.floor(v).astype(np.int32)
        fx=(u-i)[...,None];fy=(v-j)[...,None]
        tex=(ice[j%th,i%tw]*(1-fx)*(1-fy)+ice[j%th,(i+1)%tw]*fx*(1-fy)+ice[(j+1)%th,i%tw]*(1-fx)*fy+ice[(j+1)%th,(i+1)%tw]*fx*fy)
        rgb[mask]=tex[mask]*.78
        depths[mask]=surface[mask]
    else:
        # No imported ice or baked cracks. The native pool is dark blue
        # with faint bed detail, so all ice structure must come from GLSL.
        rgb[mask]=rgb[mask]*.20+np.array([8.,15.,32.])
    def box(lo,hi,color,style='stone'):
        nonlocal rgb,depths,mask
        a=(np.array(lo,np.float32)-eye)/safe
        b=(np.array(hi,np.float32)-eye)/safe
        entry=np.minimum(a,b); exit=np.maximum(a,b); d=entry.max(axis=-1); side=entry.argmax(axis=-1)
        hit=(d>.1)&(exit.min(axis=-1)>d)&(d<depths)
        if not np.any(hit): return
        wp=eye+ray*d[...,None]; X,Y,Z=wp[...,0],wp[...,1],wp[...,2]
        shade=np.take(np.array([.66,.91,1.05],np.float32),side)
        material=np.array(color,np.float32)
        if style=='stone':
            uu=np.where(side==0,Y,X); vv=np.where(side==2,Y,Z)
            grout=np.minimum(abs(np.sin((uu*.98+np.floor(vv*1.76)*.5)*math.pi)),abs(np.sin(vv*1.76*math.pi)))
            noise=.90+.09*np.sin(X*18+Y*9+Z*11)+.035*np.sin(X*53-Z*42)
            intensity=shade*noise*(.60+.40*np.clip(grout*8.,0,1))
        elif style=='glow':
            # Saturated yet readable high-contrast vertical light panels.
            border=np.minimum(1.,np.minimum(Z-lo[2],hi[2]-Z)*9)
            intensity=np.clip(.64+.35*border,0,1)
        else:
            intensity=shade*(.90+.10*np.sin(X*5.5+Y*3+Z*4))
        rgb[hit]=(intensity[...,None]*material)[hit]
        depths[hit]=d[hit]
        mask[hit]=False
    # Original dark masonry court and four lit structural piers.
    box((-10,6.35,-.5),(10,6.9,6.2),(56,71,82))
    box((-7.4,-4.0,-.5),(-6.4,6.4,5.5),(63,83,93))
    box((6.4,-4.0,-.5),(7.4,6.4,5.5),(57,72,85))
    # Back alcove, warm architectural highlights, cool glasslike columns.
    for x0,c in [(-4.5,(135,214,245)),(-1.6,(255,181,96)),(1.6,(142,224,250)),(4.5,(255,194,110))]:
        box((x0-.56,4.85,0),(x0+.56,5.9,4.15),(66,89,111))
        box((x0-.72,4.60,0),(x0+.72,5.98,.34),(91,118,135),'trim')
        box((x0-.69,4.70,3.80),(x0+.69,6.03,4.14),(99,129,145),'trim')
        box((x0-.16,4.58,.52),(x0+.16,4.85,3.53),c,'glow')
        box((x0-.36,4.55,3.06),(x0+.36,4.82,3.22),c,'glow')
    # An asymmetric nearby pillar provides a convincing moving reflection.
    box((2.6,1.5,0),(3.18,2.16,2.65),(66,94,110))
    box((2.72,1.45,.48),(3.04,1.5,2.3),(181,231,241),'glow')
    box((2.47,1.39,0),(3.31,2.26,.24),(93,122,140),'trim')
    box((-4.8,2.0,0),(-4.,2.7,1.9),(87,95,102))
    box((-4.64,1.95,.35),(-4.16,2.0,1.52),(243,172,76),'glow')
    # Native base includes only a mild color/depth atmosphere; no reflection
    # is baked into it. The production shader creates every reflection.
    distanceFog=np.clip((depths-8)/18,0,.54)
    rgb=rgb*(1-distanceFog[...,None])+np.array([22,32,43])*distanceFog[...,None]
    native=np.empty((h,w,4),np.uint8);native[...,:3]=np.clip(rgb,0,255);native[...,3]=255
    depth=np.ascontiguousarray(np.clip((A+Bz/depths+1)*.5,0,1),np.float32)
    hardware=depth.copy()
    if opaque:
        hardware[mask]=np.minimum(1,depth[mask]+8*np.spacing(depth[mask]))
    kind=6 if opaque else 4
    verts=[]
    for q in [(-5.9,-5.8,0),(5.9,-5.8,0),(5.9,6.15,0),(-5.9,-5.8,0),(5.9,6.15,0),(-5.9,6.15,0)]:
        p=np.array(q); inc=p-eye; z=inc@forward
        verts.append([inc@right*sx,inc@up*sy,A*z+Bz,z,*p,kind])
    params=np.zeros((16,4),np.float32)
    params[0]=(*eye,t);params[1]=(*right,sx);params[2]=(*up,sy);params[3]=(*forward,.94)
    params[4]=(A,Bz,1/w,1/h);params[5]=(.5,.5,.5,.5);params[6]=(.28,.34,.42,0)
    params[8]=(-1.6,4.5,2.0,5.6);params[12]=(.95,.52,.22,0)
    params[9]=(2.9,1.3,1.7,4.1);params[13]=(.48,.78,.93,0)
    return native,depth,hardware,np.ascontiguousarray(verts,np.float32),params,mask

def render(g,prog,waves,ice,w,h,times,frames=None,opaque=False):
    g("UseProgram",None,U)(prog)
    loc=lambda name:g("GetUniformLocation",I,U,S)(prog,name.encode())
    tex=(U*5)();g("GenTextures",None,I,P)(5,tex)
    for i,name in enumerate(("sceneTex","depthTex","waveTex")):
        g("ActiveTexture",None,U)(0x84C0+i);g("BindTexture",None,U,U)(0x0DE1,tex[i])
        for key in (0x2801,0x2800):g("TexParameteri",None,U,U,I)(0x0DE1,key,0x2601 if i!=1 else 0x2600)
        for key in (0x2802,0x2803):g("TexParameteri",None,U,U,I)(0x0DE1,key,0x2901 if i==2 else 0x812F)
        if i==2:
            g("TexImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,0x8058,256,256,0,0x1908,0x1401,C.cast(C.c_char_p(waves),P))
        g("Uniform1i",None,I,I)(loc(name),i)
    fbo=U();g("GenFramebuffers",None,I,P)(1,C.byref(fbo));g("BindFramebuffer",None,U,U)(0x8D40,fbo.value)
    g("ActiveTexture",None,U)(0x84C3)
    for i,internal,fmt,typ,attachment in [(3,0x8058,0x1908,0x1401,0x8CE0),(4,0x8CAC,0x1902,0x1406,0x8D00)]:
        g("BindTexture",None,U,U)(0x0DE1,tex[i])
        g("TexImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,internal,w,h,0,fmt,typ,None)
        g("FramebufferTexture2D",None,U,U,U,U,I)(0x8D40,attachment,0x0DE1,tex[i],0)
    assert g("CheckFramebufferStatus",U,U)(0x8D40)==0x8CD5
    va,vb=U(),U()
    g("GenVertexArrays",None,I,P)(1,C.byref(va));g("BindVertexArray",None,U)(va.value)
    g("GenBuffers",None,I,P)(1,C.byref(vb));g("BindBuffer",None,U,U)(0x8892,vb.value)
    for name,n,off in (("position",4,0),("world",3,16),("materialClass",1,28)):
        i=g("GetAttribLocation",I,U,S)(prog,name.encode())
        g("EnableVertexAttribArray",None,U)(i);g("VertexAttribPointer",None,U,I,U,U,I,P)(i,n,0x1406,0,32,off)
    g("Viewport",None,I,I,I,I)(0,0,w,h);g("Enable",None,U)(0x0B71);g("DepthFunc",None,U)(0x0203);g("DepthMask",None,B)(False);g("Disable",None,U)(0x0BE2)
    result=None
    for j,t in enumerate(times):
        native,depth,hardware,vertices,params,mask=scene(w,h,t,ice,opaque)
        for i,data,internal,fmt,typ in [(0,native,0x8058,0x1908,0x1401),(1,depth,0x822E,0x1903,0x1406),(4,hardware,0x8CAC,0x1902,0x1406)]:
            g("ActiveTexture",None,U)(0x84C0+(i if i<2 else 3));g("BindTexture",None,U,U)(0x0DE1,tex[i])
            if j==0:g("TexImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,internal,w,h,0,fmt,typ,data.ctypes.data)
            else:g("TexSubImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,0,0,w,h,fmt,typ,data.ctypes.data)
        g("Uniform4fv",None,I,I,P)(loc("params[0]"),16,params.ctypes.data)
        g("BufferData",None,U,C.c_ssize_t,P,U)(0x8892,vertices.nbytes,vertices.ctypes.data,0x88E8)
        g("ClearColor",None,C.c_float,C.c_float,C.c_float,C.c_float)(0,0,0,0);g("Clear",None,U)(0x4000)
        g("DrawArrays",None,U,I,I)(0x0004,0,6)
        img=np.empty_like(native);g("ReadPixels",None,I,I,I,I,U,U,P)(0,0,w,h,0x1908,0x1401,img.ctypes.data)
        assert np.any(img[...,3]>0), "no ice surface drawn"
        raw=np.where(img[...,3:4]>0,img[...,:3],native[...,:3])
        result=Image.fromarray(raw[::-1].copy())
        if frames:
            result.save(frames/f"frame_{j:03d}.png")
            if j%8==0:print("Rendered",j+1,"of",len(times),flush=True)
    g("BindFramebuffer",None,U,U)(0x8D40,0);g("DepthMask",None,B)(True)
    g("DeleteFramebuffers",None,I,P)(1,C.byref(fbo));g("DeleteBuffers",None,I,P)(1,C.byref(vb));g("DeleteVertexArrays",None,I,P)(1,C.byref(va));g("DeleteTextures",None,I,P)(5,tex)
    return result

def main(archive,output,previous,count=48):
    with zipfile.ZipFile(archive) as z:b=z.read("alt/scenes/nonmq/ice_doukutu_scene/ice_doukutu_room_1Tex_00AB30_cor_clear_ice")
    ice=np.asarray(Image.frombytes("RGBA",(256,512),b[92:]),dtype=np.float32)[...,:3]
    output.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory() as td:
        t=Path(td);old=t/"old.h";old.write_bytes(subprocess.check_output(["git","show",previous+":libultraship/include/fast/FieldWaterShader.h"],cwd=ROOT))
        source=t/"emit.cpp";images=[]
        for i,header in enumerate((str(old),"fast/FieldWaterShader.h")):
            source.write_text('#include "'+header+'"\n#include <fstream>\nint main(){using namespace Fast::FieldWater;std::ofstream("v")<<GLVertex;std::ofstream("f")<<Source(false);auto a=Waves();std::ofstream("w",std::ios::binary).write((const char*)a.data(),a.size());}')
            subprocess.run(["c++","-std=c++20","-I"+str(ROOT/"libultraship/include"),str(source),"-o",str(t/"emit")],check=True);subprocess.run([str(t/"emit")],cwd=t,check=True)
            shader.pixel_fixture=lambda *a,**k:None
            shader.architecture_fixture=lambda *a,**k:None
            def callback(g,prog,waves,*unused):
                im=render(g,prog,waves,ice,1280,720,[0.])
                im.save(output/f"version_{i}.png")
                if count:
                    frames=output/f"frames_{i}";frames.mkdir(exist_ok=True)
                    render(g,prog,waves,None,768,432,np.arange(count)/count,frames)
                if i:
                    render(g,prog,waves,ice,1280,720,[0.],opaque=True).save(output/"opaque.png")
                return im
            shader.ice_cascade_fixture=callback
            images.append(shader.compile_gl((t/"v").read_bytes(),(t/"f").read_bytes(),(t/"w").read_bytes()))
        font=ImageFont.truetype("DejaVuSans.ttf",26);small=ImageFont.truetype("DejaVuSans.ttf",18)
        sheet=Image.new("RGB",(1932,625),(15,23,29));d=ImageDraw.Draw(sheet)
        for i,label in enumerate(("Before  /  seasonal lake","After  /  seasonal lake")):
            x=6+i*960;d.text((x+8,8),label,font=font,fill="#edf6fb")
            sheet.paste(images[i].resize((960,540),Image.Resampling.LANCZOS),(x,44))
        d.text((18,595),"Production GLSL  /  Identical dark water and scene depth  /  Diagnostic render",font=small,fill="#d3e3ee")
        sheet.save(output/"comparison.png")
if __name__=="__main__":main(Path(sys.argv[1]),Path(sys.argv[2]),sys.argv[3],int(sys.argv[4]) if len(sys.argv)>4 else 48)
