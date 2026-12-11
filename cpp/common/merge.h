// Comment-preserving TOML merge, the C++ counterpart of the Rust
// `toml_edit`-based save path. Prefs edits a `toml::table`, but the file on
// disk may carry comments and a hand-written layout; rewriting the whole
// document would throw that away. This applies only the values whose TOML
// representation actually changed to the original text and leaves every
// untouched byte (comments included) alone.

#pragma once

#include <string>
#include <string_view>

namespace xerotop {

/// Apply `edited`'s values to `original`. Returns `edited` unchanged when the
/// original cannot be parsed (nothing to preserve) or when it uses a layout
/// this merger cannot patch safely.
std::string mergeConfigText(std::string_view original, std::string_view edited);

} // namespace xerotop
