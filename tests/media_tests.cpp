// Asks the bus for the MediaAPI as PUP does, and decodes tests/media/clip.mp4
// through it: 64x32, 10 fps for 1 s (10 frames), with a 440 Hz AAC track.
//
// Usage: vpxhost_media_tests <folder with clip.mp4>

#include <cstdio>
#include <string>

#include "plugins/LoggingPlugin.h"
#include "vpxhost/MediaService.h"
#include "vpxhost/PluginBus.h"

namespace
{

int g_failures = 0;

void Expect(bool condition, const std::string& message)
{
  if (!condition)
  {
    std::fprintf(stderr, "FAIL: %s\n", message.c_str());
    ++g_failures;
  }
}

MediaAPI* AskForApi(vpxhost::PluginBus& bus)
{
  const MsgPluginAPI& api = bus.Api();
  const unsigned int id = api.GetMsgID(MEDIAPI_NAMESPACE, MEDIAPI_MSG_GET_API);
  MediaAPI* media = nullptr;
  api.BroadcastMsg(bus.HostEndpointId(), id, &media);
  api.ReleaseMsgID(id);
  return media;
}

}  // namespace

int main(int argc, char** argv)
{
  if (argc != 2)
  {
    std::fprintf(stderr, "usage: %s <folder with clip.mp4>\n", argv[0]);
    return 2;
  }
  const std::string folder = argv[1];

  vpxhost::PluginBus bus({"TestHost", "Test host", "libvpxhost media tests"},
                         [](unsigned int, const std::string&, const std::string&) {});
  std::string error;
  if (!bus.Initialize(folder, &error))
  {
    std::fprintf(stderr, "FAIL: bus: %s\n", error.c_str());
    return 1;
  }

  Expect(AskForApi(bus) == nullptr, "no MediaAPI before a MediaService answers");

  {
    std::string lastError;
    vpxhost::MediaService service(bus, [&](unsigned int level, const std::string& message)
                                  {
                                    if (level >= LPI_LVL_ERROR)
                                    {
                                      lastError = message;
                                    }
                                  });
    MediaAPI* api = AskForApi(bus);
    Expect(api == &vpxhost::MediaService::Api(), "the bus answers with the service's MediaAPI");
    if (api == nullptr)
    {
      return 1;
    }
    Expect(api->version == 1, "MediaAPI version 1");

    Expect(api->Open((folder + "/missing.mp4").c_str(), MEDIA_OPEN_DEFAULT) == nullptr,
           "a missing file does not open");
    Expect(!lastError.empty(), "a file that does not open is logged");

    Media media = api->Open((folder + "/clip.mp4").c_str(), MEDIA_OPEN_DEFAULT);
    Expect(media != nullptr, "clip.mp4 opens");
    if (media == nullptr)
    {
      return 1;
    }

    MediaInfo info{};
    api->GetInfo(media, &info);
    Expect(info.videoWidth == 64 && info.videoHeight == 32, "native size 64x32");
    Expect(info.frameRate > 9.9 && info.frameRate < 10.1, "10 fps");
    Expect(info.audioSampleRate == 44100, "audio at 44100 Hz");

    // Half size, as a PUP screen smaller than the video asks for.
    api->SetVideoFrameSize(media, 32, 16);

    int videoFrames = 0;
    unsigned int audioBytes = 0;
    bool sizeOk = true;
    bool pixelsOk = true;
    double lastPts = -1.0;
    bool ptsRising = true;
    for (int guard = 0; guard < 1000; ++guard)
    {
      MediaOutput output{};
      if (api->Read(media, &output) != 0 || output.type == MEDIA_OUT_ERROR)
      {
        Expect(false, "Read reports no error");
        break;
      }
      if (output.type == MEDIA_OUT_EOF)
      {
        break;
      }
      if (output.type == MEDIA_OUT_VIDEO)
      {
        ++videoFrames;
        ptsRising = ptsRising && output.pts > lastPts;
        lastPts = output.pts;
        const uint8_t* data = nullptr;
        unsigned int width = 0;
        unsigned int height = 0;
        if (!vpxhost::MediaService::FramePixels(media, output.videoFrame, &data, &width, &height) ||
            data == nullptr)
        {
          pixelsOk = false;
        }
        else
        {
          sizeOk = sizeOk && width == 32 && height == 16;
          // testsrc2 is colourful and opaque: some pixel is not black, alpha is 255.
          bool lit = false;
          for (unsigned int i = 0; i < width * height; ++i)
          {
            lit = lit || data[i * 4] != 0 || data[i * 4 + 1] != 0 || data[i * 4 + 2] != 0;
          }
          pixelsOk = pixelsOk && lit && data[3] == 255;
        }
        api->ReleaseFrame(media, output.videoFrame);
      }
      else if (output.type == MEDIA_OUT_AUDIO)
      {
        Expect(output.audioChannels == 2, "audio comes as stereo");
        audioBytes += output.audioSize;
      }
    }
    Expect(videoFrames == 10, "10 video frames, got " + std::to_string(videoFrames));
    Expect(ptsRising, "video timestamps rise");
    Expect(pixelsOk, "every frame has opaque, lit pixels");
    Expect(sizeOk, "frames come at the size asked for, 32x16");
    Expect(audioBytes > 0, "audio is decoded");

    Expect(api->Seek(media, 0.0) == 0, "seek back to the start");
    MediaOutput first{};
    bool video = false;
    for (int guard = 0; guard < 100 && !video; ++guard)
    {
      if (api->Read(media, &first) != 0 || first.type == MEDIA_OUT_EOF)
      {
        break;
      }
      video = first.type == MEDIA_OUT_VIDEO;
      if (video)
      {
        Expect(first.pts < 0.15, "the first frame after the seek is from the start");
        api->ReleaseFrame(media, first.videoFrame);
      }
    }
    Expect(video, "frames again after the seek");

    api->Close(media);
  }

  Expect(AskForApi(bus) == nullptr, "no MediaAPI once the service is gone");
  // A plugin that got the table before keeps a valid one: PUP closes its
  // sessions when the bus unloads it, after the host dropped the service.
  Expect(vpxhost::MediaService::Api().Open != nullptr && vpxhost::MediaService::Api().Close != nullptr,
         "the table outlives the service");
  bus.Shutdown();

  if (g_failures > 0)
  {
    std::fprintf(stderr, "%d failure(s)\n", g_failures);
    return 1;
  }
  std::printf("vpxhost_media_tests passed\n");
  return 0;
}
