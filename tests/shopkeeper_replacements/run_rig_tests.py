#!/usr/bin/env python3
"""Exercise 2Ship's production Bomb Shop rig loader without game archives."""

import os
from pathlib import Path
import shlex
import subprocess
import tempfile


ROOT = Path(__file__).resolve().parents[2]
SOURCES = (
    "tests/shopkeeper_replacements/rig_loader_test.cpp",
    "mm/2s2h/Enhancements/Graphics/NayruBombShopkeeper.cpp",
    "mm/2s2h/resource/importer/AnimationFactory.cpp",
    "mm/2s2h/resource/importer/SkeletonFactory.cpp",
    "mm/2s2h/resource/type/Animation.cpp",
    "mm/2s2h/resource/type/Skeleton.cpp",
    "mm/2s2h/resource/type/SkeletonLimb.cpp",
    "libultraship/src/fast/resource/type/DisplayList.cpp",
    "libultraship/src/fast/resource/type/Texture.cpp",
    "libultraship/src/ship/resource/Resource.cpp",
    "libultraship/src/ship/resource/ResourceFactoryBinary.cpp",
    "libultraship/src/ship/resource/ResourceFactoryXML.cpp",
    *(
        f"libultraship/src/ship/utils/binarytools/{name}.cpp"
        for name in ("BinaryReader", "BinaryWriter", "MemoryStream", "Stream")
    ),
    "ZAPDTR/lib/tinyxml2/tinyxml2.cpp",
)


def main():
    with tempfile.TemporaryDirectory(prefix="mm-bomb-shop-rig-") as directory:
        build = Path(directory)
        # The loader and factory use the actual host types. Provide only the
        # resource lookup boundary, omitting desktop/audio dependencies.
        stubs = {
            "ship/resource/ResourceManager.h": """#pragma once
#include <ship/resource/Resource.h>
namespace Ship {
class ResourceManager {
  public:
    std::shared_ptr<IResource> LoadResource(const std::string& path, bool loadExact = false);
    std::shared_ptr<IResource> LoadResourceProcess(const std::string& path, bool loadExact = false);
    bool IsAltAssetsEnabled();
};
}
""",
            "2s2h/BenPort.h": "#pragma once\n#include <ship/Context.h>\n",
            "spdlog/spdlog.h": "#pragma once\n#define SPDLOG_TRACE(...) ((void)0)\n#define SPDLOG_ERROR(...) ((void)0)\n"
                               "#define SPDLOG_WARN(...) ((void)0)\n#define SPDLOG_DEBUG(...) ((void)0)\n",
        }
        for relative, contents in stubs.items():
            header = build / relative
            header.parent.mkdir(parents=True, exist_ok=True)
            header.write_text(contents)

        includes = (build, ROOT / "tests/mm_sfx_lifetime/parser_stubs", ROOT, ROOT / "mm", ROOT / "mm/include",
                    ROOT / "mm/include/PR", ROOT / "libultraship/include", ROOT / "ZAPDTR/lib/tinyxml2")
        compiler = shlex.split(os.environ.get("CXX", "c++"))
        flags = ("-std=c++20", "-O1", "-g", "-DF3DEX_GBI_2", "-fno-pie", "-no-pie",
                 "-fsanitize=address,undefined", "-fno-sanitize-recover=all", "-fno-omit-frame-pointer")
        environment = os.environ.copy()
        environment["ASAN_OPTIONS"] = ":".join(filter(None, (environment.get("ASAN_OPTIONS"), "detect_leaks=0")))
        for host, abi in (("Solo", ()), ("Combo", ("-DCOMBO_BUILD", "-DGBI_FLOAT_MTX=1", "-DGBI_S32_VTX=1"))):
            binary = build / f"rig-loader-{host.lower()}"
            subprocess.run([*compiler, *flags, *abi, *(f"-I{path}" for path in includes),
                            *(str(ROOT / source) for source in SOURCES), "-o", str(binary)], cwd=ROOT, check=True)
            print(f"2Ship {host} rig loader", flush=True)
            subprocess.run([str(binary)], check=True, env=environment)


if __name__ == "__main__":
    main()
