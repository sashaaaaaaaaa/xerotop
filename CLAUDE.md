# xerotop — working notes

A gkrellm-style, battery-conscious Wayland (wlroots/layer-shell) system-monitor
bar in Rust + GTK4. Meters, taskbar, and tray in one process. Preferences are a
separate Qt6 Widgets app (`xerotop-prefs`) that edits the running bar over
D-Bus. GPL-3.0-or-later.

## Layout

- `src/bar.rs` — assembles the layer-shell bar from config; owns the live-apply
  tiers and the central scheduler.
- `src/panels.rs` — every panel builder + the shared thread-locals/hosts. Panel
  kinds: `header clock cpu cores memory gpu disk net sensors battery volume
  brightness keyboard wx mail top uptime tasks tray`.
- `src/dbus.rs` — the `cc.xeron.xerotop.Bar` service (`Apply`/`GetState`/`Ping`,
  `StateChanged`). `Apply` parses both TOML documents first, rejects a stale base
  revision, then dispatches the lightest tier from the shared `tier::needs`.
- `src/config.rs`, `src/theme.rs` — thin `pub use` shims; the real schema and
  theme resolver live in `crates/xerotop-common`.
- `crates/xerotop-common/src/config.rs` — `Config`/`PanelConfig` (TOML at
  `~/.config/xerotop/config.toml`) and the enums. New per-panel options go on
  `PanelConfig` with `#[serde(default)]` and must be added to
  `default_panels()`. Add-panel defaults are generated from the serde defaults
  by `panel_kinds::default_panel()`, so there is no second literal to update.
- `crates/xerotop-common/src/panel_kinds.rs` — the canonical panel-kind table
  (`id`, label, graph/label-toggle flags) and add-panel defaults.
- `crates/xerotop-common/src/{theme,palette,tier}.rs` — `Theme`, graph palette,
  and the apply-tier classifier.
- `crates/xerotop-common/src/{sensors,header}.rs` — shared hwmon discovery,
  sensor defaults/palette and header glyph tables.
- `crates/xerotop-prefs-core/` — cxx bridge used by the Qt app. Rust remains
  the schema authority: it parses/validates TOML, resolves theme bundles via
  `select_theme()`, and preserves comments on Save (`toml_edit` merge).
- `qt-prefs/` — the C++ Qt Widgets app. Pages under `pages/`, the editable
  toml++ document in `document.{h,cpp}`, D-Bus calls in `client.{h,cpp}`.
- `src/prefs.rs` is gone; do not reintroduce an in-process GTK prefs window.

## Build / run

- `make build` → `target/release/xerotop` **and**
  `qt-prefs/build/xerotop-prefs` (CMake, Qt ≥ 6.5 Widgets/DBus/Svg).
  `cargo build --release` alone builds the bar; `make prefs` only the Qt app.
- Build green before committing: `cargo build --release`, `cargo test
  --workspace`, and `cmake --build qt-prefs/build`.
- Installed as a package (`/usr/bin/xerotop`, `/usr/bin/xerotop-prefs`), **not**
  symlinks. The labwc menu "XeroTop" item + autostart launch `/usr/bin/xerotop`
  (the package), so they run the *installed* build, not your dev tree.
- Dev iteration: `make link` symlinks both release binaries into `~/.local/bin`,
  so a rebuild updates them; `make run` / `make restart` rebuild + hot-swap the
  bar.
- To restart the running bar: `pkill xerotop && setsid -f xerotop >/dev/null 2>&1`.
- `xerotop --prefs` execs a sibling `xerotop-prefs`, then `PATH`; there is no
  in-process fallback. Run the dev prefs window directly:
  `XDG_CONFIG_HOME=… DISPLAY=:0 QT_QPA_PLATFORM=xcb ./qt-prefs/build/xerotop-prefs`.

## Live-apply tiers (preserve graph history!)

The bar deliberately avoids full rebuilds so scrolling graph history survives an
edit. Use the lightest tier that does the job:

- `restyle()` — CSS only (colors, fonts, opacity, **corner radius**). No rebuild.
- `relayout()` — window geometry (monitor, edge, length, align). No rebuild.
- `apply_mail()` / `apply_header()` — mail + header-command edits, applied live
  (the click handlers read their command live) without a rebuild.
- `apply()` — **full rebuild**: drops and recreates every panel, resetting all
  graph history. Only for structural changes (add/remove/reorder panels, edge
  flip, panel-content toggles).

`Apply` is versioned: prefs sends the revision its document was based on and
rejects stale replies; the prefs rebases bar-owned keys (`theme`, `temp.sensor`,
`header_button`) rather than reverting a theme the bar switched itself.
Qt text fields commit on `editingFinished` (Enter **and** focus-out) — do not
wire only `returnPressed`, or "type + Save" silently drops the edit. Spins,
combos and checks write immediately.

## Qt prefs theming

- Native by default: never call `setStyle`/`setPalette` unless fallback mode is
  selected. `followsUserTheme()` honours `QT_QPA_PLATFORMTHEME`,
  `QT_STYLE_OVERRIDE`, explicit `-style` args and non-stock style plugins
  (qt6ct, Kvantum, Breeze, …).
- `--theme=native|fallback|auto`; `auto` only falls back to a Fusion palette
  when nothing else is configured.
- Icons come from `QIcon::fromTheme`; colour swatches are custom-painted, not
  QSS backgrounds, so they survive Kvantum/Breeze.

## Adding themes  ⚠️

Themes live in `themes/<name>.toml` and are **palette + fonts only**. A theme may
technically also carry `[[header]]` and `[[sensors]]` tables, but a theme switch
**applies those to the user's config** — i.e. it overwrites the user's header
buttons / sensor colors. That machinery exists only for the prefs
"Save + panel colors" button (theme bundles are resolved in Rust by
`select_theme()`). **When adding a distributable color preset, include ONLY the
scalar palette/font fields — no `[[header]]` or `[[sensors]]` blocks.**
(`gkrellm`/`nyz` are correct references; strip any header blocks you copy from a
theme made via "Save + panel colors".)

Required fields (see any theme or `Theme::default()`): `font_family`, `background`,
`foreground`, `label`, `muted`, `font_small/normal/large`, `green cyan amber red
violet`, `led_on`, `graph_background`, `graph_background_opacity`. Use a Nerd Font
for `font_family` or the glyphs render as tofu (default: `FiraCode Nerd Font Mono`).

To ship a theme built into the binary, add it to `EMBEDDED_THEMES` in
`crates/xerotop-common/src/theme.rs` via `include_str!("../../../themes/<name>.toml")` —
then it shows in the prefs picker without a config-dir copy. Resolution order:
filesystem theme → embedded → default.

## Packaging

- `packaging/aur/PKGBUILD` (`xerotop-git`) builds from git and installs via
  `make install DESTDIR="$pkgdir" PREFIX=/usr` (a normal DESTDIR/PREFIX install;
  `make link` is the dev-only symlink shortcut). It ships both binaries and both
  desktop entries.
- `build()` runs `cargo build --frozen --release` and then configures/builds
  `qt-prefs` with CMake.
- `options=('!lto' '!debug')`: `!lto` because the `ring` crate (pulled in by the
  weather HTTPS fetch) ships non-LTO assembly and fails to link under makepkg's
  LTO; `!debug` skips an empty debug split package.
- Deps: `gtk4 gtk4-layer-shell ttf-firacode-nerd qt6-base qt6-svg`;
  makedeps add `git cargo cmake`; `brightnessctl` optdepend.
- Rebuild/install: `cd packaging/aur && makepkg -sfi`.
- `packaging/slackware/` packages the checkout it lives in (`SRC` defaults to
  the repo root, no `.info`/tarball): `cd packaging/slackware &&
  ./xerotop.SlackBuild`. It builds the bar with cargo and the Qt prefs app with
  CMake, then installs both binaries in a normal `$PKG/usr` tree.

## Commits

Clean, professional, conventional-style messages (`theme:`, `header:`, `prefs:`,
`packaging:` …). No cutesy language in commits. Do not add a model-specific
co-author trailer unless the user asks for one.
