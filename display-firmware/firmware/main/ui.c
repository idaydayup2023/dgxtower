// SparkESP32 UI: DGX Spark vitals on the board's screen.
// Three ring gauges (CPU / GPU with its clock / unified memory), a per-core heatmap,
// running/queued requests and combined temperature/power panels, and a liveness state
// that doubles as the Spark's missing power light. When the agent reports the GB10's stuck-clock state,
// the GPU ring says so. Every lv_* call here runs under display_lock().
//
// The board says how big the canvas is (BOARD_UI_W/H) and whether it's black and
// white (BOARD_DISPLAY_MONO); this file picks the matching layout and theme. A
// new screen size needs a layout below (docs/adding-a-device.md). A board whose
// rotations change the canvas's shape (the e-paper, wide or tall) has a layout for
// each, and the UI is rebuilt when the shape changes (ui_rebuild).

#include "ui.h"
#include "board.h"
#include "net.h"
#include "spark_data.h"
#include "panel_alarm.h"
#include "tower_fan.h"

#include <stdio.h>
#include <string.h>

#include "lvgl.h"

#ifndef BOARD_UI_RING_DETAILS
#define BOARD_UI_RING_DETAILS 1
#endif

// ---------------------------------------------------------------- layout

typedef struct {
    int w, h;                               // the canvas this layout is for
    int margin;                             // page side margin
    int title_y, title_w;                   // the Spark's name, top left
    const lv_font_t *title_font;
    int status_y, reason_y, dot;            // state + reason, top right; the dot's size
    int ring_r, ring_w;                     // three ring gauges
    int ring_cx[3], ring_cy[3];             // each one's center
    int ring_val_dy, ring_sub_dy;
    int ring_title_dy;                      // title's top, from the height of the arc's two ends
    const lv_font_t *ring_val_font;         // the big % in each ring
    const lv_font_t *ring_sub_font;         // the detail under it: "2405 MHz", "99/131G"
    const char *gpu_mhz_fmt;                // the GPU clock's format in that detail line
    int cores_y, cells_y, cells_h, cells_gap;   // the heatmap row
    int cells_width;                            // optional narrower row to leave room beside it
    int tile_x[2], tile_y[2], tile_w, tile_h;   // RUN/QUE and TEMP/POWER panels
    int thermal_tile_h, thermal_label_y;        // optional compact TEMP/POWER panel
    int tile_radius, tile_pad, tile_label_y, tile_value_y;
    int queue_value_dx;                         // half spacing around the RUN-QUE separator
    const lv_font_t *tile_label_font, *tile_value_font, *queue_value_font;
} layout_t;

#if BOARD_UI_W == 480 && BOARD_UI_H == 480        // the C6 AMOLED: square, roomy
static const layout_t LAYOUTS[] = {{
    .w = 480, .h = 480,
    .margin = 22, .title_y = 14, .title_w = 280, .title_font = &lv_font_montserrat_28,
    .status_y = 22, .reason_y = 46, .dot = 14,
    .ring_r = 58, .ring_w = 10, .ring_cx = {92, 240, 388}, .ring_cy = {150, 150, 150},
    .ring_val_dy = -6, .ring_sub_dy = 16, .ring_title_dy = 23, .ring_val_font = &lv_font_montserrat_28,
    .ring_sub_font = &lv_font_montserrat_14, .gpu_mhz_fmt = "%d MHz",
    .cores_y = 250, .cells_y = 276, .cells_h = 30, .cells_gap = 3,
    .tile_x = {16, 248}, .tile_y = {322, 322}, .tile_w = 216, .tile_h = 142,
    .tile_radius = 14, .tile_pad = 16, .tile_label_y = 14, .tile_value_y = -12,
    .queue_value_dx = 29,
    .tile_label_font = &lv_font_montserrat_16, .tile_value_font = &lv_font_montserrat_32,
}};
#elif BOARD_UI_W == 400 && BOARD_UI_H == 300      // 4.2" landscape (the S3 RLCD)
static const layout_t LAYOUTS[] = {{
    .w = 400, .h = 300,
    .margin = 14, .title_y = 8, .title_w = 220, .title_font = &lv_font_montserrat_28,
    .status_y = 12, .reason_y = 34, .dot = 12,
    .ring_r = 52, .ring_w = 7, .ring_cx = {72, 200, 328}, .ring_cy = {116, 116, 116},
    .ring_val_dy = -5, .ring_sub_dy = 14, .ring_title_dy = -7, .ring_val_font = &lv_font_montserrat_28,
    .ring_sub_font = &lv_font_montserrat_14, .gpu_mhz_fmt = "%d MHz",
    .cores_y = 182, .cells_y = 200, .cells_h = 22, .cells_gap = 2,
    .tile_x = {14, 206}, .tile_y = {230, 230}, .tile_w = 180, .tile_h = 62,
    .tile_radius = 8, .tile_pad = 10, .tile_label_y = 5, .tile_value_y = -4,
    .queue_value_dx = 25,
    .tile_label_font = &lv_font_montserrat_16, .tile_value_font = &lv_font_montserrat_28,
}};
#elif BOARD_UI_W == 320 && BOARD_UI_H == 240      // 2.8" landscape (the S3 TFT): tight
static const layout_t LAYOUTS[] = {{
    .w = 320, .h = 240,
    .margin = 10, .title_y = 8, .title_w = 170, .title_font = &lv_font_montserrat_24,
    .status_y = 8, .reason_y = 28, .dot = 10,
    .ring_r = 42, .ring_w = 6, .ring_cx = {56, 160, 264}, .ring_cy = {92, 92, 92},
    .ring_val_dy = -5, .ring_sub_dy = 12, .ring_title_dy = -4, .ring_val_font = &lv_font_montserrat_24,
    .ring_sub_font = &lv_font_montserrat_12, .gpu_mhz_fmt = "%dMHz",   // a 4-digit clock fits this small ring
    .cores_y = 152, .cells_y = 168, .cells_h = 14, .cells_gap = 1,
    .tile_x = {10, 164}, .tile_y = {186, 186}, .tile_w = 146, .tile_h = 52,
    .tile_radius = 8, .tile_pad = 8, .tile_label_y = 3, .tile_value_y = -2,
    .queue_value_dx = 25,
    .tile_label_font = &lv_font_montserrat_14, .tile_value_font = &lv_font_montserrat_28,
}};
#elif BOARD_UI_W == 172 && BOARD_UI_H == 320      // 1.47" strip (the S3 LCD-1.47): the tall strip case
static const layout_t LAYOUTS[] = {{
    .w = 172, .h = 320,
    .margin = 6, .title_y = 4, .title_w = 86, .title_font = &lv_font_montserrat_16,
    .status_y = 6, .reason_y = 26, .dot = 8,
    .ring_r = 26, .ring_w = 6, .ring_cx = {30, 86, 142}, .ring_cy = {78, 78, 78},
    .ring_val_dy = -5, .ring_sub_dy = 14, .ring_title_dy = -4, .ring_val_font = &lv_font_montserrat_16,
    .ring_sub_font = &lv_font_montserrat_12, .gpu_mhz_fmt = "%dMHz",
    .cores_y = 112, .cells_y = 128, .cells_h = 12, .cells_gap = 1,
    .tile_x = {6, 6}, .tile_y = {148, 248}, .tile_w = 160, .tile_h = 80,
    .thermal_tile_h = 64, .thermal_label_y = 8,
    .tile_radius = 8, .tile_pad = 8, .tile_label_y = 3, .tile_value_y = -2,
    .queue_value_dx = 37,
    .tile_label_font = &lv_font_montserrat_14, .tile_value_font = &lv_font_montserrat_28,
    .queue_value_font = &lv_font_montserrat_40,
}};                                                      // first-draft coordinates: M2 demoshot pass calibrates
#elif BOARD_UI_W == 792 && BOARD_UI_H == 272      // 5.79" e-paper (the Elecrow): wide, or tall
// "100%" in the rings' 36 px is 92 px wide and clears the arc by 5 px; a tile is as wide
// as "140.0 W" in 36 px (144) plus its padding.
static const layout_t LAYOUTS[] = {{
    // wide (rot cw): compact metric panels sit below the rings; cores remain along the bottom
    .w = 792, .h = 272,
    .margin = 16, .title_y = 6, .title_w = 440, .title_font = &lv_font_montserrat_28,
    .status_y = 10, .reason_y = 32, .dot = 12,
    .ring_r = 64, .ring_w = 9, .ring_cx = {80, 218, 356}, .ring_cy = {128, 128, 128},
    .ring_val_dy = -6, .ring_sub_dy = 24, .ring_title_dy = -6, .ring_val_font = &lv_font_montserrat_36,
    .ring_sub_font = &lv_font_montserrat_16, .gpu_mhz_fmt = "%d MHz",
    .cores_y = 204, .cells_y = 226, .cells_h = 34, .cells_gap = 4, .cells_width = 404,
    .tile_x = {432, 608}, .tile_y = {204, 204}, .tile_w = 168, .tile_h = 60,
    .tile_radius = 10, .tile_pad = 12, .tile_label_y = 4, .tile_value_y = -3,
    .queue_value_dx = 22,
    .tile_label_font = &lv_font_montserrat_16, .tile_value_font = &lv_font_montserrat_24,
}, {
    // tall (rot ccw): the board on its short end; the rings stacked, the tiles under the cores
    .w = 272, .h = 792,
    .margin = 16, .title_y = 12, .title_w = 240, .title_font = &lv_font_montserrat_28,
    .status_y = 56, .reason_y = 78, .dot = 12,
    .ring_r = 64, .ring_w = 9, .ring_cx = {136, 136, 136}, .ring_cy = {170, 314, 458},
    .ring_val_dy = -6, .ring_sub_dy = 24, .ring_title_dy = -6, .ring_val_font = &lv_font_montserrat_36,
    .ring_sub_font = &lv_font_montserrat_16, .gpu_mhz_fmt = "%d MHz",
    .cores_y = 534, .cells_y = 556, .cells_h = 40, .cells_gap = 2,
    .tile_x = {16, 16}, .tile_y = {610, 700}, .tile_w = 240, .tile_h = 82,
    .tile_radius = 10, .tile_pad = 12, .tile_label_y = 8, .tile_value_y = -8,
    .queue_value_dx = 31,
    .tile_label_font = &lv_font_montserrat_16, .tile_value_font = &lv_font_montserrat_36,
}};
#else
#error "no UI layout for this board's BOARD_UI_W x BOARD_UI_H: add one here (docs/adding-a-device.md)"
#endif

static const layout_t *L = &LAYOUTS[0];     // the one for the canvas's current shape (ui_init)

static const layout_t *layout_for(int w, int h)
{
    for (size_t i = 0; i < sizeof(LAYOUTS) / sizeof(LAYOUTS[0]); i++)
        if (LAYOUTS[i].w == w && LAYOUTS[i].h == h) return &LAYOUTS[i];
    return &LAYOUTS[0];
}

// ---------------------------------------------------------------- theme

#if BOARD_DISPLAY_MONO
// Black and white only: anything grey lands on one side or the other, so the
// mono theme says with shape what the color theme says with color.
#define C_BG     lv_color_hex(0xFFFFFF)
#define C_CARD   lv_color_hex(0xFFFFFF)
#define C_TRACK  lv_color_hex(0x000000)
#define C_GREEN  lv_color_hex(0x000000)
#define C_WHITE  lv_color_hex(0x000000)
#define C_DIM    lv_color_hex(0x000000)
#define C_AMBER  lv_color_hex(0x000000)
#define TRACK_W  2                          // a thin track; the value's arc is thick
#else
#define C_BG     lv_color_hex(0x0A0A0A)
#define C_CARD   lv_color_hex(0x161616)
#define C_TRACK  lv_color_hex(0x242424)
#define C_GREEN  lv_color_hex(0x76B900)     // NVIDIA green
#define C_WHITE  lv_color_hex(0xF2F2F2)
#define C_DIM    lv_color_hex(0x8A8A8A)
#define C_AMBER  lv_color_hex(0xF0A030)
#define C_RED    lv_color_hex(0xFF0000)     // full-intensity red for threshold values
#define TRACK_W  L->ring_w
#endif

typedef struct {
    lv_obj_t *arc;
    lv_obj_t *val;    // big % in the center
#if BOARD_UI_RING_DETAILS
    lv_obj_t *sub;    // small detail under the value ("99/131G", "2405 MHz")
#endif
    lv_obj_t *title;  // under the ring ("GPU")
} ring_t;

static lv_obj_t *s_scr, *s_name;
static lv_obj_t *s_dot, *s_livetext, *s_srctext;
static ring_t    s_cpu, s_gpu, s_mem;
static lv_obj_t *s_cells[SPARK_MAX_CORES];
#if BOARD_DISPLAY_MONO
static lv_obj_t *s_fills[SPARK_MAX_CORES];  // mono heatmap: each cell fills from the bottom
#endif
static int       s_ncells;
static lv_obj_t *s_run_val, *s_queue_val, *s_run_dash;
static lv_obj_t *s_temp_val, *s_pow_val;
static const char *s_shown_label, *s_shown_reason;   // the header at the last redraw
static uint32_t    s_shown_ms;
#ifdef BOARD_TOWER_PANEL_ALARM
static lv_obj_t *s_alarm_frame, *s_fan_line;
static panel_alarm_t s_alarm;
static lv_timer_t *s_alarm_timer;
static void draw_panel_alarm(lv_timer_t *timer)
{
    (void)timer;
    if (!s_alarm_frame) return;
    bool active=s_alarm.level!=PANEL_NORMAL;
    lv_obj_set_hidden(s_alarm_frame,!active);
    if (!active) return;
    uint32_t now=spark_now_ms();
    bool bright=panel_alarm_bright(&s_alarm,now);
    lv_color_t color=s_alarm.level==PANEL_WARNING?C_AMBER:
        bright?C_RED:lv_color_hex(0x8A1414);
    lv_obj_set_style_border_color(s_alarm_frame,color,0);
    lv_obj_set_style_bg_color(s_alarm_frame,C_RED,0);
    lv_obj_set_style_bg_opa(s_alarm_frame,panel_alarm_flash(&s_alarm,now)?LV_OPA_20:LV_OPA_TRANSP,0);
    lv_obj_set_style_text_color(s_livetext,color,0);
}
#endif

#if !BOARD_DISPLAY_MONO
// 0..100 load -> green (idle) -> yellow -> red (pinned)
static lv_color_t heat_color(int pct)
{
    if (pct < 55) return lv_color_make(0x40 + pct * (0xE0 - 0x40) / 55, 0xB9, 0x10);
    return lv_color_make(0xE0 + (pct - 55) * (0xFF - 0xE0) / 45,
                         0xB9 - (pct - 55) * (0xB9 - 0x30) / 45, 0x10);
}
#endif

static lv_obj_t *mklabel(lv_obj_t *p, const lv_font_t *f, lv_color_t c, const char *t)
{
    lv_obj_t *l = lv_label_create(p);
    lv_obj_set_style_text_font(l, f, 0);
    lv_obj_set_style_text_color(l, c, 0);
    lv_label_set_text(l, t);
    return l;
}

// ring gauge i, centered at the layout's (cx,cy) with radius r, titled below
static void make_ring(ring_t *rg, int i, const char *title)
{
    int cx = L->ring_cx[i], cy = L->ring_cy[i], r = L->ring_r;
    lv_obj_t *arc = lv_arc_create(s_scr);
    lv_obj_set_size(arc, r * 2, r * 2);
    lv_obj_set_pos(arc, cx - r, cy - r);
    lv_arc_set_rotation(arc, 135);
    lv_arc_set_bg_angles(arc, 0, 270);
    lv_arc_set_range(arc, 0, 100);
    lv_arc_set_value(arc, 0);
    lv_obj_remove_style(arc, NULL, LV_PART_KNOB);
    lv_obj_set_clickable(arc, false);
    lv_obj_set_scrollable(arc, false);             // its labels (below) must never scroll it
    lv_obj_set_style_arc_width(arc, TRACK_W, LV_PART_MAIN);
    lv_obj_set_style_arc_color(arc, C_TRACK, LV_PART_MAIN);
    lv_obj_set_style_arc_width(arc, L->ring_w, LV_PART_INDICATOR);
    lv_obj_set_style_arc_color(arc, C_GREEN, LV_PART_INDICATOR);
    rg->arc = arc;

    // children of the arc, aligned once: LVGL re-centres them when the text changes
    rg->val = mklabel(arc, L->ring_val_font, C_WHITE, "--");
    lv_obj_align(rg->val, LV_ALIGN_CENTER, 0, L->ring_val_dy);
#if BOARD_UI_RING_DETAILS
    rg->sub = mklabel(arc, L->ring_sub_font, C_DIM, "");
    lv_obj_align(rg->sub, LV_ALIGN_CENTER, 0, L->ring_sub_dy);
#endif

    // In the gap at the bottom of the arc: its two ends sit r*sin(45) below the
    // center. TOP_MID centers on the screen; offset by (cx - middle) for this ring.
    lv_obj_t *t = mklabel(s_scr, &lv_font_montserrat_16, C_DIM, title);
    lv_obj_align(t, LV_ALIGN_TOP_MID, cx - L->w / 2, cy + r * 707 / 1000 + L->ring_title_dy);
    rg->title = t;
}

#if BOARD_DISPLAY_MONO
// White on black instead of black on white: the mono theme's way of saying "look here".
static void set_inverted(lv_obj_t *label, bool on, lv_color_t normal)
{
    lv_obj_set_style_bg_color(label, C_TRACK, 0);
    lv_obj_set_style_bg_opa(label, on ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
    lv_obj_set_style_pad_hor(label, on ? 3 : 0, 0);
    lv_obj_set_style_text_color(label, on ? C_BG : normal, 0);
}
#endif

// The GB10 stuck-clock state (the agent's verdict, docs/troubleshooting.md). The header's
// second line says so; the GPU ring's arc, clock and title turn amber, or on a
// black-and-white screen the warning and the GPU title are inverted. Nothing moves, so
// nothing can run into a ring.
static int s_warning_shown = -1;                   // skip the restyle when nothing changed

static void set_gpu_warning(bool on)
{
    if (s_warning_shown == on) return;
    s_warning_shown = on;
#if BOARD_DISPLAY_MONO
    set_inverted(s_gpu.title, on, C_DIM);
    set_inverted(s_srctext, on, C_DIM);
#else
    lv_obj_set_style_text_color(s_gpu.title, on ? C_AMBER : C_DIM, 0);
#if BOARD_UI_RING_DETAILS
    lv_obj_set_style_text_color(s_gpu.sub, on ? C_AMBER : C_DIM, 0);
#endif
    lv_obj_set_style_text_color(s_srctext, on ? C_AMBER : C_DIM, 0);
#endif
}

// Readout panel i: the title and value labels are positioned by ui_init().
static lv_obj_t *make_panel(int i, const char *label)
{
    lv_obj_t *card = lv_obj_create(s_scr);
    lv_obj_remove_style_all(card);
    lv_obj_set_pos(card, L->tile_x[i], L->tile_y[i]);
    int h = (i == 1 && L->thermal_tile_h > 0) ? L->thermal_tile_h : L->tile_h;
    int label_y = (i == 1 && L->thermal_tile_h > 0) ? L->thermal_label_y : L->tile_label_y;
    lv_obj_set_size(card, L->tile_w, h);
    lv_obj_set_style_bg_color(card, C_CARD, 0);
    lv_obj_set_style_bg_opa(card, LV_OPA_COVER, 0);
    lv_obj_set_style_radius(card, L->tile_radius, 0);
#if BOARD_DISPLAY_MONO
    lv_obj_set_style_border_width(card, 2, 0);     // white on white: the outline is the card
    lv_obj_set_style_border_color(card, C_TRACK, 0);
#endif
    lv_obj_set_scrollable(card, false);

    lv_obj_t *l = mklabel(card, L->tile_label_font, C_DIM, label);
    lv_obj_align(l, LV_ALIGN_TOP_LEFT, L->tile_pad, label_y);
    return card;
}

// Title precedence: the saved name, else the Spark's hostname from the feed,
// else a generic label until the first sample arrives.
static char s_saved_name[UI_TITLE_MAX + 1];

static void refresh_title(void)
{
    const char *t = s_saved_name[0] ? s_saved_name : g_spark.host[0] ? g_spark.host : "DGX Spark";
    if (strcmp(lv_label_get_text(s_name), t) != 0) lv_label_set_text(s_name, t);
}

void ui_set_name(const char *name)
{
    strlcpy(s_saved_name, name ? name : "", sizeof(s_saved_name));
    refresh_title();
}

void ui_init(const char *name)
{
    lv_display_t *d = lv_display_get_default();
    L = layout_for(lv_display_get_horizontal_resolution(d), lv_display_get_vertical_resolution(d));
    const lv_font_t *queue_font = L->queue_value_font ? L->queue_value_font : L->tile_value_font;
    s_scr = lv_screen_active();
    lv_obj_set_style_bg_color(s_scr, C_BG, 0);
    lv_obj_set_style_bg_opa(s_scr, LV_OPA_COVER, 0);
    lv_obj_set_scrollable(s_scr, false);

    // header: title (dot-truncated so it can't run into the status) + liveness
    s_name = mklabel(s_scr, L->title_font, C_WHITE, "");
    lv_label_set_long_mode(s_name, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_width(s_name, L->title_w);
    // one line tall: without a height, DOTS wraps a long name ("dgx-spark-lab-bench-07",
    // "Lab Spark Upstairs Bench") onto more lines, down into the rings, instead of cutting it
    lv_obj_set_height(s_name, lv_font_get_line_height(L->title_font));
    lv_obj_set_pos(s_name, L->margin, L->title_y);
    ui_set_name(name);

    s_dot = lv_obj_create(s_scr);
    lv_obj_remove_style_all(s_dot);
    lv_obj_set_size(s_dot, L->dot, L->dot);
    lv_obj_set_style_radius(s_dot, L->dot / 2, 0);
    lv_obj_set_style_bg_opa(s_dot, LV_OPA_COVER, 0);
#if BOARD_DISPLAY_MONO
    lv_obj_set_style_border_width(s_dot, 2, 0);    // hollow unless ONLINE (see ui_update)
    lv_obj_set_style_border_color(s_dot, C_TRACK, 0);
#endif
    s_livetext = mklabel(s_scr, &lv_font_montserrat_16, C_DIM, "WAITING");
    lv_obj_align(s_livetext, LV_ALIGN_TOP_RIGHT, -L->margin, L->status_y);
    s_srctext = mklabel(s_scr, &lv_font_montserrat_14, C_DIM, "");
    lv_obj_align(s_srctext, LV_ALIGN_TOP_RIGHT, -L->margin, L->reason_y);

    make_ring(&s_cpu, 0, "CPU");
    make_ring(&s_gpu, 1, "GPU");
    make_ring(&s_mem, 2, "MEM");

    lv_obj_t *ch = mklabel(s_scr, &lv_font_montserrat_14, C_DIM, "CPU CORES");
    lv_obj_set_pos(ch, L->margin, L->cores_y);
    for (int i = 0; i < SPARK_MAX_CORES; i++) {
        lv_obj_t *c = lv_obj_create(s_scr);
        lv_obj_remove_style_all(c);
        lv_obj_set_style_radius(c, 3, 0);
        lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
#if !BOARD_DISPLAY_MONO
        lv_obj_set_style_bg_color(c, C_TRACK, 0);
#else
        lv_obj_set_style_bg_color(c, C_BG, 0);     // an outlined cell that fills with load
        lv_obj_set_style_border_width(c, 1, 0);
        lv_obj_set_style_border_color(c, C_TRACK, 0);
        lv_obj_t *f = lv_obj_create(c);
        lv_obj_remove_style_all(f);
        lv_obj_set_style_bg_color(f, C_TRACK, 0);
        lv_obj_set_style_bg_opa(f, LV_OPA_COVER, 0);
        lv_obj_set_width(f, lv_pct(100));
        lv_obj_set_height(f, 0);
        lv_obj_align(f, LV_ALIGN_BOTTOM_MID, 0, 0);
        s_fills[i] = f;
#endif
        lv_obj_set_hidden(c, true);
        s_cells[i] = c;
    }

    lv_obj_t *queue_panel = make_panel(0, "RUN/QUE");
    s_run_val = mklabel(queue_panel, queue_font, C_WHITE, "--");
    lv_obj_align(s_run_val, LV_ALIGN_BOTTOM_MID, -L->queue_value_dx, L->tile_value_y);
    s_run_dash = mklabel(queue_panel, queue_font, C_WHITE, "-");
    lv_obj_align(s_run_dash, LV_ALIGN_BOTTOM_MID, 0, L->tile_value_y);
    s_queue_val = mklabel(queue_panel, queue_font, C_WHITE, "--");
    lv_obj_align(s_queue_val, LV_ALIGN_BOTTOM_MID, L->queue_value_dx, L->tile_value_y);

    lv_obj_t *thermal_panel = make_panel(1, "TEMP/POWER");
    s_temp_val = mklabel(thermal_panel, L->tile_value_font, C_WHITE, "--");
    lv_obj_align(s_temp_val, LV_ALIGN_BOTTOM_LEFT, L->tile_pad, L->tile_value_y);
    s_pow_val = mklabel(thermal_panel, L->tile_value_font, C_WHITE, "--");
    lv_obj_align(s_pow_val, LV_ALIGN_BOTTOM_RIGHT, -L->tile_pad, L->tile_value_y);
#ifdef BOARD_TOWER_PANEL_ALARM
    s_fan_line=mklabel(s_scr,&lv_font_montserrat_14,C_DIM,"FAN CMD 100%");
    lv_obj_align(s_fan_line,LV_ALIGN_TOP_MID,0,230);
    s_alarm_frame=lv_obj_create(s_scr);
    lv_obj_remove_style_all(s_alarm_frame);
    lv_obj_set_pos(s_alarm_frame,2,2);
    lv_obj_set_size(s_alarm_frame,L->w-4,L->h-4);
    lv_obj_set_style_radius(s_alarm_frame,22,0);
    lv_obj_set_style_border_width(s_alarm_frame,4,0);
    lv_obj_set_scrollable(s_alarm_frame,false);
    lv_obj_set_clickable(s_alarm_frame,false);
    lv_obj_set_hidden(s_alarm_frame,true);
    if (!s_alarm_timer) s_alarm_timer=lv_timer_create(draw_panel_alarm,250,NULL);
#endif
}

// one row across the width, inside the page margins
static void layout_cells(int n)
{
    const int x0 = L->margin;
    const int right = L->cells_width ? x0 + L->cells_width : L->w - L->margin;
    int w = n ? (right - x0 - L->cells_gap * (n - 1)) / n : 0;   // n <= 32 keeps w >= 8
    for (int i = 0; i < SPARK_MAX_CORES; i++) {
        bool show = i < n;
        if (show) {
            lv_obj_set_size(s_cells[i], w, L->cells_h);
            lv_obj_set_pos(s_cells[i], x0 + i * (w + L->cells_gap), L->cells_y);
        }
        lv_obj_set_hidden(s_cells[i], !show);
    }
    s_ncells = n;
}

static void set_ring(ring_t *rg, int32_t pct, bool fresh)
{
    char buf[16];
    bool known = pct != SPARK_UNKNOWN;
    lv_arc_set_value(rg->arc, known ? pct : 0);
    if (known) snprintf(buf, sizeof(buf), "%d%%", (int)pct);
    lv_label_set_text(rg->val, known ? buf : "--");
#if BOARD_DISPLAY_MONO
    lv_obj_set_style_arc_width(rg->arc, fresh ? L->ring_w : TRACK_W, LV_PART_INDICATOR);   // stale: thin
#else
    lv_obj_set_style_arc_color(rg->arc, fresh ? C_GREEN : C_TRACK, LV_PART_INDICATOR);
#endif
}

status_t ui_status(void)
{
    link_t link = net_link();
    status_in_t in = {
        .fresh = spark_age_ms() < SPARK_STALE_MS,
        .ever_fed = g_spark.valid,
        .source = g_spark.source,
        .wifi_configured = net_wifi_configured(),
        .url_configured = net_url_configured(),
        .link = link.state,
        .problem = link_problem(&link),
        .feed = net_feed(),
    };
    return status_of(&in);
}

// A slow screen (e-paper) takes new readings at most this often, from its
// board_config.h; a change in what the header says still goes out at once
// (status_redraw_due). 0: every update redraws.
#ifndef BOARD_UI_MIN_REFRESH_MS
#define BOARD_UI_MIN_REFRESH_MS 0
#endif


static void update(bool now)
{
    char buf[32];
    status_t st = ui_status();                     // the header's state + reason (status.c)
    bool fresh = st.screen == SCREEN_ONLINE;
    bool stuck = fresh && g_spark.gpu_stuck == 1;  // stale data says nothing about now
    const char *reason = stuck ? "CLOCK STUCK" : st.reason;
    uint32_t t = spark_now_ms();
    if (!now && !status_redraw_due(s_shown_label, s_shown_reason, st.label, reason, t - s_shown_ms,
                                   BOARD_UI_MIN_REFRESH_MS))
        return;
    s_shown_label = st.label;
    s_shown_reason = reason;
    s_shown_ms = t;
    // The power light rides this exact redraw: light and screen can't disagree (A21).
    // The ONLINE feed's USB/WI-FI split lives in status_of()'s reason string.
#ifdef BOARD_HAS_POWER_LIGHT
    led_state_t led_state = st.screen == SCREEN_ONLINE
                          ? (strcmp(st.reason, "via WI-FI") == 0 ? LED_ONLINE_WIFI : LED_ONLINE_USB)
                          : st.screen == SCREEN_OFFLINE ? LED_OFFLINE
                          : st.screen == SCREEN_NO_WIFI ? LED_NO_WIFI
                          : st.screen == SCREEN_SET_HOST ? LED_SET_HOST
                                                         : LED_WAITING;
    bool threshold_alert = fresh &&
        ((g_spark.requests_waiting != SPARK_UNKNOWN && g_spark.requests_waiting > 5) ||
         (g_spark.temp_c != SPARK_UNKNOWN && g_spark.temp_c > 80));
    if (threshold_alert) led_state = LED_ALERT;
    board_led_set(led_state, stuck);
#endif
    lv_color_t col = fresh ? C_GREEN : st.screen == SCREEN_WAITING ? C_DIM : C_AMBER;

    refresh_title();
    lv_label_set_text(s_livetext, st.label);
    lv_obj_set_style_text_color(s_livetext, col, 0);
#if BOARD_DISPLAY_MONO
    lv_obj_set_style_bg_color(s_dot, fresh ? C_TRACK : C_BG, 0);   // filled = ONLINE
#else
    lv_obj_set_style_bg_color(s_dot, col, 0);
#endif
    lv_obj_align_to(s_dot, s_livetext, LV_ALIGN_OUT_LEFT_MID, -10, 0);   // after the text's new width
    lv_label_set_text(s_srctext, reason);
    set_gpu_warning(stuck);
#ifdef BOARD_TOWER_PANEL_ALARM
    panel_level_t level=panel_classify(fresh,g_spark.valid,
        st.screen!=SCREEN_WAITING,g_spark.temp_c,g_spark.requests_waiting,stuck,tower_fan_fault());
    if(!net_tower_target_valid()&&level==PANEL_NORMAL)level=PANEL_WARNING;
    panel_alarm_set(&s_alarm,level,t);
    if (level != PANEL_NORMAL) {
        lv_label_set_text(s_livetext,level==PANEL_CRITICAL?"ALERT":"WARN");
        const char *alarm_reason=st.reason;
        if (tower_fan_fault()) alarm_reason="FAN CTRL ERR";
        else if (!fresh) alarm_reason=st.screen==SCREEN_NO_WIFI?"NO WI-FI":
            st.screen==SCREEN_SET_HOST?"SET HOST":"FEED OFFLINE";
        else if (!net_tower_target_valid()) alarm_reason="SET SPARK IP";
        else if (stuck && g_spark.temp_c>80) alarm_reason="HOT + GPU";
        else if (stuck) alarm_reason="CLOCK STUCK";
        else if (g_spark.temp_c<=0 || g_spark.temp_c>150) alarm_reason="TEMP UNKNOWN";
        else if (g_spark.temp_c>80) alarm_reason="TEMP HIGH";
        else if (g_spark.temp_c>=75) alarm_reason="TEMP WARN";
        else if (g_spark.requests_waiting>5) alarm_reason="QUEUE HIGH";
        lv_label_set_text(s_srctext,alarm_reason);
        lv_obj_set_style_text_color(s_srctext,level==PANEL_CRITICAL?C_RED:C_AMBER,0);
        lv_obj_align_to(s_dot,s_livetext,LV_ALIGN_OUT_LEFT_MID,-10,0);
    } else lv_obj_set_style_text_color(s_srctext,C_DIM,0);
    snprintf(buf,sizeof(buf),"FAN CMD %u%%",tower_fan_percent());
    lv_label_set_text(s_fan_line,buf);
    lv_obj_set_style_text_color(s_fan_line,tower_fan_fault()?C_RED:
        (!fresh||g_spark.synthetic||g_spark.temp_c<=0)?C_AMBER:C_DIM,0);
    draw_panel_alarm(NULL);
#endif

    // fields are SPARK_UNKNOWN until the first sample, so no per-field `valid` checks
    set_ring(&s_cpu, g_spark.cpu, fresh);
    set_ring(&s_gpu, g_spark.gpu, fresh);
    set_ring(&s_mem, spark_mem_pct(), fresh);

#if BOARD_UI_RING_DETAILS
    // The GPU's clock under its %; nothing from an agent that doesn't send it (protocol v1).
    if (g_spark.gpu_mhz != SPARK_UNKNOWN) {
        snprintf(buf, sizeof(buf), L->gpu_mhz_fmt, (int)g_spark.gpu_mhz);
        lv_label_set_text(s_gpu.sub, buf);
    } else {
        lv_label_set_text(s_gpu.sub, "");
    }
#if !BOARD_DISPLAY_MONO
    if (stuck) lv_obj_set_style_arc_color(s_gpu.arc, C_AMBER, LV_PART_INDICATOR);
#endif
    if (spark_mem_pct() != SPARK_UNKNOWN) {
        // decimal GB, rounded — matches NVIDIA's dashboard ("99 GB of 131 GB")
        snprintf(buf, sizeof(buf), "%ld/%ldG", (long)((g_spark.mem_used_mb + 500LL) / 1000),
                 (long)((g_spark.mem_total_mb + 500LL) / 1000));
        lv_label_set_text(s_mem.sub, buf);
    } else {
        lv_label_set_text(s_mem.sub, "");
    }
#endif

    if (g_spark.ncores != s_ncells) layout_cells(g_spark.ncores);
    for (int i = 0; i < s_ncells; i++) {
#if BOARD_DISPLAY_MONO
        int inner = L->cells_h - 2;                 // inside the 1 px outline
        lv_obj_set_height(s_fills[i], fresh ? inner * g_spark.cores[i] / 100 : 0);
#else
        lv_obj_set_style_bg_color(s_cells[i], fresh ? heat_color(g_spark.cores[i]) : C_TRACK, 0);
#endif
    }

    if (g_spark.requests_running != SPARK_UNKNOWN)
        snprintf(buf, sizeof(buf), "%02ld", (long)g_spark.requests_running);
    else
        strlcpy(buf, "--", sizeof(buf));
    lv_label_set_text(s_run_val, buf);

    if (g_spark.requests_waiting != SPARK_UNKNOWN)
        snprintf(buf, sizeof(buf), "%02ld", (long)g_spark.requests_waiting);
    else
        strlcpy(buf, "--", sizeof(buf));
    lv_label_set_text(s_queue_val, buf);

    if (g_spark.temp_c != SPARK_UNKNOWN)
        snprintf(buf, sizeof(buf), "%ld\xC2\xB0", (long)g_spark.temp_c);  // integer Celsius
    else
        strlcpy(buf, "--", sizeof(buf));
    lv_label_set_text(s_temp_val, buf);

    if (g_spark.power_dw != SPARK_UNKNOWN)
        snprintf(buf, sizeof(buf), "%ldW", (long)((g_spark.power_dw + 5) / 10)); // rounded integer W
    else
        strlcpy(buf, "--", sizeof(buf));
    lv_label_set_text(s_pow_val, buf);

#if BOARD_DISPLAY_MONO
    set_inverted(s_queue_val, g_spark.requests_waiting > 5, C_WHITE);
    set_inverted(s_temp_val, g_spark.temp_c > 80, C_WHITE);
#else
    lv_obj_set_style_text_color(s_queue_val,
        fresh&&g_spark.requests_waiting > 5 ? C_AMBER : C_WHITE, 0);
    lv_obj_set_style_text_color(s_temp_val,
        fresh&&g_spark.temp_c > 80 ? C_RED : (fresh&&g_spark.temp_c>=75?C_AMBER:C_WHITE), 0);
#endif
}

void ui_update(void) { update(false); }
void ui_update_now(void) { update(true); }

void ui_rebuild(void)
{
    char name[UI_TITLE_MAX + 1];
    strlcpy(name, s_saved_name, sizeof(name));     // ui_init copies it back
#ifdef BOARD_TOWER_PANEL_ALARM
    s_alarm_frame=NULL;
#endif
    lv_obj_clean(lv_screen_active());
    s_ncells = 0;
    s_warning_shown = -1;
    s_shown_label = s_shown_reason = NULL;
    ui_init(name);
    ui_update_now();
}
