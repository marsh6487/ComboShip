"""Exercise the production Fast3D overlay and HUD editor with headless Dear ImGui."""
import os
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[2]
LUS = ROOT / "libultraship"
IMGUI = Path(os.environ["IMGUI_DIR"]).resolve()


def section(path, start, end):
    source = path.read_text()
    begin = source.index(start)
    return source[begin:source.index(end, begin)]


with tempfile.TemporaryDirectory(prefix="hud-editor-") as directory:
    work = Path(directory)
    # Isolate only the platform, archive and game services. Compile the renderer
    # dispatch, overlay registration, viewport policy and drag loop from source.
    (work / "registration.inc").write_text(section(
        LUS / "include/fast/Fast3dGui.h", "    struct GameImage {", "  protected:"))
    (work / "renderer.inc").write_text(section(
        LUS / "src/fast/interpreter.cpp", "bool Interpreter::ViewportMatchesRendererResolution()",
        "void Interpreter::StartFrame()") + section(
        LUS / "src/fast/Fast3dGui.cpp", "void Fast3dGui::DrawGame()", "void Fast3dGui::ApplyResolutionChanges()"))
    hud = ROOT / "combo/hud"
    (work / "editor.inc").write_text(section(
        hud / "HudLayoutEditor.h", "namespace Combo::HudLayout {", "} // namespace Combo::HudLayout") + "}\n")
    bridge = work / "libultraship/bridge/consolevariablebridge.h"
    bridge.parent.mkdir(parents=True)
    bridge.write_text("// CVar storage provided by editor_test.cpp\n")
    # Match libultraship's imconfig.h texture ID type.
    flags = ["-std=c++20", "-DImTextureID=void*", "-I", str(work), "-I", str(ROOT), "-I", str(IMGUI)]
    cxx = os.environ.get("CXX", "c++")
    objects = []
    for name in ("imgui", "imgui_draw", "imgui_tables", "imgui_widgets"):
        obj = work / (name + ".o")
        subprocess.run([cxx, *flags, "-c", IMGUI / (name + ".cpp"), "-o", obj], check=True)
        objects.append(obj)
    binary = work / "editor"
    subprocess.run([cxx, *flags, "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                    "-fno-pie", "-no-pie", ROOT / "tests/hud_layout/editor_test.cpp", *objects, "-o", binary], check=True)
    subprocess.run([binary], check=True)
    banner = work / "notification_draw"
    subprocess.run([cxx, *flags, "-O1", "-g", "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                    "-fno-pie", "-no-pie", ROOT / "tests/notification_banners/draw_test.cpp", *objects,
                    "-o", banner], check=True)
    subprocess.run([banner], check=True)

# The receipt resolver is exercised separately in both build modes, including
# invalid GUI handles and a failed Alt texture upload.
subprocess.run(["python3", str(ROOT / "tests/notification_banners/resource_test.py")], check=True)
