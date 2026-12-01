
static int fails, checks;
#define CHECK(c, ...) do { ++checks; if (c) printf("[zoffset] OK    "); else { printf("[zoffset] FALLA "); ++fails; } printf(__VA_ARGS__); printf("\n"); } while (0)
static bool near(float a, float b, float t = 0.008f) { return fabsf(a - b) <= t; }

static float bed;                                    // altura fisica de la cama respecto al cero del final de carrera Z
static float gap() { return current_position.z + baby_phys - bed; }   // separacion boquilla-cama
static void tick() { arq_baby_poll(); babystep.run(); }                // GUI_RefreshPage
static void G28() { homed = true; current_position = { 0, 0, 0 }; baby_phys = 0; babystep.axis_total[0] = 0; position_shift = { 0, 0, 0 }; update_workspace_offset(Z_AXIS); }
static void G1Z(float logical) { xyz_pos_t t = current_position; t.z = logical - workspace_offset.z; apply_motion_limits(t); current_position = t; }   // como G0_G1: logica -> maquina -> limites
static void M206(float v) { set_home_offset(Z_AXIS, v); }
static void tap(int id) { lv_obj_t b = { id }; screen_cb(&b, LV_EVENT_RELEASED); tick(); }
static void open_screen() { arq_baby_draw(); tick(); }
static void lower(int times) { tap(ARQ_MID_S1); for (int i = 0; i < times; ++i) tap(ARQ_MID_ZN); }   // pasos de 0,05 hacia la cama
static void dialog_interrupts() { arq_baby_clear(); disp_state = DIALOG_UI; tick(); tick(); arq_baby_draw(); tick(); }
static void machine(float bed_z) {
  if (disp_state == BABYSTEP_UI) tap(ARQ_MID_BACK);
  job = job_paused = false; planner.blocks = false; disp_state = MAIN_UI; tick(); tick();
  M206(0); eeprom_z = 0; saves = 0; G28(); bed = bed_z;
}
static const float CLICK = 39 / STEPS_Z;             // un paso de 0,05 mm son 39 pasos enteros (0,0493 mm)

int main() {
  printf("-- A) Cama 0,30 mm por debajo del final de carrera, primera capa de 0,20\n");
  { machine(-0.30f); job = true; G28(); G1Z(0.2f);
    CHECK(near(gap(), 0.50f), "sin ajustar, la boquilla queda 0,30 alta (separacion %.3f)", gap());
    open_screen(); lower(6); CHECK(near(gap(), 0.20f, 0.012f), "con babystep durante la impresion queda bien (%.3f)", gap());
    tap(ARQ_MID_BACK); job = false; tick(); tick();
    CHECK(near(eeprom_z, 6 * CLICK), "se guarda M206 Z%.3f", eeprom_z);
    job = true; G28(); G1Z(0.2f); const float g1 = gap(), z1 = current_position.z; G1Z(0.4f); const float z2 = current_position.z;
    CHECK(near(g1, 0.20f, 0.012f), "SIGUIENTE impresion: la primera capa queda a la misma altura (separacion %.3f, esperado 0,20)", g1);
    CHECK(near(z2 - z1, 0.20f, 0.001f), "la segunda capa sube 0,20 respecto a la primera (sube %.3f)", z2 - z1);
  }
  printf("-- B) Un dialogo (pausa / M600) interrumpe el ajuste\n");
  { machine(0); job = true; open_screen(); lower(4); dialog_interrupts();
    CHECK(near(-shown_um / 1000.0f, 4 * CLICK), "al volver la pantalla sigue mostrando el ajuste (%.3f)", shown_um / 1000.0f);
    tap(ARQ_MID_BACK); job = false; tick(); tick();
    CHECK(near(home_offset.z, 4 * CLICK) && near(eeprom_z, 4 * CLICK), "y al salir se guarda (M206 Z%.3f)", eeprom_z);
  }
  printf("-- C) Se sale de la pantalla sin pulsar atras (la interfaz cambia a otra)\n");
  { machine(0); job = true; open_screen(); lower(4); arq_baby_clear(); disp_state = MAIN_UI; tick(); tick(); job = false; tick(); tick();
    CHECK(near(home_offset.z, 4 * CLICK) && near(eeprom_z, 4 * CLICK), "el ajuste no se pierde (M206 Z%.3f)", eeprom_z);
  }
  printf("-- D) La impresion termina con la pantalla Babystep abierta y un ajuste ya guardado\n");
  { machine(0); job = true; open_screen(); lower(2); tap(ARQ_MID_BACK); open_screen(); lower(1);
    job = false; tick(); tick();
    CHECK(near(-shown_um / 1000.0f, 3 * CLICK), "la pantalla sigue mostrando el total (%.3f)", shown_um / 1000.0f);
    tap(ARQ_MID_BACK);
    CHECK(near(home_offset.z, 3 * CLICK) && near(eeprom_z, 3 * CLICK), "al salir quedan los 3 pasos (M206 Z%.3f, esperado %.3f)", eeprom_z, 3 * CLICK);
  }
  printf("-- E) Ajuste en reposo\n");
  { machine(-0.10f); open_screen(); lower(2); tap(ARQ_MID_BACK);
    CHECK(near(home_offset.z, 2 * CLICK) && babystep.axis_total[0] == 0, "se aplica al momento y el babystep se deshace (M206 Z%.3f)", home_offset.z);
    G28(); G1Z(0.2f); CHECK(near(gap(), 0.2f, 0.012f), "separacion correcta tras G28 (%.3f)", gap());
  }
  printf("-- F) Limite inferior de Z: cuanto puede bajar la boquilla\n");
  { machine(0); G1Z(-1); CHECK(near(current_position.z, 0, 0.001f), "sin offset, igual que Marlin: no baja de 0 (%.3f)", current_position.z);
    M206(0.30f); G1Z(-1); CHECK(near(current_position.z, -0.30f, 0.001f), "con M206 Z0,30 el limite es la Z logica 0 (maquina %.3f)", current_position.z);
    M206(-0.30f); G1Z(0); CHECK(near(current_position.z, 0.30f, 0.001f), "offset negativo: Z0 queda 0,30 arriba (%.3f)", current_position.z);
    G1Z(-1); CHECK(near(current_position.z, 0, 0.001f), "y sigue sin bajar de 0 de maquina (%.3f)", current_position.z);
    M206(10.0f); G1Z(0); CHECK(current_position.z >= -2.001f, "un M206 enorme (Z10) no puede bajar mas de 2 mm (maquina %.3f)", current_position.z);
    M206(0); position_shift.z = 1.0f; update_workspace_offset(Z_AXIS); G1Z(0); CHECK(near(current_position.z, 0, 0.001f), "G92 Z no amplia el limite (%.3f)", current_position.z);
    position_shift.z = 0; M206(0.30f); homed = false; current_position.z = 5; G1Z(-3); CHECK(near(current_position.z, -3.30f, 0.001f), "sin Home no se limita, como en Marlin (%.3f)", current_position.z); homed = true;
  }
  printf("[zoffset] %d comprobaciones, %d fallos\n", checks, fails);
  return fails ? 1 : 0;
}
