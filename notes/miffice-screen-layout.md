# Miffice screen layout

The Tessera screen on the Miffice desk ("EspControlTest", device `backdoor`, 4 × 4 grid). Rearranged 2026-12-11.

## Pages
1. **Desk**
   - Row 1: **Miffice** button (wide, amber), Desk Mixer, thermostat
   - Rows 2–3: office speaker (square, album cover), Jellyfin now playing (square)
   - Row 4: weather forecast (wide), printer, voice assist
2. **Music**: the office speaker, full page (opens by itself when office music starts)
3. **Miffice**: Lamp, Desk LEDs, Soldering LEDs and All lights, each a square tile with a brightness slider
4. **House**: doorbell and turret cameras (live), Percy's picture, the smart lock

## The Miffice button
- **Tap:** toggles `light.miffice_lights`, a light group helper with the lamp, desk LEDs (`light.moffice_desk_leds_main`) and soldering desk LED. If any are on, they all go off; if all are off, they all come on.
- **Hold:** opens page 3 (Miffice) to set each light.

The presence automation still turns the same three lights on and off by itself.

## Before (to go back)
Page 1 had: Desk Mixer, Jellyfin (2×2), Percy's picture frame, voice assist, office speaker, lock, printer, thermostat, weather (wide), doorbell and turret cameras. Page 2 was Music. Pages had no titles.
