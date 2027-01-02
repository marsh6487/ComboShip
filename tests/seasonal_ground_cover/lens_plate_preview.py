#!/usr/bin/env python3
"""Apply production Lens geometry and actual GLPass to an authorized video
plate. This is a shader diagnostic over supplied footage, NOT gameplay."""
import ctypes as C
import pathlib
import subprocess
import sys
import tempfile
import numpy as np
from PIL import Image, ImageDraw, ImageFont
import wet_shader_check as shader

W,H,FPS=1920,1080,24
ROOT=shader.ROOT
def render(backend, video, output):
    b=C.CDLL(str(backend))
    b.lens_plate_open.argtypes=[C.c_int,C.c_int]
    b.lens_plate_draw.argtypes=[C.c_int,C.c_int,C.c_float,C.c_float,C.c_void_p,C.c_void_p]
    b.lens_plate_draw.restype=C.c_int64
    b.lens_plate_open(W,H)
    decode=subprocess.Popen(['ffmpeg','-v','error','-ss','2','-i',str(video),'-t','8','-vf',f'fps={FPS},scale={W}:{H}','-f','rawvideo','-pix_fmt','rgb24','-an','-'],stdout=subprocess.PIPE)
    encode=subprocess.Popen(['ffmpeg','-y','-v','error','-f','rawvideo','-pix_fmt','rgb24','-video_size',f'{W}x{H}','-framerate',str(FPS),'-i','-','-an','-c:v','libx264','-preset','fast','-crf','18','-pix_fmt','yuv420p','-movflags','+faststart',str(output)],stdin=subprocess.PIPE)
    font=ImageFont.truetype("DejaVuSans.ttf",24)
    after=np.empty((H,W,3),np.uint8)
    max_area=max_changed=0; frames=0; before_still=after_still=None; best_delta=0
    for i in range(FPS*8):
        data=decode.stdout.read(W*H*3)
        if len(data)!=W*H*3:break
        orig=np.frombuffer(data,np.uint8).reshape(H,W,3)
        plate=np.ascontiguousarray(orig[::-1])
        area=b.lens_plate_draw(W,H,C.c_float(i/FPS),C.c_float(1.),plate.ctypes.data,after.ctypes.data)
        delta=np.max(abs(after.astype(np.int16)-plate.astype(np.int16)),axis=-1)
        assert not np.any(delta[:,W//3:2*W//3]),"center modified"
        max_area=max(max_area,area);max_changed=max(max_changed,int(np.count_nonzero(delta)))
        assert area < W*H//10
        is_on=i>=36
        img=Image.fromarray(after[::-1] if is_on else orig)
        d=ImageDraw.Draw(img)
        d.rectangle((12,12,690,53),fill=(16,21,27))
        d.text((24,17),("PINNED LENS  •  ON" if is_on else "LENS  •  OFF")+"   /   supplied footage + GLPass diagnostic",font=font,fill=(239,244,249))
        encode.stdin.write(img.tobytes())
        frames+=1
        score=int(np.count_nonzero(delta>20))
        if i>=36 and score>best_delta:
            before_still=orig.copy();after_still=after[::-1].copy();best_delta=score
    decode.stdout.close(); decode.wait();encode.stdin.close(); assert encode.wait()==0
    b.lens_plate_close()
    assert frames>=FPS*6 and max_changed>0
    print(f"PASS {frames} full-HD GPU frames; center unchanged; max local copy {max_area/(W*H):.2%}, changed pixels {max_changed/(W*H):.2%}")
    # Show two matched crops at 2x. Choose the strongest actual change,
    # without changing contrast or compositing a decorative fake drop.
    delta=np.max(abs(after_still.astype(np.int16)-before_still.astype(np.int16)),axis=-1)
    # Choose crop centered at the strongest 144x144 region.
    from scipy.ndimage import uniform_filter
    avg=uniform_filter(delta.astype(np.float32),size=144)
    row,col=np.unravel_index(np.argmax(avg),avg.shape)
    x=max(0,min(W-300,col-150));y=max(0,min(H-260,row-130))
    sheet=Image.new('RGB',(1212,604),(17,22,27)); pen=ImageDraw.Draw(sheet)
    for n,(src,label) in enumerate(((before_still,'Lens OFF'),(after_still,'Lens ON • attached beads'))):
        im=Image.fromarray(src[y:y+260,x:x+300]).resize((600,520),Image.Resampling.NEAREST)
        sheet.paste(im,(6+n*600,42));pen.text((16+n*600,10),label,font=font,fill='white')
    pen.text((16,572),'Same frame • 2× pixel crop • exact unmodified GPU readbacks',font=font,fill=(185,203,214))
    sheet.save(output.with_suffix('.png'))

if __name__=='__main__':
    video,output=map(pathlib.Path,sys.argv[1:3])
    with tempfile.TemporaryDirectory() as td:
        t=pathlib.Path(td)
        backend=t/'preview.so'
        subprocess.run(['c++','-std=c++20','-O2','-shared','-fPIC','-I'+str(ROOT/'libultraship/include'),
            str(ROOT/'tests/seasonal_ground_cover/lens_plate_preview.cpp'),'-l:libGL.so.1','-o',str(backend)],check=True)
        emit=t/'emit.cpp'
        emit.write_text('#include "fast/FieldWaterShader.h"\n#include <fstream>\nint main(){using namespace Fast::FieldWater;std::ofstream("v")<<GLVertex;std::ofstream("f")<<Source(false);}')
        subprocess.run(['c++','-std=c++20','-I'+str(ROOT/'libultraship/include'),str(emit),'-o',str(t/'emit')],check=True)
        subprocess.run([str(t/'emit')],cwd=t,check=True)
        shader.pixel_fixture=lambda *a,**k:None
        shader.ice_cascade_fixture=lambda *a,**k:None
        shader.architecture_fixture=lambda *a,**k:render(backend,video,output)
        shader.compile_gl((t/'v').read_bytes(),(t/'f').read_bytes(),b'')
