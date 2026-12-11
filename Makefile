# xerotop — convenience wrapper around cargo + CMake.
# `make install` does a normal DESTDIR-aware install (both binaries, desktop
# entries, icon and license); `make link` is the dev shortcut that symlinks the
# release binaries onto ~/.local/bin so a plain rebuild updates them.

# Install prefix. Override for packaging: `make install DESTDIR="$$pkgdir" PREFIX=/usr`.
PREFIX  ?= /usr/local
DESTDIR ?=
BIN        = target/release/xerotop
PREFS_BUILD = qt-prefs/build
PREFS_BIN   = $(PREFS_BUILD)/xerotop-prefs
# Sibling copy the bar looks for when spawning prefs from a build tree.
PREFS_STAGE = target/release/xerotop-prefs

# C++/Qt bar under development (Phase 3+). The GTK bar stays the default until
# the port reaches parity; `run-qt` is the opt-in way to try the Qt bar.
QT_BUILD = build
QT_BIN   = $(QT_BUILD)/cpp/app/xerotop-qt

# Static landing page (www/) -> the kabyhills box, served at xerotop.com via Cloudflare.
SITE_HOST ?= kh
SITE_ROOT ?= /srv/www/xerotop

.PHONY: build bar prefs qt run run-qt run-rust restart install uninstall link unlink debug check fmt clean deploy-site

# Default: optimized build of both the GTK bar and the Qt prefs app. The
# symlinks from `make link` mean this alone updates `xerotop`/`xerotop-prefs`.
build: bar prefs

bar:
	cargo build --release

# Qt6 Widgets preferences window. CMake also builds the shared Rust bridge.
prefs:
	@test -f $(PREFS_BUILD)/CMakeCache.txt || \
		cmake -S qt-prefs -B $(PREFS_BUILD) -DCMAKE_BUILD_TYPE=Release
	cmake --build $(PREFS_BUILD) --parallel
	@mkdir -p $(dir $(PREFS_STAGE))
	@ln -sf $(CURDIR)/$(PREFS_BIN) $(PREFS_STAGE)

# Build, then launch in the foreground.
run: build
	./$(BIN)

# C++/Qt bar (bar + in-process prefs) under development.
qt:
	@test -f $(QT_BUILD)/CMakeCache.txt || \
		cmake -S . -B $(QT_BUILD) -DCMAKE_BUILD_TYPE=Release
	cmake --build $(QT_BUILD) --parallel

run-qt: qt
	./$(QT_BIN)

# Explicit alias for the GTK bar while both implementations exist.
run-rust: bar
	./$(BIN)

# Rebuild and hot-swap the running bar (same as the labwc "XeroTop" menu item).
restart: build
	-pkill -x xerotop
	@sleep 0.4
	setsid ./$(BIN) >/dev/null 2>&1 < /dev/null &
	@echo "xerotop restarted"

# Normal install: copy both binaries, desktop entries, icon and license under
# $(DESTDIR)$(PREFIX). DESTDIR-aware so packaging can stage it (the AUR PKGBUILD
# calls this from package()).
install: build
	install -Dm755 $(BIN) $(DESTDIR)$(PREFIX)/bin/xerotop
	install -Dm755 $(PREFS_BIN) $(DESTDIR)$(PREFIX)/bin/xerotop-prefs
	install -Dm644 assets/cc.xeron.xerotop.desktop $(DESTDIR)$(PREFIX)/share/applications/cc.xeron.xerotop.desktop
	install -Dm644 assets/xerotop-prefs.desktop $(DESTDIR)$(PREFIX)/share/applications/xerotop-prefs.desktop
	install -Dm644 assets/cc.xeron.xerotop.svg $(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/cc.xeron.xerotop.svg
	install -Dm644 LICENSE $(DESTDIR)$(PREFIX)/share/licenses/xerotop/LICENSE

uninstall:
	rm -f $(DESTDIR)$(PREFIX)/bin/xerotop
	rm -f $(DESTDIR)$(PREFIX)/bin/xerotop-prefs
	rm -f $(DESTDIR)$(PREFIX)/share/applications/cc.xeron.xerotop.desktop
	rm -f $(DESTDIR)$(PREFIX)/share/applications/xerotop-prefs.desktop
	rm -f $(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/cc.xeron.xerotop.svg
	rm -rf $(DESTDIR)$(PREFIX)/share/licenses/xerotop

# Dev shortcut: symlink both release binaries onto ~/.local/bin, so a plain
# `make build` / rebuild updates the running `xerotop`/`xerotop-prefs`.
link: build
	mkdir -p $(HOME)/.local/bin
	ln -sf $(CURDIR)/$(BIN) $(HOME)/.local/bin/xerotop
	ln -sf $(CURDIR)/$(PREFS_BIN) $(HOME)/.local/bin/xerotop-prefs
	@echo "linked ~/.local/bin/xerotop{,-prefs} -> $(CURDIR)"

unlink:
	rm -f $(HOME)/.local/bin/xerotop
	rm -f $(HOME)/.local/bin/xerotop-prefs

# Fast unoptimized build for iterating on logic.
debug:
	cargo build

check:
	cargo check

fmt:
	cargo fmt

clean:
	cargo clean
	rm -rf $(PREFS_BUILD)

# Mirror www/ to the server (--delete so renamed/removed assets don't linger)
# and restore SELinux labels so freshly-rsynced images don't 403.
deploy-site:
	rsync -avz --delete --rsync-path="sudo rsync" www/ $(SITE_HOST):$(SITE_ROOT)/
	ssh $(SITE_HOST) 'sudo restorecon -Rv $(SITE_ROOT)/'
	@echo "deployed www/ -> $(SITE_HOST):$(SITE_ROOT)  (https://xerotop.com)"
