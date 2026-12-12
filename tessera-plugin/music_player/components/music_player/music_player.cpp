// What the player says, and the two questions to Home Assistant: the search script and the queue script (ha/).
#include <algorithm>
#include "esphome/core/log.h"
#include "music_player.h"

namespace esphome::music_player {

static const char *const TAG = "music_player";

static void copy(char *to, size_t size, const char *from) { snprintf(to, size, "%s", from ? from : ""); }

void Now::read(JsonObjectConst data) {
  copy(state, sizeof(state), data["state"] | "");
  JsonObjectConst a = data["attributes"];
  copy(title, sizeof(title), a["media_title"] | "");
  copy(artist, sizeof(artist), a["media_artist"] | "");
  copy(album, sizeof(album), a["media_album_name"] | "");
  volume = a["volume_level"].isNull() ? -1.0f : a["volume_level"].as<float>();
  shuffle = a["shuffle"] | false;
  copy(repeat, sizeof(repeat), a["repeat"] | "off");
  duration = a["media_duration"].as<float>();
  position = a["media_position"].as<float>();
  updated = static_cast<uint32_t>(a["media_position_updated_at"].as<double>());
}

float Now::elapsed(uint32_t epoch) const {
  float at = position;
  if (playing() && updated && epoch > updated) at += static_cast<float>(epoch - updated);
  if (duration > 0 && at > duration) at = duration;
  return at < 0 ? 0 : at;
}

void clock_text(char *out, size_t size, float seconds) {
  const int s = static_cast<int>(seconds);
  if (s < 0) {
    out[0] = 0;
    return;
  }
  if (s >= 3600) snprintf(out, size, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
  else snprintf(out, size, "%d:%02d", s / 60, s % 60);
}

void MusicPlayer::setup() {
  search_ = new Search();
  queue_ = new Queue();
  add_tile("player", [this]() { return make_tile(this); });
  add_card("music", [this]() { return make_card(this); }, true);
}

static const char *kind_name(Kind kind) {
  switch (kind) {
    case Kind::ALBUM: return "album";
    case Kind::ARTIST: return "artist";
    case Kind::PLAYLIST: return "playlist";
    default: return "track";
  }
}

void MusicPlayer::ask_search(const char *query, Kind kind) {
  copy(search_->query, sizeof(search_->query), query);
  search_->kind = kind;
  search_->count = 0;
  JsonDocument request;
  request["ask"] = "call_service:script.music_player_search";
  request["data"]["query"] = search_->query;
  request["data"]["type"] = kind_name(kind);
  request["data"]["limit"] = MAX_RESULTS;
  search_re_ = tessera::send(this, request.as<JsonObjectConst>());
  search_->load = search_re_ ? Load::ASKING : Load::FAILED;
  if (card_) card_->changed();
}

void MusicPlayer::ask_queue(const char *player) {
  JsonDocument request;
  request["ask"] = "call_service:script.music_player_queue";
  request["data"]["player"] = player;
  request["data"]["limit"] = MAX_QUEUE;
  queue_re_ = tessera::send(this, request.as<JsonObjectConst>());
  if (!queue_re_) queue_->load = Load::FAILED;
  else if (queue_->load != Load::DONE) queue_->load = Load::ASKING;
  if (card_) card_->changed();
}

void MusicPlayer::on_message(JsonObjectConst m) {
  const uint32_t re = m["re"] | 0u;
  if (!re) return;
  if (re == search_re_) {
    search_re_ = 0;
    Search &s = *search_;
    s.count = 0;
    if (!(m["ok"] | false)) {
      ESP_LOGW(TAG, "search failed: %s", m["error"] | "?");
      s.load = Load::FAILED;
    } else {
      JsonObjectConst r = m["result"];
      copy(s.prefix, sizeof(s.prefix), r["pf"] | "");
      for (JsonObjectConst item : r["r"].as<JsonArrayConst>()) {
        if (s.count >= MAX_RESULTS) break;
        Result &out = s.items[s.count++];
        copy(out.name, sizeof(out.name), item["n"] | "");
        copy(out.sub, sizeof(out.sub), item["s"] | "");
        copy(out.uri, sizeof(out.uri), item["u"] | "");
      }
      s.load = Load::DONE;
    }
  } else if (re == queue_re_) {
    queue_re_ = 0;
    Queue &q = *queue_;
    q.count = 0;
    if (!(m["ok"] | false)) {
      ESP_LOGW(TAG, "queue failed: %s", m["error"] | "?");
      q.load = Load::FAILED;
    } else {
      JsonObjectConst r = m["result"];
      q.ok = r["ok"] | false;
      q.cur = r["cur"] | 0;
      q.total = r["total"] | 0;
      for (JsonObjectConst item : r["r"].as<JsonArrayConst>()) {
        if (q.count >= MAX_QUEUE) break;
        copy(q.items[q.count++], sizeof(q.items[0]), item["n"] | "");
      }
      q.load = Load::DONE;
    }
  } else {
    return;
  }
  if (card_) card_->changed();
}

// The script cuts the provider's address down so it fits the screen's 48 bytes: "sp:track/…" stands for the prefix it
// told with the answer, "lib:" for the library's own, and any other "name:" is the provider's own prefix.
void MusicPlayer::play(const char *player, const Result &result, Enqueue how) {
  const char *colon = strchr(result.uri, ':');
  if (!colon || !*player) return;
  std::string scheme(result.uri, colon - result.uri);
  if (scheme == "sp") scheme = search_->prefix;
  else if (scheme == "lib") scheme = "library";
  const std::string uri = scheme + "://" + (colon + 1);
  const bool track = search_->kind == Kind::TRACK;
  JsonDocument d;
  d["media_id"] = uri;
  d["enqueue"] = how == Enqueue::NEXT ? "next" : how == Enqueue::ADD ? "add" : track ? "play" : "replace";
  tessera::action("music_assistant.play_media", player, d);
}

}  // namespace esphome::music_player
