/* The mixer screen, 1024 x 600: a bar with the output picker on top, the master strip on the left and one strip per
 * app on the right (scrolls sideways past six). Every strip has a name, a level, a slider and a mute key. */
#include <stdio.h>
#include <string.h>
#include "esp_timer.h"
#include "lvgl.h"
#include "ui.h"

#define MAX_APPS 12
#define MAX_OUTS 8
#define ID_LEN 128
#define SEND_EVERY_US (40 * 1000)  /* while dragging, at most 25 updates a second */
#define HOLD_US (600 * 1000)       /* after a touch, the PC's echo may be older than the finger */

#define COLOR_BG 0x111317
#define COLOR_STRIP 0x1C2026
#define COLOR_TRACK 0x2C323A
#define COLOR_TEXT 0xE8EAED
#define COLOR_DIM 0x8A9099
#define COLOR_MASTER 0x4CAF50
#define COLOR_APP 0x42A5F5
#define COLOR_MUTE 0xE53935

typedef struct {
    char id[ID_LEN];
    lv_obj_t *box, *name, *pct, *slider, *mute;
    lv_color_t accent;
    bool muted;
    int64_t hold_until, last_send;
} strip_t;

static strip_t s_master;
static strip_t s_apps[MAX_APPS];
static int s_app_count;
static lv_obj_t *s_apps_row, *s_empty, *s_out_btn, *s_out_label, *s_status, *s_picker;
static struct {
    char id[ID_LEN];
    char name[48];
    bool def;
} s_outs[MAX_OUTS];
static int s_out_count;

static bool safe_id(const char *id)
{
    return id[0] && !strpbrk(id, "\"\\");
}

static void send_volume(strip_t *s, int vol)
{
    char line[ID_LEN + 48];
    snprintf(line, sizeof(line), "{\"t\":\"vol\",\"id\":\"%s\",\"vol\":%d}", s->id, vol);
    link_send(line);
    s->last_send = esp_timer_get_time();
}

static void show_mute(strip_t *s, bool muted)
{
    s->muted = muted;
    lv_obj_set_style_bg_color(s->mute, lv_color_hex(muted ? COLOR_MUTE : COLOR_TRACK), 0);
    lv_label_set_text(lv_obj_get_child(s->mute, 0), muted ? LV_SYMBOL_MUTE "  Muted" : LV_SYMBOL_VOLUME_MAX);
    lv_obj_set_style_bg_color(s->slider, muted ? lv_color_hex(COLOR_DIM) : s->accent, LV_PART_INDICATOR);
}

static void show_level(strip_t *s, int vol)
{
    lv_label_set_text_fmt(s->pct, "%d%%", vol);
}

static void slider_cb(lv_event_t *e)
{
    strip_t *s = lv_event_get_user_data(e);
    int vol = lv_slider_get_value(s->slider);
    int64_t now = esp_timer_get_time();
    show_level(s, vol);
    s->hold_until = now + HOLD_US;
    if (lv_event_get_code(e) == LV_EVENT_RELEASED || now - s->last_send >= SEND_EVERY_US) send_volume(s, vol);
}

static void mute_cb(lv_event_t *e)
{
    strip_t *s = lv_event_get_user_data(e);
    char line[ID_LEN + 48];
    show_mute(s, !s->muted);
    s->hold_until = esp_timer_get_time() + HOLD_US;
    snprintf(line, sizeof(line), "{\"t\":\"mute\",\"id\":\"%s\",\"mute\":%s}", s->id, s->muted ? "true" : "false");
    link_send(line);
}

static void make_strip(strip_t *s, lv_obj_t *parent, int width, uint32_t accent, const char *name)
{
    s->accent = lv_color_hex(accent);
    s->box = lv_obj_create(parent);
    lv_obj_set_size(s->box, width, LV_PCT(100));
    lv_obj_set_style_bg_color(s->box, lv_color_hex(COLOR_STRIP), 0);
    lv_obj_set_style_border_width(s->box, 0, 0);
    lv_obj_set_style_radius(s->box, 16, 0);
    lv_obj_set_style_pad_all(s->box, 10, 0);
    lv_obj_set_style_pad_row(s->box, 8, 0);
    lv_obj_set_flex_flow(s->box, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s->box, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    lv_obj_set_scrollable(s->box, false);
    lv_obj_set_scroll_on_focus(s->box, true);

    s->name = lv_label_create(s->box);
    lv_obj_set_width(s->name, LV_PCT(100));
    lv_label_set_long_mode(s->name, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(s->name, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(s->name, &lv_font_montserrat_20, 0);
    lv_obj_set_style_text_color(s->name, lv_color_hex(COLOR_TEXT), 0);
    lv_label_set_text(s->name, name);

    s->pct = lv_label_create(s->box);
    lv_obj_set_style_text_font(s->pct, &lv_font_montserrat_28, 0);
    lv_obj_set_style_text_color(s->pct, s->accent, 0);
    lv_label_set_text(s->pct, "--");

    s->slider = lv_slider_create(s->box);
    lv_obj_set_width(s->slider, 36);
    lv_obj_set_flex_grow(s->slider, 1);
    lv_slider_set_range(s->slider, 0, 100);
    lv_obj_set_style_margin_top(s->slider, 14, 0);
    lv_obj_set_style_margin_bottom(s->slider, 14, 0);
    lv_obj_set_style_bg_color(s->slider, lv_color_hex(COLOR_TRACK), LV_PART_MAIN);
    lv_obj_set_style_bg_color(s->slider, s->accent, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s->slider, lv_color_hex(COLOR_TEXT), LV_PART_KNOB);
    lv_obj_set_style_pad_all(s->slider, 10, LV_PART_KNOB);
    lv_obj_set_ext_click_area(s->slider, 30);
    lv_obj_add_event_cb(s->slider, slider_cb, LV_EVENT_VALUE_CHANGED, s);
    lv_obj_add_event_cb(s->slider, slider_cb, LV_EVENT_RELEASED, s);

    s->mute = lv_button_create(s->box);
    lv_obj_set_size(s->mute, LV_PCT(100), 56);
    lv_obj_set_style_radius(s->mute, 12, 0);
    lv_obj_set_style_shadow_width(s->mute, 0, 0);
    lv_obj_t *label = lv_label_create(s->mute);
    lv_obj_set_style_text_font(label, &lv_font_montserrat_20, 0);
    lv_obj_center(label);
    lv_obj_add_event_cb(s->mute, mute_cb, LV_EVENT_CLICKED, s);
    show_mute(s, false);
}

static void update_strip(strip_t *s, const cJSON *data)
{
    if (esp_timer_get_time() < s->hold_until || lv_obj_has_state(s->slider, LV_STATE_PRESSED)) return;
    const cJSON *vol = cJSON_GetObjectItem(data, "vol");
    if (cJSON_IsNumber(vol)) {
        lv_slider_set_value(s->slider, vol->valueint, LV_ANIM_OFF);
        show_level(s, vol->valueint);
    }
    show_mute(s, cJSON_IsTrue(cJSON_GetObjectItem(data, "mute")));
}

/* ---------------------------------------------------------------- output picker */

static void picker_close(void)
{
    if (s_picker) lv_obj_delete_async(s_picker);  /* called from its own buttons' events */
    s_picker = NULL;
}

static void picker_backdrop_cb(lv_event_t *e)
{
    if (lv_event_get_target(e) == lv_event_get_current_target(e)) picker_close();
}

static void picker_choose_cb(lv_event_t *e)
{
    int index = (int)(intptr_t)lv_event_get_user_data(e);
    if (index < s_out_count) {
        char line[ID_LEN + 32];
        snprintf(line, sizeof(line), "{\"t\":\"out\",\"id\":\"%s\"}", s_outs[index].id);
        link_send(line);
        lv_label_set_text_fmt(s_out_label, LV_SYMBOL_AUDIO "  %s  " LV_SYMBOL_DOWN, s_outs[index].name);
    }
    picker_close();
}

static void picker_open_cb(lv_event_t *e)
{
    if (s_picker || !s_out_count) return;
    s_picker = lv_obj_create(lv_layer_top());
    lv_obj_set_size(s_picker, LV_PCT(100), LV_PCT(100));
    lv_obj_set_style_bg_color(s_picker, lv_color_black(), 0);
    lv_obj_set_style_bg_opa(s_picker, LV_OPA_60, 0);
    lv_obj_set_style_border_width(s_picker, 0, 0);
    lv_obj_set_style_radius(s_picker, 0, 0);
    lv_obj_add_event_cb(s_picker, picker_backdrop_cb, LV_EVENT_CLICKED, NULL);

    lv_obj_t *list = lv_obj_create(s_picker);
    lv_obj_set_size(list, 600, LV_SIZE_CONTENT);
    lv_obj_set_style_max_height(list, 520, 0);
    lv_obj_align(list, LV_ALIGN_TOP_MID, 0, 50);
    lv_obj_set_style_bg_color(list, lv_color_hex(COLOR_STRIP), 0);
    lv_obj_set_style_border_width(list, 0, 0);
    lv_obj_set_style_radius(list, 16, 0);
    lv_obj_set_style_pad_all(list, 12, 0);
    lv_obj_set_style_pad_row(list, 10, 0);
    lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);

    for (int i = 0; i < s_out_count; ++i) {
        lv_obj_t *button = lv_button_create(list);
        lv_obj_set_size(button, LV_PCT(100), 72);
        lv_obj_set_style_radius(button, 12, 0);
        lv_obj_set_style_shadow_width(button, 0, 0);
        lv_obj_set_style_bg_color(button, lv_color_hex(s_outs[i].def ? COLOR_MASTER : COLOR_TRACK), 0);
        lv_obj_t *label = lv_label_create(button);
        lv_obj_set_width(label, LV_PCT(100));
        lv_label_set_long_mode(label, LV_LABEL_LONG_MODE_DOTS);
        lv_obj_set_style_text_font(label, &lv_font_montserrat_24, 0);
        lv_label_set_text_fmt(label, "%s%s", s_outs[i].def ? LV_SYMBOL_OK "  " : "", s_outs[i].name);
        lv_obj_center(label);
        lv_obj_add_event_cb(button, picker_choose_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    }
}

/* ---------------------------------------------------------------- state from the PC */

static void rebuild_apps(const cJSON *apps)
{
    for (int i = 0; i < s_app_count; ++i) lv_obj_delete(s_apps[i].box);
    s_app_count = 0;
    const cJSON *app;
    cJSON_ArrayForEach(app, apps) {
        const cJSON *id = cJSON_GetObjectItem(app, "id"), *name = cJSON_GetObjectItem(app, "name");
        if (s_app_count == MAX_APPS || !cJSON_IsString(id) || !safe_id(id->valuestring)) continue;
        strip_t *s = &s_apps[s_app_count++];
        memset(s, 0, sizeof(*s));
        strlcpy(s->id, id->valuestring, sizeof(s->id));
        make_strip(s, s_apps_row, 124, COLOR_APP, cJSON_IsString(name) ? name->valuestring : "?");
    }
}

static bool same_apps(const cJSON *apps)
{
    int count = 0;
    const cJSON *app;
    cJSON_ArrayForEach(app, apps) {
        const cJSON *id = cJSON_GetObjectItem(app, "id");
        if (!cJSON_IsString(id) || !safe_id(id->valuestring)) continue;
        if (count >= s_app_count || strcmp(s_apps[count].id, id->valuestring)) return false;
        count++;
    }
    return count == s_app_count;
}

void ui_apply_state(const cJSON *state)
{
    const cJSON *master = cJSON_GetObjectItem(state, "master");
    if (cJSON_IsObject(master)) update_strip(&s_master, master);

    const cJSON *outs = cJSON_GetObjectItem(state, "outs"), *out;
    if (cJSON_IsArray(outs)) {
        s_out_count = 0;
        cJSON_ArrayForEach(out, outs) {
            const cJSON *id = cJSON_GetObjectItem(out, "id"), *name = cJSON_GetObjectItem(out, "name");
            if (s_out_count == MAX_OUTS || !cJSON_IsString(id) || !safe_id(id->valuestring)) continue;
            strlcpy(s_outs[s_out_count].id, id->valuestring, ID_LEN);
            strlcpy(s_outs[s_out_count].name, cJSON_IsString(name) ? name->valuestring : id->valuestring, 48);
            s_outs[s_out_count].def = cJSON_IsTrue(cJSON_GetObjectItem(out, "def"));
            s_out_count++;
        }
    }
    const cJSON *master_name = cJSON_GetObjectItem(master, "name");
    if (cJSON_IsString(master_name))
        lv_label_set_text_fmt(s_out_label, LV_SYMBOL_AUDIO "  %s  " LV_SYMBOL_DOWN, master_name->valuestring);

    const cJSON *apps = cJSON_GetObjectItem(state, "apps"), *app;
    if (!cJSON_IsArray(apps)) return;
    if (!same_apps(apps)) rebuild_apps(apps);
    int i = 0;
    cJSON_ArrayForEach(app, apps) {
        const cJSON *id = cJSON_GetObjectItem(app, "id");
        if (i < s_app_count && cJSON_IsString(id) && !strcmp(s_apps[i].id, id->valuestring)) update_strip(&s_apps[i++], app);
    }
    if (s_app_count) lv_obj_set_hidden(s_empty, true);
    else lv_obj_set_hidden(s_empty, false);
}

/* ---------------------------------------------------------------- screen */

static void status_timer_cb(lv_timer_t *timer)
{
    bool on = link_connected();
    lv_label_set_text(s_status, on ? LV_SYMBOL_USB "  PC" : LV_SYMBOL_WARNING "  No PC");
    lv_obj_set_style_text_color(s_status, lv_color_hex(on ? COLOR_MASTER : COLOR_DIM), 0);
    lv_label_set_text(s_empty, on ? "No apps are playing sound" : "Waiting for the PC.\nStart deskmixer on the PC.");
    if (!on && s_app_count) {  /* stale sliders would lie: clear them until the PC is back */
        for (int i = 0; i < s_app_count; ++i) lv_obj_delete(s_apps[i].box);
        s_app_count = 0;
        lv_obj_set_hidden(s_empty, false);
    }
}

void ui_init(void)
{
    lv_obj_t *screen = lv_screen_active();
    lv_obj_set_style_bg_color(screen, lv_color_hex(COLOR_BG), 0);
    lv_obj_set_style_text_color(screen, lv_color_hex(COLOR_TEXT), 0);
    lv_obj_set_scrollable(screen, false);

    lv_obj_t *title = lv_label_create(screen);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_24, 0);
    lv_label_set_text(title, "Desk Mixer");
    lv_obj_align(title, LV_ALIGN_TOP_LEFT, 20, 18);

    s_out_btn = lv_button_create(screen);
    lv_obj_set_size(s_out_btn, 480, 52);
    lv_obj_align(s_out_btn, LV_ALIGN_TOP_MID, 0, 8);
    lv_obj_set_style_bg_color(s_out_btn, lv_color_hex(COLOR_STRIP), 0);
    lv_obj_set_style_radius(s_out_btn, 26, 0);
    lv_obj_set_style_shadow_width(s_out_btn, 0, 0);
    s_out_label = lv_label_create(s_out_btn);
    lv_obj_set_width(s_out_label, LV_PCT(100));
    lv_label_set_long_mode(s_out_label, LV_LABEL_LONG_MODE_DOTS);
    lv_obj_set_style_text_align(s_out_label, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_style_text_font(s_out_label, &lv_font_montserrat_20, 0);
    lv_label_set_text(s_out_label, LV_SYMBOL_AUDIO "  Output  " LV_SYMBOL_DOWN);
    lv_obj_center(s_out_label);
    lv_obj_add_event_cb(s_out_btn, picker_open_cb, LV_EVENT_CLICKED, NULL);

    s_status = lv_label_create(screen);
    lv_obj_set_style_text_font(s_status, &lv_font_montserrat_20, 0);
    lv_obj_align(s_status, LV_ALIGN_TOP_RIGHT, -20, 22);

    lv_obj_t *body = lv_obj_create(screen);
    lv_obj_set_size(body, 1024, 600 - 68);
    lv_obj_align(body, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_set_style_bg_opa(body, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(body, 0, 0);
    lv_obj_set_style_pad_all(body, 12, 0);
    lv_obj_set_style_pad_column(body, 14, 0);
    lv_obj_set_flex_flow(body, LV_FLEX_FLOW_ROW);
    lv_obj_set_scrollable(body, false);

    strlcpy(s_master.id, "master", sizeof(s_master.id));
    make_strip(&s_master, body, 170, COLOR_MASTER, "Master");
    lv_obj_set_style_text_font(s_master.pct, &lv_font_montserrat_40, 0);
    lv_obj_set_width(s_master.slider, 48);

    s_apps_row = lv_obj_create(body);
    lv_obj_set_height(s_apps_row, LV_PCT(100));
    lv_obj_set_flex_grow(s_apps_row, 1);
    lv_obj_set_style_bg_opa(s_apps_row, LV_OPA_TRANSP, 0);
    lv_obj_set_style_border_width(s_apps_row, 0, 0);
    lv_obj_set_style_pad_all(s_apps_row, 0, 0);
    lv_obj_set_style_pad_column(s_apps_row, 10, 0);
    lv_obj_set_flex_flow(s_apps_row, LV_FLEX_FLOW_ROW);
    lv_obj_set_scroll_dir(s_apps_row, LV_DIR_HOR);
    lv_obj_set_scrollbar_mode(s_apps_row, LV_SCROLLBAR_MODE_ACTIVE);

    s_empty = lv_label_create(s_apps_row);
    lv_obj_set_ignore_layout(s_empty, true);
    lv_obj_set_style_text_font(s_empty, &lv_font_montserrat_24, 0);
    lv_obj_set_style_text_color(s_empty, lv_color_hex(COLOR_DIM), 0);
    lv_obj_set_style_text_align(s_empty, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_center(s_empty);

    status_timer_cb(NULL);
    lv_timer_create(status_timer_cb, 500, NULL);
}
