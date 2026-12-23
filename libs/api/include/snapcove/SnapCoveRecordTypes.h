// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 录屏格式、轨道事件与配置等类型

#pragma once

#include <QImage>
#include <QMetaType>
#include <QString>
#include <QVector>

#include <cstdint>

namespace snapcove
{

enum class SnapCoveRecordEncodeFormat
{
    Gif,
    Mp4
};

struct SnapCoveTrackEvent
{
    enum class Type
    {
        MouseMove,
        MouseDown,
        MouseUp,
        Wheel,
        KeyDown,
        KeyUp
    };

    Type type = Type::MouseMove;
    qint64 timestampMs = 0;
    int x = 0;
    int y = 0;
    int button = 0;
    int key = 0;
    bool extended = false;
};

struct SnapCoveAudioSegment
{
    QString filePath;
    QString kind;
    qint64 timelineOffsetMs = 0;
    qint64 durationMs = 0;
    int sampleRate = 48000;
    int channels = 2;
    qint64 sampleCount = 0;
};

struct SnapCoveCameraFrameEntry
{
    qint64 timestampMs = 0;
    qint64 offset = 0;
    int size = 0;
    int width = 0;
    int height = 0;
};

struct SnapCoveRecordConfig
{
    int fps = 30;
    int delaySeconds = 0;
    bool recordMouse = true;
    bool recordKeyboard = false;
    bool recordSystemAudio = false;
    bool recordMicrophone = false;
    bool hardwareAcceleration = false;
    int qualityLevel = 3;
    bool gifPlayLoop = true;
    SnapCoveRecordEncodeFormat encodeFormat = SnapCoveRecordEncodeFormat::Mp4;

    bool mouseSmoothTrack = true;
    bool mouseShowWheel = true;
    bool mouseShowActionButton = true;
    bool keyboardShowKeyType = true;
    int keyboardKeepTimeMs = 1500;
    double systemAudioGain = 1.0;
    double microphoneGain = 1.0;

    bool cameraEnabled = false;
    int cameraDeviceIndex = 0;
    QString cameraShape = QStringLiteral("rect");
    int cameraBorderColor = 0;
    int cameraBorderWidth = 2;
    int cameraRotation = 0;
    bool cameraMirrored = false;
};

enum class SnapCoveRecordTrack
{
    Microphone,
    SystemAudio,
    Camera,
    Mouse,
    Keyboard
};

struct SnapCoveRecordTrackStatus
{
    SnapCoveRecordTrack track = SnapCoveRecordTrack::Microphone;
    bool requested = false;
    bool active = false;
    QString detail;
};

struct SnapCoveRecordSession
{
    QString directory;
    QRect rect;
    QSize frameSize;
    qint64 durationMs = 0;
    qint64 wallDurationMs = 0;
    int logicalFrames = 0;
    int physicalFrames = 0;

    QVector<SnapCoveAudioSegment> microphoneSegments;
    QVector<SnapCoveAudioSegment> systemAudioSegments;
    QVector<SnapCoveAudioSegment> allSegments() const
    {
        QVector<SnapCoveAudioSegment> segments = microphoneSegments;
        for (const SnapCoveAudioSegment& segment : systemAudioSegments)
        {
            segments.append(segment);
        }
        return segments;
    }

    bool hasAudio() const
    {
        return !microphoneSegments.isEmpty() || !systemAudioSegments.isEmpty();
    }
};

enum class SnapCoveRecordExportStage
{
    VideoTrack,
    AudioMix,
    Complete
};

}

Q_DECLARE_METATYPE(snapcove::SnapCoveRecordTrackStatus)
