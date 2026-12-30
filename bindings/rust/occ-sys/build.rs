use std::env;
use std::path::PathBuf;

fn main() {
    if let Ok(lib_dir) = env::var("OCC_LIB_DIR") {
        println!("cargo:rustc-link-search=native={}", lib_dir);
    } else {
        let manifest_dir = PathBuf::from(env::var("CARGO_MANIFEST_DIR").unwrap());
        let repo_root = manifest_dir.join("../../..");
        for rel in ["build/bin/Release", "build/bin/Debug", "build/bin", "build/lib/Release", "build/lib"] {
            let p = repo_root.join(rel);
            if p.exists() {
                println!("cargo:rustc-link-search=native={}", p.display());
            }
        }
    }
    println!("cargo:rustc-link-lib=dylib=occ");
    println!("cargo:rerun-if-env-changed=OCC_LIB_DIR");
}
