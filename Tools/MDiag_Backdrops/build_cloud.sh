export RUSTC_BOOTSTRAP=1 PATH=/usr/lib/rust-1.97/bin:$PATH CARGO_TARGET_X86_64_PC_WINDOWS_GNU_LINKER=x86_64-w64-mingw32-gcc RUSTFLAGS="-C target-feature=+crt-static"
cargo build --release --target x86_64-pc-windows-gnu -Zbuild-std=std,panic_abort --target-dir /tmp/rt 2>&1 | tail -${1:-40}
