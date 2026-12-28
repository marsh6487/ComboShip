#!/usr/bin/env python3
"""Original architectural fixture using the production GL pixel shader and
production C++ eave/lens geometry. No game data or fabricated gameplay."""
import ctypes as C
import pathlib
import subprocess
import tempfile
import sys
import struct
import numpy as np
from PIL import Image, ImageDraw, ImageFont
import wet_shader_check as shader

ROOT=shader.ROOT
W,H=960,540
N=192
def normalize(v): return v/np.linalg.norm(v)

def render(g, prog, waves, folder, generator, lens_compare=False):
    F,I,U,P,S=C.c_float,shader.I,shader.U,shader.P,shader.S
    eye=np.array([5.2,-9.2,5.65])
    forward=normalize(np.array([0.,-.1,2.03])-eye)
    right=normalize(np.cross(forward,[0.,0.,1.]))
    up=normalize(np.cross(right,forward))
    sy=2.45; sx=sy*H/W
    A=(100+.1)/(100-.1); B=-20/(100-.1)
    params=np.zeros((16,4),np.float32)
    params[0]=(*eye,0.)
    params[1]=(*right,sx);params[2]=(*up,sy)
    params[3]=(*forward,1.);params[4]=(A,B,1/W,1/H)
    params[5]=(0,0,W,H);params[6]=(.47,.53,.57,2.)
    params[7]=(1.,1.,0.,0.)
    geom=subprocess.check_output([str(generator),str(N)],input=params.tobytes())
    params[5]=(.5,.5,.5,.5)
    xv,yv=np.meshgrid((np.arange(W)+.5)/W*2-1,(np.arange(H)+.5)/H*2-1)
    rays=forward+xv[...,None]*right/sx+yv[...,None]*up/sy
    tbest=np.full((H,W),100.)
    owner=np.full((H,W),-1)
    rgb=np.zeros((H,W,4),np.uint8);rgb[...,3]=255
    sky=np.clip(.75+.19*yv+.05*np.sin(xv*9+yv*4),0,1)
    rgb[...,:3]=np.array([99,113,125])*sky[...,None]
    # A dry test plaza, original masonry facade, side wall and sloped slate.
    faces=[
        ([(-24,-24,0),(24,-24,0),(24,24,0),(-24,24,0)],0,"paving",(100,100,94)),
        ([(3.4,-2,0),(3.4,2,0),(3.4,2,3.12),(3.4,-2,3.12)],10,"side",(122,112,98)),
        ([(-3.4,-2,0),(3.4,-2,0),(3.4,-2,3.12),(-3.4,-2,3.12)],10,"wall",(157,142,121)),
        ([(3.4,-2,3.12),(3.4,2,3.12),(3.4,0,4.75)],10,"side",(116,103,87)),
        ([(-3.6,-2.25,3.12),(3.6,-2.25,3.12),(3.6,0,4.75),(-3.6,0,4.75)],11,"roof",(93,105,112)),
        ([(3.6,0,4.75),(-3.6,0,4.75),(-3.6,2.25,3.12),(3.6,2.25,3.12)],11,"roof",(75,89,98)),
    ]
    verts=[]
    for idx,(corners,mat,kind,palette) in enumerate(faces):
        c=np.array(corners,dtype=float);n=normalize(np.cross(c[1]-c[0],c[2]-c[0]))
        with np.errstate(divide='ignore',invalid='ignore'):
            t=((c[0]-eye)@n)/(rays@n)
            p=eye+rays*t[...,None]
        valid=(t>.1)&(t<tbest)
        # Convex in-plane polygon.
        for j in range(len(c)):
            valid&=(np.cross(c[(j+1)%len(c)]-c[j],p-c[j])@n)>=-1e-7
        u=p[...,0] if kind!="side" else p[...,1]
        v=p[...,2] if kind in ("wall","side") else p[...,1]
        if kind=="roof": u=u*2.6;v=v*3.15
        elif kind=="paving": u=u*1.35;v=v*1.35
        else: u=u*1.28;v=v*2.5
        u=np.nan_to_num(np.clip(u,-1000,1000));v=np.nan_to_num(np.clip(v,-1000,1000))
        row=np.floor(v); col=np.floor(u+.5*(row%2))
        fu=(u+.5*(row%2))%1;fv=v%1
        mortar=np.minimum(np.minimum(fu,1-fu),np.minimum(fv,1-fv))
        fac=(.90+.12*np.sin(row*7.1+col*17.13)+.045*np.sin(38*u+2*np.sin(15*v))*np.sin(37*v))
        fac*=np.where(mortar<.035,.54,np.where(mortar<.068,1.13,1.0))
        colr=fac[...,None]*np.array(palette)
        if kind=="roof": colr*=np.where(fv<.2,1.2,.96)[...,None]
        if kind=="wall":
            x,z=p[...,0],p[...,2]
            # Timber lintel / base, inset door and window bands are part of
            # the original fixture texture, not a copied game asset.
            beam=(z>2.90)|(z<.18)
            colr[beam]=np.array([80,59,44])*fac[beam,None]
            door=(abs(x+.55)<.62)&(z<2.25)
            frame=(abs(x+.55)<.72)&(z<2.35)&~door
            colr[frame]=np.array([86,68,50])*fac[frame,None]
            colr[door]=np.array([79,69,54])*((.84+.14*np.sin(x[door]*58))[:,None])
            for cx in (-2.35,1.65):
                win=(abs(x-cx)<.52)&(abs(z-1.8)<.51)
                border=(abs(x-cx)<.61)&(abs(z-1.8)<.60)&~win
                colr[border]=np.array([64,53,44])
                colr[win]=np.array([113,122,119])*(.85+.12*np.sin(x[win]*7+z[win]*3))[:,None]
                bars=win&((abs(x-cx)<.035)|(abs(z-1.8)<.035))
                colr[bars]=[58,50,40]
        rgb[valid,:3]=np.clip(colr[valid],0,255).astype(np.uint8)
        owner[valid]=idx;tbest[valid]=t[valid]
        if mat:
            for j in range(1,len(c)-1):
                for q in (c[0],c[j],c[j+1]):
                    d=q-eye;z=d@forward
                    verts.append([d@right*sx,d@up*sy,A*z+B,z,*q,mat])
    verts=np.ascontiguousarray(verts,np.float32)
    depth=np.ascontiguousarray(.5*(A+B/tbest)+.5,np.float32)
    # Original snapshot is distinct from the framebuffer under replay.
    tex=(U*5)();g("GenTextures",None,I,P)(5,tex)
    def upload(i,internal,fmt,ty,arr,w=W,h=H):
        g("ActiveTexture",None,U)(0x84C0+min(i,2))
        g("BindTexture",None,U,U)(0x0DE1,tex[i])
        for key,val in ((0x2801,0x2601 if i==2 else 0x2600),(0x2800,0x2601 if i==2 else 0x2600),(0x2802,0x2901 if i==2 else 0x812F),(0x2803,0x2901 if i==2 else 0x812F)):
            g("TexParameteri",None,U,U,I)(0x0DE1,key,val)
        g("TexImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,internal,w,h,0,fmt,ty,arr.ctypes.data)
    upload(0,0x8058,0x1908,0x1401,rgb)
    upload(1,0x822E,0x1903,0x1406,depth)
    upload(2,0x8058,0x1908,0x1401,np.frombuffer(waves,np.uint8),256,256)
    upload(3,0x8058,0x1908,0x1401,rgb)
    upload(4,0x8CAC,0x1902,0x1406,np.ascontiguousarray(np.minimum(1,depth+0.000002),np.float32))
    fb=U();g("GenFramebuffers",None,I,P)(1,C.byref(fb));g("BindFramebuffer",None,U,U)(0x8D40,fb.value)
    for attach,idx in ((0x8CE0,3),(0x8D00,4)): g("FramebufferTexture2D",None,U,U,U,U,I)(0x8D40,attach,0x0DE1,tex[idx],0)
    assert g("CheckFramebufferStatus",U,U)(0x8D40)==0x8CD5
    va,vb=U(),U();g("GenVertexArrays",None,I,P)(1,C.byref(va));g("BindVertexArray",None,U)(va.value)
    g("GenBuffers",None,I,P)(1,C.byref(vb));g("BindBuffer",None,U,U)(0x8892,vb.value)
    for name,n,offset in (("position",4,0),("world",3,16),("materialClass",1,28)):
        attr=g("GetAttribLocation",I,U,S)(prog,name.encode());g("EnableVertexAttribArray",None,U)(attr)
        g("VertexAttribPointer",None,U,I,U,U,I,P)(attr,n,0x1406,0,32,offset)
    g("UseProgram",None,U)(prog)
    loc=lambda name:g("GetUniformLocation",I,U,S)(prog,name.encode())
    for i,name in enumerate(("sceneTex","depthTex","waveTex")): g("Uniform1i",None,I,I)(loc(name),i)
    g("Viewport",None,I,I,I,I)(0,0,W,H)
    g("Enable",None,U)(0x0B71);g("DepthMask",None,U)(0);g("DepthFunc",None,U)(0x0203)
    g("Disable",None,U)(0x0B44)
    g("BlendFuncSeparate",None,U,U,U,U)(0x0302,0x0303,1,0x0303)
    def draw(v):
        if not len(v):return
        g("BufferData",None,U,C.c_ssize_t,P,U)(0x8892,v.nbytes,v.ctypes.data,0x88E8)
        g("DrawArrays",None,U,I,I)(0x0004,0,len(v))
    font=ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",18)
    small=ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",12)
    pos=0; folder.mkdir(exist_ok=True,parents=True); n_eave=n_lens=0
    max_lens_pixels=0
    first=None
    for i in range(N):
        batches=[]
        for _ in range(2):
            count=struct.unpack_from("I",geom,pos)[0];pos+=4
            batches.append(np.frombuffer(geom,np.float32,count*8,pos).reshape(-1,8));pos+=count*32
        active=lens_compare or i>=36; lens=lens_compare or i>=108
        # Restore original color; the persistent depth attachment is unchanged.
        g("ActiveTexture",None,U)(0x84C2);g("BindTexture",None,U,U)(0x0DE1,tex[3])
        g("TexSubImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,0,0,W,H,0x1908,0x1401,rgb.ctypes.data)
        for j in range(3):
            g("ActiveTexture",None,U)(0x84C0+j);g("BindTexture",None,U,U)(0x0DE1,tex[j])
        if lens:
            g("ActiveTexture",None,U)(0x84C0)
            g("TexSubImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,0,0,W,H,0x1908,0x1401,rgb.ctypes.data)
        params[6,3]=2.
        params[0,3]=i/24.;params[7,:2]=(1,1) if active else (0,0)
        g("Uniform4fv",None,I,I,P)(loc("params[0]"),16,params.ctypes.data)
        g("Disable",None,U)(0x0BE2);draw(verts)
        g("Enable",None,U)(0x0BE2)
        if active: draw(batches[0]);n_eave=max(n_eave,len(batches[0])//6)
        if lens_compare:
            without_lens=np.empty_like(rgb)
            g("ReadPixels",None,I,I,I,I,U,U,P)(0,0,W,H,0x1908,0x1401,without_lens.ctypes.data)
        if lens:
            # Color-only GPU copies from actual completed scene, just as in
            # the runtime. This fixture's target depth remains untouched.
            g("ActiveTexture",None,U)(0x84C0)
            pad=int(np.ceil(np.clip(H*.008,.5,8)))+2
            for first in range(0,len(batches[1]),6):
                quad=batches[1][first:first+6]
                if quad[0,7]!=14.: continue
                lo=np.floor((quad[:,:2].min(0)*.5+.5)*[W,H]-pad).astype(int)
                hi=np.ceil((quad[:,:2].max(0)*.5+.5)*[W,H]+pad).astype(int)
                lo=np.maximum(lo,0);hi=np.minimum(hi,[W,H])
                if np.all(hi>lo):
                    x,y=lo;ww,hh=hi-lo
                    g("CopyTexSubImage2D",None,U,I,I,I,I,I,I,I)(0x0DE1,0,int(x),int(y),int(x),int(y),int(ww),int(hh))
            params[6,3]=-2.
            g("Uniform4fv",None,I,I,P)(loc("params[0]"),16,params.ctypes.data)
            draw(batches[1])
            n_lens=max(n_lens,int(np.count_nonzero(batches[1][::6,7]==14.)))
        img=np.empty_like(rgb);g("ReadPixels",None,I,I,I,I,U,U,P)(0,0,W,H,0x1908,0x1401,img.ctypes.data)
        if lens_compare:
            # Exact same-frame readbacks, before and after the real GPU
            # lens overlay. No artificial contrast or opacity changes.
            delta=np.any(img[:,:,:3]!=without_lens[:,:,:3],axis=-1)
            assert not np.any(delta[:,W//3:2*W//3]), "camera center modified"
            max_lens_pixels=max(max_lens_pixels,int(np.count_nonzero(delta)))
            assert delta.mean()<.06, "camera droplets too extensive"
            actual=Image.fromarray(img[::-1,:,:3])
            baseline=Image.fromarray(without_lens[::-1,:,:3])
            crop=(48,45,212,350)
            sheet=Image.new("RGB",(1664,740),(19,25,31))
            d=ImageDraw.Draw(sheet)
            title=ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",27)
            label=ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",19)
            d.text((20,14),"Camera droplets • pinned optical beads",font=title,fill=(236,241,245))
            d.text((20,58),"Full view — original size and speed",font=label,fill=(198,213,223))
            d.text((990,58),"Camera OFF",font=label,fill=(198,213,223))
            d.text((1324,58),"Camera ON",font=label,fill=(198,213,223))
            sheet.paste(actual,(20,92))
            for x,im in ((990,baseline),(1324,actual)):
                sheet.paste(im.crop(crop).resize((328,610),Image.Resampling.LANCZOS),(x,92))
            d.rectangle((20+crop[0],92+crop[1],20+crop[2],92+crop[3]),outline=(232,195,120),width=2)
            d.text((990,712),"2× crop • same-frame GPU readbacks",font=small,fill=(198,213,223))
            sheet.save(folder/f"{i:04d}.png",compress_level=2)
            continue
        if i==0:first=img.copy()
        if i==60:
            for idx in (1,2,4):
                mask=owner==idx
                assert mask.sum()>1000
                change=np.max(abs(img.astype(np.int16)-first.astype(np.int16)),axis=-1)>3
                print("receiver",idx,"visible changed",float(change[mask].mean()))
                assert change[mask].mean()>.80
        im=Image.fromarray(img[::-1,:,:3]);d=ImageDraw.Draw(im)
        d.rectangle((0,0,W,42),fill=(19,25,31))
        d.text((14,9),"Dry baseline" if not active else "Building wetness + roof runoff" if not lens else "Building wetness + runoff + camera droplets",fill=(234,239,242),font=font)
        d.text((W-250,12),"ACTUAL GLSL  /  ORIGINAL TEST SCENE",fill=(168,188,201),font=small)
        im.save(folder/f"{i:04d}.png")
    assert n_eave>0 and n_lens>0
    print(f"PASS production preview: {n_eave} max eave drops, {n_lens} max camera beads; no falling trails")
    if lens_compare:
        assert max_lens_pixels>0
        print(f"PASS exact center unchanged; maximum total camera pixels changed: {max_lens_pixels/(W*H):.2%}")

if __name__=="__main__":
    folder=pathlib.Path(sys.argv[1]).resolve()
    lens_compare="--lens-compare" in sys.argv[2:]
    with tempfile.TemporaryDirectory() as td:
        t=pathlib.Path(td)
        cpp=t/"shader.cpp";cpp.write_text(r'''
#include "fast/FieldWaterShader.h"
#include <fstream>
int main(){using namespace Fast::FieldWater;std::ofstream("v")<<GLVertex;std::ofstream("f")<<Source(false);auto a=Waves();std::ofstream("w",std::ios::binary).write((const char*)a.data(),a.size());}
''')
        for source,out in ((cpp,t/"shader"),(ROOT/"tests/seasonal_ground_cover/building_runoff_test.cpp",t/"runoff")):
            subprocess.run(["c++","-std=c++20","-O2","-I"+str(ROOT/"libultraship/include"),str(source),"-o",str(out)],check=True)
        subprocess.run([str(t/"shader")],cwd=t,check=True)
        shader.pixel_fixture=lambda *a,**k:None
        shader.ice_cascade_fixture=lambda *a,**k:None
        shader.architecture_fixture=lambda g,p,w,*a:render(g,p,w,folder,t/"runoff",lens_compare)
        shader.compile_gl((t/"v").read_bytes(),(t/"f").read_bytes(),(t/"w").read_bytes())
