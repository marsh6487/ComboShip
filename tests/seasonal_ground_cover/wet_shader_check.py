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
import re
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
P, I, U, S, B = C.c_void_p, C.c_int, C.c_uint, C.c_char_p, C.c_bool


def bind(lib, name, restype, *args):
    f = getattr(lib, name)
    f.restype, f.argtypes = restype, list(args)
    return f


def compile_gl(vs, fs, waves, preview=None, fog=False, backend=None, surface_preview=None, surface_motion=None, cold_preview=None, cold_motion=None, surface_scene=None, puddle_motion=None, architecture_preview=None):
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
    surf = e("CreatePbufferSurface", P, P, P, P)(display, cfg, ints(0x3057, 640 if preview or surface_preview or surface_motion or cold_preview or cold_motion or puddle_motion or architecture_preview else 192, 0x3056, 432 if preview or surface_preview or surface_motion or cold_preview or cold_motion or puddle_motion or architecture_preview else 144, 0x3038))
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
        if cold_preview or cold_motion:
            fog_pixel_fixture(g,prog,waves,surface_scene,cold_preview,cold_motion)
        if backend is not None:
            test = C.CDLL(str(backend)).field_fog_gl_backend_test
            test.restype, test.argtypes = None, []
            test()
            third_person_test = C.CDLL(str(backend)).field_third_person_gl_test
            third_person_test.restype, third_person_test.argtypes = None, []
            third_person_test()
            sky_test = C.CDLL(str(backend)).field_sky_gl_backend_test
            sky_test.restype, sky_test.argtypes = None, []
            sky_test()
    else:
        assert g("GetAttribLocation", I, U, S)(prog, b"materialClass") >= 0
        print("PASS exact production GLSL 150 compilation, link and wet uniform/attribute interface")
        pixel_fixture(g,prog,waves)
        pixel_fixture(g,prog,waves,steep=True)
        architecture_fixture(g,prog,waves,architecture_preview)
        surface_scene = ice_cascade_fixture(g,prog,waves,surface_preview,surface_motion)
        if preview:
            pixel_fixture(g,prog,waves,preview)
        if puddle_motion:
            pixel_fixture(g,prog,waves,contact_motion=puddle_motion)
    for s in shaders:
        g("DeleteShader", None, U)(s)
    g("DeleteProgram", None, U)(prog)
    e("MakeCurrent", U, P, P, P, P)(display, None, None, None)
    e("DestroyContext", U, P, P)(display, ctx)
    e("DestroySurface", U, P, P)(display, surf)
    e("Terminate", U, P)(display)
    return surface_scene


def ice_cascade_fixture(g,prog,waves,preview=None,motion=None,material_texture=None,resolution=None,pitch=None,check_ice_reflections=True):
    """Render the production ice/fall shader on original geometric receivers.
    A simple analytic color/depth snapshot stands in for the native scene.
    Test depth preservation, static frozen detail and moving falling water.
    """
    import numpy as np
    w,h=resolution or ((640,432) if preview or motion else (192,144))
    eye=np.array([0.,-4.8,2.25])
    forward=np.array([0.,1.,-.16 if pitch is None else -pitch]); forward/=np.linalg.norm(forward)
    right=np.array([1.,0.,0.]); up=np.cross(right,forward)
    sx,sy=1.35*h/w,1.35
    near,far=.1,100.; A=(far+near)/(far-near); Bz=-2*far*near/(far-near)
    xv,yv=np.meshgrid((np.arange(w)+.5)/w*2-1,(np.arange(h)+.5)/h*2-1)
    dirs=forward+xv[...,None]*right/sx+yv[...,None]*up/sy
    ground=np.minimum(far,-eye[2]/np.minimum(dirs[...,2],-.00001))
    pos=eye+dirs*ground[...,None]
    back=(5.-eye[1])/np.maximum(dirs[...,1],.00001)
    backpos=eye+dirs*back[...,None]
    wall=(back<ground)&(backpos[...,2]<4.8)
    depth=np.where(wall,back,ground)
    rgb=np.zeros((h,w,4),np.uint8)
    rgb[...,:3]=(36,47,59); rgb[...,3]=255
    noise=(np.sin(pos[...,0]*16.2+pos[...,1]*24.5)+np.sin(pos[...,0]*41.3-pos[...,1]*33.5))*4.
    gravel=np.array([73,83,89])+noise[...,None]
    floor=(ground<far*.95)&~wall
    rgb[floor,:3]=np.clip(gravel[floor],0,255).astype(np.uint8)
    ledge=(abs(pos[...,0])<3.75)&(pos[...,1]>-3.65)&(pos[...,1]<4.02)&floor
    # Generic pale, authored-style base surface, not a texture from a game.
    ice_base=np.array([94.,136.,157.])+(np.sin(pos[...,0]*3.8+pos[...,1]*4.4)*7+
                 np.sin(pos[...,0]*12.6-pos[...,1]*8.2)*4)[...,None]
    if material_texture is not None:
        # Optional visual review plate: sample the user's approved crystal
        # floor texture in world space. The regression above remains asset
        # independent; this does not pack it into any runtime or CI source.
        tex=np.asarray(material_texture,dtype=np.float32)[...,:3]
        th,tw=tex.shape[:2]
        u=pos[...,0]*.26*tw; v=pos[...,1]*.26*th
        i=np.floor(u).astype(int); j=np.floor(v).astype(int)
        fx=(u-i)[...,None]; fy=(v-j)[...,None]
        ice_base=(tex[j%th,i%tw]*(1-fx)*(1-fy)+tex[j%th,(i+1)%tw]*fx*(1-fy)+
                  tex[(j+1)%th,i%tw]*(1-fx)*fy+tex[(j+1)%th,(i+1)%tw]*fx*fy)
        # Use the supplied material as the underlying color; dim it in
        # deeper parts of this original test plane to assess transmission.
        shade=.72+.25*np.sin(pos[...,0]*.85+pos[...,1]*.96)**2
        ice_base*=shade[...,None]
    rgb[ledge,:3]=np.clip(ice_base[ledge],0,255).astype(np.uint8)
    stone=np.array([68.,88.,106.])+(np.sin(backpos[...,0]*14+backpos[...,2]*6)*6+
            np.sin(backpos[...,0]*29-backpos[...,2]*11)*3)[...,None]
    rgb[wall,:3]=np.clip(stone[wall],0,255).astype(np.uint8)
    # Waterfall curtain stands in front of a rock wall. Native-style tint is
    # already composited into the synthetic scene before the shader overlay.
    fallD=(4.4-eye[1])/np.maximum(dirs[...,1],.00001)
    fallpos=eye+dirs*fallD[...,None]
    fall=(fallD<depth)&(abs(fallpos[...,0])<2.40)&(fallpos[...,2]>.05)&(fallpos[...,2]<4.25)
    fallbase=np.array([83.,135.,148.])+(np.sin(fallpos[...,0]*10.8)*10+
             np.sin(fallpos[...,0]*19.4+fallpos[...,2]*1.2)*5)[...,None]
    rgb[fall,:3]=np.clip(fallbase[fall],0,255).astype(np.uint8)
    depth[fall]=fallD[fall]
    # Original foreground rock spire: must remain untouched even though it
    # projects across both receivers.
    def rock(lo,hi,col):
        nonzero=np.where(abs(dirs)<1.e-8,1.e-8,dirs)
        a=(np.array(lo)-eye)/nonzero; b=(np.array(hi)-eye)/nonzero
        ent=np.minimum(a,b); ext=np.maximum(a,b)
        t=ent.max(axis=-1); axis=ent.argmax(axis=-1)
        hit=(t>0)&(ext.min(axis=-1)>t)&(t<depth)
        shade=np.choose(axis,[.80,.96,1.07])
        xyz=eye+dirs*t[...,None]
        tex=1.+.06*np.sin(xyz[...,0]*23.+xyz[...,2]*11.+xyz[...,1]*19.)
        rgb[hit,:3]=np.clip(np.array(col)[None,None,:]*shade[...,None]*tex[...,None],0,255)[hit].astype(np.uint8)
        depth[hit]=t[hit]
        return hit
    rock((2.48,3.55,0),(3.72,5.2,2.85),(79,96,110))
    rock((-4.0,3.5,0),(-2.52,5.2,3.9),(79,94,109))
    occluder=rock((.72,1.7,0),(1.2,2.10,1.85),(69,78,85))
    depth_image=np.ascontiguousarray((A+Bz/depth+1)*.5,dtype=np.float32)
    textures=(U*3)(); g("GenTextures",None,I,P)(3,textures)
    location=lambda name:g("GetUniformLocation",I,U,S)(prog,name.encode())
    g("UseProgram",None,U)(prog)
    for i,name in enumerate(("sceneTex","depthTex","waveTex")):
        g("ActiveTexture",None,U)(0x84C0+i); g("BindTexture",None,U,U)(0x0DE1,textures[i])
        for key in (0x2801,0x2800):
            g("TexParameteri",None,U,U,I)(0x0DE1,key,0x2601 if i==2 else 0x2600)
        for key in (0x2802,0x2803):
            g("TexParameteri",None,U,U,I)(0x0DE1,key,0x2901 if i==2 else 0x812F)
        fmt,inner,ty,data,tw,th=(
            (0x1908,0x8058,0x1401,rgb.ctypes.data,w,h) if i==0 else
            (0x1903,0x822E,0x1406,depth_image.ctypes.data,w,h) if i==1 else
            (0x1908,0x8058,0x1401,C.cast(C.c_char_p(waves),P),256,256))
        g("TexImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,inner,tw,th,0,fmt,ty,data)
        g("Uniform1i",None,I,I)(location(name),i)
    verts=[]
    def quad(a,b,c,d,kind):
        for p in (a,b,c,a,c,d):
            p=np.array(p); inc=p-eye; z=inc@forward
            verts.append([inc@right*sx,inc@up*sy,A*z+Bz,z,*p,kind])
    quad((-3.75,-3.65,0),(3.75,-3.65,0),(3.75,4.02,0),(-3.75,4.02,0),6.)
    quad((-2.4,4.4,.05),(2.4,4.4,.05),(2.4,4.4,4.25),(-2.4,4.4,4.25),5.)
    verts=np.asarray(verts,dtype=np.float32); va,vb=U(),U()
    g("GenVertexArrays",None,I,P)(1,C.byref(va));g("BindVertexArray",None,U)(va.value)
    g("GenBuffers",None,I,P)(1,C.byref(vb));g("BindBuffer",None,U,U)(0x8892,vb.value)
    g("BufferData",None,U,C.c_ssize_t,P,U)(0x8892,verts.nbytes,verts.ctypes.data,0x88E8)
    for name,n,off in (("position",4,0),("world",3,16),("materialClass",1,28)):
        i=g("GetAttribLocation",I,U,S)(prog,name.encode())
        g("EnableVertexAttribArray",None,U)(i)
        g("VertexAttribPointer",None,U,I,U,U,I,P)(i,n,0x1406,0,32,off)
    params=np.zeros((16,4),dtype=np.float32)
    params[0]=(*eye,.5);params[1]=(*right,sx);params[2]=(*up,sy);params[3]=(*forward,.90)
    params[4]=(A,Bz,1/w,1/h);params[5]=(.5,.5,.5,.5);params[6]=(.27,.32,.39,0.)
    # Match the real overlay backend: native depth is attached for LEQUAL
    # while the shader reads a separate captured depth texture. Without the
    # hardware test, the reconstruction tolerance can hit a near-contact
    # occluder at the ice surface, which is not a valid backend simulation.
    fbo=U(); attachments=(U*2)()
    g("GenFramebuffers",None,I,P)(1,C.byref(fbo))
    g("BindFramebuffer",None,U,U)(0x8D40,fbo.value)
    g("GenTextures",None,I,P)(2,attachments)
    g("ActiveTexture",None,U)(0x84C0+3)
    # Analytic camera rays and rasterized triangles differ by a few float
    # ULPs. Give the known receiver pixels that numerical slack ONLY in
    # the hardware attachment; keep occluders and sampled depth unchanged.
    # The real backend replays the same rasterized vertices, so it doesn't
    # need this synthetic-fixture adjustment.
    receiver=(ledge & (abs(depth-ground)<1.e-4)) | (fall & (abs(depth-fallD)<1.e-4))
    hardware_depth=np.ascontiguousarray(np.where(receiver,
        np.minimum(1.,depth_image+8*np.spacing(depth_image)),depth_image),dtype=np.float32)
    for i,(internal,fmt,ty,data,attachment) in enumerate((
        (0x8058,0x1908,0x1401,None,0x8CE0),
        (0x8CAC,0x1902,0x1406,hardware_depth.ctypes.data,0x8D00),
    )):
        g("BindTexture",None,U,U)(0x0DE1,attachments[i])
        g("TexImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,internal,w,h,0,fmt,ty,data)
        g("FramebufferTexture2D",None,U,U,U,U,I)(0x8D40,attachment,0x0DE1,attachments[i],0)
    assert g("CheckFramebufferStatus",U,U)(0x8D40)==0x8CD5
    g("Viewport",None,I,I,I,I)(0,0,w,h)
    g("Enable",None,U)(0x0B71);g("DepthFunc",None,U)(0x0203)
    g("DepthMask",None,B)(False);g("Disable",None,U)(0x0BE2)
    def draw(time):
        params[0,3]=time
        g("Uniform4fv",None,I,I,P)(location("params[0]"),16,params.ctypes.data)
        F=C.c_float
        g("ClearColor",None,F,F,F,F)(0,0,0,0);g("Clear",None,U)(0x4000)
        g("DrawArrays",None,U,I,I)(0x0004,0,12)
        image=np.empty_like(rgb)
        g("ReadPixels",None,I,I,I,I,U,U,P)(0,0,w,h,0x1908,0x1401,image.ctypes.data)
        return np.where(image[...,3:4]>0,image[...,:3],rgb[...,:3]).astype(np.int16)
    a=draw(.5);b=draw(.86);base=rgb[...,:3].astype(np.int16)
    clear_ice=ledge&(abs(depth-ground)<1.e-4)
    clear_fall=fall&(abs(depth-fallD)<1.e-4)
    assert np.count_nonzero((np.max(abs(a-base),axis=-1)>4)&clear_ice)>150
    assert np.count_nonzero((np.max(abs(a-base),axis=-1)>4)&clear_fall)>150
    # Material-preservation regression: the procedural effect may modulate
    # the authored curtain but must not repaint it as a white/cyan stripe.
    assert np.percentile(np.max(abs(a-base)[clear_fall],axis=-1),95)<42
    assert a[clear_fall].mean()<base[clear_fall].mean()*1.20
    assert np.max(abs(a-b)[clear_ice])<=1, "frozen ice must stay still"
    assert np.count_nonzero((np.max(abs(a-b),axis=-1)>3)&clear_fall)>100, "waterfall must flow"
    # At equal real-time sampling, the moving highlights must not flicker/
    # flash strongly. Check the authored-color-preserving near curtain.
    assert np.mean(abs(a-b)[clear_fall])<3.3, "waterfall motion too visually abrupt"
    assert np.max(abs(a-base)[occluder])<=1, "no material applied over foreground occluder"
    print("PASS production ice/cascade pixels: opaque authored depth, static ice, moving gravity-aligned flow, occluder")
    # The actual hardware raster depth is unchanged by camera reconstruction
    # error. An opaque ice replay must continue to shade right to its near
    # edge, rather than reveal a moving band of native texture. The near
    # contact occluder still wins the depth test.
    params[0,:3]-=forward*.24
    drifted=draw(.5)
    assert np.count_nonzero((np.max(abs(drifted-base),axis=-1)>4)&clear_ice)>int(clear_ice.sum()*.70), "camera drift must not remove ice coverage"
    assert np.max(abs(drifted-base)[occluder])<=1
    params[0,:3]+=forward*.24
    # Repeat for a translucent iced pool whose native draw leaves the
    # existing scene depth. The raster-depth foreground guard must not
    # rely on reconstructed camera position in this case either.
    verts[:6,7]=4.
    g("BufferData",None,U,C.c_ssize_t,P,U)(0x8892,verts.nbytes,verts.ctypes.data,0x88E8)
    translucent_normal=draw(.5)
    assert np.max(abs(translucent_normal-draw(1.35))[clear_ice])<=1, "translucent ice refraction must stay still"
    print("PASS translucent ice is time invariant at fixed camera (no liquid flow)")
    params[0,:3]-=forward*.24
    translucent=draw(.5)
    assert np.count_nonzero((np.max(abs(translucent-base),axis=-1)>4)&clear_ice)>int(clear_ice.sum()*.70)
    assert np.max(abs(translucent-base)[occluder])<=1
    params[0,:3]+=forward*.24
    verts[:6,7]=6.
    g("BufferData",None,U,C.c_ssize_t,P,U)(0x8892,verts.nbytes,verts.ctypes.data,0x88E8)
    print("PASS ice replay uses raster depth despite camera reconstruction drift; foreground occlusion unchanged")
    if check_ice_reflections:
        # Recolor only depth-valid geometry above the ice, never the ice
        # or the foreground marker. A purely ambient sheen cannot pass.
        source=clear_fall | (wall & (abs(depth-back)<1.e-4))
        changed=rgb.copy()
        changed[source,:3]=(224,42,133)
        def upload_scene(pixels):
            g("ActiveTexture",None,U)(0x84C0)
            g("BindTexture",None,U,U)(0x0DE1,textures[0])
            g("TexSubImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,0,0,w,h,0x1908,0x1401,pixels.ctypes.data)
        for material,original in ((6.,a),(4.,translucent_normal)):
            verts[:6,7]=material
            g("BufferData",None,U,C.c_ssize_t,P,U)(0x8892,verts.nbytes,verts.ctypes.data,0x88E8)
            upload_scene(changed)
            reflected=draw(.5)
            response=np.count_nonzero((np.max(abs(reflected-original),axis=-1)>10)&clear_ice)
            assert response>max(30,int(clear_ice.sum()*.025)), ("missing real scene reflection",material,response)
            assert np.max(abs(reflected-original)[occluder])<=1
            print("PASS ice material",material,":",response,"receiver pixels reflect changed scene geometry")
        # A dark, completely uniform native pool with no bright objects to
        # reflect. The foreground must supply its own sheen and fractures.
        flat=rgb.copy()
        flat[...,:3]=(16,28,48)
        upload_scene(flat)
        near_ice=clear_ice & (yv<-.50)
        assert near_ice.sum()>100
        frozen=draw(.5)
        blue=frozen[near_ice,2]
        lift=np.median(blue)-48
        contrast=np.percentile(blue,99)-np.percentile(blue,5)
        print("Seasonal lake foreground: blue channel lift",lift,"detail range",contrast)
        assert lift>=10 and contrast>=16, "flat native pool needs near sheen and crystalline detail"
        assert np.max(abs(frozen-draw(8.))[near_ice])<=1, "frozen lake texture moved"
        # Use linear scene sampling (as in the renderer) to detect small
        # subpixel transmission shifts in high-frequency underlying detail.
        pattern=rgb.copy()
        checker=(np.indices((h,w)).sum(axis=0)%2)==0
        pattern[clear_ice & checker,:3]=(164,194,211)
        pattern[clear_ice & ~checker,:3]=(24,42,56)
        upload_scene(pattern)
        for key in (0x2800,0x2801):
            g("TexParameteri",None,U,U,I)(0x0DE1,key,0x2601)
        optics=[]
        for material in (6.,4.):
            verts[:6,7]=material
            g("BufferData",None,U,C.c_ssize_t,P,U)(0x8892,verts.nbytes,verts.ctypes.data,0x88E8)
            optics.append(draw(.5))
        bent=np.count_nonzero((np.max(abs(optics[1]-optics[0]),axis=-1)>8)&clear_ice)
        assert bent>max(25,int(clear_ice.sum()*.025)),("no translucent optical distortion",bent)
        assert np.max(abs(optics[1]-optics[0])[occluder])<=1
        print("PASS translucent ice optics:",bent,"receiver pixels differ from opaque optics; foreground untouched")
        upload_scene(rgb)
        for key in (0x2800,0x2801):
            g("TexParameteri",None,U,U,I)(0x0DE1,key,0x2600)
        verts[:6,7]=6.
        g("BufferData",None,U,C.c_ssize_t,P,U)(0x8892,verts.nbytes,verts.ctypes.data,0x88E8)


    # Fully transparent geometry must not light up the color behind it.
    for kind in (5.,5.0625,5.125,5.25):
        verts[6:,7]=kind+1./64.
        g("BufferData",None,U,C.c_ssize_t,P,U)(0x8892,verts.nbytes,verts.ctypes.data,0x88E8)
        assert np.max(abs(draw(.5)-base)[clear_fall])<=1, ("transparent waterfall edge",kind)
    verts[6:,7]=5.125
    g("BufferData",None,U,C.c_ssize_t,P,U)(0x8892,verts.nbytes,verts.ctypes.data,0x88E8)
    river=draw(.5)
    assert np.count_nonzero((np.max(abs(river-a),axis=-1)>3)&clear_fall)>100
    assert np.count_nonzero((np.max(abs(river-draw(.86)),axis=-1)>3)&clear_fall)>100
    assert np.max(abs(river-base)[occluder])<=1
    print("PASS transparent curtain/spray coverage and independent River flow")
    verts[6:,7]=5.
    # Same projection and hardware depth, 10x world scale. The far cliff
    # now sits ~5,400 units from camera, where an ordinary fall faded out.
    # Scale inverse projection depth consistently, then compare only fall pixels.
    verts[:,4:7]*=10.
    params[0,:3]*=10.;params[4,1]*=10.
    g("BufferData",None,U,C.c_ssize_t,P,U)(0x8892,verts.nbytes,verts.ctypes.data,0x88E8)
    short=draw(.5)
    verts[6:,7]=5.0625
    g("BufferData",None,U,C.c_ssize_t,P,U)(0x8892,verts.nbytes,verts.ctypes.data,0x88E8)
    distant=draw(.5);moving=draw(.86)
    assert np.max(abs(short[clear_fall]-base[clear_fall]))<=1, "ordinary distant fall should fade"
    assert np.count_nonzero((np.max(abs(distant-base),axis=-1)>4)&clear_fall)>150, "perimeter cascade remains visible at lake scale"
    assert np.count_nonzero((np.max(abs(distant-moving),axis=-1)>3)&clear_fall)>100, "distant cascade still flows"
    assert np.mean(abs(distant-moving)[clear_fall])<3.3, "distant waterfall motion too visually abrupt"
    assert np.max(abs(distant-base)[occluder])<=1, "distant cascade respects depth"
    # A known spray face still breaks up at lake scale in clear weather.
    verts[6:,7]=5.25
    g("BufferData",None,U,C.c_ssize_t,P,U)(0x8892,verts.nbytes,verts.ctypes.data,0x88E8)
    impact=draw(.5)
    assert np.count_nonzero((np.max(abs(impact-draw(1.35)),axis=-1)>0)&clear_fall)>10
    assert np.max(abs(impact-base)[occluder])<=1
    params[7,1]=1.
    assert np.array_equal(impact,draw(.5)), "rain cannot animate frozen ice or override spray"
    params[7,1]=0.
    print("PASS distant impact spray, occluder and ice isolation")
    verts[:,4:7]/=10.;verts[6:,7]=5.
    params[0,:3]/=10.;params[4,1]/=10.
    g("BufferData",None,U,C.c_ssize_t,P,U)(0x8892,verts.nbytes,verts.ctypes.data,0x88E8)
    print("PASS distant Lake Hylia curtain: visible and flowing at ~5400 world units, preserved depth")
    if preview:
        from PIL import Image,ImageDraw,ImageFont
        path=Path(preview);path.parent.mkdir(parents=True,exist_ok=True)
        gap=8; labelh=34
        sheet=Image.new("RGB",(2*w+gap,h+labelh+62),(19,23,29))
        pen=ImageDraw.Draw(sheet); font=ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",17)
        small=ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",14)
        for n,(im,label) in enumerate(((base,"Original synthetic native-like material"),(a,"Dynamic Ice + Waterfall • production shader"))):
            x=n*(w+gap);pen.text((x+9,8),label,font=font,fill=(235,240,243))
            sheet.paste(Image.fromarray(im.astype(np.uint8)[::-1]),(x,labelh))
        pen.text((10,h+labelh+10),"OFFLINE GPU MATERIAL DIAGNOSTIC • stationary crystal seams & frost / descending translucent water ribbons",font=small,fill=(222,229,234))
        pen.text((10,h+labelh+31),"Original generic geometry/color/depth snapshot; not an in-game capture or new authored game mesh.",font=small,fill=(169,193,206))
        sheet.save(path)
        print("Wrote ice/cascade material review:",path)
    if motion:
        from PIL import Image,ImageDraw,ImageFont
        path=Path(motion); path.mkdir(parents=True,exist_ok=True)
        font=ImageFont.truetype("DejaVuSans.ttf",15)
        for frame in range(72):
            image=Image.new("RGB",(w,h+58),(19,23,29))
            image.paste(Image.fromarray(draw(frame/24.).astype(np.uint8)[::-1]),(0,32))
            pen=ImageDraw.Draw(image)
            pen.text((10,8),"Production shader • waterfall flow / static crystalline ice",font=font,fill=(235,240,243))
            pen.text((10,h+39),"Offline synthetic geometry • not an in-game capture",font=font,fill=(169,193,206))
            image.save(path/f"frame_{frame:03d}.png")
        print("Wrote 72 production material motion frames:",path)
    g("BindFramebuffer",None,U,U)(0x8D40,0)
    g("Disable",None,U)(0x0B71);g("DepthMask",None,B)(True)
    g("DeleteFramebuffers",None,I,P)(1,C.byref(fbo))
    g("DeleteTextures",None,I,P)(2,attachments)
    g("DeleteBuffers",None,I,P)(1,C.byref(vb));g("DeleteVertexArrays",None,I,P)(1,C.byref(va))
    g("DeleteTextures",None,I,P)(3,textures)
    return dict(w=w,h=h,eye=eye,right=right,up=up,forward=forward,sx=sx,sy=sy,dirs=dirs,A=A,Bz=Bz,depth=depth,base=a,native=base,translucent=translucent_normal,ice_mask=clear_ice)


def pixel_fixture(g,prog,waves,preview=None,contact_motion=None,steep=False):
    """Exercise actual fragment shader against a known opaque framebuffer,
    using an analytic tiled plane plus a red vertical rectangle as scene input.
    The fixture disables hardware depth testing deliberately so the shader
    depth guard is tested independently. This is not gameplay capture.
    """
    import numpy as np
    w,h=(640,432) if preview or contact_motion else (192,144)
    eye=np.array([0.,-5.,3.],dtype=np.float64)
    forward=np.array([0.,1.,-2. if steep else -.32]); forward/=np.linalg.norm(forward)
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
    def draw(wet,rain=0.,material=2.,time=.5,lamp_x=None,contact=None,poison=False,celestial=None):
        verts[:,7]=material
        g("BufferData",None,U,C.c_ssize_t,P,U)(0x8892,verts.nbytes,verts.ctypes.data,0x88E8)
        params[0,3]=time; params[7]=(wet,rain,0,float(poison))
        params[8:]=0
        if celestial is not None:
            params[12:16,3]=celestial
        if lamp_x is not None:
            params[8]=(lamp_x,1.8,1.3,6.5)
            params[12]=(.85,.89,1.,0)
        if contact is not None:
            params[7,2:4]=contact[:2]
            age=round(contact[2]*20)
            height=round((contact[3] if len(contact)>3 else 0.)*60)
            if 0<=age<14:
                params[12,3]=(height+32770)*16+age+1
        g("Uniform4fv",None,I,I,P)(location("params[0]"),16,params.ctypes.data)
        g("ClearColor",None,F,F,F,F)(0,0,0,1);g("Clear",None,U)(0x4000)
        g("DrawArrays",None,U,I,I)(0x0004,0,6)
        result=np.empty_like(rgb)
        g("ReadPixels",None,I,I,I,I,U,U,P)(0,0,w,h,0x1908,0x1401,result.ctypes.data)
        return result[...,:3].astype(np.int16)
    if contact_motion:
        # Isolate a footstep in the exact production shader, not an imagined
        # animated ring. Use a synthetic scene/depth image and find a visible
        # wet point at boot scale. No game capture or invented frame rate.
        from PIL import Image,ImageDraw,ImageFont
        contact_motion=Path(contact_motion)
        contact_motion.mkdir(parents=True,exist_ok=True)
        valid=floor & ~wall & (ground<40.) & (pos[...,1]>-4.75)
        still=draw(1.,time=.5)
        best=None
        for center in ((-1.2,-2.1),(0.,-2.1),(1.2,-2.1),(-1.2,-1.1),(0.,-1.1),(1.2,-1.1),(-1.,1.),(1.,1.)):
            hit=draw(1.,time=.5,contact=(*center,.15))
            delta=np.max(abs(hit-still),axis=-1)
            ys,xs=np.where((delta>2)&valid)
            if len(xs) and (best is None or len(xs)>best[0]):
                best=(len(xs),center,int(xs.mean()),int(ys.mean()))
        assert best is not None and best[0]>8
        _,center,cx,cy=best
        cw,ch=320,216
        left=max(0,min(w-cw,cx-cw//2));bottom=max(0,min(h-ch,cy-ch//2))
        static=np.where(valid[...,None],still,rgb[...,:3]).astype(np.uint8)
        font=ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",18)
        small=ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",13)
        for frame in range(48):
            time=frame/24.
            age=time%1.
            current=draw(1.,time=.5,contact=(*center,age))
            current=np.where(valid[...,None],current,rgb[...,:3]).astype(np.uint8)
            sheet=Image.new("RGB",(640,270),(17,22,26))
            for i,(arr,label) in enumerate(((static,"Undisturbed puddle"),(current,"R20 planted-foot response"))):
                cropped=arr[bottom:bottom+ch,left:left+cw][::-1]
                sheet.paste(Image.fromarray(cropped),(i*cw,30))
                ImageDraw.Draw(sheet).text((i*cw+9,4),label,font=font,fill=(238,241,244))
            ImageDraw.Draw(sheet).text((8,250),"Production shader • synthetic depth/color fixture • not gameplay",font=small,fill=(193,202,209))
            sheet.save(contact_motion/f"{frame:04d}.png")
        print("Wrote depth-tested puddle contact motion:",contact_motion)
        g("DeleteBuffers",None,I,P)(1,C.byref(vb))
        g("DeleteVertexArrays",None,I,P)(1,C.byref(va))
        g("DeleteTextures",None,I,P)(3,textures)
        return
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
    if not steep:
        old=draw(0.,lamp_x=-1.8)
        params[6,3]=2.25
        lit=draw(0.,lamp_x=-1.8)
        assert np.count_nonzero(lit > old+4)>100, "Scene lights must brighten dry ground"
        assert np.array_equal(lit,draw(1.,1.,lamp_x=-1.8)), "Disabled film must stay dry"
        assert np.array_equal(dry,draw(0.)), "No lamp must leave dry ground unchanged"
        assert np.count_nonzero(lit!=draw(0.,lamp_x=1.8))>100, "Light must follow source"
        params[6,3]=2.
    valid=(floor & (ground<40.) & (pos[...,1]>-4.75))
    assert np.max(abs(dry[valid]-base[valid]))<=1, "Dry tiles must retain scene snapshot"
    if steep:
        # No elevated object can be hit by the strongly upward reflection
        # rays in this foreground region. Vary only the native ambient tint:
        # visible wet film should still respond, not vanish with SSR.
        near_floor=valid&~wall&(yv<-.12)
        assert near_floor.sum()>1000
        original_tint=params[6,:3].copy()
        params[6,:3]=(.18,.22,.26)
        dark=draw(1.)
        params[6,:3]=(.60,.63,.68)
        bright=draw(1.)
        delta=np.max(abs(bright-dark),axis=-1)
        assert np.count_nonzero((delta>4)&near_floor)>int(near_floor.sum()*.10), "off-screen sky sheen vanished"
        assert np.array_equal(draw(0.),dry), "environment fallback modified dry ground"
        params[6,:3]=original_tint
        still=draw(1.)
        # An impact near the bottom of the view must survive on both sides
        # of the foot even when SSR misses. Search fixed world positions in
        # the deterministic depressions; dry parts may legitimately reject it.
        best=0
        for x in (-1.8,-.9,0.,.9,1.8):
            for y in (-4.15,-3.65,-3.15):
                center=np.array((x,y))
                local=np.linalg.norm(pos[...,:2]-center,axis=-1)<.51
                eligible=near_floor&local
                if eligible.sum()<10:
                    continue
                stepped=draw(1.,contact=(x,y,.15))
                changed=(np.max(abs(stepped-still),axis=-1)>2)&eligible
                both=min(np.count_nonzero(changed&(pos[...,1]<y)),
                         np.count_nonzero(changed&(pos[...,1]>y)))
                best=max(best,both)
                if best>2:
                    break
            if best>2:
                break
        assert best>2, "steep camera clipped the local impact on one side"
        print(f"PASS steep foreground: {np.count_nonzero((delta>4)&near_floor)} sky-responsive pixels, contact on both sides ({best} each)")
        g("DeleteBuffers",None,I,P)(1,C.byref(vb))
        g("DeleteVertexArrays",None,I,P)(1,C.byref(va))
        g("DeleteTextures",None,I,P)(3,textures)
        return
    wet=draw(1.,1.)
    assert np.max(abs(wet[valid&wall]-base[valid&wall]))<=1, "Wet pass altered occluding rectangle"
    truefloor=valid&~wall
    # The receiver geometry & snapshot depth are unchanged, but camera
    # reconstruction can drift from the actual rasterization. Coverage must
    # stay on the same opaque plane, including its nearest screen rows.
    params[0,:3]-=forward*.24
    drifted=draw(1.,1.)
    params[0,:3]+=forward*.24
    foreground=truefloor&(yv<-.15)
    assert np.count_nonzero((np.max(abs(drifted-base),axis=-1)>3)&foreground)>int(foreground.sum()*.90), "camera drift clipped wet foreground"
    assert np.max(abs(drifted[valid&wall]-base[valid&wall]))<=1, "camera drift shaded foreground occluder"
    print("PASS wet replay uses raster depth despite camera reconstruction drift")
    reflected=(wet[...,0]-wet[...,1])-(base[...,0]-base[...,1])
    hits=int(np.sum((reflected>8)&truefloor))
    assert hits>8, f"Expected red scene reflection from depth/color SSR, got {hits} pixels"
    turf=draw(1.,1.,1.)
    assert not np.any(((turf[...,0]-turf[...,1])-(base[...,0]-base[...,1])>2)&truefloor)
    assert turf[truefloor].mean()<base[truefloor].mean()
    rings=draw(1.,1.,time=.93)
    assert np.sum(np.any(rings!=wet,axis=-1)&truefloor)>12
    # Compare identical clocks to isolate actual impacts from water waves.
    for material,amount in ((2.,.21),(3.,.21),(1.,.5),(2.,.95)):
        clear=draw(amount,0.,material)
        shower=draw(amount,1.,material)
        assert np.count_nonzero((np.max(abs(clear-shower),axis=-1)>3)&truefloor)>4
        assert np.array_equal(shower,draw(amount,1.,material)), "paused impacts must be stable"
        assert np.array_equal(clear,draw(amount,0.,material)), "no residual impacts"
    assert np.array_equal(draw(1.,1.,7.),draw(1.,0.,7.)), "no rain rings on walls"
    # Natural clear-weather dampness in the Domain is visible without direct
    # point lights, rain or a puddle hit. Off and depth occlusion stay exact.
    old_damp=draw(.70,material=2.)
    domain_damp=draw(.70,material=8.)
    domain_wall=draw(.70,material=9.)
    assert np.count_nonzero((np.max(abs(domain_damp-old_damp),axis=-1)>6)&truefloor)>int(truefloor.sum()*.55)
    assert np.count_nonzero((np.max(abs(domain_wall-base),axis=-1)>6)&truefloor)>int(truefloor.sum()*.55)
    assert np.max(abs(domain_damp[valid&wall]-base[valid&wall]))<=1
    assert np.max(abs(domain_wall[valid&wall]-base[valid&wall]))<=1
    assert np.array_equal(draw(0.,material=8.),dry) and np.array_equal(draw(0.,material=9.),dry)
    assert np.array_equal(draw(.70,1.,9.),domain_wall), "no rain rings on Domain walls"
    # A wall must never turn into a broad pale reflected sky slab. With no
    # nearby lights, the wet film mainly absorbs and modulates native stone.
    wall_gain=(domain_wall-base)[truefloor]
    assert np.percentile(wall_gain,95)<20, "wall sheen must not bleach native rock"
    assert np.count_nonzero((np.max(abs(draw(.70,1.,8.)-domain_damp),axis=-1)>3)&truefloor)>4
    print("PASS Domain clear-weather wet film coverage, toggle-off, rain and occlusion")
    assert np.array_equal(draw(0.,1.),dry), "no impacts outside the wet mask"
    for mode in (-1.,0.,1.):
        params[6,3]=mode
        clear=draw(0.,0.,0.)
        shower=draw(0.,1.,0.)
        assert np.count_nonzero((np.max(abs(clear-shower),axis=-1)>4)&truefloor)>12
        assert np.array_equal(shower,draw(0.,1.,0.)), "paused water"
        toxic=draw(0.,0.,0.,poison=True)
        violet=toxic[truefloor].mean(axis=0)
        assert min(violet[0],violet[2])>violet[1]+18, (mode,violet)
        assert np.count_nonzero((np.max(abs(toxic-draw(0.,1.,0.,poison=True)),axis=-1)>4)&truefloor)>12
        assert np.count_nonzero((np.max(abs(toxic-draw(0.,0.,0.,time=1.,poison=True)),axis=-1)>2)&truefloor)>30
        assert np.array_equal(toxic,draw(0.,0.,0.,poison=True)), "paused poison"
        assert np.array_equal(clear,draw(0.,0.,0.)), "clear water after purification"
    print("PASS poison hue, motion, rain and clean reset in lightweight, full and reflective modes")
    # Keep a fixed wave frame and change only the sky packet. Inspect both
    # the screen-space reflection and the hemisphere beyond the camera.
    params[3,3]=.37
    oot=(0xcce6ff,1.,10.,0.)
    mm=(-1.,1.,10.,0.)
    night=draw(1.,material=0.,celestial=oot)
    native=draw(1.,material=0.,celestial=mm)
    clear=draw(0.,material=0.)
    assert np.array_equal(night,draw(1.,material=0.,celestial=oot))
    assert np.count_nonzero(np.max(abs(night-clear),axis=-1)>3)>100
    starless=draw(1.,material=0.,celestial=(-1.,0.,10.,0.))
    assert np.count_nonzero(np.max(abs(native-starless),axis=-1)>2)>25
    assert np.count_nonzero(np.max(abs(night-native),axis=-1)>3)>8
    assert np.array_equal(native,draw(1.,material=0.,celestial=(0.,1.,10.,0.)))
    assert np.array_equal(draw(1.,material=0.,poison=True,celestial=oot),draw(0.,material=0.,poison=True))
    for mode in (-1.,0.):
        params[6,3]=mode
        assert np.array_equal(draw(1.,material=0.,celestial=oot),draw(0.,material=0.))
    params[6,3]=1.
    assert np.array_equal(clear,draw(0.,material=0.))
    print("PASS celestial sky response, stars, OoT moon tint, MM isolation, pause, poison and opt-outs")
    if os.environ.get("BENCH_CELESTIAL_WATER") == "1":
        # Alternate order to balance thermal drift. Include submission, texture
        # sampling, draw and synchronized readback, not a gameplay GPU timer.
        from time import perf_counter, process_time
        timing=[[],[]]
        cpu=[[],[]]
        for i in range(44):
            for state in (i%2,1-i%2):
                start=perf_counter()
                start_cpu=process_time()
                draw(float(state),material=0.,time=.05*i,celestial=oot if state else None)
                if i>=4:
                    timing[state].append(1000*(perf_counter()-start))
                    cpu[state].append(1000*(process_time()-start_cpu))
        for state,samples in enumerate(timing):
            median,p95=np.percentile(samples,[50,95])
            print(f"Water GL {w}x{h}, celestial {state}, draw+readback n={len(samples)}, median {median:.3f} ms, p95 {p95:.3f} ms, process CPU median {np.median(cpu[state]):.3f} ms")
    params[3,3]=1.
    params[6,3]=2.
    print("PASS rain impacts on lite, full and reflective water, wet film, turf, soil, puddles, pause and reset")
    # No rain: a planted contact must independently perturb the same
    # reflective surface, remain local, decay, and not affect dry ground.
    still=draw(1.)
    changed=0
    for center in ((0.,0.),(-1.,1.),(1.,1.),(0.,2.),(-2.,0.)):
        stepped=draw(1.,contact=(*center,.27))
        delta=np.max(abs(stepped-still),axis=-1)
        local=np.linalg.norm(pos[...,:2]-center,axis=-1)<.51
        assert np.max(delta[truefloor&~local])<=1
        assert np.max(abs(draw(1.,contact=(*center,1.2))-still)[truefloor])<=1
        assert np.max(abs(draw(1.,contact=(*center,.27,.5))-still)[truefloor])<=1, "impact leaked to another floor"
        assert np.max(abs(draw(0.,contact=(*center,.27))-dry)[truefloor])<=1
        changed+=np.count_nonzero((delta>2)&truefloor&local)
    assert changed>15, "Foot contact must change local reflection independently of rain"
    assert np.max(abs(draw(1.,material=7.,contact=(0.,0.,.27))-draw(1.,material=7.))[truefloor])<=1
    print(f"PASS planted-foot contact: {changed} locally affected pixels, decay, dry and wall guards")
    left,rightimg=draw(1.,lamp_x=-1.8),draw(1.,lamp_x=1.8)
    lum=(left-rightimg).sum(axis=-1)
    assert lum[truefloor&(pos[...,0]<-.4)].mean()>0
    assert lum[truefloor&(pos[...,0]>.4)].mean()<0
    print(f"PASS wet pixel fixture: {hits} visible reflected rectangle pixels, depth guard, dry exact, turf no mirror, rain motion, moving light")
    g("DeleteBuffers",None,I,P)(1,C.byref(vb))
    g("DeleteVertexArrays",None,I,P)(1,C.byref(va))
    g("DeleteTextures",None,I,P)(3,textures)


def architecture_fixture(g,prog,waves,preview=None):
    """Production pixel shader on independently rasterized, correctly sloped
    receivers. Native world up is shader Z; no hand-drawn wetness effects.
    """
    import numpy as np
    F=C.c_float
    w,h=(360,240) if preview else (192,144)
    textures=(U*3)()
    g("GenTextures",None,I,P)(3,textures)
    for i in range(3):
        g("ActiveTexture",None,U)(0x84C0+i)
        g("BindTexture",None,U,U)(0x0DE1,textures[i])
        for key in (0x2801,0x2800):
            g("TexParameteri",None,U,U,I)(0x0DE1,key,0x2601 if i==2 else 0x2600)
        for key in (0x2802,0x2803):
            g("TexParameteri",None,U,U,I)(0x0DE1,key,0x2901 if i==2 else 0x812F)
    g("TexImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,0x8058,256,256,0,0x1908,0x1401,C.cast(C.c_char_p(waves),P))
    g("UseProgram",None,U)(prog)
    location=lambda name:g("GetUniformLocation",I,U,S)(prog,name.encode())
    for i,name in enumerate(("sceneTex","depthTex","waveTex")):
        g("Uniform1i",None,I,I)(location(name),i)
    g("Viewport",None,I,I,I,I)(0,0,w,h)
    g("Disable",None,U)(0x0B71)
    g("Disable",None,U)(0x0BE2)
    va,vb=U(),U()
    g("GenVertexArrays",None,I,P)(1,C.byref(va));g("BindVertexArray",None,U)(va.value)
    g("GenBuffers",None,I,P)(1,C.byref(vb));g("BindBuffer",None,U,U)(0x8892,vb.value)
    for name,n,offset in (("position",4,0),("world",3,16),("materialClass",1,28)):
        idx=g("GetAttribLocation",I,U,S)(prog,name.encode())
        g("EnableVertexAttribArray",None,U)(idx)
        g("VertexAttribPointer",None,U,I,U,U,I,P)(idx,n,0x1406,0,32,offset)
    near,far=.1,100.
    A=(far+near)/(far-near); Bz=-2.*far*near/(far-near)
    sx,sy=1.65*h/w,1.65
    xv,yv=np.meshgrid((np.arange(w)+.5)/w*2-1,(np.arange(h)+.5)/h*2-1)
    params=np.zeros((16,4),dtype=np.float32)
    params[4]=(A,Bz,1/w,1/h)
    params[6]=(.43,.47,.52,2.)
    panels=[]
    for title,slope,material,palette in (
        ("Level paving",1.,2.,(117,109,94)),
        ("Walkable slope (normal.y = 0.71)",.71,2.,(117,109,94)),
        ("Sloped roof (normal.y = 0.87)",.87,11.,(139,80,55)),
        ("Vertical wall (normal.y = 0)",0.,10.,(137,119,91)),
        ("Steep unlabelled hard face",.50,2.,(137,119,91)),
        ("Close-range slope (tiny derivatives)",.71,2.,(117,109,94)),
    ):
        n=np.array([0.,-np.sqrt(max(0,1-slope*slope)),slope])
        v=np.array([0.,slope,np.sqrt(max(0,1-slope*slope))])
        right=np.array([1.,0.,0.])
        # Approximately 30 degree grazing angle to the actual receiver.
        eye=3.4*n-4.2*v
        if title.startswith("Close-range"): eye*=.035
        forward=-eye/np.linalg.norm(eye)
        up=np.cross(right,forward);up/=np.linalg.norm(up)
        dirs=forward+xv[...,None]*right/sx+yv[...,None]*up/sy
        t=-(eye@n)/(dirs@n)
        valid=(t>near)&(t<far)
        pos=eye+dirs*t[...,None]
        pu=pos@right;pv=pos@v
        # Stable, world-locked original texture (staggered masonry/tiles).
        row=np.floor(pv*1.7)
        brickX=pu*1.15+.5*(row%2)
        grout=(np.abs(brickX-np.round(brickX))<.045)|(np.abs(pv*1.7-np.round(pv*1.7))<.06)
        grain=(np.sin(pu*48+np.sin(pv*19))*np.cos(pv*40)+np.sin(7*pu+12*pv))*.045
        variation=.91+.16*np.sin(np.floor(brickX)*3.9+row*6.7)+grain
        variation=np.where(grout,variation*.48,variation)
        rgb=np.full((h,w,4),255,np.uint8)
        rgb[...,:3]=np.clip(variation[...,None]*np.array(palette),0,255).astype(np.uint8)
        rgb[~valid,:3]=(65,79,94)
        depth=np.ascontiguousarray(np.where(valid,.5*(A+Bz/np.maximum(t,.001))+.5,1),dtype=np.float32)
        for i,inner,fmt,ty,data in ((0,0x8058,0x1908,0x1401,rgb),(1,0x822E,0x1903,0x1406,depth)):
            g("ActiveTexture",None,U)(0x84C0+i)
            g("BindTexture",None,U,U)(0x0DE1,textures[i])
            g("TexImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,inner,w,h,0,fmt,ty,data.ctypes.data)
        verts=[]
        for u,q in ((-100,-100),(100,-100),(100,100),(-100,-100),(100,100),(-100,100)):
            p=u*right+q*v; inc=p-eye; d=inc@forward
            verts.append([inc@right*sx,inc@up*sy,A*d+Bz,d,*p,material])
        verts=np.asarray(verts,dtype=np.float32)
        g("BufferData",None,U,C.c_ssize_t,P,U)(0x8892,verts.nbytes,verts.ctypes.data,0x88E8)
        params[0]=(*eye,.5);params[1]=(*right,sx);params[2]=(*up,sy);params[3]=(*forward,1.)
        def draw(wet,rain,time,contact=False):
            params[0,3]=time;params[7]=(wet,rain,0.,0.)
            params[8:]=0
            if contact:
                params[12,3]=32770*16+4
            g("Uniform4fv",None,I,I,P)(location("params[0]"),16,params.ctypes.data)
            g("ClearColor",None,F,F,F,F)(0,0,0,1);g("Clear",None,U)(0x4000)
            g("DrawArrays",None,U,I,I)(0x0004,0,6)
            img=np.empty_like(rgb)
            g("ReadPixels",None,I,I,I,I,U,U,P)(0,0,w,h,0x1908,0x1401,img.ctypes.data)
            return img[...,:3].astype(np.int16)
        dry=draw(0.,0.,.5)
        wet=draw(1.,0.,.5)
        rain=draw(1.,1.,.5)
        later=draw(1.,1.,1.1,True)
        central=valid&(np.abs(xv)<.80)&(np.abs(yv)<.80)
        assert central.sum()>1000
        base=rgb[...,:3].astype(np.int16)
        assert np.max(abs(dry[central]-base[central]))<=1, f"{title}: dry material changed"
        coverage=np.count_nonzero((np.max(abs(wet-dry),axis=-1)>3)&central)/central.sum()
        assert coverage>.90, f"{title}: wet coverage {coverage:.2%}"
        motion=np.count_nonzero((np.max(abs(later-rain),axis=-1)>2)&central)
        impacts=np.count_nonzero((np.max(abs(rain-wet),axis=-1)>2)&central)
        if material==2. and slope>=.7:
            assert motion>10 and impacts>10, f"{title}: floor rain motion missing"
        else:
            if material >= 10.:
                assert motion>10 and impacts>10, f"{title}: gravity-directed runoff missing"
                # Rain controls amplitude only. A one-tick change in rain
                # must not reseed the running film after a long play session.
                full=draw(1.,1.,257.5)
                less=draw(1.,254./255.,257.5)
                assert np.max(abs(full-less)[central])<=2, f"{title}: rain shifted runoff phase"
                wrap=draw(1.,1.,12000.)
                zero=draw(1.,1.,0.)
                assert np.max(abs(wrap-zero)[central])<=3, f"{title}: discontinuous wetness clock"
                assert np.array_equal(later[central],draw(1.,1.,1.1,False)[central]), f"{title}: horizontal contact leakage"
            else:
                assert np.array_equal(wet[central],rain[central]) and np.array_equal(rain[central],later[central]), f"{title}: horizontal ripple/contact leakage"
            assert np.percentile((wet-dry)[central],95)<20, f"{title}: bleached texture"
            assert wet[central].mean()<dry[central].mean(), f"{title}: albedo not rain-darkened"
            if material>=10.:
                original_tint=params[6,:3].copy()
                params[6,:3]=(.10,.10,.10)
                low=draw(1.,0.,.5)
                params[6,:3]=(.85,.85,.85)
                high=draw(1.,0.,.5)
                params[6,:3]=original_tint
                assert np.count_nonzero((np.max(abs(high-low),axis=-1)>2)&central)>100, f"{title}: Fresnel film missing"
        print(f"PASS architecture {title}: {coverage:.1%} wet coverage, {impacts} rain-changed pixels, {motion} animated pixels")
        if preview and len(panels)<4:
            panels.append((title,np.where(valid[...,None],dry,base).astype(np.uint8),
                           np.where(valid[...,None],rain,base).astype(np.uint8)))
    if preview:
        from PIL import Image,ImageDraw,ImageFont
        font=ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",16)
        small=ImageFont.truetype("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",13)
        sheet=Image.new("RGB",(w*2,h*4+160),(22,26,31))
        draw=ImageDraw.Draw(sheet)
        draw.text((8,8),"Actual production wetness shader — dry vs rain",font=font,fill=(241,244,247))
        draw.text((8,32),"Dry baseline",font=small,fill=(200,211,220))
        draw.text((w+8,32),"Full wetness + rainfall",font=small,fill=(200,211,220))
        for i,(name,dry,rain) in enumerate(panels):
            y=54+i*(h+24)
            draw.text((8,y),name,font=small,fill=(241,244,247))
            sheet.paste(Image.fromarray(dry[::-1]),(0,y+20))
            sheet.paste(Image.fromarray(rain[::-1]),(w,y+20))
        draw.text((8,sheet.height-19),"Original diagnostic geometry; not gameplay.",font=small,fill=(200,211,220))
        preview=Path(preview);preview.parent.mkdir(parents=True,exist_ok=True)
        sheet.save(preview)
    g("DeleteBuffers",None,I,P)(1,C.byref(vb))
    g("DeleteVertexArrays",None,I,P)(1,C.byref(va))
    g("DeleteTextures",None,I,P)(3,textures)


def fog_pixel_fixture(g,prog,waves,scene=None,preview=None,motion=None):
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
    if scene is not None:
        w,h=scene["w"],scene["h"]
        eye,forward,right,up=scene["eye"],scene["forward"],scene["right"],scene["up"]
        sx,sy,A,Bz,dirs=scene["sx"],scene["sy"],scene["A"],scene["Bz"],scene["dirs"]
        sceneD=scene["depth"]
        ground=np.minimum(100.,-eye[2]/np.minimum(dirs[...,2],-.00001))
        pos=eye+dirs*ground[...,None]
        wall=np.zeros_like(sceneD,dtype=bool)
        rgb=np.empty((h,w,4),np.uint8);rgb[...,:3]=scene["base"];rgb[...,3]=255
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
        if i==2:
            g("GenerateMipmap",None,U)(0x0DE1)
            g("TexParameteri",None,U,U,I)(0x0DE1,0x2801,0x2703)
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
    def draw(amount=1., time=.0, light=None, wake=False, water=False, valid=True, cold=False, wake_map=None, profile=None, height_map=None,
             effects=0, strength=1., clock=.5, season=1, rain=.3, actors=(), height=1., flash=0., wind=(0.,0.), bearing=(.27,.96),
             court=(), offset=(0.,0.,0.), gains=None):
        terrain.fill(0.)
        terrain[...,2]=1. if valid else 0.
        terrain[...,1]=1. if water else 0.
        if wake: terrain[...,3]=np.clip(1.2-np.hypot(gx*.4,gy*.18),0.,1.)
        if wake_map is not None: terrain[...,3]=wake_map
        if height_map is not None: terrain[...,0]=height_map
        if scene is not None:
            terrain[...,2]=((abs(gx)<3.8)&(gy>-3.7)&(gy<4.1)).astype(np.float32)
        g("ActiveTexture",None,U)(0x84C3);g("BindTexture",None,U,U)(0x0DE1,textures[3])
        g("TexSubImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,0,0,128,128,0x1908,0x1406,terrain.ctypes.data)
        u=np.zeros((16,4),np.float32)
        u[0]=(*eye,time);u[1]=(*right,sx);u[2]=(*up,sy);u[3]=(*forward,1)
        u[4]=(A,Bz,1/w,1/h);u[5]=(.5,.5,.5,.5)
        u[6]=(.29,.31,.43,profile if profile is not None else 4. if cold else 3.);u[7]=(amount,rain,-32.,-32.)
        if light is not None: u[8]=(light,1.,.65,5.);u[12]=(1.,.65,.2,0.)
        u[0,:3]+=offset
        lights=np.zeros((14,4),np.float32)
        lights[0,3]=len(court)
        for j,lamp in enumerate(court):
            lights[10+j]=lamp
        lights[0,2]=height
        lights[9]=(*wind,*bearing)
        u[3,3]=1.+flash
        lights[0,0]=len(actors)
        for j,(position,color) in enumerate(actors):
            lights[1+2*j]=position
            lights[2+2*j]=color
        loc=g("GetUniformLocation",I,U,S)(prog,b"coverData[0]")
        assert loc>=0
        g("Uniform4fv",None,I,I,P)(loc,14,lights.ctypes.data)
        gains=np.ascontiguousarray(np.ones(16) if gains is None else gains,dtype=np.float32)
        loc=g("GetUniformLocation",I,U,S)(prog,b"effectStrength[0]")
        assert loc>=0
        g("Uniform4fv",None,I,I,P)(loc,4,gains.ctypes.data)
        if effects:
            u[12:16,3]=(effects,clock,season,strength)
        loc=g("GetUniformLocation",I,U,S)(prog,b"params[0]")
        g("Uniform4fv",None,I,I,P)(loc,16,u.ctypes.data)
        g("DrawArrays",None,U,I,I)(4,0,3)
        frame=np.empty((h,w,4),np.uint8)
        g("ReadPixels",None,I,I,I,I,U,U,P)(0,0,w,h,0x1908,0x1401,frame.ctypes.data)
        assert g("GetError",U)()==0
        return frame[...,:3].astype(np.int16)
    if scene is not None:
        from PIL import Image,ImageDraw,ImageFont
        font=ImageFont.truetype("DejaVuSans.ttf",16)
        def position(t):
            return np.array([-2.6+min(1.,max(0.,t)/2.6)*4.3,-.6,0.])
        def proxy(t):
            p=position(t)
            # Original capsule-like moving marker represented by three analytic spheres,
            # with actual ray depth so the fog cannot paint in front of occluders.
            rr=rgb.copy(); dep=sceneD.copy()
            aa=(dirs*dirs).sum(-1)
            for z,r,col in ((.35,.32,(34,61,74)),(.78,.30,(42,85,101)),(1.14,.21,(123,160,169))):
                center=p+np.array([0.,0.,z]); delta=center-eye
                bb=(dirs*delta).sum(-1); cc=(delta*delta).sum()-r*r
                disc=bb*bb-aa*cc
                d=(bb-np.sqrt(np.maximum(0.,disc)))/aa
                hit=(disc>=0)&(d>0)&(d<dep)
                hitpos=eye+dirs*d[...,None]
                normal=(hitpos-center)/r
                shade=np.clip(.70+.30*normal[...,2]-.15*normal[...,1],.46,1.12)
                rr[hit,:3]=(np.array(col)*shade[...,None])[hit].astype(np.uint8)
                dep[hit]=d[hit]
            dd=np.ascontiguousarray((A+Bz/dep+1)*.5,dtype=np.float32)
            for i,arr,fmt,ty in ((0,rr,0x1908,0x1401),(1,dd,0x1903,0x1406)):
                g("ActiveTexture",None,U)(0x84C0+i);g("BindTexture",None,U,U)(0x0DE1,textures[i])
                g("TexSubImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,0,0,w,h,fmt,ty,arr.ctypes.data)
        def frame(t,interact=True):
            proxy(t)
            m=np.zeros((128,128),np.float32)
            if interact:
                for k in range(13):
                    age=k*.14; p=position(t-age)
                    if t-age<0: continue
                    radius=1.35+age*.34
                    strength=.96*max(0.,1-age/2.4)
                    d=np.hypot(gx-p[0],gy-p[1])/radius
                    m=np.maximum(m,strength*np.clip(1-d*d,0.,1.)**2)
            return Image.fromarray(draw(time=t,cold=True,wake_map=m).astype(np.uint8)[::-1])
        if preview:
            sheet=Image.new("RGB",(2*w+8,h+87),(19,23,29)); pen=ImageDraw.Draw(sheet)
            for i,(label,img) in enumerate((("Cold mist • without disturbance",frame(1.65,False)),("Cold mist • moving proxy & wake",frame(1.65,True)))):
                x=i*(w+8); pen.text((x+10,8),label,font=font,fill=(235,240,243));sheet.paste(img,(x,34))
            pen.text((10,h+45),"Production cold mist over the shared crystalline material • original geometry and synthetic wake grid",font=font,fill=(220,229,236))
            pen.text((10,h+65),"Offline GPU diagnostic, not an in-game frame. Actual runtime wake packet tested separately.",font=font,fill=(177,193,205))
            sheet.save(preview)
        if motion:
            path=Path(motion);path.mkdir(parents=True,exist_ok=True)
            for i in range(64):
                img=Image.new("RGB",(w,h+58),(19,23,29));img.paste(frame(i/24.),(0,32))
                pen=ImageDraw.Draw(img);pen.text((10,8),"Production cold mist • moving proxy clears a low trail",font=font,fill=(235,240,243))
                pen.text((10,h+39),"Offline synthetic geometry / grid • not in-game capture",font=font,fill=(177,193,205))
                img.save(path/f"frame_{i:03d}.png")
        print("Wrote cold mist diagnostic")
        g("DeleteBuffers",None,I,P)(1,C.byref(vb));g("DeleteVertexArrays",None,I,P)(1,C.byref(va));g("DeleteTextures",None,I,P)(4,textures)
        return
    off=draw(0.)
    lowbank=draw(height=.65)
    legacy=draw(height=1.)
    assert np.array_equal(legacy,draw(height=0.))
    assert np.sum(abs(lowbank-off)) < np.sum(abs(legacy-off))*.94
    assert np.sum(abs(lowbank-off)) > np.sum(abs(legacy-off))*.08
    assert np.array_equal(draw(height=.35,profile=5.),draw(height=1.,profile=5.))
    assert not np.array_equal(draw(height=.65,cold=True),draw(height=1.,cold=True))
    assert not np.array_equal(lowbank,draw(height=.65,wind=(.23,-.13)))
    print('PASS lower outdoor mist and independent advection, old profile, winter and Ice Cavern isolation')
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
    cold=draw(cold=True)
    cold_wake=draw(cold=True,wake=True)
    assert np.abs(cold-base)[clear].mean()>np.abs(fog-base)[clear].mean(), "Cold mist should be visible over frozen ground"
    assert np.abs(cold_wake-base)[clear].mean()<np.abs(cold-base)[clear].mean(), "Cold wake must clear mist"
    assert np.max(abs(cold[wall]-base[wall]))<=3, "Cold mist must obey foreground depth"
    assert np.max(abs(draw(0.,cold=True)-base))<=1
    cavern=draw(profile=5.)
    assert np.abs(cavern-base)[clear].mean()>np.abs(cold-base)[clear].mean()*1.25
    assert np.max(abs(cavern[wall]-base[wall]))<=3
    if os.environ.get("FOG_BAND_BENCHMARK"):
        import time
        for name, light in (("ambient", None), ("point lit", 2.4)):
            draw(light=light)
            samples=[]
            for _ in range(11):
                begin=time.perf_counter()
                draw(light=light)
                samples.append((time.perf_counter()-begin)*1000.)
            print(f"Fog {name} software draw+upload+readback median: {np.median(samples):.3f} ms")
    # A continuous sweep of opaque depth along nearly identical grazing
    # rays isolates phase changes caused by the far endpoint. A stepped
    # heightfield is representative of irregular terrain beside a wall.
    # With fixed rays positive optical depth must not decrease as the
    # occluder recedes. The previous depth-scaled march violates this.
    original_camera=eye,forward,right,up,sx,sy
    eye=np.array([0.,-12.,.52])
    forward=np.array([0.,1.,0.]);right=np.array([1.,0.,0.]);up=np.array([0.,0.,1.])
    sx=sy=10000.
    sweep=np.broadcast_to(np.linspace(2.,39.,h)[:,None],(h,w))
    swept=np.ascontiguousarray((A+Bz/sweep+1)*.5,dtype=np.float32)
    constant=np.empty_like(rgb);constant[:]=(18,19,23,255)
    for i,arr,fmt,ty in ((0,constant,0x1908,0x1401),(1,swept,0x1903,0x1406)):
        g("ActiveTexture",None,U)(0x84C0+i);g("BindTexture",None,U,U)(0x0DE1,textures[i])
        g("TexSubImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,0,0,w,h,fmt,ty,arr.ctypes.data)
    height_map=np.where(np.cos(gy*1.23)>.0,.27,-.22).astype(np.float32)
    band=draw(amount=.35,height_map=height_map)
    curve=band[...,2].mean(axis=1)
    negative=float(np.maximum(0.,-np.diff(curve)-.1).sum())
    print(f"Fog occluder depth sweep: cumulative negative luminance steps {negative:.3f}")
    if os.environ.get("FOG_BAND_OUTPUT"):
        from PIL import Image
        Image.fromarray(band.astype(np.uint8)[::-1]).save(os.environ["FOG_BAND_OUTPUT"])
    if not os.environ.get("FOG_BAND_BASELINE"):
        assert negative<1.5, "Opaque depth sweep reveals coherent fog bands"
    print(f"PASS fog pixel fixture: {np.sum(delta[clear]>10)} affected ground pixels, depth cap, no-receiver/off exact, wake, thinner open water, moving lights and advection")

    # Reuse this program and its production samplers. Give the far ground a
    # textured edge for the refraction test and a shallow step for contact AO.
    eye,forward,right,up,sx,sy=original_camera
    pattern=rgb.copy()
    pattern[clear,0]=np.where(np.sin(pos[clear,0]*5.)>0.,35,160)
    step=clear & (pos[...,0]>.4) & (ground<10.)
    plateau=sceneD.copy()
    plateau[step]*=.88
    tex_depth=np.ascontiguousarray((A+Bz/plateau+1)*.5,dtype=np.float32)
    for i,arr,fmt,ty in ((0,pattern,0x1908,0x1401),(1,tex_depth,0x1903,0x1406)):
        g("ActiveTexture",None,U)(0x84C0+i)
        g("BindTexture",None,U,U)(0x0DE1,textures[i])
        g("TexSubImage2D",None,U,I,I,I,I,I,U,U,P)(0x0DE1,0,0,0,w,h,fmt,ty,arr.ctypes.data)
    def environment(mask,**kw):
        options=dict(amount=0.,time=1.25,water=True,height_map=.34,rain=0.,light=-1.2)
        options.update(kw)
        return draw(effects=mask,**options)
    control=environment(0)
    lite=np.ones(16,dtype=np.float32)
    lite[15]=0.
    cheap=environment(2,gains=lite)
    assert np.any(cheap!=environment(2)) and np.any(cheap!=control)
    assert np.all(cheap<=control) and np.array_equal(cheap,environment(2,gains=lite))
    assert np.array_equal(environment(8|16,gains=lite),environment(8|16))
    lite[1]=0.
    assert np.array_equal(environment(2,gains=lite),control)
    print("PASS lower-cost contact shadows, static replay, independent canopy and disabled strength")
    # The existing depth fixture, aligned to the native Z2_TOWN paving.
    # Check coverage in all four quadrants with no fog or native lights.
    anchors=[(x/60.,y/60.,z/60.,1.) for x,y,z in
             [(962,1932,322),(1238,1932,322),(879,1535,320),(1321,1535,320)]]
    def courtyard(mask=1, **kwargs):
        return environment(mask,light=None,clock=0.,court=anchors,offset=(1100/60.,1690/60.,200/60.),**kwargs)
    unlit=courtyard(0)
    dry=courtyard()
    wet=courtyard(rain=1.)
    assert np.array_equal(unlit,courtyard(strength=0.))
    for lr in (-1,1):
        for fb in (-1,1):
            area=clear & (pos[...,0]*lr>0) & (pos[...,1]*fb>0) & (abs(pos[...,0])<4.8) & (abs(pos[...,1])<4.8)
            assert area.sum()>30 and np.mean((dry-unlit)[area,0]>10)>.94
    assert np.count_nonzero(wet[...,1]>dry[...,1]+22)>40
    assert np.array_equal(dry[clear & (pos[...,1]>8.)],unlit[clear & (pos[...,1]>8.)])
    assert np.array_equal(environment(1,light=None,clock=0.),control)
    print("PASS native courtyard coverage, rain highlights, exterior falloff and light reset")
    assert np.array_equal(environment(2048,flash=0.), control)
    assert np.array_equal(environment(2048,flash=1.,strength=0.),control)
    assert np.array_equal(environment(2048,flash=1.,profile=5.),control)
    # Outdoor flash is independent of lamp slots and the mist switch.
    bright=environment(2048,flash=1.)
    rainy=environment(2048,flash=1.,rain=1.)
    assert np.count_nonzero(bright>control+3)>100
    assert np.count_nonzero(rainy>bright+1)>30
    assert np.count_nonzero(bright!=environment(2048,flash=1.,bearing=(-.87,-.49)))>200
    print('PASS storm off, native sheet, directional light, wet reflection, cave isolation')
    assert np.array_equal(environment(1023,strength=0.),control)
    assert np.array_equal(environment(4,water=False),control)
    assert np.array_equal(environment(8|16|128|256,clock=0.),control)
    assert np.array_equal(environment(128,season=3),control)
    assert np.array_equal(environment(128,rain=1.),control)
    assert np.array_equal(environment(512,season=4),control)
    assert np.array_equal(environment(1,light=None),control)
    assert np.array_equal(environment(1023,profile=5.),control)
    assert np.array_equal(environment(64|128)[wall],control[wall])
    for bit in (1,2,4,8,16,32,64,128,256,512):
        enabled=environment(bit)
        count=np.count_nonzero(np.any(enabled!=control,axis=-1))
        assert count>5, (bit,count)
        print('PASS outdoor effect',bit,'changed pixels',count)
        if bit in (4,8,16,32,128,256):
            assert np.count_nonzero(environment(bit,time=3.8)!=enabled)>5, bit
    def actor(x, tint=(1.,.28,.04,1.), **kwargs):
        return environment(1024,actors=[((x,-.5,.68,3.8),tint)],**kwargs)
    flame=actor(-1.95)
    assert np.array_equal(actor(-1.95,strength=0.),control)
    assert np.array_equal(environment(1024),control)
    assert np.array_equal(flame[wall],control[wall])
    assert np.array_equal(actor(0.)[wall],control[wall])
    assert np.array_equal(actor(-1.95,profile=5.),flame)
    assert np.count_nonzero(flame!=control)>250
    assert np.sum(flame[...,0]-control[...,0])>np.sum(flame[...,2]-control[...,2])*2
    blue=actor(-1.95,(.12,.5,1.,1.))
    assert np.sum(blue[...,2]-control[...,2])>np.sum(blue[...,0]-control[...,0])*2
    assert actor(-1.95,rain=1.).sum()>flame.sum()
    assert (flame-actor(1.95))[clear & (pos[...,0]<-.5)].sum()>0
    assert (flame-actor(1.95))[clear & (pos[...,0]>.5)].sum()<0
    print("PASS moving light hue, opaque occluder, wet highlights, movement, indoor and off controls")
    lamp_off=np.ones(16,dtype=np.float32)
    lamp_off[0]=0.
    assert np.array_equal(environment(1|2,gains=lamp_off),environment(2))
    assert np.array_equal(environment(512,gains=lamp_off),environment(512))
    print("PASS independent lamp strength leaves occlusion and seasonal grade intact")
    lit=environment(1)
    assert lit.sum()>control.sum()
    assert environment(2).sum()<control.sum()
    assert control.sum()<environment(1,strength=.5).sum()<lit.sum()
    assert np.count_nonzero(environment(1023,amount=.5)!=environment(0,amount=.5))>1000
    profiles=[environment(512,season=i) for i in range(4)]
    for i in range(4):
        for j in range(i):
            assert np.abs(profiles[i]-profiles[j]).mean()>1.
    print("PASS outdoor motion, time, strength, fog independence, foreground and four seasonal responses")
    g("DeleteBuffers",None,I,P)(1,C.byref(vb));g("DeleteVertexArrays",None,I,P)(1,C.byref(va));g("DeleteTextures",None,I,P)(4,textures)


def compile_hlsl(sources):
    # GLSL permits vecN(1.) as a scalar splat, but the shared HLSL aliases
    # expand to floatN(1.), which D3DCompiler_47 rejects for Shader Model 4.
    # shaderc may accept this syntax; catch literal splats even without it.
    scalar_splat = re.compile(rb"\b(?:vec|float)[234]\(\s*[+-]?(?:\d+(?:\.\d*)?|\.\d+)(?:[eE][+-]?\d+)?[fF]?\s*\)")
    for variant, source in sources:
        match = scalar_splat.search(source)
        assert match is None, f"{variant}: D3DCompiler-incompatible scalar vector constructor: {match.group(0)!r}"
    print("PASS generated HLSL literal vector constructors use explicit components")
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
    parser.add_argument("--surface-preview",type=Path,help="optional original ice/cascade material review PNG")
    parser.add_argument("--surface-motion",type=Path,help="optional 72-frame production shader animation directory")
    parser.add_argument("--cold-preview",type=Path,help="optional cold ice mist comparison PNG (use with surface preview)")
    parser.add_argument("--cold-motion",type=Path,help="optional cold mist motion frames (use with surface preview)")
    parser.add_argument("--puddle-motion",type=Path,help="optional production planted-foot contact clip frames")
    parser.add_argument("--architecture-preview",type=Path,help="production floor/roof/wall shader comparison PNG")
    args=parser.parse_args()
    # MSVC rejects individual narrow string literals larger than 16,380 bytes.
    # Check the production raw fragments even on Linux; allow room for CRLF.
    for name in ("FieldWaterShader.h", "FieldEnvironmentShader.h", "FieldFogShader.h", "FieldSkyShader.h"):
        text = (ROOT / "libultraship/include/fast" / name).read_text()
        for match in re.finditer(r'R"([a-zA-Z0-9_]*)\((.*?)\)\1"', text, re.S):
            size = len(match.group(2).replace("\n", "\r\n").encode("utf-8")) + 1
            assert size <= 16380, f"{name}: oversized {match.group(1)} raw string ({size} bytes)"
    print("PASS shader raw string sizes within MSVC limit")
    with tempfile.TemporaryDirectory() as d:
        d = Path(d)
        # Keep native-independent contact, vegetation and fog packet/geometry
        # regressions on the existing environmental shader CI entry point.
        for name in ("field_sky_test", "celestial_water_test", "environment_capture_test", "wet_contact_test", "grass_lod_test", "fog_near_capture_test", "building_runoff_test"):
            test=d/name
            subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-O2",
                            "-I"+str(ROOT), "-I"+str(ROOT/"libultraship/include"),
                            str(ROOT/"tests/seasonal_ground_cover"/(name+".cpp")), "-o", str(test)], check=True)
            subprocess.run([str(test)], check=True)
        clock_test = d/"fog_clock_host_test"
        subprocess.run([os.environ.get("CC", "cc"), "-std=c17", "-Wall", "-Wextra", "-Werror",
                        "-I"+str(ROOT), str(ROOT/"tests/seasonal_ground_cover/fog_clock_host_test.c"),
                        "-o", str(clock_test)], check=True)
        subprocess.run([str(clock_test)], check=True)
        source = d/"emit.cpp"
        source.write_text(r'''
#include "fast/FieldWaterShader.h"
#include <fstream>
int main() {
    using namespace Fast::FieldWater;
    std::ofstream("vs.glsl") << GLVertex;
    std::ofstream("ps.glsl") << Source(false);
    std::ofstream("sky_direct.hlsl") << Source(true,false,false,true);
    std::ofstream("sky_ms.hlsl") << Source(true,true,false,true);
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
        scene=compile_gl((d/"vs.glsl").read_bytes(), (d/"ps.glsl").read_bytes(), (d/"waves.bin").read_bytes(), args.preview, surface_preview=args.surface_preview, surface_motion=args.surface_motion, puddle_motion=args.puddle_motion, architecture_preview=args.architecture_preview)
        backend = d/"gl_backend.so"
        subprocess.run([os.environ.get("CXX", "c++"), "-std=c++20", "-shared", "-fPIC",
                        "-I"+str(ROOT/"libultraship/include"),
                        str(ROOT/"tests/seasonal_ground_cover/field_fog_gl_backend_test.cpp"),
                        "-l:libGL.so.1", "-o", str(backend)], check=True)
        compile_gl((d/"vs.glsl").read_bytes(), (d/"fog.glsl").read_bytes(), (d/"waves.bin").read_bytes(),
                   fog=True, backend=backend, cold_preview=args.cold_preview, cold_motion=args.cold_motion, surface_scene=scene)
        compile_hlsl([(p.stem,p.read_bytes()) for p in (d/"direct.hlsl",d/"ms.hlsl",d/"fog_direct.hlsl",d/"fog_ms.hlsl",d/"sky_direct.hlsl",d/"sky_ms.hlsl")])


if __name__ == "__main__":
    main()
