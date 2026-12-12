#pragma once
// Music player: a tile and a card for a Music Assistant player. The tile shows what plays and the keys of a player; the
// card searches Music Assistant (Spotify and the rest of its providers) with a keyboard of its own and queues what it
// finds, and lists what is up next. Search and queue go through two Home Assistant scripts (ha/ in the repository)
// that answer in a few hundred bytes, since the screen takes 3 KB at most.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include "esphome/core/component.h"
#include "esphome/components/smart_display/plugin_api.h"

namespace esphome::music_player {

constexpr int MAX_RESULTS = 15, MAX_QUEUE = 12;

struct Rect {
  int x, y, w, h;
  bool has(const tessera::Point &p) const { return p.x >= x && p.x < x + w && p.y >= y && p.y < y + h; }
};

// What the player says it plays, read from a tile's data (the card is sent the same).
struct Now {
  char state[16]{};
  char title[96]{}, artist[96]{}, album[96]{};
  float volume = -1;  // 0 to 1, -1 while unknown
  bool shuffle = false;
  char repeat[8]{};   // off, all, one
  float duration = 0, position = 0;
  uint32_t updated = 0;  // when `position` was true, seconds since 1970

  void read(JsonObjectConst data);
  bool playing() const { return !strcmp(state, "playing"); }
  bool idle() const { return !*state || !strcmp(state, "off") || !strcmp(state, "idle") || !strcmp(state, "standby") ||
                              !strcmp(state, "unavailable") || !strcmp(state, "unknown"); }
  // Where the song is now: the position the player reported plus the time since, while it plays.
  float elapsed(uint32_t epoch) const;
};
// "3:07", or "" for none.
void clock_text(char *out, size_t size, float seconds);

enum class Kind : uint8_t { TRACK, ALBUM, ARTIST, PLAYLIST };
enum class Load : uint8_t { NONE, ASKING, DONE, FAILED };
enum class Enqueue : uint8_t { NOW, NEXT, ADD };

// One thing the search found: its words, and its address with the provider cut short (the script's "sp:track/…").
struct Result {
  char name[52], sub[52], uri[72];
};
struct Search : tessera::InPsram {
  char query[48]{};
  Kind kind = Kind::TRACK;
  Load load = Load::NONE;
  char prefix[48]{};  // the provider's own address prefix ("spotify--yC7KVCDe"), which "sp:" stands for
  Result items[MAX_RESULTS]{};
  int count = 0;
};
struct Queue : tessera::InPsram {
  Load load = Load::NONE;
  bool ok = false;  // false: the player does not play from a Music Assistant queue (Spotify Connect, a cast)
  int cur = 0, total = 0, count = 0;
  char items[MAX_QUEUE][52]{};
};

// A card that wants to hear when the search or the queue answered.
class Listener {
 public:
  virtual ~Listener() = default;
  virtual void changed() = 0;
};

class MusicPlayer : public Component, public tessera::Plugin {
 public:
  void setup() override;
  float get_setup_priority() const override { return setup_priority::DATA; }
  void on_message(JsonObjectConst message) override;

  Search &search() { return *search_; }
  Queue &queue() { return *queue_; }
  // Ask the search script for `query`, found as `kind`; the answer comes to the card that listens.
  void ask_search(const char *query, Kind kind);
  void ask_queue(const char *player);
  // Play, or queue, a search result on the player.
  void play(const char *player, const Result &result, Enqueue how);

  void listen(Listener *card) { card_ = card; }
  void unlisten(Listener *card) { if (card_ == card) card_ = nullptr; }
  // Whether the next card opens on its search (the tile's search key) rather than on what is up next.
  bool open_on_search = false;

 protected:
  Search *search_{nullptr};
  Queue *queue_{nullptr};
  Listener *card_{nullptr};
  uint32_t search_re_{0}, queue_re_{0};
};

// views.cpp: the tile and the card.
tessera::Tile *make_tile(MusicPlayer *plugin);
tessera::Card *make_card(MusicPlayer *plugin);

}  // namespace esphome::music_player
