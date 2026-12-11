#pragma once
// Desk Mixer: the PC's sound on a Tessera screen. A program on the PC (pc/ in the DeskMixer repository) reads PipeWire
// and sends its state over the screen's USB-Serial-JTAG port, one JSON line at a time; the screen sends back what a
// finger changed. The protocol is in the repository's notes/v1-protocol.md.
#include <cstdint>
#include <vector>
#include "esphome/core/component.h"
#include "esphome/components/smart_display/plugin_api.h"

namespace esphome::desk_mixer {

constexpr int MAX_APPS = 12, MAX_OUTS = 8;

// One slider: the PC ("master") or an app ("app:firefox").
struct Strip {
  char id[40];
  char name[28];
  int vol;
  bool mute, play;
};
// An output: PipeWire's sink name, its description, and whether it is the default.
struct Output {
  char id[128];
  char name[44];
  bool def;
};
// What the PC sent last, kept in PSRAM.
struct Mixer : tessera::InPsram {
  bool connected = false;
  Strip master{};
  Output outs[MAX_OUTS]{};
  int out_count = 0;
  Strip apps[MAX_APPS]{};
  int app_count = 0;
};

// A tile or the card on the glass: painted again whenever the PC says something new.
class View {
 public:
  virtual ~View() = default;
  virtual void paint() = 0;
};

struct Link;

class DeskMixer : public Component, public tessera::Plugin {
 public:
  void setup() override;
  void loop() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

  const Mixer &mixer() const;
  // A slider moved: the newest value goes to the PC within 50 ms, and the PC's own word for it waits until the finger
  // rested.
  void slide(const char *id, int vol);
  // Whether a finger moved that slider in the last moment (its value is the finger's, not the PC's).
  bool held(const char *id) const;
  void mute(const char *id, bool on);
  void choose_output(const char *id);

  void attach(View *view);
  void detach(View *view);

 protected:
  void read_();
  void line_(char *line, size_t len);
  void send_(const char *type, const char *id, int vol, int mute);
  void hello_();
  void paint_();

  Link *link_{nullptr};
  std::vector<View *> views_;
  uint32_t last_rx_{0}, last_hello_{0};
};

// views.cpp: the tile and the card.
tessera::Tile *make_tile(DeskMixer *plugin);
tessera::Card *make_card(DeskMixer *plugin);

}  // namespace esphome::desk_mixer
