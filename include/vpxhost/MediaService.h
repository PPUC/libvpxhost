#pragma once

// The host's media decoding for VPX plugins (MediaPlugin.h): PUP and FlexDMD
// no longer decode video themselves, they ask the host for a MediaAPI on the
// bus (namespace "Media", "GetAPI:1") and turn its frames into textures through
// VPXPluginAPI::UpdateTextureFromFrame. A host without them plays no video.
//
// The decoder is VPX's own (src/media/MediaPlayer.cpp of the vpinball checkout
// the SDK comes from), on FFmpeg. It is part of the optional vpxhost::media
// library (VPXHOST_BUILD_MEDIA), so that hosts which play no video do not
// link FFmpeg.

#include <cstdint>
#include <functional>
#include <string>

#include "plugins/MediaPlugin.h"

namespace vpxhost
{

class PluginBus;

class MediaService final
{
 public:
  // Called for the decoder's messages (FFmpeg missing, a file that does not
  // open). level is one of LPI_LVL_*. Without it they go to stderr.
  using LogHandler = std::function<void(unsigned int level, const std::string& message)>;

  // Answers the bus's MediaAPI requests from now on. Construct it after
  // PluginBus::Initialize and before loading a plugin that plays video: PUP
  // asks once, when it loads. Destroying it only stops the answers.
  explicit MediaService(PluginBus& bus, LogHandler log = {});
  ~MediaService();

  MediaService(const MediaService&) = delete;
  MediaService& operator=(const MediaService&) = delete;

  // The function table the bus hands out. It lives as long as the process, so
  // a plugin that got it may still close its sessions after the service is
  // gone (the bus unloads plugins after the host shuts down).
  static const MediaAPI& Api();

  // For the host's VPXPluginAPI::UpdateTextureFromFrame: the frame as tightly
  // packed sRGBA8 pixels (width * 4 bytes per row), owned by the session and
  // valid until the frame is released. The host then fills the texture as its
  // UpdateTexture does. Returns false for a frame without pixels.
  static bool FramePixels(Media media, MediaFrame frame, const uint8_t** data, unsigned int* width,
                          unsigned int* height);

 private:
  static void MSGPIAPI OnGetMediaApi(unsigned int msgId, void* context, void* msgData);

  PluginBus& m_bus;
  unsigned int m_getMediaApiId = 0;
};

}  // namespace vpxhost
