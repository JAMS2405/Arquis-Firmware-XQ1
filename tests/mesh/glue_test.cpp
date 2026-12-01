// Pruebas del controlador REAL de la malla (arquis_mesh.cpp) sobre el Marlin simulado de fake_marlin.h: un "usuario" baja la
// boquilla con los pasos de la pantalla hasta que toca una superficie de cama simulada y confirma; se comprueba lo que queda en
// Marlin. Es una simulacion: no sustituye a la prueba en la impresora.
#include "fake_marlin.h"
#include "arquis_mesh.h"

static int fails = 0, checks = 0;
#define CHECK(cond, ...) do { ++checks; if (!(cond)) { ++fails; printf("[mesh-glue] FALLA: "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static bool near(float a, float b, float t = 0.006f) { return fabsf(a - b) <= t; }

static float bed[25];                 // Z NATIVA en la que roza el papel en cada nodo
static float home_drift = 0;          // variacion del Home entre sesiones (desplaza toda la cama)
static float ax(int p) { return 15 + 67.5f * (p % 5); }
static float ay(int p) { return 15 + 67.5f * (p / 5); }
static float surface(int p) { return roundf((bed[p] + home_drift) * 100) / 100; }

static arq_mesh_info_t info() { arq_mesh_info_t i; arq_mesh_ctl_info(&i); return i; }
static void pump(int n = 1) { for (int i = 0; i < n; ++i) { arq_mesh_ctl_poll(); fake_run_gcode(); fake_ms += 250; } }
static bool wait_state(uint8_t st, int max = 400) { for (int i = 0; i < max; ++i) { if (info().st == st && !queue.has_commands_queued()) return true; pump(); } return false; }

static void reset_machine(float off_z = 0, float off_xy = 0) {
  if (arq_mesh_ctl_session_active()) { arq_mesh_ctl_cancel(); pump(20); }
  arq_mesh_ctl_ack();
  fake_homed = false; soft_endstop.min.z = 0; home_offset = { off_xy, -off_xy, off_z }; home_drift = 0; fake_job = false;
  fake_log.clear(); fake_min_native_z = 100;
}

// El usuario ajusta el punto en curso hasta que roza el papel y confirma. Devuelve el punto medido (o -1 si algo falla).
static int measure() {
  if (!wait_state(ARQ_MESH_ADJUST)) { printf("   no llega a ADJUST: estado %u (%s)\n", info().st, arq_mesh_err_text(info().err)); return -1; }
  const int p = info().cur;
  if (!near(current_position.x, ax(p), 0.01f) || !near(current_position.y, ay(p), 0.01f)) { printf("   punto %d: boquilla en %.2f,%.2f\n", p, current_position.x, current_position.y); return -1; }
  const float target = surface(p);
  if (current_position.z < target - 0.005f) { printf("   punto %d: llega a Z%.2f, POR DEBAJO del papel (%.2f)\n", p, current_position.z, target); return -1; }
  for (int i = 0; i < 600 && !near(info().z_now, target, 0.004f); ++i) {
    const float d = info().z_now - target;
    arq_mesh_ctl_select_step(fabsf(d) >= 0.0999f ? 1 : 3);
    if (!arq_mesh_ctl_jog(d > 0 ? -1 : +1)) break;
    pump();
  }
  if (!near(current_position.z, target, 0.004f)) { printf("   punto %d: no alcanza %.2f (Z %.3f)\n", p, target, current_position.z); return -1; }
  const uint8_t e = arq_mesh_ctl_confirm();
  if (e) { printf("   confirmar punto %d: %s\n", p, arq_mesh_err_text(e)); return -1; }
  return p;
}
static int measure_all() { int n = 0; while (n < 40) { const uint8_t st = info().st; if (st == ARQ_MESH_REVIEW) return n; if (measure() < 0) return -1; ++n; pump(); } return -1; }
static float stored(int p) { return bedlevel.z_values[p % 5][p / 5]; }
static bool matches_bed(uint32_t nodes) {       // la malla guardada = altura relativa al centro en esos nodos
  bool ok = true;
  for (int p = 0; p < 25; ++p) if (nodes & (1u << p)) if (!near(stored(p), surface(p) - surface(12), 0.011f)) { printf("   nodo %d: %.3f esperado %.3f\n", p, stored(p), surface(p) - surface(12)); ok = false; }
  return ok;
}
static void tilted_bed() { for (int p = 0; p < 25; ++p) bed[p] = 0.12f + 0.04f * (p % 5) - 0.05f * (p / 5) + (p == 7 ? 0.20f : 0) + (p == 16 ? -0.15f : 0); }

int main() {
  // ---- 1) M206: el asistente funciona con cualquier home offset y la malla no depende de el -------------------------------------
  for (const float off : { 0.0f, 0.18f, -0.25f, 0.012f, 0.60f }) {
    reset_machine(off, off == 0.60f ? 1.5f : 0);
    tilted_bed();
    CHECK(arq_mesh_ctl_set_size(3) == ARQ_MESH_OK && arq_mesh_ctl_start(0) == ARQ_MESH_OK, "empezar 3x3");
    const int n = measure_all();
    CHECK(n == 9, "M206 Z%+.3f: se miden los 9 puntos sin errores (%d)", off, n);
    CHECK(arq_mesh_ctl_commit() == ARQ_MESH_OK && matches_bed(arq_mesh_grid_mask(3)), "M206 Z%+.3f: la malla coincide con la cama", off);
    CHECK(arq_mesh_is_3x3(&bedlevel.z_values[0][0]) , "3x3 entregada a Marlin como 5x5 compatible");
    pump(30);
    CHECK(near(current_position.z, 10.0f, 0.01f) && soft_endstop.min.z == 0, "termina a Z10 (maquina) y restablece el limite de Z (Z=%.2f)", current_position.z);
  }
  // ---- 2) 5x5 saltando un punto y volviendo --------------------------------------------------------------------------------------
  reset_machine(0.18f); tilted_bed();
  CHECK(arq_mesh_ctl_set_size(5) == ARQ_MESH_OK && arq_mesh_ctl_start(60) == ARQ_MESH_OK, "empezar 5x5");
  fake_ms += 40000;
  CHECK(wait_state(ARQ_MESH_ADJUST, 600), "llega al primer punto tras calentar y estabilizar");
  CHECK(arq_mesh_ctl_set_size(3) == ARQ_MESH_E_STATE && info().n == 5, "no se cambia el tamano con una sesion en curso");
  for (int i = 0; i < 3; ++i) { measure(); pump(); }
  CHECK(wait_state(ARQ_MESH_ADJUST) && info().cur == 3, "en el punto 3");
  fake_log.clear();
  CHECK(arq_mesh_ctl_goto(8) == ARQ_MESH_OK && wait_state(ARQ_MESH_ADJUST) && info().cur == 8, "saltar a un punto lejano");
  CHECK(near(current_position.z, 1.0f, 0.001f), "tras un salto la boquilla llega a la altura inicial (%.2f)", current_position.z);
  CHECK(fake_log.rfind("G1 Z5.18 F600\nG1 X", 0) == 0, "con M206 Z0,18: primero sube a la altura segura (en coordenadas logicas) y despues se mueve en XY: %s", fake_log.c_str());
  const int total = measure_all();
  CHECK(total == 22 && info().st == ARQ_MESH_REVIEW && info().count == 25, "se completan todos, incluidos los saltados (%d)", total);
  CHECK(arq_mesh_ctl_commit() == ARQ_MESH_OK && info().dirty, "aplicada, pendiente de guardar");
  CHECK(arq_mesh_ctl_save() == ARQ_MESH_OK && !info().dirty && matches_bed(0x1FFFFFFu), "guardada y correcta");
  pump(30); arq_mesh_ctl_ack();
  CHECK(info().n == 5 && info().size_sel == 5 && !arq_mesh_is_3x3(&bedlevel.z_values[0][0]), "es una 5x5");

  // ---- 3) Corregir un solo punto de la malla guardada, con el Home desplazado ----------------------------------------------------
  { float before[25]; for (int p = 0; p < 25; ++p) before[p] = stored(p);
    reset_machine(0.18f); bed[7] += 0.30f; home_drift = 0.07f;
    CHECK(arq_mesh_ctl_start_edit(0, ARQ_MESH_CENTER) == ARQ_MESH_OK, "corregir la malla guardada");
    CHECK(wait_state(ARQ_MESH_ADJUST) && info().cur == 12 && info().edit && info().ref_pending, "pide primero el centro");
    CHECK(arq_mesh_ctl_goto(7) == ARQ_MESH_E_REF, "antes de la referencia no se salta");
    measure(); pump(4);
    CHECK(info().st == ARQ_MESH_REVIEW && info().rel, "tras la referencia: revision sin recorrer la cama");
    CHECK(arq_mesh_ctl_goto(7) == ARQ_MESH_OK, "elegir el punto 7");
    CHECK(measure() == 7, "se mide solo el 7"); pump(4);
    CHECK(info().st == ARQ_MESH_REVIEW && info().meas == ((1u << 12) | (1u << 7)), "vuelve a la revision");
    CHECK(arq_mesh_ctl_commit() == ARQ_MESH_OK && arq_mesh_ctl_save() == ARQ_MESH_OK, "aplicar y guardar");
    bool others = true; for (int p = 0; p < 25; ++p) if (p != 7 && !near(stored(p), before[p], 0.001f)) others = false;
    CHECK(others, "los otros 24 puntos no cambian aunque el Home haya variado");
    CHECK(near(stored(7), before[7] + 0.30f, 0.011f) && matches_bed(0x1FFFFFFu), "el punto 7 refleja la cama nueva (%.3f -> %.3f)", before[7], stored(7));
    pump(30); arq_mesh_ctl_ack();
  }
  // ---- 4) Centro mal medido: referencia de confianza + centro --------------------------------------------------------------------
  { reset_machine(); tilted_bed();
    for (int p = 0; p < 25; ++p) bedlevel.z_values[p % 5][p / 5] = p == 12 ? 0.0f : (bed[p] - bed[12]) - 0.15f;
    CHECK(arq_mesh_ctl_start_edit(0, 6) == ARQ_MESH_OK, "corregir usando el punto 6 como referencia");
    CHECK(measure() == 6, "mide la referencia"); pump(4);
    CHECK(arq_mesh_ctl_goto(12) == ARQ_MESH_OK && measure() == 12, "y el centro"); pump(4);
    CHECK(arq_mesh_ctl_commit() == ARQ_MESH_OK, "aplicar");
    CHECK(matches_bed(0x1FFFFFFu & ~(1u << 6)) && near(stored(12), 0, 0.001f), "toda la malla queda corregida");
    pump(30); arq_mesh_ctl_ack();
  }
  // ---- 5) Cancelar o fallar una correccion deja la malla intacta ------------------------------------------------------------------
  { float before[25]; for (int p = 0; p < 25; ++p) before[p] = stored(p);
    reset_machine(); bed[3] += 0.5f;
    arq_mesh_ctl_start_edit(0, 12); measure(); pump(4); arq_mesh_ctl_goto(3); measure(); pump(4);
    arq_mesh_ctl_cancel(); pump(30);
    bool same = true; for (int p = 0; p < 25; ++p) if (stored(p) != before[p]) same = false;
    CHECK(same && planner.leveling_active && soft_endstop.min.z == 0, "cancelar: malla intacta, compensacion como estaba");
    arq_mesh_ctl_ack();
    arq_mesh_ctl_start_edit(0, 12); measure(); pump(4); fake_job = true; pump(4); fake_job = false; pump(30);
    same = true; for (int p = 0; p < 25; ++p) if (stored(p) != before[p]) same = false;
    CHECK(info().st == ARQ_MESH_ERROR && same, "si empieza una impresion se aborta sin tocar la malla");
    arq_mesh_ctl_ack();
  }
  // ---- 6) Ajuste fino -------------------------------------------------------------------------------------------------------------------
  { reset_machine(); planner.leveling_active = true; settings.save();
    const float a = stored(3); const int saves = settings.saves;
    CHECK(arq_mesh_ctl_tune(3, +1) == ARQ_MESH_OK && arq_mesh_ctl_tune(3, +1) == ARQ_MESH_OK, "+0,02");
    CHECK(near(stored(3), a + 0.02f, 0.001f) && planner.leveling_active && info().dirty && settings.saves == saves, "cambia en memoria, sigue activa y NO guarda sola");
    CHECK(arq_mesh_ctl_save() == ARQ_MESH_OK && !info().dirty && near(settings.z[3][0], a + 0.02f, 0.001f), "Guardar lo escribe en la EEPROM");
    CHECK(arq_mesh_ctl_tune(12, +1) == ARQ_MESH_E_CENTER, "centro: no se ajusta");
    fake_job = true; CHECK(arq_mesh_ctl_tune(3, +1) == ARQ_MESH_E_PRINTING, "imprimiendo: no"); fake_job = false;
    arq_mesh_ctl_start(0); CHECK(arq_mesh_ctl_tune(3, +1) == ARQ_MESH_E_STATE, "midiendo: no"); arq_mesh_ctl_cancel(); pump(30); arq_mesh_ctl_ack();
    planner.leveling_active = false; arq_mesh_ctl_tune(3, -1); CHECK(!planner.leveling_active, "si estaba desactivada, sigue desactivada");
    arq_mesh_ctl_tune(3, +1); queue.inject("G90"); CHECK(arq_mesh_ctl_tune(3, +1) == ARQ_MESH_E_STATE, "con ordenes pendientes: no"); queue.pending.clear();
    settings.broken = true; CHECK(arq_mesh_ctl_save() == ARQ_MESH_E_EEPROM && info().dirty, "si M500 falla sigue marcada como sin guardar"); settings.broken = false; arq_mesh_ctl_save();
  }
  // ---- 7) Eleccion de tamano y proteccion de una 5x5 con detalle propio -------------------------------------------------------------
  { reset_machine();
    CHECK(arq_mesh_ctl_set_size(3) == ARQ_MESH_OK && info().size_sel == 3 && info().n == 5, "con una 5x5 guardada, elegir 3x3 solo afecta a la proxima medicion");
    float before[25]; for (int p = 0; p < 25; ++p) before[p] = stored(p);
    CHECK(arq_mesh_ctl_tune(1, +1) == ARQ_MESH_OK, "se puede ajustar un punto intermedio de la 5x5");
    bool only = true; for (int p = 0; p < 25; ++p) if (p != 1 && stored(p) != before[p]) only = false;
    CHECK(only, "sin recalcular los demas");
    CHECK(arq_mesh_ctl_start_edit(0, 12) == ARQ_MESH_OK && info().n == 5, "y corregirla sigue siendo en 5x5");
    arq_mesh_ctl_cancel(); pump(30); arq_mesh_ctl_ack();
    // medir en 3x3 y despues corregir en 3x3
    reset_machine(-0.25f); tilted_bed(); arq_mesh_ctl_set_size(3); arq_mesh_ctl_start(0); measure_all(); arq_mesh_ctl_commit(); arq_mesh_ctl_save(); pump(30); arq_mesh_ctl_ack();
    CHECK(info().n == 3 && info().mask == arq_mesh_grid_mask(3), "la malla 3x3 se muestra en 3x3");
    CHECK(arq_mesh_ctl_load() == ARQ_MESH_OK && info().n == 3 && info().size_sel == 3, "tras Cargar (o reiniciar) se reconoce como 3x3");
    CHECK(arq_mesh_ctl_tune(1, +1) == ARQ_MESH_E_BAD_POINT, "3x3: intermedios no editables");
    CHECK(arq_mesh_ctl_tune(0, +1) == ARQ_MESH_OK && arq_mesh_is_3x3(&bedlevel.z_values[0][0]) && info().n == 3, "ajustar una esquina mantiene la 3x3");
    CHECK(arq_mesh_ctl_start_edit(0, 1) == ARQ_MESH_E_BAD_POINT, "referencia que no es nodo: rechazada");
    reset_machine(); tilted_bed(); bed[0] += 0.2f;
    CHECK(arq_mesh_ctl_start_edit(0, 12) == ARQ_MESH_OK && info().n == 3, "corregir en 3x3"); measure(); pump(4);
    CHECK(info().count == 9, "9 puntos en revision");
    arq_mesh_ctl_goto(0); measure(); pump(4); arq_mesh_ctl_commit();
    CHECK(near(stored(0), surface(0) - surface(12), 0.011f) && arq_mesh_is_3x3(&bedlevel.z_values[0][0]), "esquina corregida e intermedios recalculados");
    pump(30); arq_mesh_ctl_ack();
  }
  // ---- 8) Sin malla valida no se corrige ni se ajusta ----------------------------------------------------------------------------------
  { reset_machine(); bedlevel.grid_spacing = { 0, 0 }; planner.leveling_active = false;
    CHECK(arq_mesh_ctl_start_edit(0, 12) == ARQ_MESH_E_NO_MESH && arq_mesh_ctl_tune(3, +1) == ARQ_MESH_E_NO_MESH && !info().mesh_ok, "sin malla no se corrige ni se ajusta");
    arq_mesh_ctl_set_size(3); CHECK(info().n == 3, "sin malla, el mapa muestra el tamano que se va a medir (3x3)");
    arq_mesh_ctl_set_size(5); CHECK(info().n == 5, "y 5x5");
  }
  printf("[mesh-glue] %d comprobaciones, %d fallos\n", checks, fails);
  return fails ? 1 : 0;
}
