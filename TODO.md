# xerotop-qt — TODO

Running list of planned work and ideas. Done items live in git history; this is
what's *not* built yet.

## Panels / widgets to add

- **Now playing (MPRIS)** — current track/artist + play-pause over D-Bus (we
  already talk D-Bus for the tray).
- **Network info** — IP address / wifi SSID alongside the net throughput graph.

## Polish / architecture

- **Horizontal-mode polish** — top/bottom edges work but the layout (fixed graph
  widths, etc.) needs tuning for a horizontal bar.
- **Multiple bars** — more than one bar at once.
- **Occlusion-aware pausing** — stop updating when the bar is covered/offscreen.
- **More themes** — `breeze`, `breeze-light`, `gkrellm` and `nyz` ship embedded;
  keep adding palette/font presets, and native packs (metrics + surfaces +
  krell sprites) where artwork helps.
- **Theme authoring** — an asset picker/editor for pack surfaces, per-panel
  surfaces (`surfaces.panel_cpu`, …) and live artwork reload; v1 has one generic
  panel surface and caches images until a restart.

## Docs / site

- (Done: real screenshot at `www/screenshot.png`, in the README + site.)
- Refresh the screenshot when the layout changes meaningfully.
