#!/usr/bin/env python3
"""Compile/link the production water+wet surface and interactive fog shaders, no game/assets required.

Usage: python3 -B tests/seasonal_ground_cover/wet_shader_check.py
Mesa desktop GL/EGL performs the actual GLSL 150 compile/link. When installed,
shaderc validates the generated HLSL (both depth texture variants) to SPIR-V;
this is a syntax/semantic check rather than D3DCompile or Windows runtime proof.
"""
from pathlib import Path
import argparse
import ctypes as C
import os
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
P, I, U, S, B = C.c_void_p, C.c_int, C.c_uint, C.c_char_p, C.c_bool


def bind(lib, name, restype, *args):
    f = getattr(lib, name)
    f.restype, f.argtypes = restype, list(args)
    return f


def compile_gl(vs, fs, waves, preview=None, fog=False, backend=None):
    egl = C.CDLL("libEGL.so.1")
    gl = C.CDLL("libGL.so.1")

    def e(n, r, *a):
        return bind(egl, "egl"+n, r, *a)

    def g(n, r, *a):
        return bind(gl, "gl"+n, r, *a)

    def ints(*a):
        return (I*len(a))(*a)

    display = e("GetPlatformDisplay", P, U, P, P)(0x31DD, None, None)  # surfaceless Mesa
    assert display and e("Initialize", U, P, P, P)(display, None, None)
    assert e("BindAPI", U, U)(0x30A2)  # desktop OpenGL
    cfg, cnt = P(), I()
    assert e("ChooseConfig", U, P, P, P, I, P)(
        display, ints(0x3033, 1, 0x3040, 8, 0x3024, 8, 0x3023, 8,
                      0x3022, 8, 0x3025, 24, 0x3038), C.byref(cfg), 1, C.byref(cnt)
    ) and cnt.value
    surf = e("CreatePbufferSurface", P, P, P, P)(display, cfg, ints(0x3057, 640 if preview else 192, 0x3056, 432 if preview else 144, 0x3038))
    ctx = e("CreateContext", P, P, P, P, P)(display, cfg, None, ints(0x3098, 3, 0x30FB, 2, 0x3038))
    assert surf and ctx and e("MakeCurrent", U, P, P, P, P)(display, surf, surf, ctx)
    print("OpenGL:", g("GetString", S, U)(0x1F02).decode())
    shaders = []
    for kind, source in ((0x8B31, vs), (0x8B30, fs)):
        shader = g("CreateShader", U, U)(kind)
        g("ShaderSource", None, U, I, P, P)(shader, 1, (S*1)(source), (I*1)(len(source)))
        g("CompileShader", None, U)(shader)
        ok = I()
        g("GetShaderiv", None, U, U, P)(shader, 0x8B81, C.byref(ok))
        if not ok.value:
            log = C.create_string_buffer(32768)
            g("GetShaderInfoLog", None, U, I, P, P)(shader, len(log), None, log)
            raise RuntimeError(log.value.decode())
        shaders.append(shader)
    prog = g("CreateProgram", U)()
    for s in shaders:
        g("AttachShader", None, U, U)(prog, s)
    g("LinkProgram", None, U)(prog)
    ok = I()
    g("GetProgramiv", None, U, U, P)(prog, 0x8B82, C.byref(ok))
    if not ok.value:
        log = C.create_string_buffer(32768)
        g("GetProgramInfoLog", None, U, I, P, P)(prog, len(log), None, log)
        raise RuntimeError(log.value.decode())
    assert g("GetUniformLocation", I, U, S)(prog, b"params[15]") >= 0
    if fog:
        assert g("GetUniformLocation", I, U, S)(prog, b"fogTex") >= 0
        print("PASS exact production GLSL 150 fog compilation and link")
        fog_pixel_fixture(g,prog,waves)
        if backend is not None:
            test = C.CDLL(str(backend)).field_fog_gl_backend_test
            test.restype, test.argtypes = None, []
            test()
    else:
        assert g("GetAttribLocation", I, U, S)(prog, b"materialClass") >= 0
        print("PASS exact production GLSL 150 compilation, link and wet uniform/attribute interface")
        pixel_fixture(g,prog,waves)
        if preview:
            pixel_fixture(g,prog,waves,preview)
    for s in shaders:
        g("DeleteShader", None, U)(s)
    g("DeleteProgram", None, U)(prog)
    e("MakeCurrent", U, P, P, P, P)(display, None, None, None)
    e("DestroyContext", U, P, P)(display, ctx)
    e("DestroySurface", U, P, P)(display, surf)
    e("Terminate", U, P)(display)


def pixel_fixture(g,prog,waves,preview=None):
    """Exercise actual fragment shader against a known opaque framebuffer,
    using an analytic tiled plane plus a red vertical rectangle as scene input.
    The fixture disables hardware depth testing deliberately so the shader
    depth guard is tested independently. This is not gameplay capture.
    """
    import numpy as np
    w,h=(640,432) if preview else (192,144)
    eye=np.array([0.,-5.,3.],dtype=np.float64)
    forward=np.array([0.,1.,-.32]); forward/=np.linalg.norm(forward)
    right=np.array([1.,0.,0.]); up=np.cross(right,forward); up/=np.linalg.norm(up)
    sx,sy=1.65*h/w,1.65
    near,far=.1,100.
    A=(far+near)/(far-near); Bz=-2.*far*near/(far-near)
    xv,yv=np.meshgrid((np.arange(w)+.5)/w*2-1,(np.arange(h)+.5)/h*2-1)
    dirs=forward+xv[...,None]*right/sx+yv[...,None]*up/sy
    ground=np.where(dirs[...,2]<-.0001,-eye[2]/np.minimum(dirs[...,2],-.0001),far)
    ground=np.minimum(ground,far)
    pos=eye+dirs*ground[...,None]
    # A red rectangle above the floor. Its actual screen color/depth will
    # be recovered by SSR, rather than synthesized by the wet shader.
    wallD=(3.2-eye[1])/np.maximum(dirs[...,1],.00001)
    wallpos=eye+dirs*wallD[...,None]
    wall=(wallD<ground)&(abs(wallpos[...,0])<.85)&(wallpos[...,2]>0)&(wallpos[...,2]<2.35)
    floor=ground<far*.95
    grout=(np.minimum(abs(pos[...,0]-np.round(pos[...,0])),
                       abs(pos[...,1]-np.round(pos[...,1])))<.025)
    rgb=np.zeros((h,w,4),np.uint8)
    rgb[...,:3]=(90,108,125); rgb[...,3]=255
    rgb[floor,:3]=(122,116,103)
    rgb[floor&grout,:3]=(43,41,39)
    rgb[wall,:3]=(242,32,19)
    dscene=np.where(wall,wallD,ground)
    if preview:
        # Original generic courtyard, procedurally lit masonry and paving.
        # Raycast source snapshot only; all wet and moving-light shading uses
        # the exact production GPU shader and the supplied color/depth.
        noise=(np.sin(pos[...,0]*71.3+pos[...,1]*63.1)+
               np.sin(pos[...,0]*23.4-pos[...,1]*32.7))*2.8
        checker=((np.floor(pos[...,0])+np.floor(pos[...,1]))%3-1)*7
        stone=np.array([152.,139.,120.])+(noise+checker)[...,None]
        rgb[floor&~grout,:3]=np.clip(stone[floor&~grout],0,255).astype(np.uint8)
        rgb[floor&grout,:3]=(62,58,53)
        dscene=ground.copy(); rgb[wall,:3]=(152,139,120)
        def box(lo,hi,col):
            # slab test: assign directional face shading to simple solids
            nonzero=np.where(abs(dirs)<1.e-7,1.e-7,dirs)
            ta=(np.array(lo)-eye)/nonzero;tb=(np.array(hi)-eye)/nonzero
            ent=np.minimum(ta,tb); ext=np.maximum(ta,tb)
            t=ent.max(axis=-1); axis=ent.argmax(axis=-1)
            hit=(t>0)&(ext.min(axis=-1)>t)&(t<dscene)
            shade=np.choose(axis,[.72,.90,1.02])
            xyz=eye+dirs*t[...,None]
            m=1.+.035*np.sin(xyz[...,0]*37.+xyz[...,2]*22.+xyz[...,1]*19.)
            colors=np.array(col)[None,None,:]*shade[...,None]*m[...,None]
            rgb[hit,:3]=np.clip(colors[hit],0,255).astype(np.uint8)
            dscene[hit]=t[hit]
        box((-7,11,0),(7,11.5,3.4),(137,124,109))
        box((-7,-2,0),(-6.6,11.5,2.8),(132,122,112))
        box((6.6,-2,0),(7,11.5,2.8),(132,122,112))
        for x in (-4.8,-2.4,2.4,4.8):
            box((x-.19,10.65,0),(x+.19,11.05,3.25),(168,148,122))
        box((-.92,3.1,0),(.92,3.8,.22),(99,91,81))
        box((-.6,3.2,.22),(.6,3.7,2.30),(200,103,77))
        box((-.72,3.12,2.30),(.72,3.8,2.44),(234,159,108))
        box((2.3,4.6,0),(3.75,5.4,.25),(95,104,103))
        box((2.45,4.7,.25),(3.6,5.3,.90),(78,153,154))
        # Give wall/pillar silhouettes a bit of architectural contrast.
        wall=(dscene<ground-1.e-6)
    depth=np.ascontiguousarray((A+Bz/dscene+1)*.5,dtype=np.float32)
    F=C.c_float
    textures=(U*3)()
    g("GenTextures",None,I,P)(3,textures)
    for i in range(3):
        g("ActiveTexture",None,U)(0x84C0+i);g("BindTexture",None,U,U)(0x0DE1,textures[i])
        for key in (0x2801,0x2800):
            g("TexParameteri",None,U,U,I)(0x0DE1,key,0x2601 if i==2 else 0x2600)
        for key in (0x2802,0x2803):
            g("TexParameteri",None,U,U,I)(0x0DE1,key,0x2901 if i==2 else 0x812F)
        fmt,inner,ty,data,tw,th=(
            (0x1908,0x8058,0x1401,rgb.ctypes.data,w,h) if i==0
            else (0x1903,0x822E,0x1406,depth.ctypes.data,w,h) if i==1
            else (0x1908,0x8058,0x1401,C.cast(C.c_char_p(waves),P),256,256))
        g("TexImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,inner,tw,th,0,fmt,ty,data)
    g("UseProgram",None,U)(prog)
    location=lambda name:g("GetUniformLocation",I,U,S)(prog,name.encode())
    for i,name in enumerate(("sceneTex","depthTex","waveTex")):
        g("Uniform1i",None,I,I)(location(name),i)
    g("Viewport",None,I,I,I,I)(0,0,w,h)
    g("Disable",None,U)(0x0B71) # GL_DEPTH_TEST
    g("Disable",None,U)(0x0BE2) # GL_BLEND
    verts=[]
    for x,y in ((-60,-4.9),(60,-4.9),(60,95.),(-60,-4.9),(60,95.),(-60,95.)):
        p=np.array([x,y,0.]); inc=p-eye; d=inc@forward
        verts.append([inc@right*sx,inc@up*sy,A*d+Bz,d,*p,2.])
    verts=np.asarray(verts,dtype=np.float32)
    va,vb=U(),U()
    g("GenVertexArrays",None,I,P)(1,C.byref(va));g("BindVertexArray",None,U)(va.value)
    g("GenBuffers",None,I,P)(1,C.byref(vb));g("BindBuffer",None,U,U)(0x8892,vb.value)
    attrs=(("position",4,0),("world",3,16),("materialClass",1,28))
    for name,n,offset in attrs:
        index=g("GetAttribLocation",I,U,S)(prog,name.encode())
        assert index>=0
        g("EnableVertexAttribArray",None,U)(index)
        g("VertexAttribPointer",None,U,I,U,U,I,P)(index,n,0x1406,0,32,offset)
    params=np.zeros((16,4),dtype=np.float32)
    params[0]=(*eye,.5); params[1]=(*right,sx); params[2]=(*up,sy)
    params[3]=(*forward,1.);params[4]=(A,Bz,1/w,1/h)
    params[5]=(.5,.5,.5,.5); params[6]=(.43,.47,.52,2.)
    def draw(wet,rain=0.,material=2.,time=.5,lamp_x=None):
        verts[:,7]=material
        g("BufferData",None,U,C.c_ssize_t,P,U)(0x8892,verts.nbytes,verts.ctypes.data,0x88E8)
        params[0,3]=time; params[7]=(wet,rain,0,0)
        params[8:]=0
        if lamp_x is not None:
            params[8]=(lamp_x,1.8,1.3,6.5)
            params[12]=(.85,.89,1.,0)
        g("Uniform4fv",None,I,I,P)(location("params[0]"),16,params.ctypes.data)
        g("ClearColor",None,F,F,F,F)(0,0,0,1);g("Clear",None,U)(0x4000)
        g("DrawArrays",None,U,I,I)(0x0004,0,6)
        result=np.empty_like(rgb)
        g("ReadPixels",None,I,I,I,I,U,U,P)(0,0,w,h,0x1908,0x1401,result.ctypes.data)
        return result[...,:3].astype(np.int16)
    if preview:
        from PIL import Image,ImageDraw,ImageFont
        # Add a tiny original emissive sphere into the opaque snapshot at
        # the same coordinates as the real point light uniform. This lets
        # the reflection show both the source object and its moving glint.
        def render_scene(lamp_x=None):
            src=rgb.copy(); dst=dscene.copy()
            if lamp_x is not None:
                sphere=np.array([lamp_x,1.8,1.3])-eye
                aa=(dirs*dirs).sum(axis=-1)
                bb=(dirs*sphere).sum(axis=-1)
                cc=(sphere*sphere).sum()-.12**2
                disc=bb*bb-aa*cc
                t=(bb-np.sqrt(np.maximum(0,disc)))/aa
                hit=(disc>=0)&(t>0)&(t<dst)
                src[hit,:3]=(248,240,255)
                dst[hit]=t[hit]
            dep=np.ascontiguousarray((A+Bz/dst+1)*.5,dtype=np.float32)
            for i,(arr,fmt,ty) in enumerate(((src,0x1908,0x1401),(dep,0x1903,0x1406))):
                g("ActiveTexture",None,U)(0x84C0+i)
                g("BindTexture",None,U,U)(0x0DE1,textures[i])
                g("TexSubImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,0,0,w,h,fmt,ty,arr.ctypes.data)
            return src[...,:3]
        def frame(wet,rain,lamp_x):
            src=render_scene(lamp_x)
            img=draw(wet,rain,lamp_x=lamp_x,time=.79)
            visible=(ground<95)&(pos[...,1]>-4.75)&(abs(pos[...,0])<60.)
            # In game the unmodified pixels outside captured triangles remain
            # in the framebuffer; reproduce that compositing for the review.
            img=np.where(visible[...,None],img,src).astype(np.uint8)
            return Image.fromarray(img[::-1])
        labels=("Dry paving", "Rain-soaked • irregular puddles & SSR", "Moving light • left", "Moving light • right")
        imgs=[frame(0,0,None),frame(1,1,None),frame(1,1,-1.8),frame(1,1,1.8)]
        gap=8; labelh=34
        sheet=Image.new("RGB",(2*w+gap,2*(h+labelh)+gap+54),(19,23,29))
        pen=ImageDraw.Draw(sheet)
        font=ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",17)
        small=ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",15)
        for i,(image,label) in enumerate(zip(imgs,labels)):
            x=(i%2)*(w+gap);y=(i//2)*(h+labelh+gap)
            pen.text((x+10,y+7),label,font=font,fill=(231,236,242))
            sheet.paste(image,(x,y+labelh))
        pen.text((10,2*(h+labelh)+gap+9),"OFFLINE SHADER DIAGNOSTIC  •  original generic courtyard  •  actual production wet-surface shader",font=small,fill=(210,219,226))
        pen.text((10,2*(h+labelh)+gap+30),"Synthetic opaque color/depth snapshot; not a Clock Town or game runtime capture.",font=small,fill=(171,190,202))
        preview=Path(preview)
        preview.parent.mkdir(parents=True,exist_ok=True)
        sheet.save(preview)
        print("Wrote offline shader diagnostic:",preview)
        g("DeleteBuffers",None,I,P)(1,C.byref(vb))
        g("DeleteVertexArrays",None,I,P)(1,C.byref(va))
        g("DeleteTextures",None,I,P)(3,textures)
        return
    base=rgb[...,:3].astype(np.int16)
    dry=draw(0.)
    valid=(floor & (ground<40.) & (pos[...,1]>-4.75))
    assert np.max(abs(dry[valid]-base[valid]))<=1, "Dry tiles must retain scene snapshot"
    wet=draw(1.,1.)
    assert np.max(abs(wet[valid&wall]-base[valid&wall]))<=1, "Wet pass altered occluding rectangle"
    truefloor=valid&~wall
    reflected=(wet[...,0]-wet[...,1])-(base[...,0]-base[...,1])
    hits=int(np.sum((reflected>8)&truefloor))
    assert hits>8, f"Expected red scene reflection from depth/color SSR, got {hits} pixels"
    turf=draw(1.,1.,1.)
    assert not np.any(((turf[...,0]-turf[...,1])-(base[...,0]-base[...,1])>2)&truefloor)
    assert turf[truefloor].mean()<base[truefloor].mean()
    rings=draw(1.,1.,time=.93)
    assert np.sum(np.any(rings!=wet,axis=-1)&truefloor)>12
    left,rightimg=draw(1.,lamp_x=-1.8),draw(1.,lamp_x=1.8)
    lum=(left-rightimg).sum(axis=-1)
    assert lum[truefloor&(pos[...,0]<-.4)].mean()>0
    assert lum[truefloor&(pos[...,0]>.4)].mean()<0
    print(f"PASS wet pixel fixture: {hits} visible reflected rectangle pixels, depth guard, dry exact, turf no mirror, rain motion, moving light")
    g("DeleteBuffers",None,I,P)(1,C.byref(vb))
    g("DeleteVertexArrays",None,I,P)(1,C.byref(va))
    g("DeleteTextures",None,I,P)(3,textures)


def fog_pixel_fixture(g,prog,waves):
    """Render exact shared fullscreen fog against a synthetic depth/color
    snapshot; test off, foreground clipping, local lights, waking, water and
    deterministic advection. No game geometry or protected assets are used."""
    import numpy as np
    w,h=192,144
    F=C.c_float
    eye=np.array([0.,-6.,2.4])
    forward=np.array([0.,1.,-.20]); forward/=np.linalg.norm(forward)
    right=np.array([1.,0.,0.])
    up=np.cross(right,forward); up/=np.linalg.norm(up)
    sx,sy=1.65*h/w,1.65
    near,far=.1,100.
    A=(far+near)/(far-near); Bz=-2.*far*near/(far-near)
    xv,yv=np.meshgrid((np.arange(w)+.5)/w*2-1,(np.arange(h)+.5)/h*2-1)
    dirs=forward+xv[...,None]*right/sx+yv[...,None]*up/sy
    ground=np.where(dirs[...,2]<-.0001,-eye[2]/np.minimum(dirs[...,2],-.0001),far)
    ground=np.minimum(ground,far)
    pos=eye+dirs*ground[...,None]
    # A near, opaque wall in a band that would otherwise see fog on the
    # meadow. Its cap remains original because the ray terminates early.
    wallD=(eye[1]+1.-eye[1])/np.maximum(dirs[...,1],.00001)
    wp=eye+dirs*wallD[...,None]
    wall=(wallD<ground)&(abs(wp[...,0])<.21)&(wp[...,2]>1.)&(wp[...,2]<2.9)
    sceneD=np.where(wall,wallD,ground)
    rgb=np.empty((h,w,4),np.uint8); rgb[:]=(35,65,35,255); rgb[wall]=(200,40,20,255)
    depth=np.ascontiguousarray((A+Bz/sceneD+1)*.5,dtype=np.float32)
    terrain=np.zeros((128,128,4),np.float32);terrain[...,2]=1.
    gy,gx=np.meshgrid((np.arange(128)+.5)*.5-32,(np.arange(128)+.5)*.5-32,indexing="ij")
    textures=(U*4)();g("GenTextures",None,I,P)(4,textures)
    for i in range(4):
        g("ActiveTexture",None,U)(0x84C0+i);g("BindTexture",None,U,U)(0x0DE1,textures[i])
        for key in (0x2801,0x2800):
            g("TexParameteri",None,U,U,I)(0x0DE1,key,0x2600 if i==1 else 0x2601)
        for key in (0x2802,0x2803):
            g("TexParameteri",None,U,U,I)(0x0DE1,key,0x2901 if i==2 else 0x812F)
        fmt,inner,ty,data,tw,th=(
            (0x1908,0x8058,0x1401,rgb.ctypes.data,w,h) if i==0
            else (0x1903,0x822E,0x1406,depth.ctypes.data,w,h) if i==1
            else (0x1908,0x8058,0x1401,C.cast(C.c_char_p(waves),P),256,256) if i==2
            else (0x1908,0x8814,0x1406,terrain.ctypes.data,128,128))
        g("TexImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,inner,tw,th,0,fmt,ty,data)
    g("UseProgram",None,U)(prog)
    for i,name in enumerate((b"sceneTex",b"depthTex",b"waveTex",b"fogTex")):
        g("Uniform1i",None,I,I)(g("GetUniformLocation",I,U,S)(prog,name),i)
    va,vb=U(),U()
    g("GenVertexArrays",None,I,P)(1,C.byref(va));g("BindVertexArray",None,U)(va)
    g("GenBuffers",None,I,P)(1,C.byref(vb));g("BindBuffer",None,U,U)(0x8892,vb)
    triangle=np.array([[-1,-1,0,1],[3,-1,0,1],[-1,3,0,1]],np.float32)
    g("BufferData",None,U,C.c_size_t,P,U)(0x8892,triangle.nbytes,triangle.ctypes.data,0x88E4)
    at=g("GetAttribLocation",I,U,S)(prog,b"position")
    assert at>=0
    g("EnableVertexAttribArray",None,U)(at)
    g("VertexAttribPointer",None,U,I,U,B,I,P)(at,4,0x1406,False,16,None)
    g("Viewport",None,I,I,I,I)(0,0,w,h)
    for cap in (0x0BE2,0x0B71,0x0C11,0x0B44):g("Disable",None,U)(cap)

    low=ground<43.
    clear=low&~wall
    base=rgb[...,:3].astype(np.int16)
    def draw(amount=1., time=.0, light=None, wake=False, water=False, valid=True):
        terrain.fill(0.)
        terrain[...,2]=1. if valid else 0.
        terrain[...,1]=1. if water else 0.
        if wake: terrain[...,3]=np.clip(1.2-np.hypot(gx*.4,gy*.18),0.,1.)
        g("ActiveTexture",None,U)(0x84C3);g("BindTexture",None,U,U)(0x0DE1,textures[3])
        g("TexSubImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,0,0,128,128,0x1908,0x1406,terrain.ctypes.data)
        u=np.zeros((16,4),np.float32)
        u[0]=(*eye,time);u[1]=(*right,sx);u[2]=(*up,sy);u[3]=(*forward,1)
        u[4]=(A,Bz,1/w,1/h);u[5]=(.5,.5,.5,.5)
        u[6]=(.29,.31,.43,3.);u[7]=(amount,.3,-32.,-32.)
        if light is not None: u[8]=(light,1.,.65,5.);u[12]=(1.,.65,.2,0.)
        loc=g("GetUniformLocation",I,U,S)(prog,b"params[0]")
        g("Uniform4fv",None,I,I,P)(loc,16,u.ctypes.data)
        g("DrawArrays",None,U,I,I)(4,0,3)
        frame=np.empty((h,w,4),np.uint8)
        g("ReadPixels",None,I,I,I,I,U,U,P)(0,0,w,h,0x1908,0x1401,frame.ctypes.data)
        assert g("GetError",U)()==0
        return frame[...,:3].astype(np.int16)
    off=draw(0.)
    assert np.max(abs(off-base))<=1, "Fog off must equal original colors"
    fog=draw()
    delta=np.abs(fog-base).sum(axis=-1)
    assert np.sum(delta[clear]>10)>400, "Terrain should visibly scatter"
    assert np.max(delta[wall])<=3, "Foreground opaque wall cannot receive fog behind it"
    invalid=draw(valid=False)
    assert np.max(abs(invalid-base))<=1, "No receiver means no substituted fog"
    wake=draw(wake=True)
    water=draw(water=True)
    assert np.abs(wake-base)[clear].mean()<np.abs(fog-base)[clear].mean(), "Wake must carve mist"
    assert np.abs(water-base)[clear].mean()<np.abs(fog-base)[clear].mean(), "Open water must remain more visible"
    left,rightimg=draw(light=-2.4),draw(light=2.4)
    lum=(left-rightimg).sum(axis=-1)
    assert lum[clear&(pos[...,0]<-.5)].mean()>0
    assert lum[clear&(pos[...,0]>.5)].mean()<0
    animated=draw(time=6.)
    assert np.sum(np.any(animated!=fog,axis=-1)&clear)>100, "World noise advects on logic time"
    print(f"PASS fog pixel fixture: {np.sum(delta[clear]>10)} affected ground pixels, depth cap, no-receiver/off exact, wake, thinner open water, moving lights and advection")
    g("DeleteBuffers",None,I,P)(1,C.byref(vb));g("DeleteVertexArrays",None,I,P)(1,C.byref(va));g("DeleteTextures",None,I,P)(4,textures)


def compile_hlsl(sources):
    try:
        lib = C.CDLL("libshaderc.so.1")
    except OSError:
        print("SKIP HLSL/SPIR-V validation: libshaderc.so.1 is unavailable")
        return
    def f(n, r, *a):
        return bind(lib, "shaderc_"+n, r, *a)
    compiler = f("compiler_initialize", P)()
    options = f("compile_options_initialize", P)()
    assert compiler and options
    f("compile_options_set_source_language", None, P, I)(options, 1)  # HLSL
    f("compile_options_set_auto_bind_uniforms", None, P, B)(options, True)
    f("compile_options_set_auto_map_locations", None, P, B)(options, True)
    try:
        for variant, source in sources:
            for kind, entry in ((0,b"WaterVS"), (1,b"WaterPS")):
                result = f("compile_into_spv", P, P,S,C.c_size_t,I,S,S,P)(
                    compiler, source, len(source), kind, b"field_water.hlsl", entry, options)
                assert result
                try:
                    status = f("result_get_compilation_status", I,P)(result)
                    if status:
                        raise RuntimeError(f("result_get_error_message", S,P)(result).decode())
                    print(f"PASS generated HLSL {variant} {entry.decode()} via shaderc/SPIR-V")
                finally:
                    f("result_release", None,P)(result)
    finally:
        f("compile_options_release", None,P)(options)
        f("compiler_release", None,P)(compiler)


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--preview",type=Path,help="optional original courtyard shader review PNG")
    args=parser.parse_args()
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        source = d/"emit.cpp"
        source.write_text(r'''
#include "fast/FieldWaterShader.h"
#include <fstream>
int main() {
    using namespace Fast::FieldWater;
    std::ofstream("vs.glsl") << GLVertex;
    std::ofstream("ps.glsl") << Source(false);
    std::ofstream("direct.hlsl") << Source(true,false);
    std::ofstream("ms.hlsl") << Source(true,true);
    std::ofstream("fog.glsl") << Source(false,false,true);
    std::ofstream("fog_direct.hlsl") << Source(true,false,true);
    std::ofstream("fog_ms.hlsl") << Source(true,true,true);
    auto waves=Waves();
    std::ofstream("waves.bin",std::ios::binary).write(reinterpret_cast<const char*>(waves.data()),waves.size());
}
''')
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20",
                        "-I"+str(ROOT/"libultraship/include"),
                        str(source), "-o", str(d/"emit")], check=True)
        subprocess.run([str(d/"emit")], cwd=d, check=True)
        compile_gl((d/"vs.glsl").read_bytes(), (d/"ps.glsl").read_bytes(), (d/"waves.bin").read_bytes(), args.preview)
        backend = d/"gl_backend.so"
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-shared", "-fPIC",
                        "-I"+str(ROOT/"libultraship/include"),
                        str(ROOT/"tests/seasonal_ground_cover/field_fog_gl_backend_test.cpp"),
                        "-l:libGL.so.1", "-o", str(backend)], check=True)
        compile_gl((d/"vs.glsl").read_bytes(), (d/"fog.glsl").read_bytes(), (d/"waves.bin").read_bytes(),
                   fog=True, backend=backend)
        compile_hlsl([(p.stem,p.read_bytes()) for p in (d/"direct.hlsl",d/"ms.hlsl",d/"fog_direct.hlsl",d/"fog_ms.hlsl")])


if __name__ == "__main__":
    main()
