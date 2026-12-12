# AGENTS.md

## Scope

`libvpxhost` is the VPX plugin host shared by `ppuc` and the ColorizingDMD
editor. It holds what both need to host VPX message plugins and nothing
application-specific: no SDL, no Qt, no PinMAME.

- `include/vpxhost/PluginBus.h`, `src/PluginBus.cpp`: the bus. Started as
  `ppuc/src/PluginBus.*`; ppuc moves to this library.
- `include/vpxhost/MediaService.h`, `src/MediaService.cpp`: the host's
  `MediaAPI` (`plugins/MediaPlugin.h`), which PUP and FlexDMD ask the host for
  since vpinball bc03310 instead of decoding video themselves. Its own target,
  `vpxhost::media` (`VPXHOST_BUILD_MEDIA`), because it links FFmpeg. The decoder
  is VPX's `src/media/MediaPlayer.cpp`, compiled from the vpinball checkout like
  `MsgPluginManager.cpp`; `src/media/core/stdafx.h` stands in for VPX's
  precompiled header it includes. Do not copy VPX's decoder in.
- `tests/`: `vpxhost_tests` drives the bus against `tests/testplugin`, a plugin
  that reports through the host's logging API what it was given.
  `vpxhost_media_tests` asks the bus for the `MediaAPI` and decodes
  `tests/media/clip.mp4` (64x32, 10 fps, 1 s, with an AAC track).

## Rules

- Keep it free of application dependencies. Something only one application
  needs stays in that application; something both need moves here.
- The plugin SDK is not vendored. It comes from the vpinball checkout passed as
  `VPXHOST_VPINBALL_DIR`. Keep `VPINBALL_SHA` in the workflow equal to the one
  `ppuc/platforms/config.sh` pins.
- Every behaviour of the bus a plugin can observe gets a check in
  `tests/plugin_bus_tests.cpp`, through the test plugin: real plugins fail
  silently when a host gets it wrong.
- One bus per process (the SDK's C APIs have no context pointer).
- A host that serves `MediaAPI` must also fill `VPXPluginAPI::UpdateTextureFromFrame`
  (with `MediaService::FramePixels` and its own `UpdateTexture`): PUP calls it
  for every video frame.

## Build And Validation

```sh
cmake -S . -B build -DVPXHOST_VPINBALL_DIR=<vpinball checkout> -DVPXHOST_BUILD_MEDIA=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

In the PPUC workspace a checkout is at `../ppuc/external/vpinball/vpinball`.
FFmpeg comes from pkg-config, or from `VPXHOST_FFMPEG_INCLUDE_DIR` and
`VPXHOST_FFMPEG_LIBRARY_DIR` (ppuc passes the FFmpeg it builds for the VPX
plugins, under `third-party/` of its vpinball checkout).
