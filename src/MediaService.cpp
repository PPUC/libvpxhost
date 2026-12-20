#include "vpxhost/MediaService.h"

#include <cstdio>
#include <mutex>
#include <utility>

#include <plog/Appenders/IAppender.h>
#include <plog/Init.h>
#include <plog/Log.h>

#include "plugins/LoggingPlugin.h"
#include "vpxhost/PluginBus.h"
#include "media/MediaPlayer.h"

// VPX's decoder logs through plog. vpxhost::media compiles it with a plog
// instance of its own (PLOG_DEFAULT_INSTANCE_ID, set in CMakeLists.txt), so a
// host that uses plog itself keeps its own logger; this file feeds that
// instance into the service's log handler.

namespace vpxhost
{
namespace
{

// Never destroyed. ppuc keeps its MediaService in a namespace-scope
// unique_ptr, so ~MediaService runs during static teardown at exit(), in an
// order across translation units the language leaves open. A mutex destroyed
// before it made the lock there throw, and std::terminate abort the process.
// plog may also log during teardown through the forwarder below.
struct LogState
{
  std::mutex mutex;
  MediaService::LogHandler handler;
};

LogState& Log()
{
  static LogState* const state = new LogState;
  return *state;
}

unsigned int LevelOf(plog::Severity severity)
{
  switch (severity)
  {
    case plog::fatal:
    case plog::error:
      return LPI_LVL_ERROR;
    case plog::warning:
      return LPI_LVL_WARN;
    case plog::info:
      return LPI_LVL_INFO;
    default:
      return LPI_LVL_DEBUG;
  }
}

class LogForwarder final : public plog::IAppender
{
 public:
  void write(const plog::Record& record) override
  {
    const std::string message = record.getMessage();
    LogState& log = Log();
    std::lock_guard lock(log.mutex);
    if (log.handler)
    {
      log.handler(LevelOf(record.getSeverity()), message);
    }
    else
    {
      std::fprintf(stderr, "[Media] %s\n", message.c_str());
    }
  }
};

void InstallLogForwarder()
{
  static LogForwarder* const forwarder = new LogForwarder;  // see LogState
  static std::once_flag once;
  std::call_once(once, [] { plog::init<PLOG_DEFAULT_INSTANCE_ID>(plog::info, forwarder); });
}

VPX::MediaPlayer* Player(Media media) { return static_cast<VPX::MediaPlayer*>(media); }

Media MSGPIAPI Open(const char* path, unsigned int flags)
{
  if (path == nullptr || flags != MEDIA_OPEN_DEFAULT)
  {
    return nullptr;
  }
  VPX::MediaPlayer* media = VPX::MediaPlayer::TryOpen(path);
  if (media == nullptr)  // FFmpeg is not available
  {
    return nullptr;
  }
  if (!media->IsOpen())
  {
    delete media;
    return nullptr;
  }
  return media;
}

void MSGPIAPI GetInfo(Media media, MediaInfo* info)
{
  if (media != nullptr && info != nullptr)
  {
    Player(media)->GetInfo(info);
  }
}

int MSGPIAPI Read(Media media, MediaOutput* output)
{
  if (media == nullptr || output == nullptr)
  {
    return -1;
  }
  return Player(media)->Read(output);
}

int MSGPIAPI Seek(Media media, double position)
{
  if (media == nullptr)
  {
    return -1;
  }
  return Player(media)->Seek(position);
}

void MSGPIAPI SetVideoFrameSize(Media media, unsigned int width, unsigned int height)
{
  if (media != nullptr)
  {
    Player(media)->SetVideoFrameSize(width, height);
  }
}

void MSGPIAPI ReleaseFrame(Media media, MediaFrame frame)
{
  if (media != nullptr)
  {
    Player(media)->ReleaseFrame(frame);
  }
}

int MSGPIAPI GetFramePixels(Media media, MediaFrame frame, const uint8_t** data, unsigned int* width,
                            unsigned int* height)
{
  if (media == nullptr || frame == nullptr || data == nullptr || width == nullptr || height == nullptr)
  {
    return -1;
  }
  return Player(media)->GetFramePixels(frame, data, width, height);
}

void MSGPIAPI Close(Media media) { delete Player(media); }

}  // namespace

MediaService::MediaService(PluginBus& bus, LogHandler log) : m_bus(bus)
{
  {
    LogState& state = Log();
    std::lock_guard lock(state.mutex);
    state.handler = std::move(log);
  }
  InstallLogForwarder();

  const MsgPluginAPI& api = m_bus.Api();
  m_getMediaApiId = api.GetMsgID(MEDIAPI_NAMESPACE, MEDIAPI_MSG_GET_API);
  api.SubscribeMsg(m_bus.HostEndpointId(), m_getMediaApiId, OnGetMediaApi, this);
}

MediaService::~MediaService()
{
  const MsgPluginAPI& api = m_bus.Api();
  api.UnsubscribeMsg(m_getMediaApiId, OnGetMediaApi, this);
  api.ReleaseMsgID(m_getMediaApiId);
  LogState& log = Log();
  std::lock_guard lock(log.mutex);
  log.handler = {};
}

const MediaAPI& MediaService::Api()
{
  static const MediaAPI api = {
      .version = 1,
      .Open = Open,
      .GetInfo = GetInfo,
      .Read = Read,
      .Seek = Seek,
      .SetVideoFrameSize = SetVideoFrameSize,
      .ReleaseFrame = ReleaseFrame,
      .GetFramePixels = GetFramePixels,
      .Close = Close,
  };
  return api;
}

bool MediaService::FramePixels(Media media, MediaFrame frame, const uint8_t** data, unsigned int* width,
                               unsigned int* height)
{
  return GetFramePixels(media, frame, data, width, height) == 0;
}

void MSGPIAPI MediaService::OnGetMediaApi(unsigned int, void*, void* msgData)
{
  if (msgData != nullptr)
  {
    // The SDK hands out non-const tables; plugins only call through it.
    *static_cast<MediaAPI**>(msgData) = const_cast<MediaAPI*>(&Api());
  }
}

}  // namespace vpxhost
