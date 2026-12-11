#include "desk_mixer.h"
#include <algorithm>
#include <cstring>
#include "esphome/core/defines.h"
#include "esphome/core/hal.h"
#include "esphome/core/log.h"
#ifdef USE_ESP32
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#endif

namespace esphome::desk_mixer {

static const char *const TAG = "desk_mixer";
static constexpr size_t LINE_MAX_BYTES = 8192;  // the PC's state with 12 apps and 8 outputs is about 3 KB
static constexpr uint32_t SEND_EVERY_MS = 50, HOLD_MS = 800, SILENT_MS = 5000, HELLO_EVERY_MS = 3000;

// A slider's newest value on its way to the PC.
struct Pending {
  char id[40];
  int vol;
  bool due;
  uint32_t sent, touched;
};
// The link's own memory, in PSRAM: the line being read, the sliders' values on their way, the PC's state.
struct Link : tessera::InPsram {
  Mixer mixer;
  Pending pending[MAX_APPS + 1]{};
  char line[LINE_MAX_BYTES];
  size_t len = 0;
  bool overflow = false;
};

// A text cut to fit, never inside a character of several bytes.
static void copy(char *to, size_t size, const char *from) {
  if (!from) from = "";
  size_t n = strnlen(from, size);
  if (n == size) {
    n = size - 1;
    while (n && (static_cast<uint8_t>(from[n]) & 0xC0) == 0x80) --n;
  }
  memcpy(to, from, n);
  to[n] = 0;
}
template <size_t N> static void copy(char (&to)[N], const char *from) { copy(to, N, from); }

static void read_strip(Strip &strip, JsonObjectConst in, const char *id) {
  copy(strip.id, id);
  copy(strip.name, in["name"] | "");
  strip.vol = std::clamp(in["vol"] | 0, 0, 100);
  strip.mute = in["mute"] | false;
  strip.play = in["play"] | true;
}

// The port: the chip's own USB (the board's "Full speed" USB-C). Where it is not there (the editor's preview) the tile
// shows "No PC".
static bool s_port = false;

static bool port_open() {
#ifdef USE_ESP32
  if (usb_serial_jtag_is_driver_installed()) return s_port = true;
  usb_serial_jtag_driver_config_t config = {.tx_buffer_size = 2048, .rx_buffer_size = 4096};
  if (usb_serial_jtag_driver_install(&config) != ESP_OK) return false;
#if CONFIG_ESP_CONSOLE_SECONDARY_USB_SERIAL_JTAG || CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG
  // ESPHome keeps this port as the console's second outlet (the log itself goes to UART0): through the driver, a stray
  // line of the console waits its turn instead of writing into the middle of a message, and drops after 50 ms of no PC.
  usb_serial_jtag_vfs_use_driver();
#endif
  return s_port = true;
#else
  return false;
#endif
}

static int port_read(uint8_t *to, size_t size) {
#ifdef USE_ESP32
  return s_port ? usb_serial_jtag_read_bytes(to, size, 0) : 0;
#else
  return 0;
#endif
}

static void port_write(const char *data, size_t size) {
#ifdef USE_ESP32
  if (s_port) usb_serial_jtag_write_bytes(data, size, 0);
#endif
}

void DeskMixer::setup() {
  link_ = new Link();
  if (!port_open()) ESP_LOGE(TAG, "The USB-Serial-JTAG driver did not start: no link to the PC");
  add_tile("mixer", [this]() { return make_tile(this); });
  add_card("mixer", [this]() { return make_card(this); }, true);
  hello_();
}

const Mixer &DeskMixer::mixer() const { return link_->mixer; }

// Nothing here waits: the driver hands over what it has, and a write that finds its buffer full (no PC reading) drops.
void DeskMixer::loop() {
  const uint32_t now = millis();
  read_();

  for (Pending &p : link_->pending) {
    if (p.due && now - p.sent >= SEND_EVERY_MS) {
      send_("vol", p.id, p.vol, -1);
      p.due = false;
      p.sent = now;
    }
  }

  const bool connected = last_rx_ && now - last_rx_ < SILENT_MS;
  if (connected != link_->mixer.connected) {
    link_->mixer.connected = connected;
    ESP_LOGI(TAG, connected ? "PC linked" : "PC silent");
    paint_();
  }
  if (!connected && now - last_hello_ >= HELLO_EVERY_MS) hello_();
}

void DeskMixer::read_() {
  uint8_t chunk[256];
  Link &l = *link_;
  for (int round = 0; round < 8; ++round) {  // at most 2 KB a loop, so a flood cannot hold the screen up
    const int n = port_read(chunk, sizeof(chunk));
    if (n <= 0) return;
    for (int i = 0; i < n; ++i) {
      const char c = static_cast<char>(chunk[i]);
      if (c == '\n') {
        if (!l.overflow) line_(l.line, l.len);
        l.len = 0;
        l.overflow = false;
      } else if (c != '\r') {
        if (l.len < LINE_MAX_BYTES - 1) l.line[l.len++] = c;
        else l.overflow = true;  // too long: the whole line goes
      }
    }
  }
}

void DeskMixer::line_(char *line, size_t len) {
  if (!len || line[0] != '{') return;
  JsonDocument doc;
  if (deserializeJson(doc, line, len)) return;
  last_rx_ = millis();
  if (!last_rx_) last_rx_ = 1;
  const char *type = doc["t"] | "";
  if (!strcmp(type, "hello")) {
    hello_();
    return;
  }
  if (strcmp(type, "state")) return;  // a ping only says the PC is there

  Mixer &m = link_->mixer;
  read_strip(m.master, doc["master"], "master");
  m.out_count = 0;
  for (JsonObjectConst out : doc["outs"].as<JsonArrayConst>()) {
    if (m.out_count == MAX_OUTS) break;
    Output &o = m.outs[m.out_count++];
    copy(o.id, out["id"] | "");
    copy(o.name, out["name"] | "");
    o.def = out["def"] | false;
  }
  m.app_count = 0;
  for (JsonObjectConst app : doc["apps"].as<JsonArrayConst>()) {
    if (m.app_count == MAX_APPS) break;
    const char *id = app["id"] | "";
    if (!*id) continue;
    read_strip(m.apps[m.app_count++], app, id);
  }
  m.connected = true;
  paint_();
}

void DeskMixer::send_(const char *type, const char *id, int vol, int mute) {
  JsonDocument doc;
  doc["t"] = type;
  doc["id"] = id;
  if (vol >= 0) doc["vol"] = vol;
  if (mute >= 0) doc["mute"] = mute == 1;
  char out[200];
  size_t n = serializeJson(doc, out, sizeof(out) - 1);
  if (!n || n >= sizeof(out) - 1) return;
  out[n++] = '\n';
  port_write(out, n);
}

void DeskMixer::hello_() {
  static const char HELLO[] = "{\"t\":\"hello\",\"proto\":1,\"board\":\"tessera\"}\n";
  port_write(HELLO, sizeof(HELLO) - 1);
  last_hello_ = millis();
}

void DeskMixer::slide(const char *id, int vol) {
  const uint32_t now = millis();
  Pending *slot = nullptr;
  for (Pending &p : link_->pending)
    if (!strcmp(p.id, id)) slot = &p;
  if (!slot) {  // a free slot, else the one the finger left longest ago
    for (Pending &p : link_->pending)
      if (!p.due && (!slot || !p.id[0] || (slot->id[0] && now - p.touched > now - slot->touched))) slot = &p;
    if (!slot) slot = &link_->pending[0];
  }
  if (strcmp(slot->id, id)) {
    copy(slot->id, id);
    slot->sent = 0;
  }
  slot->vol = std::clamp(vol, 0, 100);
  slot->due = true;
  slot->touched = now;
  // The tile shows the finger's value at once; the PC's next state agrees.
  Mixer &m = link_->mixer;
  if (!strcmp(id, "master")) m.master.vol = slot->vol;
  for (int i = 0; i < m.app_count; ++i)
    if (!strcmp(m.apps[i].id, id)) m.apps[i].vol = slot->vol;
}

bool DeskMixer::held(const char *id) const {
  for (const Pending &p : link_->pending)
    if (!strcmp(p.id, id)) return p.due || millis() - p.touched < HOLD_MS;
  return false;
}

void DeskMixer::mute(const char *id, bool on) { send_("mute", id, -1, on ? 1 : 0); }

void DeskMixer::choose_output(const char *id) { send_("out", id, -1, -1); }

void DeskMixer::attach(View *view) { views_.push_back(view); }

void DeskMixer::detach(View *view) { views_.erase(std::remove(views_.begin(), views_.end(), view), views_.end()); }

void DeskMixer::paint_() {
  for (View *view : views_) view->paint();
  tessera::refresh();
}

}  // namespace esphome::desk_mixer
