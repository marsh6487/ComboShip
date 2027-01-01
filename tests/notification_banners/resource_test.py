"""Compile actual receipt resolver and draw calls with archive and GUI test doubles."""
from pathlib import Path
import os
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
IMG = r'''
#pragma once
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
struct ImVec2 { float x,y; ImVec2(float a=0,float b=0):x(a),y(b){} };
struct ImVec4 { float x,y,z,w; ImVec4(float a=0,float b=0,float c=0,float d=0):x(a),y(b),z(c),w(d){} };
using ImTextureID=void*; using ImU32=uint32_t;
struct ImFont { ImVec2 CalcTextSizeA(float s,float,float,const char* t){ return {float(std::string(t).size())*s*.5f,s}; } };
struct Gradient { ImVec2 a,b; ImU32 c[4]; };
struct ImDrawList {
  std::vector<Gradient> gradients;
  int quads=0, images=0;
  std::vector<std::string> texts;
  void AddText(ImFont*,float,ImVec2,ImU32,const char* text,const char*,float,const ImVec4*){texts.emplace_back(text);}
  void AddRectFilled(ImVec2,ImVec2,ImU32,float=0){}
  void AddRectFilledMultiColor(ImVec2 a,ImVec2 b,ImU32 x,ImU32 y,ImU32 z,ImU32 w){gradients.push_back({a,b,{x,y,z,w}});}
  void AddImage(ImTextureID id,ImVec2,ImVec2,ImVec2,ImVec2,ImU32){if(id)++images;}
  void AddQuad(ImVec2,ImVec2,ImVec2,ImVec2,ImU32,float){++quads;}
  void PushClipRect(ImVec2,ImVec2,bool){} void PopClipRect(){}
};
namespace ImGui {
  inline ImDrawList list; inline ImFont font;
  inline void* GetMainViewport(){return nullptr;}
  inline ImDrawList* GetForegroundDrawList(void*){return &list;}
  inline ImFont* GetFont(){return &font;}
  inline ImU32 ColorConvertFloat4ToU32(ImVec4 c) {
    auto channel=[](float x){return ImU32(std::lround(x*255));};
    return channel(c.x)|(channel(c.y)<<8)|(channel(c.z)<<16)|(channel(c.w)<<24);
  }
}
'''
STUB = r'''
#pragma once
#include "imgui.h"
#include <cassert>
#include <map>
#include <memory>
#include <string>
#include <stdexcept>
#define TEX_FLAG_LOAD_AS_RAW 1
namespace Ship { struct Resource { virtual ~Resource()=default; }; }
namespace Fast {
enum class TextureType { Error, RGBA32bpp, RGBA16bpp, Palette4bpp, Palette8bpp, Grayscale4bpp,
  Grayscale8bpp, GrayscaleAlpha4bpp, GrayscaleAlpha8bpp, GrayscaleAlpha16bpp };
struct Texture:Ship::Resource {
  TextureType Type=TextureType::RGBA32bpp;
  uint16_t Width=16,Height=16;
  uint32_t Flags=0,ImageDataSize=16*16*4;
  uint8_t buffer[16*16*4]={};
  uint8_t* ImageData=buffer;
};
struct Fast3dGui {
  std::map<std::string,std::pair<ImTextureID,ImVec2>> textures;
  int loads=0,unloads=0;
  bool failNextUpload=false;
  bool HasTextureByName(const std::string& k){return textures.contains(k);}
  ImTextureID GetTextureByName(const std::string& k){return textures.contains(k)?textures[k].first:nullptr;}
  ImVec2 GetTextureSize(const std::string& k){return textures.contains(k)?textures[k].second:ImVec2{};}
  void LoadGuiTexture(const std::string& k,const Texture& t){
    ++loads;
    textures[k]={failNextUpload?nullptr:reinterpret_cast<void*>(intptr_t(loads)),{float(t.Width),float(t.Height)}};
    failNextUpload=false;
  }
  void UnloadTexture(const std::string& k){++unloads; textures.erase(k);}
};
}
namespace Ship {
struct ResourceManager {
  std::map<std::string,std::shared_ptr<Resource>> native,alt;
  std::vector<std::pair<std::string,bool>> queries;
  std::shared_ptr<Resource> LoadResource(const std::string& p,bool exact){
    queries.emplace_back(p,exact);
    if(!exact&&alt.contains(p))return alt[p];
    if(!native.contains(p))return nullptr;
    return native[p];
  }
};
inline std::shared_ptr<ResourceManager> local,oot,mm;
struct Context {
 static Context* GetRawInstance(){static Context c;return &c;}
 auto GetResourceManager(){return local;}
};
struct CrossRMRegistry {
 static std::shared_ptr<ResourceManager> Get(const char* k){return std::string(k)=="oot"?oot:mm;}
};
}
'''
HARNESS = r'''
#include "combo/hud/NotificationBannerAssets.h"
#include <iostream>
using namespace ComboNotification;
using namespace Ship;
struct Option {
 Kind kind=Kind::Item;
 std::string prefix, message, suffix;
 ImVec4 prefixColor{1,1,1,1},messageColor{1,1,1,1},suffixColor{1,1,1,1};
 const char* itemIcon=nullptr;
 Icon icon;
 float elapsed=2,remainingTime=8;
 std::array<float,11> bars{};
};
int main(){
 auto gui=std::make_shared<Fast::Fast3dGui>();
 oot=std::make_shared<ResourceManager>();mm=std::make_shared<ResourceManager>();local=oot;
 const std::string op="textures/parameter_static/gRupeeCounterIconTex",mp="parameter_static/gRupeeCounterIconTex";
 const std::string seed="textures/icon_item_static/gItemIconDekuSeedsTex",hp="textures/icon_item_24_static/gQuestIconHeartContainerTex";
 oot->native[op]=std::make_shared<Fast::Texture>();oot->native[seed]=std::make_shared<Fast::Texture>();
 oot->native[hp]=std::make_shared<Fast::Texture>();
 mm->native[mp]=std::make_shared<Fast::Texture>();
 auto invalid=std::make_shared<Fast::Texture>();invalid->ImageDataSize=1;
 oot->alt[op]=invalid;
 auto rupee=PickupIcon(0,"Red Rupee");
 // The raw borrowed entry and receipt-owned entry can both exist with invalid handles.
 gui->textures[rupee.path]={nullptr,{16,16}};
 const auto key="ComboReceipt:0:"+op;
 gui->textures[key]={nullptr,{16,16}};
 auto t=ResolveTexture(gui,rupee,nullptr,0);
 assert(Usable(t)&&t.tint.x==1&&t.tint.y<1&&gui->unloads==1&&gui->textures.contains(rupee.path));
 assert(oot->queries.size()==2&&!oot->queries[0].second&&oot->queries[1].second);
 const auto before=gui->loads;
 for(auto name:{"Green Rupee","Blue Rupee","Yellow Rupee","Red Rupee","Purple Rupee","Silver Rupee","Huge Rupee"})
   assert(Usable(ResolveTexture(gui,PickupIcon(0,name),nullptr,0)));
 assert(gui->loads==before);
 // Successful resource with an initially unusable GUI upload must reattempt exact.
 gui->failNextUpload=true;
 assert(Usable(ResolveTexture(gui,PickupIcon(0,"Heart Container"),nullptr,0)));
 assert(gui->unloads==2);
 assert(Usable(ResolveTexture(gui,PickupIcon(1,"Deku Seeds"),nullptr,0)));
 // Cross-origin HUD path must resolve the other archive in Combo.
#ifdef COMBO_BUILD
 assert(Usable(ResolveTexture(gui,PickupIcon(1,"Blue Rupee"),nullptr,0)));
 assert(!mm->queries.empty()&&mm->queries[0].first==mp);
 local=mm;
 assert(Usable(ResolveTexture(gui,PickupIcon(0,"Deku Seeds"),nullptr,1)));
#else
 // Local archive aliases or the matching icon from the installed host bank.
 assert(Usable(ResolveTexture(gui,PickupIcon(1,"Blue Rupee"),nullptr,0)));
#endif
 // Recover a receipt that carried only its name.
 Option n{};n.suffix="Deku Seeds (30)";
 assert(Usable(ResolveReceiptTexture(gui,n,0)));
 auto clean=std::make_shared<Fast::Fast3dGui>();
 oot->native.clear();mm->native.clear();oot->alt.clear();
 auto missing=ResolveReceiptTexture(clean,n,0);
 assert(!Usable(missing)&&std::string(missing.fallback)=="SEEDS");
 ImGui::list={};
 Draw(std::vector<Option>{n},0,1.8f,.5f,false,[&](auto&){return missing;},{0,0},{1280,720},0,0,Kind::Item);
 assert(ImGui::list.quads==0&&ImGui::list.images==0);
 assert(std::find(ImGui::list.texts.begin(),ImGui::list.texts.end(),"SEEDS")!=ImGui::list.texts.end());
 // The default music backdrop is solid behind the full text region.
 ImGui::list={}; n.kind=Kind::Music;n.message="Soundtrack";
 Draw(std::vector<Option>{n},0,1.8f,.5f,false,[&](auto&){return Texture{};},{0,0},{1280,720},0,0,Kind::Music);
 auto& g=ImGui::list.gradients[0];
 assert(g.b.x-g.a.x>=389);
 assert((g.c[0]>>24)==255&&(g.c[1]>>24)>=249);
 assert((g.c[0]&255)<=4);
 std::cout<<"PASS receipt cache, owner, exact retry, known fallback and soundtrack contrast\n";
}
'''
with tempfile.TemporaryDirectory(prefix="receipt-resolver-") as folder:
    root=Path(folder)
    for name in ("NotificationBannerAssets.h","NotificationBannerDraw.h","NotificationBannerState.h","NotificationPickupIcons.h"):
        dst=root/"combo/hud"/name;dst.parent.mkdir(parents=True,exist_ok=True)
        shutil.copy(ROOT/"combo/hud"/name,dst)
    for name in ("ComboCollectibleShimmer.h","ComboYellowRupee.h"):
        dst=root/"combo/menu"/name;dst.parent.mkdir(parents=True,exist_ok=True)
        shutil.copy(ROOT/"combo/menu"/name,dst)
    (root/"imgui.h").write_text(IMG)
    (root/"stub.h").write_text(STUB)
    for header in ("fast/Fast3dGui.h","fast/resource/type/Texture.h","ship/Context.h","ship/resource/ResourceManager.h","ship/resource/CrossRMRegistry.h"):
        p=root/header;p.parent.mkdir(parents=True,exist_ok=True);p.write_text('#include "stub.h"\n')
    (root/"combo/ComboResolve.h").write_text('inline void* Combo_ResolveSym(const char*, const char*) {return nullptr;}\n')
    (root/"combo/menu/ComboItemDrawABI.h").write_text('struct CwItemIconInfo {const char* path; bool hasColor; unsigned char color[4];}; using Fn_GetItemIconInfo=int(*)(const char*,CwItemIconInfo*);\n')
    (root/"test.cpp").write_text(HARNESS)
    for combo in (False,True):
        # The Combo test executable lives at the temporary root, not in the header directory.
        binary=root/("combo-test" if combo else "solo-test")
        subprocess.run(["c++","-std=c++20","-O1","-g","-fsanitize=address,undefined","-fno-sanitize-recover=all","-fno-pie","-no-pie","-I",str(root),*(["-DCOMBO_BUILD"] if combo else []),str(root/"test.cpp"),"-o",str(binary)],check=True)
        subprocess.run([str(binary)],check=True,env={**os.environ,"ASAN_OPTIONS":"detect_leaks=0"})
