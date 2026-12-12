# Music player

A better face for a Music Assistant player on a Tessera screen.

- **The tile** shows the cover, the title and the artist of what plays, a progress bar, and the keys of a player: play
  and pause, previous and next, shuffle, repeat and the volume. Tap the cover or the title for the card.
- **Up next** (on the card) lists the songs after the current one in the player's Music Assistant queue.
- **Search** (on the card) has a keyboard of its own and looks through Music Assistant's providers, Spotify among them,
  for songs, albums, artists or playlists. Each result has three keys: play now, play next, and add to the queue.

> The keyboard has Latin letters, digits and a few signs. The screen's fonts carry no Japanese, so a title in kana or
> kanji shows as blanks on the glass, and a search in kana cannot be typed here.

## Set up

1. The search and the queue are two Home Assistant scripts, because the screen cannot take what Music Assistant answers
   in full (3 KB at most). Create them from `ha/music_player_search.yaml` and `ha/music_player_queue.yaml` (Settings,
   Automations & scenes, Scripts, add a script, Edit in YAML), under the ids `music_player_search` and
   `music_player_queue`. They find Music Assistant on their own.
2. Copy this folder to `/config/tessera-plugins/music_player/` on Home Assistant (the Samba share, Studio Code Server or
   File editor) and add the plugin to the screen. Rebuild and install the firmware.
3. Put the **Music player** tile on a page and choose a Music Assistant player for it (only players that carry
   `mass_player_type` are offered).

## Notes

- When a player plays through Spotify Connect (you chose it from the Spotify app), it has no Music Assistant queue, and
  Up next says so. Anything you start from Search plays through Music Assistant and has one.
- Play now on a song puts it first and keeps the rest of the queue; on an album, artist or playlist it replaces the queue.
- The plugin asks Home Assistant for `script.music_player_search`, `script.music_player_queue` and
  `music_assistant.play_media`, and the player's own play, skip, shuffle, repeat and volume.
