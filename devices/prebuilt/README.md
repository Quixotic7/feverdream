# Prebuilt devices for the page

Devices sent to us already built, as WebAssembly, for the page's own engine to load when it starts. Each is its
`.wasm` with a sha256 file beside it:

```
NAME.wasm
NAME.wasm.sha256        what `shasum -a 256 NAME.wasm` (or `sha256sum`) writes: the 64 hex digits first
```

`make web` copies both into `web/devices/prebuilt/` and lists the `.wasm` in `web/devices/index.json`, after the
devices built from source in `devices/`. At start the page reads each, works out its sha256 itself, and loads it only
if that is the one written beside it. One whose bytes differ, or that has no sha256 file, or whose file holds no
sha256, is not loaded, and the page says which and why (the line at the bottom, and its log). The project keeps a
missing device's values either way, and its place says what it needs.

To add one or a new version of one, after reviewing it:

```bash
cp ~/from-them/mycelium.wasm devices/prebuilt/
(cd devices/prebuilt && shasum -a 256 mycelium.wasm > mycelium.wasm.sha256)
make web
```

The sha256 is written here, by whoever reviewed the build, and not taken from the sender's own file: it pins the
build that was reviewed. A device's uid must not be one another device already has; the later one is refused.

Only the page loads from here. On the Move, a device is a library in `/data/UserData/feverdream/devices/`
(`devices/README.md`).
