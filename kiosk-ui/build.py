"""Bangun simulator kiosk LVGL di Windows."""

import os
import pathlib
import shutil
import subprocess
import sys
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent
PROJECT = ROOT.parent
TOOLS = PROJECT / ".tools"
LVGL_ZIP = TOOLS / "lvgl-9.3.0.zip"
LVGL = TOOLS / "lvgl-9.3.0"
GCC_EXE = TOOLS / "w64devkit" / "bin" / "gcc.exe"
SDL_ZIP = TOOLS / "SDL2-devel-2.32.8-mingw.zip"
SDL = TOOLS / "SDL2"


def extract_lvgl():
    src = LVGL / "src"
    if src.exists():
        return
    if not LVGL_ZIP.exists():
        sys.exit("LVGL belum terunduh")
    print("ekstrak LVGL")
    with zipfile.ZipFile(LVGL_ZIP) as zf:
        zf.extractall(TOOLS)
    nested = TOOLS / "lvgl-9.3.0" / "lvgl-9.3.0"
    if nested.exists() and not src.exists():
        pass
    unpacked = TOOLS / "lvgl-9.3.0"
    inner = unpacked / "src"
    if not inner.exists():
        alt = TOOLS / "lvgl-9.3.0"
        # GitHub zip membungkus folder lvgl-9.3.0
        if (TOOLS / "lvgl-9.3.0" / "lvgl-9.3.0").exists():
            return
    if not (LVGL / "src").exists():
        wrapped = list(TOOLS.glob("lvgl-*/src"))
        if not wrapped:
            sys.exit("sumber LVGL tidak ketemu")


def extract_sdl():
    inc = SDL / "x86_64-w64-mingw32" / "include" / "SDL2" / "SDL.h"
    if inc.exists():
        return
    if not SDL_ZIP.exists():
        sys.exit("SDL2 belum terunduh")
    print("ekstrak SDL2")
    with zipfile.ZipFile(SDL_ZIP) as zf:
        zf.extractall(TOOLS)
    found = list(TOOLS.glob("SDL2-*/x86_64-w64-mingw32/include/SDL2/SDL.h"))
    if not found:
        sys.exit("header SDL2 tidak ketemu")
    unpacked = found[0].parents[3]
    if unpacked != SDL:
        if SDL.exists():
            shutil.rmtree(SDL)
        unpacked.rename(SDL)


def lvgl_root():
    if (LVGL / "src").exists():
        return LVGL
    wrapped = TOOLS / "lvgl-9.3.0" / "lvgl-9.3.0"
    if (wrapped / "src").exists():
        return wrapped
    matches = list(TOOLS.glob("lvgl-*/src/lvgl.h"))
    if not matches:
        sys.exit("lvgl.h tidak ketemu")
    return matches[0].parent


def sources(lvgl):
    files = []
    for dirpath, _, names in os.walk(lvgl / "src"):
        for name in names:
            if name.endswith(".c"):
                files.append(pathlib.Path(dirpath) / name)
    files.extend((ROOT / "src" / "main.c", ROOT / "src" / "ui.c", ROOT / "src" / "screens.c"))
    return files


def main():
    if not GCC_EXE.exists():
        sys.exit(f"gcc belum ada: {GCC_EXE}")
    extract_lvgl()
    extract_sdl()
    lvgl = lvgl_root()
    out = ROOT / "build"
    out.mkdir(exist_ok=True)
    (ROOT / "preview").mkdir(exist_ok=True)
    objdir = out / "obj"
    if objdir.exists():
        shutil.rmtree(objdir)
    objdir.mkdir()
    sdl_inc = SDL / "x86_64-w64-mingw32" / "include"
    sdl_lib = SDL / "x86_64-w64-mingw32" / "lib"
    gcc = str(GCC_EXE)
    flags = [
        gcc, "-std=c11", "-O2", "-Wall", "-DWIN32",
        "-DLV_CONF_INCLUDE_SIMPLE",
        f"-I{ROOT}",
        f"-I{lvgl}",
        f"-I{sdl_inc}",
        "-DLV_LVGL_H_INCLUDE_SIMPLE",
    ]
    objs = []
    for src in sources(lvgl):
        obj = objdir / (src.stem + ".o")
        # nama file bisa bentrok (lv_*.c di folder berbeda)
        rel = src.relative_to(lvgl) if str(src).startswith(str(lvgl)) else pathlib.Path("app") / src.name
        obj = objdir / str(rel).replace("\\", "_").replace("/", "_")
        obj = obj.with_suffix(".o")
        obj.parent.mkdir(parents=True, exist_ok=True)
        cmd = flags + ["-c", str(src), "-o", str(obj)]
        print("cc", src.name)
        subprocess.check_call(cmd)
        objs.append(str(obj))
    exe = out / "insaf_kiosk.exe"
    rsp = out / "objs.rsp"
    rsp.write_text("\n".join(f'"{path}"' for path in objs), encoding="utf-8")
    link = [
        gcc, "-o", str(exe), f"@{rsp}",
        f"-L{sdl_lib}",
        "-lSDL2",
        "-lm",
    ]
    print("link")
    subprocess.check_call(link)
    shutil.copy2(sdl_lib / ".." / "bin" / "SDL2.dll", out / "SDL2.dll")
    print(exe)


if __name__ == "__main__":
    main()
