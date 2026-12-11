# Vendored dependencies

## toml++ (`toml.hpp`)

- Version: 3.5.1 (`master` at vendoring time)
- Upstream: https://github.com/marzer/tomlplusplus
- License: MIT (SPDX header retained in the file)

Single-header, header-only build (`TOML_HEADER_ONLY` is implicit when included
directly like this). Vendored so the Qt app builds offline and without a
system `tomlplusplus` package.
