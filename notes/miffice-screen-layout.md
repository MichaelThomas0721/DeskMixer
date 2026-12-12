# Miffice screen layout

The Tessera screen on the Miffice desk ("EspControlTest", device `backdoor`, 4 × 4 grid). Rearranged 2026-12-11; music and doorbell reworked 2026-12-12.

## Pages
1. **Desk**
   - Row 1: **Miffice** button (wide, amber), Desk Mixer, thermostat
   - Rows 2–3: office speaker (square, album cover), Jellyfin now playing (square)
   - Row 4: weather forecast (wide), printer (the voice assist tile was removed 2026-12-12)
2. **Music**: the new **Music player** plugin tile (see below) on the office speaker, full page (opens by itself when office music starts)
3. **Miffice**: Lamp, Desk LEDs, Soldering LEDs and All lights, each a square tile with a brightness slider
4. **House**: doorbell and turret cameras (live), Percy's picture, the smart lock

## The Miffice button
- **Tap:** toggles `light.miffice_lights`, a light group helper with the lamp, desk LEDs (`light.moffice_desk_leds_main`) and soldering desk LED. If any are on, they all go off; if all are off, they all come on.
- **Hold:** opens page 3 (Miffice) to set each light.

The presence automation still turns the same three lights on and off by itself.

## Before (to go back)
Page 1 had: Desk Mixer, Jellyfin (2×2), Percy's picture frame, voice assist, office speaker, lock, printer, thermostat, weather (wide), doorbell and turret cameras. Page 2 was Music. Pages had no titles.

## Music player plugin (2026-12-12)
- Plugin `tessera-plugin/music_player` (copy to the HA `config/tessera-plugins` share, rebuild and flash, then add the "Music player" tile in the Tessera editor in place of the old Music tile).
- Tile: cover, title, progress, prev/play/next, shuffle, repeat, volume, search key.
- Card: "Up next" queue and "Search" (own keyboard; songs, albums, artists, playlists; play now, play next, add).
- Needs two HA scripts, already created: `script.music_player_search` and `script.music_player_queue` (copies in `tessera-plugin/music_player/ha/`).
- Limits: no Japanese text; players on Spotify Connect (e.g. `media_player.michael_s_office`) have no Music Assistant queue until something is started from Search.

## Doorbell
Automation `automation.tessera_doorbell_on_the_miffice_screen` shows the doorbell camera full screen on the Tessera event `esp_screens_doorbell`. Not test-fired.
