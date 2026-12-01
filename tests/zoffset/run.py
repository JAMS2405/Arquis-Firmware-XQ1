#!/usr/bin/env python3
"""Offset Z permanente: compila en el PC el codigo REAL (seccion Babystep de arquis_tools.cpp, apply_motion_limits y
set_home_offset de motion.cpp, add_mm/add_steps de babystep.cpp, con las macros reales de Marlin) sobre una boquilla simulada.
No es una compilacion de Marlin ni sustituye a la prueba en la impresora.   Uso: python tests/zoffset/run.py [raiz del repo]"""
import pathlib, re, subprocess, sys, tempfile

HERE = pathlib.Path(__file__).resolve().parent
ROOT = pathlib.Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else HERE.parent.parent

def read(path):
    return (ROOT / path).read_text(encoding="utf-8").replace("\r\n", "\n")

def func(src, signature, indent=""):
    """Texto de la funcion que empieza en `signature`, hasta su llave de cierre con la sangria indicada."""
    start = src.index(signature)
    end = "\n" + indent + "}\n"
    return src[start:src.index(end, start) + len(end)]

motion = read("Marlin/src/module/motion.cpp")
baby = read("Marlin/src/feature/babystep.cpp")
tools = read("Marlin/src/lcd/extui/mks_ui/arquis_tools.cpp")
a, b = tools.index("// ==== BABYSTEP (draw_baby_stepping.cpp)"), tools.index("// ==== VELOCIDAD (draw_change_speed.cpp)")
cfg = "".join(f"#define {m.group(1)} {m.group(2)}\n" for m in
              re.finditer(r"^\s*#define\s+(ARQUIS_ZOFFSET_\w+)\s+([-\d.]+f?)", read("Marlin/Configuration_adv.h"), re.M))

parts = [
    '#include "prelude.h"',
    f'#include "{(ROOT / "Marlin/src/core/macros.h").as_posix()}"',
    cfg,
    '#include "fake.h"',
    func(motion, "  void set_home_offset(const AxisEnum axis, const_float_t v) {", "  "),
    func(motion, "  void apply_motion_limits(xyz_pos_t &target) {", "  "),
    func(baby, "void Babystep::add_mm(const AxisEnum axis, const_float_t mm) {"),
    func(baby, "void Babystep::add_steps(const AxisEnum axis, const int16_t distance) {"),
    tools[a:b],
    (HERE / "scenarios.inc").read_text(encoding="utf-8"),
]
with tempfile.TemporaryDirectory() as tmp:
    cpp = pathlib.Path(tmp) / "zoffset.cpp"
    cpp.write_text("\n".join(parts), encoding="utf-8")
    exe = pathlib.Path(tmp) / "zoffset.exe"
    c = subprocess.run(["g++", "-std=gnu++17", "-w", "-I", str(HERE), str(cpp), "-o", str(exe)], capture_output=True, text=True)
    if c.returncode:
        print(c.stderr[:5000]); sys.exit(2)
    r = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
    print(r.stdout, end="")
    sys.exit(r.returncode)
