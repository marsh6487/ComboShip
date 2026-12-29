#!/usr/bin/env python3
"""Original ice receiver with the supplied approved floor texture, rendered
by two actual production shader revisions. No game executable or assets are
distributed with the diagnostic; supply the user-authored archive locally."""
import pathlib
import subprocess
import sys
import tempfile
import zipfile
from PIL import Image,ImageDraw,ImageFont
import numpy as np
import wet_shader_check as shader

ROOT=shader.ROOT
def render(archive, out, previous):
    with zipfile.ZipFile(archive) as z:
        b=z.read('alt/scenes/nonmq/ice_doukutu_scene/ice_doukutu_room_1Tex_00AB30_cor_clear_ice')
    assert len(b)==92+256*512*4
    tex=Image.frombytes('RGBA',(256,512),b[92:])
    original=np.asarray(tex)
    with tempfile.TemporaryDirectory() as td:
        t=pathlib.Path(td)
        old=t/'old.h'
        old.write_bytes(subprocess.check_output(['git','show',previous+':libultraship/include/fast/FieldWaterShader.h'],cwd=ROOT))
        source=t/'emit.cpp'
        data=[]
        for n,header in enumerate((str(old),'fast/FieldWaterShader.h')):
            source.write_text('#include "'+header+'"\n#include <fstream>\nint main(){using namespace Fast::FieldWater;std::ofstream("v")<<GLVertex;std::ofstream("f")<<Source(false);auto a=Waves();std::ofstream("w",std::ios::binary).write((const char*)a.data(),a.size());}')
            subprocess.run(['c++','-std=c++20','-I'+str(ROOT/'libultraship/include'),str(source),'-o',str(t/'emit')],check=True)
            subprocess.run([str(t/'emit')],cwd=t,check=True)
            shader.pixel_fixture=lambda *a,**k:None
            shader.architecture_fixture=lambda *a,**k:None
            actual=shader.ice_cascade_fixture
            shader.ice_cascade_fixture=lambda g,p,w,*a:actual(g,p,w,material_texture=original,resolution=(960,540),pitch=.35,check_ice_reflections=(n==1))
            data.append(shader.compile_gl((t/'v').read_bytes(),(t/'f').read_bytes(),(t/'w').read_bytes()))
            shader.ice_cascade_fixture=actual
    # Match geometry, depth, material and camera between shader revisions.
    # No postprocessing of the readbacks other than layout.
    old,new=data
    def image(arr): return Image.fromarray(arr[::-1].astype(np.uint8))
    sheet=Image.new('RGB',(1936,742),(17,23,30))
    pen=ImageDraw.Draw(sheet)
    title=ImageFont.truetype('DejaVuSans.ttf',25)
    small=ImageFont.truetype('DejaVuSans.ttf',19)
    for i,(a,label) in enumerate(((old['base'],'R31 — current ice'),(new['base'],'R32 — clear reflective ice'))):
        x=4+i*968
        pen.text((x+8,9),label,font=title,fill=(238,244,249))
        sheet.paste(image(a),(x,45))
    sheet.paste(tex.resize((128,128),Image.Resampling.LANCZOS).convert('RGB'),(12,600))
    pen.text((157,616),'Exact approved Ice Cavern crystal texture used as the base on both receivers.',font=small,fill=(225,234,242))
    pen.text((157,649),'Identical pitched-camera fixture; clearer ice shows reflected scene geometry, with no cloudy blue overlay.',font=small,fill=(190,207,220))
    pen.text((157,682),'Not an in-game render. No new archive or resource replacement is required for the shader.',font=small,fill=(190,207,220))
    sheet.save(out)
    # Direct view with no frame captions: the translucent and opaque class
    # are rendered separately. Both use the same camera and color input.
    path=out.with_name(out.stem+'_Surfaces.png')
    sheet=Image.new('RGB',(1936,620),(17,23,30));pen=ImageDraw.Draw(sheet)
    for i,(a,label) in enumerate(((new['translucent'],'Translucent ice replay'),(new['base'],'Opaque ice replay'))):
        x=4+i*968
        pen.text((x+8,9),label,font=title,fill=(238,244,249));sheet.paste(image(a),(x,45))
    pen.text((12,592),'Production R32 GLSL / same geometry, camera and material input / depth and foreground occlusion preserved',font=small,fill=(190,207,220))
    sheet.save(path)
    print('Wrote',out,path)
if __name__=='__main__':
    render(pathlib.Path(sys.argv[1]),pathlib.Path(sys.argv[2]),sys.argv[3])
