#pragma once
// Boquilla y Marlin simulados. La posicion FISICA de la boquilla es la Z de maquina ordenada mas el babystep hecho (que no pasa
// por el planificador ni por los limites). G28 lleva la boquilla a la Z 0 del final de carrera y anula el babystep.
typedef float const_float_t;
enum AxisEnum { X_AXIS, Y_AXIS, Z_AXIS };
struct xyz_pos_t { float x, y, z; float &operator[](int i) { return i == 0 ? x : i == 1 ? y : z; } };
static xyz_pos_t current_position, home_offset, position_shift, workspace_offset;
static void update_workspace_offset(const AxisEnum a) { workspace_offset[a] = home_offset[a] + position_shift[a]; }
static bool homed = false;
static bool axis_was_homed(const AxisEnum) { return homed; }
static bool axes_should_home(const int) { return !homed; }
#define _BV(b) (1 << (b))
struct { bool _enabled = true; xyz_pos_t min = { 0, 0, 0 }, max = { 300, 300, 450 }; } soft_endstop;

static const float STEPS_Z = 791.74f;
struct Planner { struct { float axis_steps_per_mm[3] = { 160, 160, STEPS_Z }; } settings; float mm_per_step[3] = { 1 / 160.0f, 1 / 160.0f, 1 / STEPS_Z };
  bool blocks = false; bool has_blocks_queued() { return blocks; } } planner;
static bool job = false, job_paused = false;
static bool printJobOngoing() { return job; }
static bool printingIsPaused() { return job_paused; }

#define BS_AXIS_IND(A) 0
#define BS_TOTAL_IND(A) 0
static float baby_phys = 0;                 // mm de babystep Z aplicados fisicamente desde el ultimo G28
struct Babystep { int16_t steps[1] = { 0 }, axis_total[1] = { 0 }; int16_t accum = 0;
  void add_mm(const AxisEnum axis, const_float_t mm);
  void add_steps(const AxisEnum axis, const int16_t distance);
  void run() { baby_phys += steps[0] / STEPS_Z; steps[0] = 0; } } babystep;

static int saves = 0; static float eeprom_z = 0;
struct { bool save() { ++saves; eeprom_z = home_offset.z; return true; } } settings;

// ---- Pantalla -----------------------------------------------------------------------------------------------------------------------------
enum { MAIN_UI, BABYSTEP_UI, DIALOG_UI };
static int disp_state = MAIN_UI;
struct lv_obj_t { int mks_obj_id; };
typedef int lv_event_t;
#define LV_EVENT_RELEASED 1
static lv_obj_t the_screen;
static lv_obj_t *lv_screen_create(int s, const char *) { disp_state = s; return &the_screen; }
static void lv_obj_del(lv_obj_t *) {}
static void arq_screen_apply(lv_obj_t *) {}
static void add_to_group(lv_obj_t *) {}
static void remove_group() {}
static void arq_move_forget() {}
struct arq_move_model_t { int step; int32_t z_off_um; };
static int32_t shown_um;                    // lo que muestra la pantalla
static void arq_move_update(const arq_move_model_t *m) { shown_um = m->z_off_um; }
typedef void (*cb_t)(lv_obj_t *, lv_event_t);
static cb_t screen_cb;
static void arq_move_build(lv_obj_t *, cb_t cb, bool) { screen_cb = cb; }
enum { ARQ_MID_BACK = 1, ARQ_MID_S01, ARQ_MID_S1, ARQ_MID_S10, ARQ_MID_XN, ARQ_MID_XP, ARQ_MID_YN, ARQ_MID_YP, ARQ_MID_ZN, ARQ_MID_ZP };
void arq_baby_clear();
static void goto_previous_ui() { arq_baby_clear(); disp_state = MAIN_UI; }
#define PSTR(x) x
#define F(x) x
#define sprintf_P sprintf
static char *dtostrf(double v, int, int prec, char *o) { sprintf(o, "%.*f", prec, v); return o; }
struct { void process_subcommands_now(const char *g) { char ax; float v; if (sscanf(g, "M290 %c%f", &ax, &v) == 2 && ax == 'Z') { babystep.add_mm(Z_AXIS, v); babystep.run(); } } } gcode;
