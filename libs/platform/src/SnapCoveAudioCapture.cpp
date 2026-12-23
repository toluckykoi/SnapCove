// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 音频采集实现

#include <snapcove/SnapCoveAudioCapture.h>

#include <QDebug>
#include <QMutex>
#include <QString>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <exception>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

#if defined(Q_OS_WIN)
#include <audioclient.h>
#include <endpointvolume.h>
#include <mmdeviceapi.h>
#include <windows.h>
#endif

#if defined(Q_OS_MACOS)
#include <snapcove/SnapCoveMacSupport.h>
#endif

namespace snapcove
{

#if defined(Q_OS_WIN)

namespace
{

const CLSID snapCoveCLSID_MMDeviceEnumerator = {
    0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}};
const IID snapCoveIID_IMMDeviceEnumerator = {
    0xA95664D2, 0x9614, 0x4F35, {0xA7, 0x46, 0xDE, 0x8D, 0xB6, 0x36, 0x17, 0xE6}};
const IID snapCoveIID_IAudioClient = {
    0x1CB9AD4C, 0xDBFA, 0x4C32, {0xB1, 0x78, 0xC2, 0xF5, 0x68, 0xA7, 0x03, 0xB2}};
const IID snapCoveIID_IAudioCaptureClient = {
    0xC8ADBD64, 0xE71E, 0x48A0, {0xA4, 0xDE, 0x18, 0x5C, 0x39, 0x5C, 0xD3, 0x17}};
const IID snapCoveIID_IAudioEndpointVolume = {
    0x5CDF2C82, 0x841E, 0x4546, {0x97, 0x22, 0x0C, 0xF7, 0x40, 0x78, 0x22, 0x9A}};

struct SnapCoveComGuard
{
    bool initialized = false;
    SnapCoveComGuard()
    {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
        if (hr == RPC_E_CHANGED_MODE)
        {
            hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
        }
        initialized = SUCCEEDED(hr);
    }
    ~SnapCoveComGuard()
    {
        if (initialized)
        {
            CoUninitialize();
        }
    }
};

template <typename T> void snapCoveSafeRelease(T** pointer)
{
    if (*pointer)
    {
        (*pointer)->Release();
        *pointer = nullptr;
    }
}

struct SnapCoveSavedVolume
{
    bool valid = false;
    bool muted = false;
    float level = 0.0f;
};
SnapCoveSavedVolume snapCoveSavedMicrophoneVolume;
QMutex snapCoveSavedMicrophoneVolumeMutex;

}

class SnapCoveAudioCapture::Impl
{
  public:
    bool start(SnapCoveAudioCapture::Source source, SnapCoveAudioCapture::SampleHandler handler,
               int* sampleRate, int* channels, QString* error)
    {
        stop();
        snapCoveStopping_.store(false);
        snapCoveSource_ = source;
        snapCoveHandler_ = std::move(handler);
        {
            std::lock_guard<std::mutex> lock(snapCoveStartMutex_);
            snapCoveStartDone_ = false;
            snapCoveStartOk_ = false;
            snapCoveStartError_.clear();
        }
        snapCoveThread_ = std::thread(&Impl::captureLoop, this);

        std::unique_lock<std::mutex> lock(snapCoveStartMutex_);
        const bool ready = snapCoveStartCv_.wait_for(lock, std::chrono::seconds(15),
                                                     [this] { return snapCoveStartDone_; });
        if (!ready)
        {
            lock.unlock();
            snapCoveStopping_.store(true);
            if (snapCoveThread_.joinable())
            {
                snapCoveThread_.join();
            }
            if (error)
            {
                *error = QStringLiteral("音频采集初始化超时");
            }
            return false;
        }
        const bool ok = snapCoveStartOk_;
        const QString startError = snapCoveStartError_;
        const int rate = snapCoveStartRate_;
        const int channelCount = snapCoveStartChannels_;
        lock.unlock();
        if (!ok)
        {
            snapCoveStopping_.store(true);
            if (snapCoveThread_.joinable())
            {
                snapCoveThread_.join();
            }
            if (error)
            {
                *error = startError;
            }
            return false;
        }
        if (sampleRate)
        {
            *sampleRate = rate;
        }
        if (channels)
        {
            *channels = channelCount;
        }
        return true;
    }

    bool setupStream(QString* error)
    {
        IMMDeviceEnumerator* enumerator = nullptr;
        HRESULT hr = CoCreateInstance(snapCoveCLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                      snapCoveIID_IMMDeviceEnumerator,
                                      reinterpret_cast<void**>(&enumerator));
        if (FAILED(hr))
        {
            if (error)
            {
                *error = QStringLiteral("音频设备枚举失败 (%1)").arg(long(hr));
            }
            return false;
        }

        IMMDevice* device = nullptr;
        const EDataFlow flow =
            snapCoveSource_ == SnapCoveAudioCapture::Source::Microphone ? eCapture : eRender;
        hr = enumerator->GetDefaultAudioEndpoint(flow, eConsole, &device);
        snapCoveSafeRelease(&enumerator);
        if (FAILED(hr) || !device)
        {
            if (error)
            {
                *error = snapCoveSource_ == SnapCoveAudioCapture::Source::Microphone
                             ? QStringLiteral("No microphone device detected")
                             : QStringLiteral("No system audio device detected");
            }
            return false;
        }

        IAudioClient* client = nullptr;
        hr = device->Activate(snapCoveIID_IAudioClient, CLSCTX_ALL, nullptr,
                              reinterpret_cast<void**>(&client));
        if (FAILED(hr))
        {
            snapCoveSafeRelease(&device);
            if (error)
            {
                *error = QStringLiteral("音频客户端激活失败 (%1)").arg(long(hr));
            }
            return false;
        }

        WAVEFORMATEX* mixFormat = nullptr;
        hr = client->GetMixFormat(&mixFormat);
        if (FAILED(hr) || !mixFormat)
        {
            snapCoveSafeRelease(&client);
            snapCoveSafeRelease(&device);
            if (error)
            {
                *error = QStringLiteral("音频混音格式获取失败");
            }
            return false;
        }

        const DWORD flags = snapCoveSource_ == SnapCoveAudioCapture::Source::SystemAudio
                                ? AUDCLNT_STREAMFLAGS_LOOPBACK
                                : 0;
        hr = client->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, 20000000, 0, mixFormat, nullptr);
        if (FAILED(hr))
        {
            CoTaskMemFree(mixFormat);
            snapCoveSafeRelease(&client);
            snapCoveSafeRelease(&device);
            if (error)
            {
                *error = QStringLiteral("音频流初始化失败 (%1)").arg(long(hr));
            }
            return false;
        }

        IAudioCaptureClient* captureClient = nullptr;
        hr = client->GetService(snapCoveIID_IAudioCaptureClient,
                                reinterpret_cast<void**>(&captureClient));
        if (FAILED(hr) || !captureClient)
        {
            CoTaskMemFree(mixFormat);
            snapCoveSafeRelease(&client);
            snapCoveSafeRelease(&device);
            if (error)
            {
                *error = QStringLiteral("音频采集客户端获取失败 (%1)").arg(long(hr));
            }
            return false;
        }

        int rate = 48000;
        int channelCount = 2;
        bool floatSource = true;
        const bool supportedTag = mixFormat->wFormatTag == WAVE_FORMAT_PCM ||
                                  mixFormat->wFormatTag == WAVE_FORMAT_IEEE_FLOAT ||
                                  mixFormat->wFormatTag == WAVE_FORMAT_EXTENSIBLE;
        if (!supportedTag)
        {
            const WORD formatTag = mixFormat->wFormatTag;
            CoTaskMemFree(mixFormat);
            snapCoveSafeRelease(&captureClient);
            snapCoveSafeRelease(&client);
            snapCoveSafeRelease(&device);
            if (error)
            {
                *error = QStringLiteral("不支持的音频格式标签 (%1)").arg(int(formatTag));
            }
            return false;
        }
        {
            rate = int(mixFormat->nSamplesPerSec);
            channelCount = int(mixFormat->nChannels);
            if (mixFormat->wFormatTag == WAVE_FORMAT_EXTENSIBLE)
            {
                const auto* ext = reinterpret_cast<const WAVEFORMATEXTENSIBLE*>(mixFormat);
                if (ext->SubFormat == KSDATAFORMAT_SUBTYPE_IEEE_FLOAT)
                {
                    floatSource = true;
                }
                else if (ext->SubFormat == KSDATAFORMAT_SUBTYPE_PCM)
                {
                    floatSource = false;
                }
                else
                {
                    CoTaskMemFree(mixFormat);
                    snapCoveSafeRelease(&captureClient);
                    snapCoveSafeRelease(&client);
                    snapCoveSafeRelease(&device);
                    if (error)
                    {
                        *error = QStringLiteral("不支持的扩展音频子格式");
                    }
                    return false;
                }
            }
            else
            {
                floatSource = mixFormat->wFormatTag == WAVE_FORMAT_IEEE_FLOAT ||
                              (mixFormat->wBitsPerSample == 32 &&
                               mixFormat->wFormatTag == WAVE_FORMAT_IEEE_FLOAT);
            }
            if (!floatSource && mixFormat->wBitsPerSample != 16)
            {
                const int bitsPerSample = int(mixFormat->wBitsPerSample);
                CoTaskMemFree(mixFormat);
                snapCoveSafeRelease(&captureClient);
                snapCoveSafeRelease(&client);
                snapCoveSafeRelease(&device);
                if (error)
                {
                    *error = QStringLiteral("不支持的音频采样格式 (%1 bit)").arg(bitsPerSample);
                }
                return false;
            }
            if (floatSource && mixFormat->wBitsPerSample != 32)
            {
                const int bitsPerSample = int(mixFormat->wBitsPerSample);
                CoTaskMemFree(mixFormat);
                snapCoveSafeRelease(&captureClient);
                snapCoveSafeRelease(&client);
                snapCoveSafeRelease(&device);
                if (error)
                {
                    *error = QStringLiteral("不支持的浮点音频位深 (%1 bit)").arg(bitsPerSample);
                }
                return false;
            }
        }
        CoTaskMemFree(mixFormat);

        if (FAILED(client->Start()))
        {
            snapCoveSafeRelease(&captureClient);
            snapCoveSafeRelease(&client);
            snapCoveSafeRelease(&device);
            if (error)
            {
                *error = QStringLiteral("音频流启动失败");
            }
            return false;
        }

        snapCoveClient_ = client;
        snapCoveCaptureClient_ = captureClient;
        snapCoveDevice_ = device;
        snapCoveFloatSource_ = floatSource;
        snapCoveChannels_ = channelCount;
        snapCoveRate_ = rate;
        return true;
    }

    void stop()
    {
        snapCoveStopping_.store(true);
        if (snapCoveThread_.joinable())
        {
            snapCoveThread_.join();
        }
        std::lock_guard<std::mutex> lock(snapCoveStateMutex_);
        if (snapCoveClient_)
        {
            snapCoveClient_->Stop();
        }
        snapCoveSafeRelease(&snapCoveCaptureClient_);
        snapCoveSafeRelease(&snapCoveClient_);
        snapCoveSafeRelease(&snapCoveDevice_);
    }

    void captureLoop()
    {
        SnapCoveComGuard com;
        QString setupError;
        bool setupOk = false;
        if (!com.initialized)
        {
            setupError = QStringLiteral("COM 初始化失败");
        }
        else
        {
            setupOk = setupStream(&setupError);
        }
        {
            std::lock_guard<std::mutex> lock(snapCoveStartMutex_);
            snapCoveStartDone_ = true;
            snapCoveStartOk_ = setupOk;
            snapCoveStartError_ = setupError;
            snapCoveStartRate_ = snapCoveRate_;
            snapCoveStartChannels_ = snapCoveChannels_;
        }
        snapCoveStartCv_.notify_all();
        if (!setupOk)
        {
            return;
        }

        while (!snapCoveStopping_.load())
        {
            Sleep(10);
            IAudioCaptureClient* captureClient = nullptr;
            {
                std::lock_guard<std::mutex> lock(snapCoveStateMutex_);
                captureClient = snapCoveCaptureClient_;
            }
            if (!captureClient)
            {
                continue;
            }
            UINT32 packetLength = 0;
            while (!snapCoveStopping_.load() &&
                   captureClient->GetNextPacketSize(&packetLength) == S_OK && packetLength > 0)
            {
                BYTE* data = nullptr;
                UINT32 frames = 0;
                DWORD flags = 0;
                if (captureClient->GetBuffer(&data, &frames, &flags, nullptr, nullptr) != S_OK)
                {
                    break;
                }
                try
                {
                    if (snapCoveHandler_ && frames > 0)
                    {
                        const int channelCount = snapCoveChannels_;
                        snapCoveScratch_.resize(size_t(frames) * size_t(channelCount));
                        if (flags & AUDCLNT_BUFFERFLAGS_SILENT)
                        {
                            std::memset(snapCoveScratch_.data(), 0,
                                        snapCoveScratch_.size() * sizeof(qint16));
                        }
                        else if (snapCoveFloatSource_)
                        {
                            const float* source = reinterpret_cast<const float*>(data);
                            const size_t count = size_t(frames) * size_t(channelCount);
                            for (size_t i = 0; i < count; ++i)
                            {
                                float value = source[i];
                                if (!std::isfinite(value))
                                {
                                    value = 0.0f;
                                }
                                else if (value > 1.0f)
                                {
                                    value = 1.0f;
                                }
                                else if (value < -1.0f)
                                {
                                    value = -1.0f;
                                }
                                snapCoveScratch_[i] = qint16(value * 32767.0f);
                            }
                        }
                        else
                        {
                            std::memcpy(snapCoveScratch_.data(), data,
                                        size_t(frames) * size_t(channelCount) * sizeof(qint16));
                        }
                        snapCoveHandler_(snapCoveScratch_.data(), int(frames), channelCount);
                    }
                }
                catch (const std::exception& ex)
                {
                    qWarning() << "SnapCoveAudioCapture: sample handler exception:" << ex.what();
                    captureClient->ReleaseBuffer(frames);
                    snapCoveStopping_.store(true);
                    break;
                }
                catch (...)
                {
                    qWarning() << "SnapCoveAudioCapture: unknown sample handler exception";
                    captureClient->ReleaseBuffer(frames);
                    snapCoveStopping_.store(true);
                    break;
                }
                captureClient->ReleaseBuffer(frames);
            }
        }

        std::lock_guard<std::mutex> lock(snapCoveStateMutex_);
        if (snapCoveClient_)
        {
            snapCoveClient_->Stop();
        }
        snapCoveSafeRelease(&snapCoveCaptureClient_);
        snapCoveSafeRelease(&snapCoveClient_);
        snapCoveSafeRelease(&snapCoveDevice_);
    }

    std::thread snapCoveThread_;
    std::atomic_bool snapCoveStopping_{false};
    std::mutex snapCoveStartMutex_;
    std::condition_variable snapCoveStartCv_;
    bool snapCoveStartDone_ = false;
    bool snapCoveStartOk_ = false;
    QString snapCoveStartError_;
    int snapCoveStartRate_ = 48000;
    int snapCoveStartChannels_ = 2;
    SnapCoveAudioCapture::Source snapCoveSource_ = SnapCoveAudioCapture::Source::Microphone;
    std::mutex snapCoveStateMutex_;
    IAudioClient* snapCoveClient_ = nullptr;
    IAudioCaptureClient* snapCoveCaptureClient_ = nullptr;
    IMMDevice* snapCoveDevice_ = nullptr;
    bool snapCoveFloatSource_ = true;
    int snapCoveRate_ = 48000;
    int snapCoveChannels_ = 2;
    SnapCoveAudioCapture::SampleHandler snapCoveHandler_;
    std::vector<qint16> snapCoveScratch_;
};

bool SnapCoveAudioCapture::hasDevice(Source source, QString* error)
{
    SnapCoveComGuard com;
    if (!com.initialized)
    {
        if (error)
        {
            *error = QStringLiteral("COM 初始化失败");
        }
        return false;
    }
    IMMDeviceEnumerator* enumerator = nullptr;
    HRESULT hr =
        CoCreateInstance(snapCoveCLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL,
                         snapCoveIID_IMMDeviceEnumerator, reinterpret_cast<void**>(&enumerator));
    if (FAILED(hr))
    {
        if (error)
        {
            *error = QStringLiteral("音频设备枚举失败");
        }
        return false;
    }
    IMMDevice* device = nullptr;
    hr = enumerator->GetDefaultAudioEndpoint(source == Source::Microphone ? eCapture : eRender,
                                             eConsole, &device);
    snapCoveSafeRelease(&enumerator);
    if (FAILED(hr) || !device)
    {
        snapCoveSafeRelease(&device);
        if (error)
        {
            *error = source == Source::Microphone
                         ? QStringLiteral("No microphone device detected")
                         : QStringLiteral("No system audio device detected");
        }
        return false;
    }
    snapCoveSafeRelease(&device);
    return true;
}

SnapCoveAudioCapture::SnapCoveAudioCapture() : snapCoveImpl_(new Impl) {}

SnapCoveAudioCapture::~SnapCoveAudioCapture()
{
    stop();
}

bool SnapCoveAudioCapture::start(Source source, SampleHandler handler, int* sampleRate,
                                 int* channels, QString* error)
{
    return snapCoveImpl_->start(source, std::move(handler), sampleRate, channels, error);
}

void SnapCoveAudioCapture::stop()
{
    snapCoveImpl_->stop();
}

bool SnapCoveAudioCapture::isRunning() const
{
    return snapCoveImpl_->snapCoveThread_.joinable() && !snapCoveImpl_->snapCoveStopping_.load();
}

bool SnapCoveAudioCapture::saveAndBoostMicrophoneVolume(QString* error)
{
    SnapCoveComGuard com;
    if (!com.initialized)
    {
        return false;
    }
    IMMDeviceEnumerator* enumerator = nullptr;
    IMMDevice* device = nullptr;
    IAudioEndpointVolume* volume = nullptr;
    HRESULT hr =
        CoCreateInstance(snapCoveCLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL,
                         snapCoveIID_IMMDeviceEnumerator, reinterpret_cast<void**>(&enumerator));
    if (FAILED(hr))
    {
        return false;
    }
    hr = enumerator->GetDefaultAudioEndpoint(eCapture, eConsole, &device);
    snapCoveSafeRelease(&enumerator);
    if (FAILED(hr))
    {
        return false;
    }
    hr = device->Activate(snapCoveIID_IAudioEndpointVolume, CLSCTX_ALL, nullptr,
                          reinterpret_cast<void**>(&volume));
    snapCoveSafeRelease(&device);
    if (FAILED(hr))
    {
        return false;
    }
    BOOL muted = FALSE;
    float level = 0.0f;
    const HRESULT muteHr = volume->GetMute(&muted);
    const HRESULT levelHr = volume->GetMasterVolumeLevelScalar(&level);
    if (FAILED(muteHr) || FAILED(levelHr))
    {
        snapCoveSafeRelease(&volume);
        if (error)
        {
            *error = QStringLiteral("无法读取麦克风音量状态，跳过自动增益");
        }
        return false;
    }

    {
        QMutexLocker lock(&snapCoveSavedMicrophoneVolumeMutex);
        snapCoveSavedMicrophoneVolume.valid = true;
        snapCoveSavedMicrophoneVolume.muted = muted != FALSE;
        snapCoveSavedMicrophoneVolume.level = level;
    }

    if (muted || level < 0.8f)
    {
        volume->SetMute(FALSE, nullptr);
        volume->SetMasterVolumeLevelScalar(1.0f, nullptr);
        snapCoveSafeRelease(&volume);
        if (error)
        {
            *error = QStringLiteral("麦克风音量过低，已临时提升至 100%（录制结束自动还原）");
        }
        return true;
    }
    snapCoveSafeRelease(&volume);
    return true;
}

void SnapCoveAudioCapture::restoreMicrophoneVolume()
{
    SnapCoveSavedVolume saved;
    {
        QMutexLocker lock(&snapCoveSavedMicrophoneVolumeMutex);
        saved = snapCoveSavedMicrophoneVolume;
        snapCoveSavedMicrophoneVolume.valid = false;
    }
    if (!saved.valid)
    {
        return;
    }
    SnapCoveComGuard com;
    if (!com.initialized)
    {
        return;
    }
    IMMDeviceEnumerator* enumerator = nullptr;
    IMMDevice* device = nullptr;
    IAudioEndpointVolume* volume = nullptr;
    if (FAILED(CoCreateInstance(snapCoveCLSID_MMDeviceEnumerator, nullptr, CLSCTX_ALL,
                                snapCoveIID_IMMDeviceEnumerator,
                                reinterpret_cast<void**>(&enumerator))))
    {
        return;
    }
    if (FAILED(enumerator->GetDefaultAudioEndpoint(eCapture, eConsole, &device)))
    {
        snapCoveSafeRelease(&enumerator);
        return;
    }
    if (SUCCEEDED(device->Activate(snapCoveIID_IAudioEndpointVolume, CLSCTX_ALL, nullptr,
                                   reinterpret_cast<void**>(&volume))))
    {
        volume->SetMute(saved.muted ? TRUE : FALSE, nullptr);
        volume->SetMasterVolumeLevelScalar(saved.level, nullptr);
        snapCoveSafeRelease(&volume);
    }
    snapCoveSafeRelease(&device);
    snapCoveSafeRelease(&enumerator);
}

#elif defined(Q_OS_LINUX)

#include <pulse/error.h>
#include <pulse/pulseaudio.h>
#include <pulse/simple.h>

namespace
{

constexpr int snapCovePulseSampleRate = 48000;

struct SnapCovePulseClient
{
    pa_mainloop* loop = nullptr;
    pa_context* context = nullptr;
    QString defaultSource;
    QString defaultSink;
    bool infoDone = false;

    ~SnapCovePulseClient()
    {
        close();
    }

    bool open(QString* error)
    {
        close();
        loop = pa_mainloop_new();
        if (!loop)
        {
            if (error)
            {
                *error = QStringLiteral("PulseAudio 初始化失败");
            }
            return false;
        }
        context = pa_context_new(pa_mainloop_get_api(loop), "SnapCove");
        if (!context)
        {
            close();
            if (error)
            {
                *error = QStringLiteral("PulseAudio 初始化失败");
            }
            return false;
        }
        if (pa_context_connect(context, nullptr, PA_CONTEXT_NOFLAGS, nullptr) < 0)
        {
            if (error)
            {
                *error = QStringLiteral("无法连接 PulseAudio: %1")
                             .arg(QString::fromUtf8(pa_strerror(pa_context_errno(context))));
            }
            close();
            return false;
        }
        if (!waitForReady(3000))
        {
            if (error)
            {
                *error = QStringLiteral("无法连接 PulseAudio");
            }
            close();
            return false;
        }
        return true;
    }

    void close()
    {
        if (context)
        {
            pa_context_disconnect(context);
            pa_context_unref(context);
            context = nullptr;
        }
        if (loop)
        {
            pa_mainloop_free(loop);
            loop = nullptr;
        }
        defaultSource.clear();
        defaultSink.clear();
        infoDone = false;
    }

    bool waitForReady(int timeoutMs)
    {
        const auto deadline =
            std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (std::chrono::steady_clock::now() < deadline)
        {
            const pa_context_state_t state = pa_context_get_state(context);
            if (state == PA_CONTEXT_READY)
            {
                return true;
            }
            if (!PA_CONTEXT_IS_GOOD(state))
            {
                return false;
            }
            int ret = 0;
            pa_mainloop_iterate(loop, 0, &ret);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return false;
    }

    bool waitUntil(std::function<bool()> done, int timeoutMs)
    {
        const auto deadline =
            std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
        while (std::chrono::steady_clock::now() < deadline)
        {
            if (done())
            {
                return true;
            }
            int ret = 0;
            pa_mainloop_iterate(loop, 0, &ret);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        return done();
    }

    static void onServerInfo(pa_context*, const pa_server_info* info, void* userdata)
    {
        auto* self = static_cast<SnapCovePulseClient*>(userdata);
        if (!self)
        {
            return;
        }
        if (info)
        {
            if (info->default_source_name)
            {
                self->defaultSource = QString::fromUtf8(info->default_source_name);
            }
            if (info->default_sink_name)
            {
                self->defaultSink = QString::fromUtf8(info->default_sink_name);
            }
        }
        self->infoDone = true;
    }

    bool queryServerInfo(int timeoutMs = 3000)
    {
        infoDone = false;
        pa_operation* operation =
            pa_context_get_server_info(context, &SnapCovePulseClient::onServerInfo, this);
        if (!operation)
        {
            return false;
        }
        waitUntil([this] { return infoDone; }, timeoutMs);
        pa_operation_unref(operation);
        return infoDone;
    }

    bool waitOperation(pa_operation* operation, int timeoutMs = 2000)
    {
        if (!operation)
        {
            return false;
        }
        bool completed = false;
        waitUntil(
            [&operation, &completed]
            {
                completed = operation != nullptr &&
                            pa_operation_get_state(operation) != PA_OPERATION_RUNNING;
                return completed;
            },
            timeoutMs);
        pa_operation_unref(operation);
        return completed;
    }

    struct SourceInfo
    {
        bool done = false;
        bool ok = false;
        bool muted = false;
        pa_cvolume volume{};
    };

    static void onSourceInfo(pa_context*, const pa_source_info* info, int eol, void* userdata)
    {
        auto* state = static_cast<SourceInfo*>(userdata);
        if (!state)
        {
            return;
        }
        if (eol > 0 || !info)
        {
            state->done = true;
            return;
        }
        state->ok = true;
        state->muted = info->mute != 0;
        state->volume = info->volume;
        state->done = true;
    }

    bool querySourceInfo(const QString& name, SourceInfo* state, int timeoutMs = 3000)
    {
        if (!state)
        {
            return false;
        }
        *state = SourceInfo();
        const QByteArray encoded = name.toUtf8();
        pa_operation* operation = pa_context_get_source_info_by_name(
            context, encoded.constData(), &SnapCovePulseClient::onSourceInfo, state);
        if (!operation)
        {
            return false;
        }
        waitUntil([state] { return state->done; }, timeoutMs);
        pa_operation_unref(operation);
        return state->ok;
    }

    bool setSourceMute(const QString& name, bool muted)
    {
        const QByteArray encoded = name.toUtf8();
        return waitOperation(pa_context_set_source_mute_by_name(context, encoded.constData(),
                                                                muted ? 1 : 0, nullptr, nullptr));
    }

    bool setSourceVolume(const QString& name, const pa_cvolume& volume)
    {
        const QByteArray encoded = name.toUtf8();
        return waitOperation(pa_context_set_source_volume_by_name(context, encoded.constData(),
                                                                  &volume, nullptr, nullptr));
    }
};

struct SnapCoveSavedPulseVolume
{
    bool valid = false;
    bool muted = false;
    pa_cvolume volume{};
};

QMutex snapCovePulseSavedMutex;
SnapCoveSavedPulseVolume snapCovePulseSavedVolume;

QString snapCovePulseDefaultServerName(bool sink, QString* error)
{
    SnapCovePulseClient client;
    if (!client.open(error))
    {
        return {};
    }
    if (!client.queryServerInfo(3000))
    {
        if (error)
        {
            *error = QStringLiteral("无法读取 PulseAudio 默认设备");
        }
        return {};
    }
    return sink ? client.defaultSink : client.defaultSource;
}

}

class SnapCoveAudioCapture::Impl
{
  public:
    ~Impl()
    {
        stop();
    }

    bool start(SnapCoveAudioCapture::Source source, SnapCoveAudioCapture::SampleHandler handler,
               int* sampleRate, int* channels, QString* error)
    {
        stop();
        snapCoveStopping_.store(false);
        snapCoveSource_ = source;
        snapCoveHandler_ = std::move(handler);
        {
            std::lock_guard<std::mutex> lock(snapCoveStartMutex_);
            snapCoveStartDone_ = false;
            snapCoveStartOk_ = false;
            snapCoveStartError_.clear();
        }
        snapCoveThread_ = std::thread(&Impl::captureLoop, this);

        std::unique_lock<std::mutex> lock(snapCoveStartMutex_);
        const bool ready = snapCoveStartCv_.wait_for(lock, std::chrono::seconds(15),
                                                     [this] { return snapCoveStartDone_; });
        if (!ready)
        {
            lock.unlock();
            snapCoveStopping_.store(true);
            if (snapCoveThread_.joinable())
            {
                snapCoveThread_.join();
            }
            if (error)
            {
                *error = QStringLiteral("音频采集初始化超时");
            }
            return false;
        }
        const bool ok = snapCoveStartOk_;
        const QString startError = snapCoveStartError_;
        const int rate = snapCoveStartRate_;
        const int channelCount = snapCoveStartChannels_;
        lock.unlock();
        if (!ok)
        {
            snapCoveStopping_.store(true);
            if (snapCoveThread_.joinable())
            {
                snapCoveThread_.join();
            }
            if (error)
            {
                *error = startError;
            }
            return false;
        }
        if (sampleRate)
        {
            *sampleRate = rate;
        }
        if (channels)
        {
            *channels = channelCount;
        }
        if (error)
        {
            error->clear();
        }
        return true;
    }

    void stop()
    {
        snapCoveStopping_.store(true);
        if (snapCoveThread_.joinable())
        {
            snapCoveThread_.join();
        }
    }

    bool isRunning() const
    {
        return snapCoveThread_.joinable() && !snapCoveStopping_.load();
    }

  private:
    void captureLoop()
    {
        const bool systemAudio = snapCoveSource_ == SnapCoveAudioCapture::Source::SystemAudio;
        const int channelCount = systemAudio ? 2 : 1;
        QString resolveError;
        SnapCovePulseClient client;
        if (!client.open(&resolveError))
        {
            finishStart(false, resolveError);
            return;
        }
        if (!client.queryServerInfo(3000))
        {
            finishStart(false, QStringLiteral("无法读取 PulseAudio 默认设备"));
            return;
        }
        QString deviceName;
        if (systemAudio)
        {
            if (client.defaultSink.isEmpty())
            {
                finishStart(false, QStringLiteral("No system audio device detected"));
                return;
            }
            deviceName = client.defaultSink + QStringLiteral(".monitor");
        }
        else
        {
            if (client.defaultSource.isEmpty())
            {
                finishStart(false, QStringLiteral("No microphone device detected"));
                return;
            }
            deviceName = client.defaultSource;
        }
        const QByteArray device = deviceName.toUtf8();

        pa_sample_spec spec{};
        spec.format = PA_SAMPLE_S16LE;
        spec.rate = snapCovePulseSampleRate;
        spec.channels = static_cast<uint8_t>(channelCount);

        pa_buffer_attr attr{};
        attr.maxlength = static_cast<uint32_t>(-1);
        attr.tlength = static_cast<uint32_t>(-1);
        attr.prebuf = static_cast<uint32_t>(-1);
        attr.minreq = static_cast<uint32_t>(-1);
        attr.fragsize = static_cast<uint32_t>(snapCovePulseSampleRate / 100 * channelCount *
                                              static_cast<int>(sizeof(qint16)));

        int paError = 0;
        pa_simple* stream =
            pa_simple_new(nullptr, "SnapCove", PA_STREAM_RECORD, device.constData(),
                          systemAudio ? "SnapCove System Audio" : "SnapCove Microphone", &spec,
                          nullptr, &attr, &paError);
        if (!stream)
        {
            finishStart(false, QStringLiteral("音频采集初始化失败: %1")
                                   .arg(QString::fromUtf8(pa_strerror(paError))));
            return;
        }

        finishStart(true, QString());

        const int framesPerRead = snapCovePulseSampleRate / 100;
        std::vector<char> buffer(static_cast<size_t>(framesPerRead) * channelCount *
                                 sizeof(qint16));
        while (!snapCoveStopping_.load())
        {
            if (pa_simple_read(stream, buffer.data(), buffer.size(), &paError) < 0)
            {
                break;
            }
            if (snapCoveHandler_)
            {
                snapCoveHandler_(reinterpret_cast<const qint16*>(buffer.data()), framesPerRead,
                                 channelCount);
            }
        }
        pa_simple_free(stream);
    }

    void finishStart(bool ok, const QString& error)
    {
        {
            std::lock_guard<std::mutex> lock(snapCoveStartMutex_);
            snapCoveStartOk_ = ok;
            snapCoveStartError_ = error;
            snapCoveStartRate_ = snapCovePulseSampleRate;
            snapCoveStartChannels_ =
                snapCoveSource_ == SnapCoveAudioCapture::Source::SystemAudio ? 2 : 1;
            snapCoveStartDone_ = true;
        }
        snapCoveStartCv_.notify_all();
    }

    std::atomic<bool> snapCoveStopping_{false};
    std::thread snapCoveThread_;
    std::mutex snapCoveStartMutex_;
    std::condition_variable snapCoveStartCv_;
    bool snapCoveStartDone_ = false;
    bool snapCoveStartOk_ = false;
    QString snapCoveStartError_;
    int snapCoveStartRate_ = snapCovePulseSampleRate;
    int snapCoveStartChannels_ = 1;
    SnapCoveAudioCapture::Source snapCoveSource_ = SnapCoveAudioCapture::Source::Microphone;
    SnapCoveAudioCapture::SampleHandler snapCoveHandler_;
};

bool SnapCoveAudioCapture::hasDevice(Source source, QString* error)
{
    QString resolveError;
    const QString name =
        snapCovePulseDefaultServerName(source == Source::SystemAudio, &resolveError);
    if (name.isEmpty())
    {
        if (error)
        {
            *error = source == Source::Microphone
                         ? QStringLiteral("No microphone device detected")
                         : QStringLiteral("No system audio device detected");
        }
        return false;
    }
    if (error)
    {
        error->clear();
    }
    return true;
}

SnapCoveAudioCapture::SnapCoveAudioCapture() : snapCoveImpl_(new Impl) {}
SnapCoveAudioCapture::~SnapCoveAudioCapture()
{
    stop();
}

bool SnapCoveAudioCapture::start(Source source, SampleHandler handler, int* sampleRate,
                                 int* channels, QString* error)
{
    return snapCoveImpl_->start(source, std::move(handler), sampleRate, channels, error);
}

void SnapCoveAudioCapture::stop()
{
    snapCoveImpl_->stop();
}

bool SnapCoveAudioCapture::isRunning() const
{
    return snapCoveImpl_->isRunning();
}

bool SnapCoveAudioCapture::saveAndBoostMicrophoneVolume(QString* error)
{
    SnapCovePulseClient client;
    QString resolveError;
    if (!client.open(&resolveError) || !client.queryServerInfo(3000))
    {
        if (error)
        {
            *error = QStringLiteral("无法连接 PulseAudio，跳过自动增益");
        }
        return false;
    }
    if (client.defaultSource.isEmpty())
    {
        return false;
    }
    SnapCovePulseClient::SourceInfo info;
    if (!client.querySourceInfo(client.defaultSource, &info, 3000))
    {
        if (error)
        {
            *error = QStringLiteral("无法读取麦克风音量状态，跳过自动增益");
        }
        return false;
    }
    {
        QMutexLocker lock(&snapCovePulseSavedMutex);
        snapCovePulseSavedVolume.valid = true;
        snapCovePulseSavedVolume.muted = info.muted;
        snapCovePulseSavedVolume.volume = info.volume;
    }

    float level = 0.0f;
    const int channelCount = std::max<int>(1, info.volume.channels);
    for (int index = 0; index < channelCount; ++index)
    {
        level += static_cast<float>(info.volume.values[index]) / PA_VOLUME_NORM;
    }
    level /= channelCount;

    if (info.muted || level < 0.8f)
    {
        pa_cvolume boosted{};
        boosted.channels = static_cast<uint8_t>(channelCount);
        for (int index = 0; index < channelCount; ++index)
        {
            boosted.values[index] = PA_VOLUME_NORM;
        }
        client.setSourceMute(client.defaultSource, false);
        client.setSourceVolume(client.defaultSource, boosted);
        if (error)
        {
            *error = QStringLiteral("麦克风音量过低，已临时提升至 100%（录制结束自动还原）");
        }
        return true;
    }
    return true;
}

void SnapCoveAudioCapture::restoreMicrophoneVolume()
{
    SnapCoveSavedPulseVolume saved;
    {
        QMutexLocker lock(&snapCovePulseSavedMutex);
        saved = snapCovePulseSavedVolume;
        snapCovePulseSavedVolume.valid = false;
    }
    if (!saved.valid)
    {
        return;
    }
    SnapCovePulseClient client;
    QString resolveError;
    if (!client.open(&resolveError) || !client.queryServerInfo(3000))
    {
        return;
    }
    if (client.defaultSource.isEmpty())
    {
        return;
    }
    client.setSourceMute(client.defaultSource, saved.muted);
    client.setSourceVolume(client.defaultSource, saved.volume);
}

#elif defined(Q_OS_MACOS)

namespace
{

struct SnapCoveMacAudioBridge
{
    mutable QMutex mutex;
    SnapCoveAudioCapture::SampleHandler handler;
    bool running = false;

    void dispatch(const qint16* samples, int frames, int channels)
    {
        SnapCoveAudioCapture::SampleHandler copy;
        {
            QMutexLocker lock(&mutex);
            if (!running || !handler)
            {
                return;
            }
            copy = handler;
        }
        copy(samples, frames, channels);
    }
};

void snapCoveMacAudioTrampoline(void* context, const qint16* samples, int frames, int channels)
{
    if (!context)
    {
        return;
    }
    static_cast<SnapCoveMacAudioBridge*>(context)->dispatch(samples, frames, channels);
}

}

class SnapCoveAudioCapture::Impl
{
  public:
    ~Impl()
    {
        stop();
    }

    bool start(Source source, SnapCoveAudioCapture::SampleHandler handler, int* sampleRate,
               int* channels, QString* error)
    {
        stop();
        if (!handler)
        {
            if (error)
            {
                *error = QStringLiteral("音频回调为空");
            }
            return false;
        }
        {
            QMutexLocker lock(&snapCoveBridge_.mutex);
            snapCoveBridge_.handler = std::move(handler);
            snapCoveBridge_.running = false;
        }

        QString startError;
        int rate = 0;
        int channelCount = 0;
        if (!mac::audioStart(source == Source::SystemAudio, &snapCoveBridge_,
                             &snapCoveMacAudioTrampoline, &rate, &channelCount, &startError))
        {
            QMutexLocker lock(&snapCoveBridge_.mutex);
            snapCoveBridge_.handler = nullptr;
            if (error)
            {
                *error = startError.isEmpty() ? QStringLiteral("音频采集启动失败") : startError;
            }
            return false;
        }

        {
            QMutexLocker lock(&snapCoveBridge_.mutex);
            snapCoveBridge_.running = true;
        }
        if (sampleRate)
        {
            *sampleRate = rate;
        }
        if (channels)
        {
            *channels = channelCount;
        }
        if (error)
        {
            error->clear();
        }
        return true;
    }

    void stop()
    {
        bool wasRunning = false;
        {
            QMutexLocker lock(&snapCoveBridge_.mutex);
            wasRunning = snapCoveBridge_.running;
            snapCoveBridge_.running = false;
        }
        if (!wasRunning)
        {
            return;
        }

        mac::audioStop(&snapCoveBridge_);
        QMutexLocker lock(&snapCoveBridge_.mutex);
        snapCoveBridge_.handler = nullptr;
    }

    bool isRunning() const
    {
        QMutexLocker lock(&snapCoveBridge_.mutex);
        return snapCoveBridge_.running;
    }

  private:
    SnapCoveMacAudioBridge snapCoveBridge_;
};

bool SnapCoveAudioCapture::hasDevice(Source source, QString* error)
{
    return mac::audioHasDevice(source == Source::SystemAudio, error);
}

SnapCoveAudioCapture::SnapCoveAudioCapture() : snapCoveImpl_(new Impl) {}
SnapCoveAudioCapture::~SnapCoveAudioCapture()
{
    stop();
}

bool SnapCoveAudioCapture::start(Source source, SampleHandler handler, int* sampleRate,
                                 int* channels, QString* error)
{
    return snapCoveImpl_->start(source, std::move(handler), sampleRate, channels, error);
}

void SnapCoveAudioCapture::stop()
{
    snapCoveImpl_->stop();
}

bool SnapCoveAudioCapture::isRunning() const
{
    return snapCoveImpl_->isRunning();
}

bool SnapCoveAudioCapture::saveAndBoostMicrophoneVolume(QString* error)
{
    return mac::audioSaveAndBoostMicrophoneVolume(error);
}

void SnapCoveAudioCapture::restoreMicrophoneVolume()
{
    mac::audioRestoreMicrophoneVolume();
}

#else

bool SnapCoveAudioCapture::hasDevice(Source, QString*)
{
    return false;
}

SnapCoveAudioCapture::SnapCoveAudioCapture() = default;
SnapCoveAudioCapture::~SnapCoveAudioCapture() = default;

bool SnapCoveAudioCapture::start(Source, SampleHandler, int*, int*, QString*)
{
    return false;
}

void SnapCoveAudioCapture::stop() {}
bool SnapCoveAudioCapture::isRunning() const
{
    return false;
}
bool SnapCoveAudioCapture::saveAndBoostMicrophoneVolume(QString*)
{
    return false;
}
void SnapCoveAudioCapture::restoreMicrophoneVolume() {}

#endif

}
