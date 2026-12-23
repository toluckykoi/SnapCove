// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 音频采集

#pragma once

#include <QString>

#include <functional>
#include <memory>

namespace snapcove
{

class SnapCoveAudioCapture final
{
  public:
    enum class Source
    {
        Microphone,
        SystemAudio
    };

    using SampleHandler = std::function<void(const qint16* samples, int frames, int channels)>;

    SnapCoveAudioCapture();
    ~SnapCoveAudioCapture();

    SnapCoveAudioCapture(const SnapCoveAudioCapture&) = delete;
    SnapCoveAudioCapture& operator=(const SnapCoveAudioCapture&) = delete;

    static bool hasDevice(Source source, QString* error = nullptr);

    bool start(Source source, SampleHandler handler, int* sampleRate, int* channels,
               QString* error = nullptr);
    void stop();
    bool isRunning() const;

    static bool saveAndBoostMicrophoneVolume(QString* error = nullptr);
    static void restoreMicrophoneVolume();

  private:
    class Impl;
    std::unique_ptr<Impl> snapCoveImpl_;
};

}
