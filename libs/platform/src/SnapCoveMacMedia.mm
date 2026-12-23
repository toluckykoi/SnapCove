// @Author      ：幸运锦鲤
// @Time        : 2026-12-01
// @version     : Objective-C++
// @Update time : 2026-12-23
// @Description : macOS 音频与摄像头媒体采集实现

#include <snapcove/SnapCoveMacSupport.h>

#if defined(Q_OS_MACOS)

#include <QImage>
#include <QMutex>
#include <QMutexLocker>

#import <AVFoundation/AVFoundation.h>
#import <CoreAudio/CoreAudio.h>
#import <CoreMedia/CoreMedia.h>
#import <CoreVideo/CoreVideo.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <map>
#include <memory>
#include <vector>


#if __has_include(<ScreenCaptureKit/ScreenCaptureKit.h>)
#    import <ScreenCaptureKit/ScreenCaptureKit.h>
#    define SNAPCOVE_HAVE_SCK 1
#else
#    define SNAPCOVE_HAVE_SCK 0
#endif


#if defined(__MAC_OS_X_VERSION_MAX_ALLOWED) && __MAC_OS_X_VERSION_MAX_ALLOWED >= 120000
#    define SNAPCOVE_AUDIO_ELEMENT_MAIN kAudioObjectPropertyElementMain
#else
#    define SNAPCOVE_AUDIO_ELEMENT_MAIN kAudioObjectPropertyElementMaster
#endif

namespace snapcove::mac
{


struct SnapCoveAudioSession
{
    void* context = nullptr;

    std::atomic<MacAudioSampleHandler> handler{nullptr};
    int sampleRate = 48000;
    int channels = 1;
    std::atomic<bool> running{false};


    AVAudioEngine* engine = nil;
    AVAudioConverter* converter = nil;
    AVAudioFormat* outputFormat = nil;

#if SNAPCOVE_HAVE_SCK

    id stream = nil;
    id delegate = nil;
#endif
};

struct SnapCoveCameraSession
{
    void* context = nullptr;
    MacCameraFrameHandler frameHandler = nullptr;
    std::atomic<bool> running{false};

    AVCaptureSession* session = nil;
    AVCaptureVideoDataOutput* output = nil;
    id delegate = nil;

    mutable QMutex frameMutex;
    QImage latestFrame;
    qint64 latestTimestampMs = 0;
};

}


#if SNAPCOVE_HAVE_SCK
@interface SnapCoveMacSystemAudioDelegate : NSObject <SCStreamOutput, SCStreamDelegate>
@property(nonatomic, assign) snapcove::mac::SnapCoveAudioSession* session;
@end

@implementation SnapCoveMacSystemAudioDelegate

- (void)stream:(SCStream*)stream
    didOutputSampleBuffer:(CMSampleBufferRef)sampleBuffer
                   ofType:(SCStreamOutputType)type
{
    Q_UNUSED(stream)
    if (type != SCStreamOutputTypeAudio) {
        return;
    }
    if (!self.session || !self.session->running.load(std::memory_order_acquire)) {
        return;
    }
    if (!CMSampleBufferIsValid(sampleBuffer)) {
        return;
    }
    CMAudioFormatDescriptionRef format =
        (CMAudioFormatDescriptionRef)CMSampleBufferGetFormatDescription(sampleBuffer);
    if (!format) {
        return;
    }
    const AudioStreamBasicDescription* description =
        CMAudioFormatDescriptionGetStreamBasicDescription(format);
    if (!description || description->mFormatID != kAudioFormatLinearPCM
        || description->mBytesPerFrame == 0) {
        return;
    }
    CMBlockBufferRef block = CMSampleBufferGetDataBuffer(sampleBuffer);
    if (!block) {
        return;
    }
    size_t length = 0;
    char* data = nullptr;
    if (CMBlockBufferGetDataPointer(block, 0, nullptr, &length, &data) != noErr || !data) {
        return;
    }
    const int channelCount = int(description->mChannelsPerFrame);
    const int frames = int(length / description->mBytesPerFrame);
    if (channelCount <= 0 || frames <= 0) {
        return;
    }
    std::vector<qint16> converted(size_t(frames) * size_t(channelCount));
    const bool isFloat = (description->mFormatFlags & kAudioFormatFlagIsFloat) != 0;
    const bool isSignedInt = (description->mFormatFlags & kAudioFormatFlagIsSignedInteger) != 0;
    if (isFloat && description->mBitsPerChannel == 32) {
        const float* source = reinterpret_cast<const float*>(data);
        for (size_t index = 0; index < converted.size(); ++index) {
            const float sample = std::max(-1.0f, std::min(1.0f, source[index]));
            converted[index] = qint16(std::lround(double(sample) * 32767.0));
        }
    } else if (isSignedInt && description->mBitsPerChannel == 16) {
        std::memcpy(converted.data(), data, converted.size() * sizeof(qint16));
    } else {
        return;
    }
    snapcove::mac::MacAudioSampleHandler callback =
        self.session->handler.load(std::memory_order_acquire);
    if (callback) {
        callback(self.session->context, converted.data(), frames, channelCount);
    }
}

- (void)stream:(SCStream*)stream didStopWithError:(NSError*)error
{
    Q_UNUSED(stream)
    Q_UNUSED(error)
    if (self.session) {
        self.session->running.store(false, std::memory_order_release);
    }
}

@end
#endif

@interface SnapCoveMacCameraDelegate : NSObject <AVCaptureVideoDataOutputSampleBufferDelegate>
@property(nonatomic, assign) snapcove::mac::SnapCoveCameraSession* session;
@end

@implementation SnapCoveMacCameraDelegate

- (void)captureOutput:(AVCaptureOutput*)output
    didOutputSampleBuffer:(CMSampleBufferRef)sampleBuffer
           fromConnection:(AVCaptureConnection*)connection
{
    Q_UNUSED(output)
    Q_UNUSED(connection)
    if (!self.session || !self.session->running.load(std::memory_order_acquire)) {
        return;
    }
    CVImageBufferRef pixelBuffer = CMSampleBufferGetImageBuffer(sampleBuffer);
    if (!pixelBuffer) {
        return;
    }
    CVPixelBufferLockBaseAddress(pixelBuffer, kCVPixelBufferLock_ReadOnly);
    const size_t width = CVPixelBufferGetWidth(pixelBuffer);
    const size_t height = CVPixelBufferGetHeight(pixelBuffer);
    const size_t bytesPerRow = CVPixelBufferGetBytesPerRow(pixelBuffer);
    const OSType format = CVPixelBufferGetPixelFormatType(pixelBuffer);
    void* base = CVPixelBufferGetBaseAddress(pixelBuffer);
    QImage image;
    if (base && width > 0 && height > 0) {
        if (format == kCVPixelFormatType_32BGRA) {
            QImage view(static_cast<uchar*>(base), int(width), int(height), int(bytesPerRow),
                        QImage::Format_ARGB32);
            image = view.copy();
        } else if (format == kCVPixelFormatType_32RGBA) {
            QImage view(static_cast<uchar*>(base), int(width), int(height), int(bytesPerRow),
                        QImage::Format_RGBA8888);
            image = view.copy();
        } else if (format == kCVPixelFormatType_420YpCbCr8BiPlanarVideoRange
                   || format == kCVPixelFormatType_420YpCbCr8BiPlanarFullRange) {

            CIImage* ciImage = [CIImage imageWithCVPixelBuffer:pixelBuffer];
            static CIContext* context = [CIContext contextWithOptions:nil];
            CGImageRef cgImage = [context createCGImage:ciImage
                                               fromRect:CGRectMake(0, 0, width, height)];
            if (cgImage) {
                image = QImage(int(CGImageGetWidth(cgImage)), int(CGImageGetHeight(cgImage)),
                               QImage::Format_RGB32);
                CGColorSpaceRef space = CGColorSpaceCreateDeviceRGB();
                CGContextRef bitmap = CGBitmapContextCreate(
                    image.bits(), size_t(image.width()), size_t(image.height()), 8,
                    size_t(image.bytesPerLine()), space,
                    kCGImageAlphaNoneSkipFirst | kCGBitmapByteOrder32Little);
                if (bitmap) {
                    CGContextDrawImage(bitmap,
                                       CGRectMake(0, 0, image.width(), image.height()), cgImage);
                    CGContextRelease(bitmap);
                }
                CGColorSpaceRelease(space);
                CGImageRelease(cgImage);
            }
        }
    }
    CVPixelBufferUnlockBaseAddress(pixelBuffer, kCVPixelBufferLock_ReadOnly);
    if (image.isNull()) {
        return;
    }
    const qint64 timestampMs =
        qint64(CMTimeGetSeconds(CMSampleBufferGetPresentationTimeStamp(sampleBuffer)) * 1000.0);
    QMutexLocker locker(&self.session->frameMutex);
    self.session->latestFrame = image;
    self.session->latestTimestampMs = timestampMs;
    if (self.session->frameHandler) {
        self.session->frameHandler(self.session->context);
    }
}

@end


namespace snapcove::mac
{

namespace
{

QMutex& snapCoveMediaMutex()
{
    static QMutex mutex;
    return mutex;
}

std::map<void*, std::shared_ptr<SnapCoveAudioSession>>& snapCoveAudioSessions()
{
    static std::map<void*, std::shared_ptr<SnapCoveAudioSession>> sessions;
    return sessions;
}

std::map<void*, std::shared_ptr<SnapCoveCameraSession>>& snapCoveCameraSessions()
{
    static std::map<void*, std::shared_ptr<SnapCoveCameraSession>> sessions;
    return sessions;
}

struct SnapCoveAudioVolumeState
{
    AudioObjectID deviceId = kAudioObjectUnknown;
    Float32 volume = 1.0f;
    UInt32 muted = 0;
    bool haveVolume = false;
    bool haveMute = false;
};

SnapCoveAudioVolumeState& snapCoveSavedVolumeState()
{
    static SnapCoveAudioVolumeState state;
    return state;
}

AudioObjectID snapCoveDefaultInputDevice()
{
    AudioObjectID device = kAudioObjectUnknown;
    UInt32 size = sizeof(device);
    AudioObjectPropertyAddress address{kAudioHardwarePropertyDefaultInputDevice,
                                       kAudioObjectPropertyScopeGlobal,
                                       SNAPCOVE_AUDIO_ELEMENT_MAIN};
    if (AudioObjectGetPropertyData(kAudioObjectSystemObject, &address, 0, nullptr, &size, &device)
        != noErr) {
        return kAudioObjectUnknown;
    }
    return device;
}

bool snapCoveReadFloatProperty(AudioObjectID device, AudioObjectPropertySelector selector,
                               Float32* value)
{
    if (device == kAudioObjectUnknown || !value) {
        return false;
    }
    AudioObjectPropertyAddress address{selector, kAudioObjectPropertyScopeGlobal,
                                       SNAPCOVE_AUDIO_ELEMENT_MAIN};
    Float32 current = 0.0f;
    UInt32 size = sizeof(current);
    if (AudioObjectGetPropertyData(device, &address, 0, nullptr, &size, &current) != noErr) {
        return false;
    }
    *value = current;
    return true;
}

bool snapCoveWriteFloatProperty(AudioObjectID device, AudioObjectPropertySelector selector,
                                Float32 value)
{
    if (device == kAudioObjectUnknown) {
        return false;
    }
    AudioObjectPropertyAddress address{selector, kAudioObjectPropertyScopeGlobal,
                                       SNAPCOVE_AUDIO_ELEMENT_MAIN};
    return AudioObjectSetPropertyData(device, &address, 0, nullptr, sizeof(value), &value)
           == noErr;
}

bool snapCoveReadUInt32Property(AudioObjectID device, AudioObjectPropertySelector selector,
                                UInt32* value)
{
    if (device == kAudioObjectUnknown || !value) {
        return false;
    }
    AudioObjectPropertyAddress address{selector, kAudioObjectPropertyScopeGlobal,
                                       SNAPCOVE_AUDIO_ELEMENT_MAIN};
    UInt32 current = 0;
    UInt32 size = sizeof(current);
    if (AudioObjectGetPropertyData(device, &address, 0, nullptr, &size, &current) != noErr) {
        return false;
    }
    *value = current;
    return true;
}

bool snapCoveWriteUInt32Property(AudioObjectID device, AudioObjectPropertySelector selector,
                                 UInt32 value)
{
    if (device == kAudioObjectUnknown) {
        return false;
    }
    AudioObjectPropertyAddress address{selector, kAudioObjectPropertyScopeGlobal,
                                       SNAPCOVE_AUDIO_ELEMENT_MAIN};
    return AudioObjectSetPropertyData(device, &address, 0, nullptr, sizeof(value), &value)
           == noErr;
}

bool snapCoveStartMicrophone(const std::shared_ptr<SnapCoveAudioSession>& session,
                             int* sampleRate, int* channels, QString* error)
{
    AVAudioEngine* engine = [[AVAudioEngine alloc] init];
    AVAudioInputNode* input = engine.inputNode;
    if (!input) {
        if (error) {
            *error = QStringLiteral("未找到音频输入设备");
        }
        return false;
    }
    AVAudioFormat* inputFormat = [input outputFormatForBus:0];
    if (!inputFormat || inputFormat.channelCount == 0) {
        if (error) {
            *error = QStringLiteral("音频输入设备不可用");
        }
        return false;
    }
    const double inputRate = inputFormat.sampleRate > 0.0 ? inputFormat.sampleRate : 48000.0;
    const int outputRate = int(std::lround(inputRate));

    AVAudioFormat* outputFormat =
        [[AVAudioFormat alloc] initWithCommonFormat:AVAudioPCMFormatInt16
                                         sampleRate:outputRate
                                           channels:1
                                        interleaved:YES];
    AVAudioConverter* converter = [[AVAudioConverter alloc] initFromFormat:inputFormat
                                                                  toFormat:outputFormat];
    if (!outputFormat || !converter) {
        if (error) {
            *error = QStringLiteral("无法创建音频格式转换器");
        }
        return false;
    }
    session->engine = engine;
    session->converter = converter;
    session->outputFormat = outputFormat;
    session->sampleRate = outputRate;
    session->channels = 1;


    std::shared_ptr<SnapCoveAudioSession> holder = session;
    [input installTapOnBus:0
                bufferSize:1024
                    format:inputFormat
                     block:^(AVAudioPCMBuffer* buffer, AVAudioTime* when) {
                         Q_UNUSED(when)
                         if (!holder->running.load(std::memory_order_acquire) || !buffer) {
                             return;
                         }
                         const AVAudioFrameCount capacity = buffer.frameLength;
                         if (capacity == 0) {
                             return;
                         }
                         AVAudioPCMBuffer* converted =
                             [[AVAudioPCMBuffer alloc] initWithPCMFormat:holder->outputFormat
                                                           frameCapacity:capacity];
                         if (!converted) {
                             return;
                         }
                         __block BOOL supplied = NO;
                         AVAudioConverterInputBlock inputBlock =
                             ^AVAudioBuffer*(AVAudioPacketCount inPackets,
                                             AVAudioConverterInputStatus* outStatus) {
                                 Q_UNUSED(inPackets)
                                 if (supplied) {
                                     *outStatus = AVAudioConverterInputStatus_NoDataNow;
                                     return nil;
                                 }
                                 supplied = YES;
                                 *outStatus = AVAudioConverterInputStatus_HaveData;
                                 return buffer;
                             };
                         NSError* convertError = nil;
                         [holder->converter convertToBuffer:converted
                                                      error:&convertError
                                             withInputFromBlock:inputBlock];
                         if (convertError || converted.frameLength == 0) {
                             return;
                         }
                         if (!converted.int16ChannelData) {
                             return;
                         }
                         MacAudioSampleHandler callback =
                             holder->handler.load(std::memory_order_acquire);
                         if (!callback) {
                             return;
                         }
                         callback(holder->context, converted.int16ChannelData[0],
                                  int(converted.frameLength),
                                  int(converted.format.channelCount));
                     }];

    NSError* startError = nil;
    if (![engine startAndReturnError:&startError]) {
        [input removeTapOnBus:0];
        if (error) {
            *error = startError ? QString::fromNSString(startError.localizedDescription)
                                : QStringLiteral("启动音频引擎失败");
        }
        return false;
    }
    if (sampleRate) {
        *sampleRate = session->sampleRate;
    }
    if (channels) {
        *channels = session->channels;
    }
    return true;
}

#if SNAPCOVE_HAVE_SCK
bool snapCoveStartSystemAudio(const std::shared_ptr<SnapCoveAudioSession>& session,
                              int* sampleRate, int* channels, QString* error)
{
    if (@available(macOS 13.0, *)) {
        __block SCShareableContent* shareable = nil;
        __block NSError* contentError = nil;
        dispatch_semaphore_t semaphore = dispatch_semaphore_create(0);
        [SCShareableContent
            getShareableContentExcludingDesktopWindows:NO
                                   onScreenWindowsOnly:YES
                                     completionHandler:^(SCShareableContent* content,
                                                         NSError* fetchError) {
                                         shareable = content;
                                         contentError = fetchError;
                                         dispatch_semaphore_signal(semaphore);
                                     }];
        dispatch_semaphore_wait(semaphore, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC));
        if (!shareable || shareable.displays.count == 0) {
            if (error) {
                *error = contentError
                             ? QString::fromNSString(contentError.localizedDescription)
                             : QStringLiteral("无法获取可采集的显示器");
            }
            return false;
        }
        SCDisplay* display = shareable.displays.firstObject;
        SCContentFilter* filter =
            [[SCContentFilter alloc] initWithDisplay:display excludingWindows:@[]];
        SCStreamConfiguration* configuration = [[SCStreamConfiguration alloc] init];
        configuration.capturesAudio = YES;
        configuration.excludesCurrentProcessAudio = YES;
        configuration.sampleRate = 48000;
        configuration.channelCount = 2;

        configuration.width = 2;
        configuration.height = 2;
        configuration.minimumFrameInterval = CMTimeMake(1, 1);

        SnapCoveMacSystemAudioDelegate* delegate = [[SnapCoveMacSystemAudioDelegate alloc] init];
        delegate.session = session.get();
        SCStream* stream = [[SCStream alloc] initWithFilter:filter
                                               configuration:configuration
                                                    delegate:delegate];
        NSError* addError = nil;
        if (![stream addStreamOutput:delegate
                                type:SCStreamOutputTypeAudio
                  sampleHandlerQueue:dispatch_get_global_queue(QOS_CLASS_USER_INITIATED, 0)
                               error:&addError]) {
            if (error) {
                *error = addError ? QString::fromNSString(addError.localizedDescription)
                                  : QStringLiteral("无法添加系统音频输出");
            }
            return false;
        }
        dispatch_semaphore_t startSemaphore = dispatch_semaphore_create(0);
        __block NSError* startError = nil;
        [stream startCaptureWithCompletionHandler:^(NSError* captureError) {
            startError = captureError;
            dispatch_semaphore_signal(startSemaphore);
        }];
        dispatch_semaphore_wait(startSemaphore, dispatch_time(DISPATCH_TIME_NOW, 5 * NSEC_PER_SEC));
        if (startError) {
            if (error) {
                *error = QString::fromNSString(startError.localizedDescription);
            }
            return false;
        }
        session->stream = stream;
        session->delegate = delegate;
        session->sampleRate = 48000;
        session->channels = 2;
        if (sampleRate) {
            *sampleRate = session->sampleRate;
        }
        if (channels) {
            *channels = session->channels;
        }
        return true;
    }
    if (error) {
        *error = QStringLiteral("系统声音采集需要 macOS 13 或更高版本");
    }
    return false;
}
#endif

AVCaptureDeviceDiscoverySession* snapCoveDiscoverySession()
{
    if (@available(macOS 10.15, *)) {
        return [AVCaptureDeviceDiscoverySession
            discoverySessionWithDeviceTypes:@[
                AVCaptureDeviceTypeBuiltInWideAngleCamera, AVCaptureDeviceTypeExternalUnknown
            ]
                                  mediaType:AVMediaTypeVideo
                                   position:AVCaptureDevicePositionUnspecified];
    }
    return nil;
}

}


bool audioHasDevice(bool systemAudio, QString* error)
{
    if (systemAudio) {
#if SNAPCOVE_HAVE_SCK
        if (@available(macOS 13.0, *)) {
            return true;
        }
#endif
        if (error) {
            *error = QStringLiteral("系统声音采集需要 macOS 13 或更高版本");
        }
        return false;
    }
    return snapCoveDefaultInputDevice() != kAudioObjectUnknown;
}

bool audioStart(bool systemAudio, void* context, MacAudioSampleHandler handler, int* sampleRate,
                int* channels, QString* error)
{
    if (!handler) {
        if (error) {
            *error = QStringLiteral("音频回调为空");
        }
        return false;
    }
    auto session = std::make_shared<SnapCoveAudioSession>();
    session->context = context;
    session->handler.store(handler, std::memory_order_release);
    session->running.store(true, std::memory_order_release);

    bool started = false;
    if (systemAudio) {
#if SNAPCOVE_HAVE_SCK
        started = snapCoveStartSystemAudio(session, sampleRate, channels, error);
#else
        if (error) {
            *error = QStringLiteral("系统声音采集不可用");
        }
#endif
    } else {
        started = snapCoveStartMicrophone(session, sampleRate, channels, error);
    }
    if (!started) {
        session->running.store(false, std::memory_order_release);
        return false;
    }
    QMutexLocker locker(&snapCoveMediaMutex());
    snapCoveAudioSessions()[context] = session;
    return true;
}

void audioStop(void* context)
{
    std::shared_ptr<SnapCoveAudioSession> session;
    {
        QMutexLocker locker(&snapCoveMediaMutex());
        auto& sessions = snapCoveAudioSessions();
        auto it = sessions.find(context);
        if (it != sessions.end()) {
            session = it->second;
            sessions.erase(it);
        }
    }
    if (!session) {
        return;
    }
    session->running.store(false, std::memory_order_release);
    if (session->engine) {
        AVAudioInputNode* input = session->engine.inputNode;
        if (input) {
            [input removeTapOnBus:0];
        }
        [session->engine stop];
        session->engine = nil;
    }
#if SNAPCOVE_HAVE_SCK
    if (@available(macOS 13.0, *)) {
        if (session->stream) {
            SCStream* stream = (SCStream*)session->stream;
            dispatch_semaphore_t semaphore = dispatch_semaphore_create(0);
            [stream stopCaptureWithCompletionHandler:^(NSError* stopError) {
                Q_UNUSED(stopError)
                dispatch_semaphore_signal(semaphore);
            }];
            dispatch_semaphore_wait(semaphore,
                                    dispatch_time(DISPATCH_TIME_NOW, 2 * NSEC_PER_SEC));
        }
    }
    session->stream = nil;
    session->delegate = nil;
#endif
    session->handler.store(nullptr, std::memory_order_release);
}

bool audioSaveAndBoostMicrophoneVolume(QString* error)
{
    const AudioObjectID device = snapCoveDefaultInputDevice();
    if (device == kAudioObjectUnknown) {
        if (error) {
            *error = QStringLiteral("未找到音频输入设备");
        }
        return false;
    }
    SnapCoveAudioVolumeState& state = snapCoveSavedVolumeState();
    state = SnapCoveAudioVolumeState();
    state.deviceId = device;
    state.haveVolume =
        snapCoveReadFloatProperty(device, kAudioDevicePropertyVolumeScalar, &state.volume);
    state.haveMute = snapCoveReadUInt32Property(device, kAudioDevicePropertyMute, &state.muted);
    if (state.haveMute && state.muted != 0) {
        snapCoveWriteUInt32Property(device, kAudioDevicePropertyMute, 0);
    }
    if (state.haveVolume) {

        snapCoveWriteFloatProperty(device, kAudioDevicePropertyVolumeScalar,
                                   std::min<Float32>(1.0f, state.volume * 1.7f));
    }
    return state.haveVolume || state.haveMute;
}

void audioRestoreMicrophoneVolume()
{
    SnapCoveAudioVolumeState& state = snapCoveSavedVolumeState();
    if (state.deviceId == kAudioObjectUnknown) {
        return;
    }
    if (state.haveVolume) {
        snapCoveWriteFloatProperty(state.deviceId, kAudioDevicePropertyVolumeScalar,
                                   state.volume);
    }
    if (state.haveMute) {
        snapCoveWriteUInt32Property(state.deviceId, kAudioDevicePropertyMute, state.muted);
    }
    state = SnapCoveAudioVolumeState();
}

QStringList cameraDevices(QString* error)
{
    AVCaptureDeviceDiscoverySession* discovery = snapCoveDiscoverySession();
    QStringList devices;
    for (AVCaptureDevice* device in discovery.devices) {
        devices.append(QString::fromNSString(device.localizedName));
    }
    if (devices.isEmpty() && error) {
        *error = QStringLiteral("未找到摄像头设备");
    }
    return devices;
}

bool cameraStart(int deviceIndex, const QSize& requestedSize, QSize* actualSize, void* context,
                 MacCameraFrameHandler frameHandler, QString* error)
{
    AVCaptureDeviceDiscoverySession* discovery = snapCoveDiscoverySession();
    NSArray<AVCaptureDevice*>* discovered = discovery.devices;
    if (discovered.count == 0) {
        if (error) {
            *error = QStringLiteral("未找到摄像头设备");
        }
        return false;
    }
    const NSInteger index = NSInteger(deviceIndex);
    if (index < 0 || index >= NSInteger(discovered.count)) {
        if (error) {
            *error = QStringLiteral("摄像头索引越界");
        }
        return false;
    }
    AVCaptureDevice* device = discovered[NSUInteger(index)];


    AVCaptureSessionPreset preset = AVCaptureSessionPreset1280x720;
    if (requestedSize.width() <= 640) {
        preset = AVCaptureSessionPreset640x480;
    } else if (requestedSize.width() <= 1280) {
        preset = AVCaptureSessionPreset1280x720;
    } else if (requestedSize.width() <= 1920) {
        preset = AVCaptureSessionPreset1920x1080;
    } else {
        preset = AVCaptureSessionPresetHigh;
    }
    if (![device supportsAVCaptureSessionPreset:preset]) {
        preset = AVCaptureSessionPresetHigh;
    }

    AVCaptureSession* session = [[AVCaptureSession alloc] init];
    [session beginConfiguration];
    [session setSessionPreset:preset];
    NSError* inputError = nil;
    AVCaptureDeviceInput* input = [AVCaptureDeviceInput deviceInputWithDevice:device
                                                                       error:&inputError];
    if (!input || ![session canAddInput:input]) {
        [session commitConfiguration];
        if (error) {
            *error = inputError ? QString::fromNSString(inputError.localizedDescription)
                                : QStringLiteral("无法打开摄像头");
        }
        return false;
    }
    [session addInput:input];

    AVCaptureVideoDataOutput* output = [[AVCaptureVideoDataOutput alloc] init];
    output.videoSettings = @{
        (__bridge NSString*)kCVPixelBufferPixelFormatTypeKey : @(kCVPixelFormatType_32BGRA)
    };
    output.alwaysDiscardsLateVideoFrames = YES;

    auto cameraSession = std::make_shared<SnapCoveCameraSession>();
    cameraSession->context = context;
    cameraSession->frameHandler = frameHandler;
    cameraSession->session = session;
    cameraSession->output = output;
    cameraSession->running.store(true, std::memory_order_release);

    SnapCoveMacCameraDelegate* delegate = [[SnapCoveMacCameraDelegate alloc] init];
    delegate.session = cameraSession.get();
    cameraSession->delegate = delegate;
    dispatch_queue_t queue = dispatch_queue_create("com.snapcove.camera", DISPATCH_QUEUE_SERIAL);
    [output setSampleBufferDelegate:delegate queue:queue];
    if ([session canAddOutput:output]) {
        [session addOutput:output];
    }
    [session commitConfiguration];
    [session startRunning];

    if (actualSize) {
        const CMVideoDimensions dimensions =
            CMVideoFormatDescriptionGetDimensions(device.activeFormat.formatDescription);
        *actualSize = QSize(int(dimensions.width), int(dimensions.height));
    }
    QMutexLocker locker(&snapCoveMediaMutex());
    snapCoveCameraSessions()[context] = cameraSession;
    return true;
}

void cameraStop(void* context)
{
    std::shared_ptr<SnapCoveCameraSession> session;
    {
        QMutexLocker locker(&snapCoveMediaMutex());
        auto& sessions = snapCoveCameraSessions();
        auto it = sessions.find(context);
        if (it != sessions.end()) {
            session = it->second;
            sessions.erase(it);
        }
    }
    if (!session) {
        return;
    }
    session->running.store(false, std::memory_order_release);
    if (session->output) {
        [session->output setSampleBufferDelegate:nil queue:nil];
    }
    if (session->session) {
        [session->session stopRunning];
    }
    session->session = nil;
    session->output = nil;
    session->delegate = nil;
    session->frameHandler = nullptr;
}

bool cameraLatestFrame(void* context, QImage* frame, qint64* timestampMs)
{
    std::shared_ptr<SnapCoveCameraSession> session;
    {
        QMutexLocker locker(&snapCoveMediaMutex());
        auto& sessions = snapCoveCameraSessions();
        auto it = sessions.find(context);
        if (it != sessions.end()) {
            session = it->second;
        }
    }
    if (!session) {
        return false;
    }
    QMutexLocker locker(&session->frameMutex);
    if (session->latestFrame.isNull()) {
        return false;
    }
    if (frame) {
        *frame = session->latestFrame;
    }
    if (timestampMs) {
        *timestampMs = session->latestTimestampMs;
    }
    return true;
}

}

#endif
