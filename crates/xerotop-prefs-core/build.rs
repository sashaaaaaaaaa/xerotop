//! Build the `cxx` bridge and publish its generated C++ headers at a stable
//! path, because CMake (not cargo) compiles the Qt application and needs to
//! find them. `OUT_DIR` is target-specific and hashed, so copy the bridge tree
//! up to `<cargo-target>/<profile>/prefs-bridge/`.

use std::path::{Path, PathBuf};

fn main() {
    cxx_build::bridge("src/lib.rs")
        .std("c++17")
        .compile("xerotop-prefs-core-bridge");
    println!("cargo:rerun-if-changed=src/lib.rs");

    let out = PathBuf::from(std::env::var_os("OUT_DIR").expect("OUT_DIR"));
    // Only the include tree is useful to CMake; the sources and the `crate`
    // symlink in `cxxbridge/` must not be copied (following that symlink would
    // drag the whole Rust crate along).
    let bridge = out.join("cxxbridge").join("include");
    // OUT_DIR = <target>/<profile>/build/<pkg>-<hash>/out
    let target_profile = out
        .ancestors()
        .nth(4)
        .map(Path::to_path_buf)
        .unwrap_or_else(|| out.clone());
    let published = target_profile.join("prefs-bridge");
    let _ = std::fs::remove_dir_all(&published);
    if let Err(e) = copy_tree(&bridge, &published.join("include")) {
        println!("cargo:warning=cannot publish prefs cxx headers: {e}");
    }
}

fn copy_tree(from: &Path, to: &Path) -> std::io::Result<()> {
    std::fs::create_dir_all(to)?;
    for entry in std::fs::read_dir(from)? {
        let entry = entry?;
        let dest = to.join(entry.file_name());
        if entry.file_type()?.is_dir() {
            copy_tree(&entry.path(), &dest)?;
        } else {
            std::fs::copy(entry.path(), dest)?;
        }
    }
    Ok(())
}
