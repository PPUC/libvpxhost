# libvpxhost

Hosts [VPX](https://github.com/vpinball/vpinball) message plugins in an
application that is not VPX: the plugin bus (`MsgPluginManager` of the VPX
plugin SDK), plugin discovery and loading, the settings answers, the script
class registry and the logging API.

It is shared by the PPUC applications:

- [ppuc](https://github.com/PPUC/ppuc): runs PinMAME, PUP, AltSound, B2S and
  DMD output as VPX plugins on a real machine.
- [PPUC Colorizing DMD](https://github.com/PPUC/PPUC-Colorizing-DMD): the Serum
  colorization editor, for DMD output, PuP testing and video import.

## Use

```cpp
#include "vpxhost/PluginBus.h"

vpxhost::PluginBus bus({"MyApp", "My application", "Hosts VPX plugins"});
std::string error;
if (!bus.Initialize("/path/to/plugins", &error)) { /* error says why */ }
bus.SetSettingOverride("PUP", "PUPFolder", "/media/pupvideos");
bus.LoadPluginById("PUP");
// In the main loop:
bus.Process();
```

- One bus per process; it is not thread safe. Construct it on the thread that
  runs the main loop and keep it alive longer than everything that uses a
  plugin.
- The plugin folder holds one folder per plugin with its `plugin.cfg` and
  library, as VPX ships them.
- `AddPluginFolder` scans one more folder after `Initialize`, such as plugins
  the user installed beside those the application ships. A plugin whose id
  was found in an earlier folder is skipped.
- Settings: plugins get the host's override, or their own default. Every
  setting type of the SDK takes an override (string, folder, file, bool, int,
  float). Set overrides before the plugin is loaded.
- Logging: the second constructor argument receives the bus's own messages and
  every plugin's log lines; without it they go to stdout.

### Video for PUP and FlexDMD

Since vpinball bc03310 these plugins do not decode video themselves: they ask
the host for a `MediaAPI` (`plugins/MediaPlugin.h`) and turn its frames into
textures through `VPXPluginAPI::UpdateTextureFromFrame`. Without both, PUP
plays no video. `vpxhost::media` provides the first, on VPX's own decoder:

```cpp
#include "vpxhost/MediaService.h"

vpxhost::PluginBus bus(...);
bus.Initialize(pluginDir, &error);
vpxhost::MediaService media(bus);  // before loading PUP, which asks when it loads
bus.LoadPluginById("PUP");

// In the host's VPXPluginAPI:
void UpdateTextureFromFrame(Media m, MediaFrame frame, VPXTexture* texture)
{
  const uint8_t* rgba; unsigned int w, h;
  if (vpxhost::MediaService::FramePixels(m, frame, &rgba, &w, &h))
    UpdateTexture(texture, w, h, VPXTEXFMT_sRGBA8, rgba);  // the host's own
}
```

## Build

The plugin SDK comes from a vpinball checkout, the one the application builds
its plugins from:

```sh
cmake -S . -B build -DVPXHOST_VPINBALL_DIR=/path/to/vpinball
cmake --build build
ctest --test-dir build --output-on-failure
```

Only `plugins/plugins/`, `src/media/` and a few headers of
`third-party/include/` (mINI, plog, unordered_dense, stl.h) are used; see
`.github/workflows/libvpxhost.yml` for a sparse checkout of just those. CI uses
vpinball at the commit ppuc pins (`VPINBALL_SHA` in `ppuc/platforms/config.sh`).

`-DVPXHOST_BUILD_MEDIA=ON` adds `vpxhost::media`, which links FFmpeg
(avcodec, avformat, avutil, swresample, swscale): from pkg-config, or from
`VPXHOST_FFMPEG_INCLUDE_DIR` and `VPXHOST_FFMPEG_LIBRARY_DIR`. On Windows VPX's
decoder opens the FFmpeg DLLs next to the executable at run time, under VPX's
names, so only the headers are needed to build.

The result is a static library, `vpxhost::vpxhost`, which carries the SDK's
include folders. As a subproject:

```cmake
set(VPXHOST_VPINBALL_DIR "${VPINBALL_DIR}")
add_subdirectory(libvpxhost)
target_link_libraries(myapp PRIVATE vpxhost::vpxhost)   # or vpxhost::media
```

## License

GPLv3 or later, as the VPX plugin SDK it compiles in.
