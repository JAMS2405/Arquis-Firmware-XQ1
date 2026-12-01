#!/usr/bin/env bash
# Compila el controlador REAL de la malla (arquis_mesh.cpp + arquis_mesh_logic.cpp) contra el Marlin simulado de fake_marlin.h.
# Uso: build_glue.sh <carpeta de salida> [archivo de prueba]     (genera <salida>/glue)
set -e
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$(cd "$HERE/../.." && pwd)"; OUT="$1"; TEST="${2:-$HERE/glue_test.cpp}"
MKS="$ROOT/Marlin/src/lcd/extui/mks_ui"
T="$OUT/tree"; rm -rf "$T"; D="$T/Marlin/src/lcd/extui/mks_ui"; mkdir -p "$D"
for h in inc/MarlinConfigPre.h inc/MarlinConfig.h MarlinCore.h module/motion.h module/planner.h module/temperature.h module/probe.h \
         module/settings.h feature/bedlevel/bedlevel.h gcode/queue.h lcd/extui/mks_ui/draw_ui.h; do
  mkdir -p "$(dirname "$T/Marlin/src/$h")"
  printf '#pragma once\n#include "fake_marlin.h"\n' > "$T/Marlin/src/$h"
done
cp "$MKS"/arquis_mesh.h "$MKS"/arquis_mesh.cpp "$MKS"/arquis_mesh_logic.h "$MKS"/arquis_mesh_logic.cpp "$D/"
g++ -std=gnu++17 -Wall -Wextra -Wno-unused-parameter ${SAN--fsanitize=address,undefined} -I"$HERE" -I"$D" \
    "$TEST" "$D/arquis_mesh.cpp" "$D/arquis_mesh_logic.cpp" -o "$OUT/glue"
