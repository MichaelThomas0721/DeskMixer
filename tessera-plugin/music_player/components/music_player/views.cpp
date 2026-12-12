// The tile (what plays, with the keys of a player) and the card (what is up next, and a search with a keyboard of its
// own). Both paint from what the player says (Now), which comes in on_state; the card also hears the search and the
// queue when the plugin gets their answers.
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <string>
#include "music_player.h"

namespace esphome::music_player {

using tessera::Font;
namespace ui = tessera::ui;

static constexpr uint32_t ICON_PLAY = 0xF040A, ICON_PAUSE = 0xF03E4, ICON_NEXT = 0xF04AD, ICON_PREV = 0xF04AE,
                          ICON_SHUFFLE = 0xF049F, ICON_REPEAT = 0xF0456, ICON_REPEAT_ONE = 0xF0458, ICON_PLUS = 0xF0415,
                          ICON_QUEUE = 0xF0CB8, ICON_NOTE = 0xF0387, ICON_VOLUME = 0xF057E, ICON_MUTED = 0xF0581,
                          ICON_LEFT = 0xF0141, ICON_RIGHT = 0xF0142;

// ---------------------------------------------------------------- small parts

// A key: a block that takes taps, with a word or an icon in the middle. The view hit-tests taps against `r`.
struct Key {
  lv_obj_t *blk = nullptr, *lab = nullptr;
  Rect r{};
  bool on = true;  // shown (a hidden key takes no tap)
};

static void show(lv_obj_t *obj, bool on) {
  if (on == lv_obj_is_hidden(obj)) lv_obj_set_hidden(obj, !on);
}

static Key make_key(lv_obj_t *parent, Rect r, const std::string &text, Font font) {
  Key k;
  k.r = r;
  k.blk = ui::block(parent, theme::BUTTON);
  lv_obj_set_pos(k.blk, r.x, r.y);
  lv_obj_set_size(k.blk, r.w, r.h);
  lv_obj_set_style_pad_all(k.blk, 0, 0);
  ui::takes_taps(k.blk);
  k.lab = ui::label(k.blk, font, theme::INK);
  lv_obj_set_width(k.lab, r.w);
  lv_obj_set_style_text_align(k.lab, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(k.lab, LV_ALIGN_CENTER, 0, 0);
  ui::set_text(k.lab, text);
  return k;
}

static void place(Key &k, Rect r) {
  k.r = r;
  lv_obj_set_pos(k.blk, r.x, r.y);
  lv_obj_set_size(k.blk, r.w, r.h);
  lv_obj_set_width(k.lab, r.w);
  lv_obj_align(k.lab, LV_ALIGN_CENTER, 0, 0);
}

static void show(Key &k, bool on) {
  k.on = on;
  show(k.blk, on);
}

// Lit in the accent while `on` (a key that stands for a state), else a plain key.
static void lit(Key &k, bool on) {
  ui::set_fill(k.blk, on ? tessera::Tone::ACCENT : tessera::Tone::NORMAL, theme::BUTTON);
  ui::set_color(k.lab, on ? theme::ON_ACCENT : theme::INK);
}

static void set_icon(Key &k, uint32_t codepoint) { ui::set_text(k.lab, ui::icon(codepoint)); }

static lv_obj_t *text_label(lv_obj_t *parent, Font font, theme::Role role, int x, int y, int w, bool center = false) {
  lv_obj_t *l = ui::label(parent, font, role);
  lv_obj_set_pos(l, x, y);
  lv_obj_set_width(l, w);
  if (center) lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  return l;
}

static const char *next_repeat(const char *repeat) { return !strcmp(repeat, "off") ? "all" : !strcmp(repeat, "all") ? "one" : "off"; }

// A horizontal slider drawn like Tessera's own: a rounded track, the fill, a thin handle bar inside the fill.
static lv_obj_t *make_slider(lv_obj_t *parent, Rect r, void (*on_change)(lv_event_t *), void *user) {
  const int h = r.h, radius = h / 2, handle_w = std::max(4, h / 6), handle_h = h * 2 / 5, inset = std::max(6, h / 5);
  lv_obj_t *s = lv_slider_create(parent);
  lv_obj_remove_style_all(s);
  lv_obj_set_pos(s, r.x, r.y);
  lv_obj_set_size(s, r.w, h);
  lv_obj_set_style_radius(s, radius, LV_PART_MAIN);
  lv_obj_set_style_radius(s, radius, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(s, ui::color(theme::TRACK), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(s, ui::color(theme::ACCENT), LV_PART_INDICATOR);
  lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_INDICATOR);
  lv_obj_set_style_bg_color(s, ui::color(theme::SLIDER_KNOB), LV_PART_KNOB);
  lv_obj_set_style_bg_opa(s, LV_OPA_COVER, LV_PART_KNOB);
  lv_obj_set_style_radius(s, LV_RADIUS_CIRCLE, LV_PART_KNOB);
  const int across = -(h - handle_h) / 2, along = -(h - handle_w) / 2;
  lv_obj_set_style_pad_top(s, across, LV_PART_KNOB);
  lv_obj_set_style_pad_bottom(s, across, LV_PART_KNOB);
  lv_obj_set_style_pad_left(s, along - inset, LV_PART_KNOB);
  lv_obj_set_style_pad_right(s, along + inset, LV_PART_KNOB);
  lv_slider_set_range(s, 0, 100);
  lv_slider_set_value(s, 0, LV_ANIM_OFF);
  lv_obj_set_gesture_bubble(s, false);
  lv_obj_add_event_cb(s, on_change, LV_EVENT_VALUE_CHANGED, user);
  return s;
}

// ---------------------------------------------------------------- the tile

class PlayerTile : public tessera::Tile {
 public:
  explicit PlayerTile(MusicPlayer *plugin) : plugin_(plugin) {}

  void create(const tessera::TileContext &c) override {
    width_ = c.width;
    height_ = c.height;
    tile_ = c.tile;
    snprintf(entity_, sizeof(entity_), "%s", c.entity);
    snprintf(name_, sizeof(name_), "%s", *c.name ? c.name : plugin_->text("name"));
    parent_ = c.parent;

    const int gap = ui::mm(2);
    const int big = ui::line_height(Font::BODY_LARGE), body = ui::line_height(Font::BODY),
              head = ui::line_height(Font::TITLE);
    wide_ = width_ >= height_ * 13 / 10 && height_ >= ui::mm(45);

    cover_ = ui::pictures() ? ui::picture(c.parent) : nullptr;
    title_ = ui::label(c.parent, wide_ ? Font::TITLE : Font::BODY_LARGE, theme::INK);
    artist_ = ui::label(c.parent, wide_ ? Font::BODY_LARGE : Font::BODY, theme::MUTED);
    album_ = ui::label(c.parent, Font::BODY, theme::MUTED);
    for (lv_obj_t *l : {title_, artist_, album_}) ui::marquee(l);
    track_ = ui::block(c.parent, theme::TRACK);
    fill_ = ui::block(c.parent, theme::ACCENT);
    times_ = ui::label(c.parent, Font::BODY, theme::MUTED);

    int key_h = wide_ ? std::max(ui::mm(14), ui::line_height(Font::ICON) + gap) : (height_ >= ui::mm(60) ? ui::mm(11) : ui::mm(9));
    const int sec_h = ui::mm(9), bar_h = std::max(4, ui::mm(1));
    prev_ = make_key(c.parent, {0, 0, 10, key_h}, ui::icon(ICON_PREV), Font::ICON);
    play_ = make_key(c.parent, {0, 0, 10, key_h}, ui::icon(ICON_PLAY), Font::ICON);
    next_ = make_key(c.parent, {0, 0, 10, key_h}, ui::icon(ICON_NEXT), Font::ICON);
    find_ = make_key(c.parent, {0, 0, 10, wide_ ? sec_h : key_h}, ui::icon(ICON_QUEUE), Font::ICON);
    if (wide_) {
      shuffle_ = make_key(c.parent, {0, 0, 10, sec_h}, ui::icon(ICON_SHUFFLE), Font::ICON);
      repeat_ = make_key(c.parent, {0, 0, 10, sec_h}, ui::icon(ICON_REPEAT), Font::ICON);
      speaker_ = ui::label(c.parent, Font::ICON, theme::MUTED);
      ui::set_text(speaker_, ui::icon(ICON_VOLUME));
    }

    if (wide_) {
      // The cover at the left, as large as the room allows; everything else in a column beside it.
      const int side = std::min(height_, width_ * 46 / 100), cx = 0, cy = (height_ - side) / 2;
      const int rx = side + 2 * gap, rw = width_ - rx;
      const int total = head + big + body + bar_h + body + key_h + sec_h + 6 * gap;
      int y = std::max(0, (height_ - total) / 2);
      if (cover_) {
        lv_obj_set_pos(cover_, cx, cy);
        lv_obj_set_size(cover_, side, side);
      }
      layout_text(title_, rx, y, rw, head);
      y += head;
      layout_text(artist_, rx, y, rw, big);
      y += big;
      layout_text(album_, rx, y, rw, body);
      y += body + gap * 2;
      bar_ = {rx, y, rw, bar_h};
      y += bar_h + gap / 2;
      layout_text(times_, rx, y, rw, body);
      y += body + gap;
      // prev, play (twice as wide), next
      const int unit = (rw - 2 * gap) / 4;
      place(prev_, {rx, y, unit, key_h});
      place(play_, {rx + unit + gap, y, 2 * unit, key_h});
      place(next_, {rx + 3 * unit + 2 * gap, y, rw - (3 * unit + 2 * gap), key_h});
      y += key_h + gap * 2;
      // shuffle, repeat, volume, search
      const int sw = std::max(sec_h * 3 / 2, ui::mm(14));
      place(shuffle_, {rx, y, sw, sec_h});
      place(repeat_, {rx + sw + gap, y, sw, sec_h});
      place(find_, {rx + rw - sw, y, sw, sec_h});
      const int icon_w = ui::line_height(Font::ICON);
      const int sx = rx + 2 * (sw + gap) + icon_w + gap, sr = rx + rw - sw - gap;
      lv_obj_set_pos(speaker_, rx + 2 * (sw + gap), y + (sec_h - icon_w) / 2);
      slider_ = make_slider(c.parent, {sx, y, std::max(sr - sx, ui::mm(10)), sec_h}, on_volume, this);
    } else {
      const int text_h = big + body + bar_h + 3 * gap;
      int side = std::min(width_, height_ - text_h - key_h - gap);
      const bool has_cover = side >= ui::mm(14);
      int y = 0;
      if (has_cover) {
        if (cover_) {
          lv_obj_set_pos(cover_, (width_ - side) / 2, 0);
          lv_obj_set_size(cover_, side, side);
        }
        y = side + gap;
      } else if (cover_) {
        lv_obj_set_size(cover_, 0, 0);
        show(cover_, false);
      }
      const int room = height_ - key_h - gap;  // the keys stand at the bottom
      layout_text(title_, 0, y, width_, big);
      layout_text(artist_, 0, y + big, width_, body);
      bar_ = {0, std::min(y + big + body + gap, room - bar_h), width_, bar_h};
      const int unit = (width_ - 3 * gap) / 4, ky = height_ - key_h;
      place(prev_, {0, ky, unit, key_h});
      place(play_, {unit + gap, ky, unit, key_h});
      place(next_, {2 * (unit + gap), ky, unit, key_h});
      place(find_, {3 * (unit + gap), ky, width_ - 3 * (unit + gap), key_h});
      show(album_, false);
      show(times_, false);
    }
    lv_obj_set_pos(track_, bar_.x, bar_.y);
    lv_obj_set_size(track_, bar_.w, bar_.h);
    lv_obj_set_pos(fill_, bar_.x, bar_.y);
    lv_obj_set_size(fill_, 0, bar_.h);
    lv_obj_set_style_radius(track_, bar_.h / 2, 0);
    lv_obj_set_style_radius(fill_, bar_.h / 2, 0);
    paint();
  }

  void on_state(JsonObjectConst data) override {
    now_.read(data);
    paint();
  }

  void on_tick(uint32_t epoch) override {
    epoch_ = epoch;
    paint_progress();
  }

  void on_theme() override {
    ui::set_color(title_, theme::INK);
    ui::set_color(artist_, theme::MUTED);
    ui::set_color(album_, theme::MUTED);
    ui::set_color(times_, theme::MUTED);
    ui::set_fill(track_, tessera::Tone::NORMAL, theme::TRACK);
    ui::set_fill(fill_, tessera::Tone::NORMAL, theme::ACCENT);
    if (speaker_) ui::set_color(speaker_, theme::MUTED);
    if (slider_) {
      lv_obj_set_style_bg_color(slider_, ui::color(theme::TRACK), LV_PART_MAIN);
      lv_obj_set_style_bg_color(slider_, ui::color(theme::ACCENT), LV_PART_INDICATOR);
      lv_obj_set_style_bg_color(slider_, ui::color(theme::SLIDER_KNOB), LV_PART_KNOB);
    }
    for (Key *k : {&prev_, &next_, &find_}) lit(*k, false);
    paint();
  }

  void on_tap() override {
    const tessera::Point p = tessera::tap_point();
    if (!entity_[0]) return;
    if (prev_.r.has(p)) {
      tessera::action("media_player.media_previous_track", entity_);
    } else if (next_.r.has(p)) {
      tessera::action("media_player.media_next_track", entity_);
    } else if (play_.r.has(p)) {
      tessera::wish(entity_, tessera::Wish::PLAYING, now_.playing() ? "0" : "1");
    } else if (wide_ && shuffle_.r.has(p)) {
      tessera::wish(entity_, tessera::Wish::SHUFFLE, now_.shuffle ? "0" : "1");
    } else if (wide_ && repeat_.r.has(p)) {
      tessera::wish(entity_, tessera::Wish::REPEAT, next_repeat(now_.repeat));
    } else if (find_.r.has(p)) {
      open(true);
    } else {
      open(false);
    }
  }

 private:
  void open(bool search) {
    plugin_->open_on_search = search;
    tessera::open_card(plugin_->plugin_id(), "music", entity_, tile_, name_);
  }

  void layout_text(lv_obj_t *label, int x, int y, int w, int h) {
    lv_obj_set_pos(label, x, y);
    lv_obj_set_size(label, w, h);
  }

  void paint() {
    const bool idle = now_.idle();
    ui::set_text(title_, idle ? plugin_->text("nothing_playing") : *now_.title ? now_.title : plugin_->text("unknown_title"));
    ui::set_text(artist_, idle ? "" : now_.artist);
    ui::set_text(album_, idle ? "" : now_.album);
    set_icon(play_, now_.playing() ? ICON_PAUSE : ICON_PLAY);
    lit(play_, now_.playing());
    if (wide_) {
      lit(shuffle_, now_.shuffle);
      lit(repeat_, strcmp(now_.repeat, "off") != 0);
      set_icon(repeat_, !strcmp(now_.repeat, "one") ? ICON_REPEAT_ONE : ICON_REPEAT);
      if (slider_ && !lv_obj_has_state(slider_, LV_STATE_PRESSED) && now_.volume >= 0) {
        const int v = static_cast<int>(now_.volume * 100 + 0.5f);
        if (lv_slider_get_value(slider_) != v) lv_slider_set_value(slider_, v, LV_ANIM_OFF);
      }
    }
    if (cover_) ui::set_picture(cover_, idle || !entity_[0] ? "" : std::string("cover:") + entity_, tessera::Fit::COVER);
    paint_progress();
  }

  void paint_progress() {
    const bool known = now_.duration > 0 && !now_.idle();
    const float at = now_.elapsed(epoch_);
    lv_obj_set_width(fill_, known ? static_cast<int>(bar_.w * std::min(1.0f, at / now_.duration)) : 0);
    show(track_, !now_.idle());
    show(fill_, known);
    if (wide_) {
      char a[16], b[16], line[40];
      clock_text(a, sizeof(a), at);
      clock_text(b, sizeof(b), now_.duration);
      snprintf(line, sizeof(line), "%s / %s", a, b);
      ui::set_text(times_, known ? line : "");
    }
  }

  static void on_volume(lv_event_t *e) {
    auto *tile = static_cast<PlayerTile *>(lv_event_get_user_data(e));
    char value[8];
    snprintf(value, sizeof(value), "%d", static_cast<int>(lv_slider_get_value(static_cast<lv_obj_t *>(lv_event_get_target(e)))));
    if (tile->entity_[0]) tessera::wish(tile->entity_, tessera::Wish::VOLUME, value);
  }

  MusicPlayer *plugin_;
  Now now_;
  uint32_t epoch_ = 0;
  int width_ = 0, height_ = 0, tile_ = -1;
  bool wide_ = false;
  char entity_[64]{}, name_[48]{};
  lv_obj_t *parent_{}, *cover_{}, *title_{}, *artist_{}, *album_{}, *track_{}, *fill_{}, *times_{}, *slider_{}, *speaker_{};
  Rect bar_{};
  Key prev_, play_, next_, find_, shuffle_, repeat_;
};

// ---------------------------------------------------------------- the card

enum class Tab : uint8_t { QUEUE, SEARCH };

// One row of the search's results: a block with the name and what it is by, and three keys: play now, play next, add.
struct Row {
  lv_obj_t *box, *name, *sub;
  Key keys[3];
  Rect rect;
  int result = -1;  // which of Search::items it shows
};

struct KbKey {
  Key key;
  char ch;      // the letter it types, 0 for the special ones
  uint8_t kind;  // 0 letter, 1 delete, 2 space, 3 search
};

class MusicCard : public tessera::Card, public Listener {
 public:
  explicit MusicCard(MusicPlayer *plugin) : plugin_(plugin) {}
  ~MusicCard() override { plugin_->unlisten(this); }

  void open(const tessera::CardContext &c) override {
    snprintf(entity_, sizeof(entity_), "%s", c.entity);
    width_ = c.width;
    height_ = c.height;
    const int gap = ui::mm(2), pad = ui::mm(2);
    const int big = ui::line_height(Font::BODY_LARGE), body = ui::line_height(Font::BODY);
    gap_ = gap;

    // The strip on top: the cover, what plays, and prev / play / next.
    const int strip = ui::mm(13), kw = ui::mm(13);
    if (ui::pictures()) {
      cover_ = ui::picture(c.parent);
      lv_obj_set_pos(cover_, 0, 0);
      lv_obj_set_size(cover_, strip, strip);
    }
    const int tx = (cover_ ? strip + gap : 0), tw = width_ - tx - 3 * (kw + gap);
    title_ = text_label(c.parent, Font::BODY_LARGE, theme::INK, tx, (strip - big - body) / 2, tw);
    artist_ = text_label(c.parent, Font::BODY, theme::MUTED, tx, (strip - big - body) / 2 + big, tw);
    ui::marquee(title_);
    ui::marquee(artist_);
    prev_ = make_key(c.parent, {width_ - 3 * (kw + gap) + gap, 0, kw, strip}, ui::icon(ICON_PREV), Font::ICON);
    play_ = make_key(c.parent, {width_ - 2 * (kw + gap) + gap, 0, kw, strip}, ui::icon(ICON_PLAY), Font::ICON);
    next_ = make_key(c.parent, {width_ - (kw + gap) + gap, 0, kw, strip}, ui::icon(ICON_NEXT), Font::ICON);

    // The tabs, with a line of news at the right.
    const int tab_h = ui::mm(8), tab_y = strip + gap, tab_w = ui::mm(34);
    tab_queue_ = make_key(c.parent, {0, tab_y, tab_w, tab_h}, plugin_->text("up_next"), Font::BODY_LARGE);
    tab_search_ = make_key(c.parent, {tab_w + gap, tab_y, tab_w, tab_h}, plugin_->text("search"), Font::BODY_LARGE);
    info_ = text_label(c.parent, Font::BODY, theme::MUTED, 2 * (tab_w + gap) + pad, tab_y + (tab_h - body) / 2,
                       width_ - 2 * (tab_w + gap) - pad);
    lv_obj_set_style_text_align(info_, LV_TEXT_ALIGN_RIGHT, 0);
    top_ = tab_y + tab_h + gap;
    const int area = height_ - top_;

    // Up next: a line for each, and a line in the middle for when there is nothing to list.
    queue_row_h_ = std::max(ui::mm(7), big + gap);
    queue_rows_ = std::clamp(area / queue_row_h_, 1, MAX_QUEUE);
    for (int i = 0; i < MAX_QUEUE; ++i) {
      qrow_[i] = text_label(c.parent, Font::BODY_LARGE, theme::INK, pad, top_ + i * queue_row_h_, width_ - 2 * pad);
      ui::marquee(qrow_[i]);
    }
    message_ = text_label(c.parent, Font::BODY_LARGE, theme::MUTED, width_ / 8, top_ + area / 2 - big, width_ * 3 / 4, true);
    lv_obj_set_height(message_, big * 3);

    // The search line, with its key (Search while typing, Edit once the results are in).
    const int in_h = ui::mm(9), go_w = ui::mm(30);
    input_ = ui::block(c.parent, theme::CARD);
    lv_obj_set_pos(input_, 0, top_);
    lv_obj_set_size(input_, width_ - go_w - gap, in_h);
    lv_obj_set_style_pad_all(input_, 0, 0);
    ui::takes_taps(input_);
    input_rect_ = {0, top_, width_ - go_w - gap, in_h};
    query_ = text_label(input_, Font::BODY_LARGE, theme::INK, pad, (in_h - big) / 2, input_rect_.w - 2 * pad);
    hint_ = text_label(input_, Font::BODY_LARGE, theme::MUTED, pad, (in_h - big) / 2, input_rect_.w - 2 * pad);
    ui::set_text(hint_, plugin_->text("type_hint"));
    go_ = make_key(c.parent, {width_ - go_w, top_, go_w, in_h}, plugin_->text("search_go"), Font::BODY_LARGE);
    lit(go_, true);

    make_keyboard(c.parent, top_ + in_h + gap);
    make_results(c.parent, top_ + in_h + gap, tab_h);

    now_.read(JsonObjectConst());
    typing_ = true;
    tab_ = plugin_->open_on_search ? Tab::SEARCH : Tab::QUEUE;
    Search &s = plugin_->search();
    if (s.count > 0 || s.load == Load::ASKING) typing_ = false;
    page_ = 0;
    plugin_->listen(this);
    if (entity_[0]) plugin_->ask_queue(entity_);
    paint();
  }

  void on_state(JsonObjectConst data) override {
    char title[96];
    snprintf(title, sizeof(title), "%s", now_.title);
    now_.read(data);
    if (strcmp(title, now_.title) && entity_[0]) plugin_->ask_queue(entity_);
    paint_now();
  }

  void changed() override { paint(); }

  void on_tick(uint32_t) override {
    if (toast_ && --toast_ == 0) paint_info();
    if (refresh_ && --refresh_ == 0 && entity_[0]) plugin_->ask_queue(entity_);
    // The queue changes under a phone's hand too: look again now and then while it shows.
    if (tab_ == Tab::QUEUE && entity_[0] && ++idle_ >= 15) {
      idle_ = 0;
      plugin_->ask_queue(entity_);
    }
  }

  bool tap_repeats() override { return true; }

  bool on_back() override {
    // From the results back to the keyboard, one step at a time.
    if (tab_ == Tab::SEARCH && !typing_) {
      typing_ = true;
      paint();
      return true;
    }
    return false;
  }

  void on_tap() override {
    const tessera::Point p = tessera::tap_point();
    if (entity_[0]) {
      if (prev_.r.has(p)) return void(tessera::action("media_player.media_previous_track", entity_));
      if (next_.r.has(p)) return void(tessera::action("media_player.media_next_track", entity_));
      if (play_.r.has(p)) return void(tessera::wish(entity_, tessera::Wish::PLAYING, now_.playing() ? "0" : "1"));
    }
    if (tab_queue_.r.has(p)) return switch_to(Tab::QUEUE);
    if (tab_search_.r.has(p)) return switch_to(Tab::SEARCH);
    if (tab_ == Tab::SEARCH) tap_search(p);
  }

  void on_theme() override {
    ui::set_color(title_, theme::INK);
    ui::set_color(artist_, theme::MUTED);
    ui::set_color(info_, theme::MUTED);
    ui::set_color(message_, theme::MUTED);
    ui::set_color(query_, theme::INK);
    ui::set_color(hint_, theme::MUTED);
    ui::set_fill(input_, tessera::Tone::NORMAL, theme::CARD);
    for (lv_obj_t *l : qrow_) ui::set_color(l, theme::INK);
    for (Row &row : rows_) {
      ui::set_fill(row.box, tessera::Tone::NORMAL, theme::CARD);
      ui::set_color(row.name, theme::INK);
      ui::set_color(row.sub, theme::MUTED);
    }
    paint();
  }

 private:
  static constexpr int MAX_ROWS = 6;

  // ---- building

  void make_keyboard(lv_obj_t *parent, int top) {
    static const char *const ROWS[5] = {"1234567890", "qwertyuiop", "asdfghjkl<", "zxcvbnm'-.", "$&_ >"};
    const int avail = height_ - top;
    const int key_h = std::clamp((avail - 4 * gap_) / 5, ui::mm(6), ui::mm(12));
    const int unit = (width_ - 9 * gap_) / 10;
    int n = 0;
    for (int r = 0; r < 5; ++r) {
      int x = 0;
      for (const char *s = ROWS[r]; *s; ++s) {
        // Row 4: $ & _ then a space bar of six units, then Search of two (the '_' and '>' stand in the string for them).
        int units = 1;
        uint8_t kind = 0;
        char ch = *s;
        std::string label(1, ch);
        if (r == 2 && ch == '<') {
          kind = 1;
          label = plugin_->text("delete");
        } else if (r == 4 && ch == '_') {
          units = 6;
          kind = 2;
          ch = ' ';
          label = plugin_->text("space");
        } else if (r == 4 && ch == '>') {
          units = 2;
          kind = 3;
          ch = 0;
          label = plugin_->text("search_go");
        }
        const int w = units * unit + (units - 1) * gap_;
        KbKey &k = kb_[n++];
        k.key = make_key(parent, {x, top + r * (key_h + gap_), w, key_h}, label, Font::BODY_LARGE);
        k.ch = ch;
        k.kind = kind;
        if (kind == 3) lit(k.key, true);
        x += w + gap_;
      }
    }
    kb_count_ = n;
  }

  void make_results(lv_obj_t *parent, int top, int tab_h) {
    const int big = ui::line_height(Font::BODY_LARGE), body = ui::line_height(Font::BODY);
    const int pad = ui::mm(2);
    // The kinds of thing to look for, and the pager at the right.
    const int tab_w = ui::mm(30), pager_w = ui::mm(12);
    static const Kind KINDS[4] = {Kind::TRACK, Kind::ALBUM, Kind::ARTIST, Kind::PLAYLIST};
    static const char *const NAMES[4] = {"songs", "albums", "artists", "playlists"};
    for (int i = 0; i < 4; ++i) {
      kind_[i] = make_key(parent, {i * (tab_w + gap_), top, tab_w, tab_h}, plugin_->text(NAMES[i]), Font::BODY);
      kinds_[i] = KINDS[i];
    }
    page_prev_ = make_key(parent, {width_ - 2 * pager_w - gap_, top, pager_w, tab_h}, ui::icon(ICON_LEFT), Font::ICON);
    page_next_ = make_key(parent, {width_ - pager_w, top, pager_w, tab_h}, ui::icon(ICON_RIGHT), Font::ICON);
    page_label_ = text_label(parent, Font::BODY, theme::MUTED, width_ - 2 * pager_w - gap_ - ui::mm(24), top + (tab_h - body) / 2,
                             ui::mm(22));
    lv_obj_set_style_text_align(page_label_, LV_TEXT_ALIGN_RIGHT, 0);

    const int ry = top + tab_h + gap_, avail = height_ - ry;
    row_h_ = std::max(ui::mm(9), big + body + gap_);
    rows_n_ = std::clamp((avail + gap_) / (row_h_ + gap_), 1, MAX_ROWS);
    const int kw = row_h_ * 12 / 10;
    for (int i = 0; i < MAX_ROWS; ++i) {
      Row &row = rows_[i];
      row.rect = {0, ry + i * (row_h_ + gap_), width_, row_h_};
      row.box = ui::block(parent, theme::CARD);
      lv_obj_set_pos(row.box, 0, row.rect.y);
      lv_obj_set_size(row.box, width_, row_h_);
      lv_obj_set_style_pad_all(row.box, 0, 0);
      const int text_w = width_ - 3 * (kw + gap_) - 2 * pad;
      row.name = text_label(row.box, Font::BODY_LARGE, theme::INK, pad, (row_h_ - big - body) / 2, text_w);
      row.sub = text_label(row.box, Font::BODY, theme::MUTED, pad, (row_h_ - big - body) / 2 + big, text_w);
      ui::marquee(row.name);
      ui::marquee(row.sub);
      static const uint32_t ICONS[3] = {ICON_PLAY, ICON_NEXT, ICON_PLUS};
      for (int k = 0; k < 3; ++k) {
        // The keys are the page's, not the row's, so the row's own block takes no tap from them.
        row.keys[k] = make_key(parent, {width_ - (3 - k) * (kw + gap_) + gap_, row.rect.y + 2, kw, row_h_ - 4}, ui::icon(ICONS[k]), Font::ICON);
      }
    }
    results_top_ = ry;
    message_search_y_ = ry + avail / 2 - big;
  }

  // ---- painting

  void paint() {
    paint_now();
    lit(tab_queue_, tab_ == Tab::QUEUE);
    lit(tab_search_, tab_ == Tab::SEARCH);
    const bool queue = tab_ == Tab::QUEUE, search = tab_ == Tab::SEARCH;
    paint_queue(queue);
    paint_search(search);
    paint_info();
  }

  void paint_now() {
    const bool idle = now_.idle();
    ui::set_text(title_, idle ? plugin_->text("nothing_playing") : *now_.title ? now_.title : plugin_->text("unknown_title"));
    ui::set_text(artist_, idle ? "" : now_.artist);
    set_icon(play_, now_.playing() ? ICON_PAUSE : ICON_PLAY);
    lit(play_, now_.playing());
    if (cover_) ui::set_picture(cover_, idle || !entity_[0] ? "" : std::string("cover:") + entity_, tessera::Fit::COVER);
  }

  void paint_info() {
    if (toast_) {
      ui::set_text(info_, toast_text_);
      return;
    }
    const Queue &q = plugin_->queue();
    char text[48] = "";
    if (tab_ == Tab::QUEUE && q.load == Load::DONE && q.ok && q.total > q.cur + 1) {
      snprintf(text, sizeof(text), "%s", tessera::format(plugin_->text("in_queue"), q.total - q.cur - 1).c_str());
    }
    ui::set_text(info_, text);
  }

  void paint_queue(bool on) {
    const Queue &q = plugin_->queue();
    for (int i = 0; i < MAX_QUEUE; ++i) {
      const bool shown = on && q.ok && q.load == Load::DONE && i < q.count && i < queue_rows_;
      show(qrow_[i], shown);
      if (shown) ui::set_text(qrow_[i], q.items[i]);
    }
    const char *words = "";
    if (on) {
      if (q.load == Load::ASKING && q.count == 0) words = plugin_->text("loading");
      else if (q.load == Load::FAILED) words = plugin_->text("queue_failed");
      else if (q.load == Load::DONE && !q.ok) words = plugin_->text("queue_unavailable");
      else if (q.load == Load::DONE && q.count == 0) words = plugin_->text("queue_empty");
    }
    show_message(on && *words, words, top_ + (height_ - top_) / 2 - ui::line_height(Font::BODY_LARGE));
  }

  void show_message(bool on, const char *words, int y) {
    show(message_, on);
    if (!on) return;
    lv_obj_set_y(message_, y);
    ui::set_text(message_, words);
  }

  void paint_search(bool on) {
    const Search &s = plugin_->search();
    show(input_, on);
    show(go_, on);
    show(query_, on && query_len_ > 0);
    show(hint_, on && query_len_ == 0 && typing_);
    ui::set_text(query_, typing_ ? std::string(query_text_) + "|" : std::string(query_text_));
    ui::set_text(go_.lab, plugin_->text(typing_ ? "search_go" : "edit"));
    for (int i = 0; i < kb_count_; ++i) show(kb_[i].key, on && typing_);
    const bool results = on && !typing_;
    for (int i = 0; i < 4; ++i) {
      show(kind_[i], results);
      lit(kind_[i], kinds_[i] == s.kind);
    }
    const int pages = pages_();
    page_ = std::min(page_, std::max(0, pages - 1));
    const bool paged = results && pages > 1;
    show(page_prev_, paged);
    show(page_next_, paged);
    show(page_label_, paged);
    if (paged) {
      char text[32];
      snprintf(text, sizeof(text), "%d / %d", page_ + 1, pages);
      ui::set_text(page_label_, text);
    }
    for (int i = 0; i < MAX_ROWS; ++i) {
      Row &row = rows_[i];
      const int at = page_ * rows_n_ + i;
      const bool shown = results && s.load == Load::DONE && i < rows_n_ && at < s.count;
      show(row.box, shown);
      for (Key &k : row.keys) show(k, shown);
      row.result = shown ? at : -1;
      if (!shown) continue;
      ui::set_text(row.name, s.items[at].name);
      ui::set_text(row.sub, s.items[at].sub);
    }
    const char *words = "";
    if (results) {
      if (s.load == Load::ASKING) words = plugin_->text("searching");
      else if (s.load == Load::FAILED) words = plugin_->text("search_failed");
      else if (s.load == Load::DONE && s.count == 0) words = plugin_->text("no_results");
    }
    show_message(*words, words, message_search_y_);
  }

  int pages_() const {
    const Search &s = plugin_->search();
    return std::max(1, (s.count + rows_n_ - 1) / rows_n_);
  }

  // ---- taps

  void switch_to(Tab tab) {
    if (tab == tab_) return;
    tab_ = tab;
    idle_ = 0;
    if (tab == Tab::QUEUE && entity_[0]) plugin_->ask_queue(entity_);
    paint();
  }

  void search_now() {
    if (query_len_ > 0) {
      typing_ = false;
      page_ = 0;
      plugin_->ask_search(query_text_, plugin_->search().kind);
    }
    paint();
  }

  void tap_search(const tessera::Point &p) {
    if (go_.r.has(p)) {
      if (typing_) search_now();
      else {
        typing_ = true;
        paint();
      }
      return;
    }
    if (typing_) {
      for (int i = 0; i < kb_count_; ++i) {
        KbKey &k = kb_[i];
        if (!k.key.r.has(p)) continue;
        if (k.kind == 3) search_now();
        else {
          if (k.kind == 1) {
            if (query_len_ > 0) query_text_[--query_len_] = 0;
          } else if (query_len_ < MAX_QUERY) {
            query_text_[query_len_++] = k.ch;
            query_text_[query_len_] = 0;
          }
          paint_search(true);
        }
        return;
      }
      return;
    }
    if (input_rect_.has(p)) {
      typing_ = true;
      return paint();
    }
    for (int i = 0; i < 4; ++i) {
      if (!kind_[i].r.has(p)) continue;
      if (kinds_[i] != plugin_->search().kind && query_len_ > 0) {
        page_ = 0;
        plugin_->ask_search(query_text_, kinds_[i]);
      }
      return;
    }
    const int pages = pages_();
    if (pages > 1 && page_prev_.r.has(p)) {
      page_ = (page_ + pages - 1) % pages;
      return paint();
    }
    if (pages > 1 && page_next_.r.has(p)) {
      page_ = (page_ + 1) % pages;
      return paint();
    }
    for (Row &row : rows_) {
      if (row.result < 0) continue;
      for (int k = 0; k < 3; ++k) {
        if (!row.keys[k].r.has(p)) continue;
        if (!entity_[0]) return;
        static const Enqueue HOW[3] = {Enqueue::NOW, Enqueue::NEXT, Enqueue::ADD};
        static const char *const SAID[3] = {"playing_it", "plays_next", "added"};
        plugin_->play(entity_, plugin_->search().items[row.result], HOW[k]);
        snprintf(toast_text_, sizeof(toast_text_), "%s", plugin_->text(SAID[k]));
        toast_ = 3;
        refresh_ = 2;
        paint_info();
        return;
      }
    }
  }

  MusicPlayer *plugin_;
  Now now_;
  char entity_[64]{};
  int width_ = 0, height_ = 0, gap_ = 0, top_ = 0;
  Tab tab_ = Tab::QUEUE;
  bool typing_ = true;
  static constexpr int MAX_QUERY = 40;
  char query_text_[MAX_QUERY + 1]{};  // what the keyboard typed
  int query_len_ = 0;
  int page_ = 0, rows_n_ = 1, row_h_ = 0, queue_rows_ = 1, queue_row_h_ = 0, results_top_ = 0, message_search_y_ = 0;
  int toast_ = 0, refresh_ = 0, idle_ = 0;
  char toast_text_[48]{};

  lv_obj_t *cover_{}, *title_{}, *artist_{}, *info_{}, *message_{}, *input_{}, *query_{}, *hint_{}, *page_label_{};
  lv_obj_t *qrow_[MAX_QUEUE]{};
  Key prev_, play_, next_, tab_queue_, tab_search_, go_, page_prev_, page_next_, kind_[4];
  Kind kinds_[4]{};
  Rect input_rect_{};
  KbKey kb_[48]{};
  int kb_count_ = 0;
  Row rows_[MAX_ROWS]{};
};

tessera::Tile *make_tile(MusicPlayer *plugin) { return new PlayerTile(plugin); }
tessera::Card *make_card(MusicPlayer *plugin) { return new MusicCard(plugin); }

}  // namespace esphome::music_player
