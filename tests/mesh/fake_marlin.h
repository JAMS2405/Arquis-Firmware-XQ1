#pragma once
// Marlin SIMULADO minimo para probar el controlador REAL de la malla (arquis_mesh.cpp) en el PC. Reproduce lo que importa aqui:
//  - los G1 llegan en coordenadas LOGICAS y Marlin las pasa a nativas restando el home offset (M206), como LOGICAL_TO_NATIVE;
//  - el limite software minimo de Z se aplica a la Z nativa (apply_motion_limits);
//  - current_position es NATIVA.
// No es Marlin: no sustituye a la compilacion con PlatformIO ni a la prueba en la impresora.
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

#define HAS_TFT_LVGL_UI 1
#define ARQUIS_UI 1
#define AUTO_BED_LEVELING_BILINEAR 1
#define PROBE_MANUALLY 1
#define EEPROM_SETTINGS 1
#define ENABLE_LEVELING_AFTER_G28 1
#define ENABLE_LEVELING_FADE_HEIGHT 1
#define ENABLED(x) (x)
#define ANY(a, b) ((a) || (b))
#define HAS_HEATED_BED 1
#define HAS_SOFTWARE_ENDSTOPS 1
#define MANUAL_PROBE_START_Z 1.0
#define Z_CLEARANCE_BETWEEN_PROBES 5
#define XY_PROBE_FEEDRATE 6000
#define BED_MAX_TARGET 115
#define SEC_TO_MS(s) ((s) * 1000UL)
#define SET_SOFT_ENDSTOP_LOOSE(on) do { soft_endstop.loose = (on); } while (0)

typedef uint32_t millis_t;
enum { X_AXIS, Y_AXIS, Z_AXIS };
struct xy_pos_t { float x, y; void set(float a, float b) { x = a; y = b; } };
struct xyz_pos_t { float x, y, z; };

// ---- Movimiento -------------------------------------------------------------------------------------------------------------------
inline xyz_pos_t current_position = { 0, 0, 0 }, home_offset = { 0, 0, 0 };
inline float feedrate_mm_s = 50;
inline bool fake_homed = false;
inline bool all_axes_homed() { return fake_homed; }
#define LOGICAL_X_POSITION(v) ((v) + home_offset.x)
#define LOGICAL_Y_POSITION(v) ((v) + home_offset.y)
#define LOGICAL_Z_POSITION(v) ((v) + home_offset.z)
struct fake_endstop_t { bool loose = false; xyz_pos_t min = { 0, 0, 0 }; };
inline fake_endstop_t soft_endstop;
inline void update_software_endstops(int) { soft_endstop.min.z = 0; }

// ---- Reloj y estado ------------------------------------------------------------------------------------------------------------------
inline uint32_t fake_ms = 1000;
inline millis_t millis() { return fake_ms; }
inline bool fake_job = false;
inline bool IsRunning() { return true; }
inline bool printJobOngoing() { return fake_job; }
inline bool printingIsActive() { return fake_job; }
inline bool printingIsPaused() { return false; }

struct fake_planner_t { bool leveling_active = false; float z_fade_height = 10; bool has_blocks_queued() { return false; } void synchronize() {} };
inline fake_planner_t planner;
struct fake_thermal_t { int16_t target = 0; int16_t degTargetBed() { return target; } int16_t wholeDegBed() { return target; } void setTargetBed(int16_t t) { target = t; } };
inline fake_thermal_t thermalManager;
struct fake_probe_t { float min_x() { return 15; } float max_x() { return 285; } float min_y() { return 15; } float max_y() { return 285; } };
inline fake_probe_t probe;

// ---- Malla bilineal 5x5 ------------------------------------------------------------------------------------------------------------
typedef float bed_mesh_t[5][5];
struct fake_bedlevel_t {
  bed_mesh_t z_values = {};
  xy_pos_t grid_spacing = { 0, 0 }, grid_start = { 0, 0 };
  int refreshes = 0;
  void set_grid(const xy_pos_t &sp, const xy_pos_t &st) { grid_spacing = sp; grid_start = st; }
  void refresh_bed_level() { ++refreshes; }
};
inline fake_bedlevel_t bedlevel;
inline bool g29_in_progress = false;
inline bool leveling_is_valid() { return bedlevel.grid_spacing.x > 0; }
inline void set_bed_leveling_enabled(bool on) { planner.leveling_active = on && leveling_is_valid(); }

// ---- EEPROM ----------------------------------------------------------------------------------------------------------------------------
struct fake_settings_t {
  bed_mesh_t z; xy_pos_t sp, st; bool has = false, broken = false; int saves = 0;
  bool save() { if (broken) return false; memcpy(z, bedlevel.z_values, sizeof z); sp = bedlevel.grid_spacing; st = bedlevel.grid_start; has = true; ++saves; return true; }
  bool validate() { return has && !broken; }
  bool load() { if (!validate()) return false; memcpy(bedlevel.z_values, z, sizeof z); bedlevel.set_grid(sp, st); return true; }
};
inline fake_settings_t settings;

// ---- Cola de G-code: inject() guarda las lineas; fake_run_gcode() las ejecuta ------------------------------------------------------
struct fake_queue_t { std::string pending; bool has_commands_queued() { return !pending.empty(); } void inject(const char *c) { pending = c; } };
inline fake_queue_t queue;
inline std::string fake_log;
inline float fake_min_native_z = 100;       // Z nativa mas baja alcanzada

inline void fake_run_line(const std::string &l) {
  if (l == "G90") return;
  if (l.rfind("G28", 0) == 0) { fake_homed = true; current_position = { 0, 0, 0 }; planner.leveling_active = false; return; }
  if (l.rfind("G1", 0) != 0) { printf("[fake] G-code no esperado: %s\n", l.c_str()); exit(2); }
  const char *s; float v;
  if ((s = strchr(l.c_str(), 'X')) && sscanf(s + 1, "%f", &v) == 1) current_position.x = v - home_offset.x;
  if ((s = strchr(l.c_str(), 'Y')) && sscanf(s + 1, "%f", &v) == 1) current_position.y = v - home_offset.y;
  if ((s = strchr(l.c_str(), 'Z')) && sscanf(s + 1, "%f", &v) == 1) {
    float n = v - home_offset.z;
    if (n < soft_endstop.min.z) n = soft_endstop.min.z;
    current_position.z = n;
    if (n < fake_min_native_z) fake_min_native_z = n;
  }
}
inline void fake_run_gcode() {
  std::string all = queue.pending; queue.pending.clear();
  size_t a = 0;
  while (a < all.size()) { size_t b = all.find('\n', a); if (b == std::string::npos) b = all.size(); const std::string l = all.substr(a, b - a); fake_log += l + "\n"; fake_run_line(l); a = b + 1; }
}

// ---- Interfaz -----------------------------------------------------------------------------------------------------------------------------
enum { IDLE, WORKING, PAUSING, PAUSED, REPRINTING, REPRINTED, RESUMING };
struct fake_uicfg_t { int print_state = IDLE; };
inline fake_uicfg_t uiCfg;
