// The tile (the PC's volume and output at a glance) and the card (a slider and a mute key for the PC and every app,
// and the outputs to choose from). Both paint from DeskMixer::mixer(), whenever the PC says something new.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include "desk_mixer.h"

namespace esphome::desk_mixer {

using tessera::Font;
namespace ui = tessera::ui;

static constexpr uint32_t ICON_VOLUME = 0xF057E, ICON_MUTED = 0xF0581, ICON_LEFT = 0xF0141, ICON_RIGHT = 0xF0142;

static std::string percent(const Strip &s, const tessera::Plugin *plugin) {
  if (s.mute) return plugin->text("muted");
  char text[8];
  snprintf(text, sizeof(text), "%d%%", s.vol);
  return text;
}

static const char *default_output(const Mixer &m) {
  for (int i = 0; i < m.out_count; ++i)
    if (m.outs[i].def) return m.outs[i].name;
  return m.master.name;
}

// ---------------------------------------------------------------- the tile

class MixerTile : public tessera::Tile, public View {
 public:
  explicit MixerTile(DeskMixer *plugin) : plugin_(plugin) {}
  ~MixerTile() override { plugin_->detach(this); }

  void create(const tessera::TileContext &c) override {
    width_ = c.width;
    height_ = c.height;
    tile_ = c.tile;
    snprintf(title_, sizeof(title_), "%s", *c.name ? c.name : plugin_->text("name"));

    output_ = ui::label(c.parent, Font::BODY, theme::MUTED);
    lv_obj_set_width(output_, width_);
    lv_obj_set_style_text_align(output_, LV_TEXT_ALIGN_CENTER, 0);
    ui::marquee(output_);
    value_ = ui::label(c.parent, Font::VALUE, theme::INK);
    lv_obj_set_width(value_, width_);
    lv_obj_set_style_text_align(value_, LV_TEXT_ALIGN_CENTER, 0);
    apps_ = ui::label(c.parent, Font::BODY, theme::MUTED);
    lv_obj_set_width(apps_, width_);
    lv_obj_set_style_text_align(apps_, LV_TEXT_ALIGN_CENTER, 0);
    plugin_->attach(this);
    paint();
  }

  void paint() override {
    const Mixer &m = plugin_->mixer();
    std::string big = m.connected ? percent(m.master, plugin_) : plugin_->text("no_pc");
    Font face = Font::VALUE;
    for (Font f : {Font::VALUE, Font::HEADLINE, Font::TITLE}) {
      face = f;
      if (ui::text_width(big, f) <= width_) break;
    }
    ui::set_font(value_, face);
    ui::set_text(value_, big);
    ui::set_text(output_, m.connected ? default_output(m) : "");
    ui::set_text(apps_, !m.connected      ? ""
                        : m.app_count     ? tessera::format(plugin_->text("apps"), m.app_count)
                                          : std::string(plugin_->text("no_apps")));

    // The output over the number, how many apps play under it, together in the middle.
    const int lh = ui::line_height(Font::BODY), vh = ui::line_height(face);
    const bool room = height_ >= vh + 2 * lh;
    lv_obj_set_height(output_, lh);
    lv_obj_set_height(value_, vh);
    lv_obj_set_height(apps_, lh);
    const int top = (height_ - vh - (room ? 2 * lh : 0)) / 2;
    lv_obj_set_pos(output_, 0, top);
    lv_obj_set_pos(value_, 0, top + (room ? lh : 0));
    lv_obj_set_pos(apps_, 0, top + (room ? lh : 0) + vh);
    lv_obj_set_hidden(output_, !room);
    lv_obj_set_hidden(apps_, !room);
  }

  void on_theme() override {
    ui::set_color(output_, theme::MUTED);
    ui::set_color(value_, theme::INK);
    ui::set_color(apps_, theme::MUTED);
  }

  void on_tap() override { tessera::open_card(plugin_->plugin_id(), "mixer", "", tile_, title_); }

 private:
  DeskMixer *plugin_;
  int width_ = 0, height_ = 0, tile_ = -1;
  char title_[48]{};
  lv_obj_t *output_{}, *value_{}, *apps_{};
};

// ---------------------------------------------------------------- the card

struct Rect {
  int x, y, w, h;
  bool has(const tessera::Point &p) const { return p.x >= x && p.x < x + w && p.y >= y && p.y < y + h; }
};

// One column of the card: a name, the value, a standing slider and a mute key. Strip 0 is the PC, the rest are apps.
struct Column {
  lv_obj_t *box, *name, *value, *slider, *key, *icon;
  Rect key_rect;
  int below;  // the slider's room under 0, so its handle still sits on the track there
  char id[40];
  bool mute;
};

// An output in the list: a key with its name; the default one is lit.
struct OutputRow {
  lv_obj_t *key, *name;
  Rect rect;
};

class MixerCard : public tessera::Card, public View {
 public:
  explicit MixerCard(DeskMixer *plugin) : plugin_(plugin) {}
  ~MixerCard() override { plugin_->detach(this); }

  void open(const tessera::CardContext &c) override {
    const int gap = ui::mm(2), pad = ui::mm(2);
    const int out_w = std::max(ui::mm(30), c.width * 26 / 100);
    const int left_w = c.width - out_w - gap;
    // As many columns as fit at about 16 mm each: the PC's, then a page of apps.
    const int want = ui::mm(16);
    columns_ = std::clamp((left_w + gap) / (want + gap), 2, MAX_APPS + 1);
    const int col_w = (left_w - gap * (columns_ - 1)) / columns_;
    const int body = ui::line_height(Font::BODY), title = ui::line_height(Font::TITLE);
    const int key_h = std::max(ui::mm(10), ui::line_height(Font::ICON) + pad);

    for (int i = 0; i < columns_; ++i) {
      Column &col = cols_[i];
      const int x = i * (col_w + gap);
      col.box = ui::block(c.parent, theme::CARD);
      lv_obj_set_pos(col.box, x, 0);
      lv_obj_set_size(col.box, col_w, c.height);
      lv_obj_set_style_pad_all(col.box, 0, 0);
      lv_obj_set_scrollable(col.box, false);

      col.name = ui::label(col.box, Font::BODY, theme::MUTED);
      lv_obj_set_pos(col.name, pad, pad);
      lv_obj_set_width(col.name, col_w - 2 * pad);
      lv_obj_set_style_text_align(col.name, LV_TEXT_ALIGN_CENTER, 0);
      ui::marquee(col.name);
      col.value = ui::label(col.box, Font::TITLE, theme::INK);
      lv_obj_set_pos(col.value, pad, pad + body);
      lv_obj_set_width(col.value, col_w - 2 * pad);
      lv_obj_set_style_text_align(col.value, LV_TEXT_ALIGN_CENTER, 0);

      const int key_y = c.height - pad - key_h;
      col.key = ui::block(col.box, theme::BUTTON);
      lv_obj_set_pos(col.key, pad, key_y);
      lv_obj_set_size(col.key, col_w - 2 * pad, key_h);
      ui::takes_taps(col.key);
      col.icon = ui::label(col.key, Font::ICON, theme::INK);
      lv_obj_set_width(col.icon, col_w - 2 * pad);
      lv_obj_set_style_text_align(col.icon, LV_TEXT_ALIGN_CENTER, 0);
      lv_obj_align(col.icon, LV_ALIGN_CENTER, 0, 0);
      col.key_rect = {x + pad, key_y, col_w - 2 * pad, key_h};

      const int top = pad + body + title + pad, slider_h = key_y - pad - top;
      const int slider_w = std::min(col_w - 2 * pad, ui::mm(12));
      col.slider = make_slider(col.box, (col_w - slider_w) / 2, top, slider_w, slider_h, col.below);
      col.id[0] = 0;
    }

    // The outputs, on the right: a heading, a key for each, and the pages of apps under them when they need more than one.
    const int ox = left_w + gap;
    heading_ = ui::label(c.parent, Font::BODY, theme::MUTED);
    lv_obj_set_pos(heading_, ox + pad, 0);
    lv_obj_set_width(heading_, out_w - 2 * pad);
    ui::set_text(heading_, plugin_->text("output"));
    const int pager_h = ui::mm(10);
    const int list_top = body + pad, list_h = c.height - list_top - pager_h - gap;
    const int row_h = std::min(ui::mm(10), (list_h - gap * (MAX_OUTS - 1)) / MAX_OUTS);
    for (int i = 0; i < MAX_OUTS; ++i) {
      OutputRow &row = outs_[i];
      row.rect = {ox, list_top + i * (row_h + gap), out_w, row_h};
      row.key = ui::block(c.parent, theme::BUTTON);
      lv_obj_set_pos(row.key, row.rect.x, row.rect.y);
      lv_obj_set_size(row.key, row.rect.w, row.rect.h);
      ui::takes_taps(row.key);
      row.name = ui::label(row.key, Font::BODY, theme::INK);
      lv_obj_set_width(row.name, out_w - 2 * pad);
      lv_obj_align(row.name, LV_ALIGN_LEFT_MID, pad, 0);
    }
    const int half = (out_w - gap) / 2, pager_y = c.height - pager_h;
    prev_rect_ = {ox, pager_y, half, pager_h};
    next_rect_ = {ox + half + gap, pager_y, half, pager_h};
    prev_ = pager_key(c.parent, prev_rect_, ICON_LEFT);
    next_ = pager_key(c.parent, next_rect_, ICON_RIGHT);
    page_label_ = ui::label(c.parent, Font::BODY, theme::MUTED);
    lv_obj_set_width(page_label_, out_w);
    lv_obj_set_style_text_align(page_label_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(page_label_, ox, pager_y - body - gap);

    // While no PC speaks: a line in the middle that says what to do.
    waiting_ = ui::label(c.parent, Font::TITLE, theme::INK);
    lv_obj_set_width(waiting_, c.width);
    lv_obj_set_style_text_align(waiting_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(waiting_, 0, c.height / 2 - title);
    ui::set_text(waiting_, plugin_->text("waiting"));
    hint_ = ui::text(c.parent, Font::BODY, theme::MUTED);
    lv_obj_set_size(hint_, c.width * 2 / 3, body * 2);
    lv_obj_set_style_text_align(hint_, LV_TEXT_ALIGN_CENTER, 0);
    lv_obj_set_pos(hint_, c.width / 6, c.height / 2 + pad);
    ui::set_text(hint_, plugin_->text("waiting_hint"));

    plugin_->attach(this);
    paint();
  }

  void paint() override {
    const Mixer &m = plugin_->mixer();
    show(waiting_, !m.connected);
    show(hint_, !m.connected);

    const int per_page = columns_ - 1, pages = std::max(1, (m.app_count + per_page - 1) / per_page);
    page_ = std::min(page_, pages - 1);
    for (int i = 0; i < columns_; ++i) {
      const int app = page_ * per_page + i - 1;
      const Strip *s = !m.connected ? nullptr : i == 0 ? &m.master : app < m.app_count ? &m.apps[app] : nullptr;
      paint_column(cols_[i], s, i == 0);
    }

    for (int i = 0; i < MAX_OUTS; ++i) {
      OutputRow &row = outs_[i];
      const bool shown = m.connected && i < m.out_count;
      show(row.key, shown);
      if (!shown) continue;
      ui::set_text(row.name, m.outs[i].name);
      ui::set_fill(row.key, m.outs[i].def ? tessera::Tone::ACCENT : tessera::Tone::NORMAL, theme::BUTTON);
      ui::set_color(row.name, m.outs[i].def ? theme::ON_ACCENT : theme::INK);
    }
    show(heading_, m.connected);

    const bool paged = m.connected && pages > 1;
    show(prev_, paged);
    show(next_, paged);
    show(page_label_, paged);
    if (paged) {
      char text[32];
      snprintf(text, sizeof(text), "%d / %d", page_ + 1, pages);
      ui::set_text(page_label_, text);
    }
  }

  void on_tap() override {
    const tessera::Point p = tessera::tap_point();
    const Mixer &m = plugin_->mixer();
    if (!m.connected) return;
    for (int i = 0; i < columns_; ++i) {
      const Column &col = cols_[i];
      if (col.id[0] && col.key_rect.has(p)) {
        plugin_->mute(col.id, !col.mute);
        return;
      }
    }
    for (int i = 0; i < m.out_count && i < MAX_OUTS; ++i) {
      if (outs_[i].rect.has(p)) {
        if (!m.outs[i].def) plugin_->choose_output(m.outs[i].id);
        return;
      }
    }
    const int per_page = columns_ - 1, pages = std::max(1, (m.app_count + per_page - 1) / per_page);
    if (pages > 1 && prev_rect_.has(p)) page_ = (page_ + pages - 1) % pages;
    else if (pages > 1 && next_rect_.has(p)) page_ = (page_ + 1) % pages;
    else return;
    paint();
  }

  void on_theme() override {
    for (int i = 0; i < columns_; ++i) {
      Column &col = cols_[i];
      ui::set_fill(col.box, tessera::Tone::NORMAL, theme::CARD);
      ui::set_fill(col.key, tessera::Tone::NORMAL, theme::BUTTON);
      ui::set_color(col.name, theme::MUTED);
      ui::set_color(col.value, theme::INK);
      ui::set_color(col.icon, theme::INK);
      lv_obj_set_style_bg_color(col.slider, ui::color(theme::TRACK), LV_PART_MAIN);
      lv_obj_set_style_bg_color(col.slider, ui::color(theme::SLIDER_KNOB), LV_PART_KNOB);
    }
    ui::set_color(heading_, theme::MUTED);
    ui::set_color(page_label_, theme::MUTED);
    ui::set_color(waiting_, theme::INK);
    ui::set_color(hint_, theme::MUTED);
    paint();
  }

 private:
  static void show(lv_obj_t *obj, bool on) {
    if (on == lv_obj_is_hidden(obj)) lv_obj_set_hidden(obj, !on);
  }

  void paint_column(Column &col, const Strip *s, bool master) {
    show(col.box, s != nullptr);
    if (!s) {
      col.id[0] = 0;
      return;
    }
    if (strcmp(col.id, s->id)) {
      snprintf(col.id, sizeof(col.id), "%s", s->id);
      lv_obj_remove_state(col.slider, LV_STATE_PRESSED);
    }
    col.mute = s->mute;
    ui::set_text(col.name, master ? plugin_->text("master") : s->name);
    ui::set_color(col.name, master || s->play ? theme::INK : theme::MUTED);
    ui::set_text(col.value, percent(*s, plugin_));
    ui::set_text(col.icon, ui::icon(s->mute ? ICON_MUTED : ICON_VOLUME));
    ui::set_fill(col.key, s->mute ? tessera::Tone::ALERT : tessera::Tone::NORMAL, theme::BUTTON);
    lv_obj_set_style_bg_color(col.slider, s->mute ? ui::color(theme::OFF) : ui::color(theme::ACCENT),
                              LV_PART_INDICATOR);
    // A slider under a finger, or let go a moment ago, shows the finger's value until the PC has caught up.
    if (!lv_obj_has_state(col.slider, LV_STATE_PRESSED) && !plugin_->held(s->id) &&
        lv_slider_get_value(col.slider) != s->vol)
      lv_slider_set_value(col.slider, s->vol, LV_ANIM_OFF);
  }

  // A standing slider drawn like Tessera's own: one radius on the track and the fill, a handle bar inside the fill.
  lv_obj_t *make_slider(lv_obj_t *parent, int x, int y, int w, int h, int &below) {
    const int radius = std::max(8, w / 7), handle_h = std::max(4, w / 18), handle_w = w * 2 / 5,
              inset = std::max(6, w / 9);
    lv_obj_t *s = lv_slider_create(parent);
    lv_obj_remove_style_all(s);
    lv_obj_set_pos(s, x, y);
    lv_obj_set_size(s, w, h);
    lv_slider_set_orientation(s, LV_SLIDER_ORIENTATION_VERTICAL);
    lv_obj_set_style_radius(s, radius, LV_PART_MAIN);
    lv_obj_set_style_radius(s, radius, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s, ui::color(theme::TRACK), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_bg_color(s, ui::color(theme::ACCENT), LV_PART_INDICATOR);
    lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_INDICATOR);
    lv_obj_set_style_bg_color(s, ui::color(theme::SLIDER_KNOB), LV_PART_KNOB);
    lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_KNOB);
    lv_obj_set_style_radius(s, LV_RADIUS_CIRCLE, LV_PART_KNOB);
    const int side = -(w - handle_w) / 2;
    lv_obj_set_style_pad_left(s, side, LV_PART_KNOB);
    lv_obj_set_style_pad_right(s, side, LV_PART_KNOB);
    lv_obj_set_style_pad_top(s, -(w - handle_h) / 2 - inset, LV_PART_KNOB);
    lv_obj_set_style_pad_bottom(s, -(w - handle_h) / 2 + inset, LV_PART_KNOB);
    below = 100 * (inset + handle_h) / std::max(1, h - (inset + handle_h));
    lv_slider_set_range(s, -below, 100);
    lv_slider_set_value(s, 0, LV_ANIM_OFF);
    lv_obj_set_gesture_bubble(s, false);
    lv_obj_add_event_cb(s, on_slide, LV_EVENT_VALUE_CHANGED, this);
    return s;
  }

  lv_obj_t *pager_key(lv_obj_t *parent, const Rect &r, uint32_t icon) {
    lv_obj_t *key = ui::block(parent, theme::BUTTON);
    lv_obj_set_pos(key, r.x, r.y);
    lv_obj_set_size(key, r.w, r.h);
    ui::takes_taps(key);
    lv_obj_t *glyph = ui::label(key, Font::ICON, theme::INK);
    ui::set_text(glyph, ui::icon(icon));
    lv_obj_align(glyph, LV_ALIGN_CENTER, 0, 0);
    return key;
  }

  // A finger moves a slider: its value shows at once, and goes to the PC (DeskMixer::slide sends the newest every 50 ms).
  static void on_slide(lv_event_t *e) {
    auto *card = static_cast<MixerCard *>(lv_event_get_user_data(e));
    auto *slider = static_cast<lv_obj_t *>(lv_event_get_target(e));
    for (int i = 0; i < card->columns_; ++i) {
      Column &col = card->cols_[i];
      if (col.slider != slider || !col.id[0]) continue;
      int v = lv_slider_get_value(slider);
      if (v < 0) {  // the room under 0 is only for the handle
        v = 0;
        lv_slider_set_value(slider, 0, LV_ANIM_OFF);
      }
      card->plugin_->slide(col.id, v);
      if (!col.mute) {
        char text[16];
        snprintf(text, sizeof(text), "%d%%", v);
        ui::set_text(col.value, text);
      }
      return;
    }
  }

  DeskMixer *plugin_;
  int columns_ = 0, page_ = 0;
  Column cols_[MAX_APPS + 1]{};
  OutputRow outs_[MAX_OUTS]{};
  Rect prev_rect_{}, next_rect_{};
  lv_obj_t *heading_{}, *prev_{}, *next_{}, *page_label_{}, *waiting_{}, *hint_{};
};

tessera::Tile *make_tile(DeskMixer *plugin) { return new MixerTile(plugin); }
tessera::Card *make_card(DeskMixer *plugin) { return new MixerCard(plugin); }

}  // namespace esphome::desk_mixer
