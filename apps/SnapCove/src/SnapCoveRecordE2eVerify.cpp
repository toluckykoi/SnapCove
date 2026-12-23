// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 录屏端到端校验与 MP4/GIF 输出验证实现

#include <SnapCoveRecordE2eVerify.h>

#include <snapcove/SnapCoveVideoProbe.h>

#include <QDir>
#include <QFile>

#if defined(Q_OS_WIN)
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <windows.h>
#endif

namespace snapcove
{

#if defined(Q_OS_WIN)

namespace
{

bool snapCoveProbeMp4(const QString& path, SnapCoveRecordE2eVerification* out, QString* error)
{
    if (FAILED(MFStartup(MF_VERSION, MFSTARTUP_NOSOCKET)))
    {
        if (error)
        {
            *error = QStringLiteral("MF 初始化失败");
        }
        return false;
    }

    IMFSourceReader* reader = nullptr;
    const HRESULT opened =
        MFCreateSourceReaderFromURL(reinterpret_cast<LPCWSTR>(path.utf16()), nullptr, &reader);
    if (FAILED(opened) || !reader)
    {
        MFShutdown();
        if (error)
        {
            *error = QStringLiteral("MP4 打开失败 (%1)").arg(long(opened));
        }
        return false;
    }

    IMFMediaType* currentType = nullptr;
    if (SUCCEEDED(
            reader->GetCurrentMediaType(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), &currentType)))
    {
        UINT32 width = 0;
        UINT32 height = 0;
        MFGetAttributeSize(currentType, MF_MT_FRAME_SIZE, &width, &height);
        out->mp4Width = int(width);
        out->mp4Height = int(height);
        currentType->Release();
    }

    int frames = 0;
    qint64 lastTs = 0;
    qint64 lastDur = 0;
    while (true)
    {
        IMFSample* sample = nullptr;
        DWORD flags = 0;
        const HRESULT hr = reader->ReadSample(DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM), 0,
                                              nullptr, &flags, nullptr, &sample);
        if (FAILED(hr))
        {
            break;
        }
        if (sample)
        {
            ++frames;
            LONGLONG timestamp = 0;
            LONGLONG sampleDuration = 0;
            if (SUCCEEDED(sample->GetSampleTime(&timestamp)))
            {
                lastTs = timestamp;
            }
            if (SUCCEEDED(sample->GetSampleDuration(&sampleDuration)))
            {
                lastDur = sampleDuration;
            }
            sample->Release();
        }
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM)
        {
            break;
        }
    }
    out->mp4Frames = frames;
    out->mp4DurationMs = (lastTs + lastDur) / 10000;
    reader->Release();
    MFShutdown();
    return frames > 0;
}

}

#endif

bool snapCoveVerifyRecordOutputs(const QString& mp4Path, const QString& gifPath,
                                 const QString& recordDirectory, SnapCoveRecordE2eVerification* out,
                                 QString* error)
{
    if (!out)
    {
        if (error)
        {
            *error = QStringLiteral("校验结果缓冲区为空");
        }
        return false;
    }
    if (!QFile::exists(mp4Path))
    {
        if (error)
        {
            *error = QStringLiteral("MP4 不存在: %1").arg(mp4Path);
        }
        return false;
    }
    if (!QFile::exists(gifPath))
    {
        if (error)
        {
            *error = QStringLiteral("GIF 不存在: %1").arg(gifPath);
        }
        return false;
    }

#if defined(Q_OS_WIN)
    if (!snapCoveProbeMp4(mp4Path, out, error))
    {
        return false;
    }
#else
    SnapCoveVideoProbeResult video;
    if (!snapCoveProbeVideoFile(mp4Path, &video, error))
    {
        return false;
    }
    out->mp4Frames = video.frames;
    out->mp4DurationMs = video.durationMs;
    out->mp4Width = video.width;
    out->mp4Height = video.height;
#endif

    QFile gif(gifPath);
    if (!gif.open(QIODevice::ReadOnly))
    {
        if (error)
        {
            *error = QStringLiteral("GIF 打开失败");
        }
        return false;
    }
    const QByteArray data = gif.readAll();
    if (data.size() < 14 || data.mid(0, 6) != "GIF89a")
    {
        if (error)
        {
            *error = QStringLiteral("GIF 头无效");
        }
        return false;
    }
    out->gifWidth = quint8(data[6]) | (quint8(data[7]) << 8);
    out->gifHeight = quint8(data[8]) | (quint8(data[9]) << 8);
    const bool hasGct = (quint8(data[10]) >> 7) & 1;
    int pos = 13 + (hasGct ? 3 * (1 << ((quint8(data[10]) & 7) + 1)) : 0);
    int frames = 0;
    bool loop = false;
    while (pos < data.size())
    {
        const quint8 block = quint8(data[pos]);
        if (block == 0x3B)
        {
            break;
        }
        if (block == 0x21)
        {
            ++pos;
            if (pos >= data.size())
            {
                break;
            }
            const quint8 label = quint8(data[pos]);
            ++pos;
            if (label == 0xFF)
            {
                loop = true;
            }
            while (pos < data.size())
            {
                const quint8 subSize = quint8(data[pos]);
                ++pos;
                if (subSize == 0)
                {
                    break;
                }
                pos += subSize;
            }
            continue;
        }
        if (block == 0x2C)
        {
            ++frames;
            ++pos;
            pos += 8;
            if (pos >= data.size())
            {
                break;
            }
            const quint8 packed = quint8(data[pos]);
            ++pos;
            if (packed & 0x80)
            {
                pos += 3 * (1 << ((packed & 7) + 1));
            }
            ++pos;
            while (pos < data.size())
            {
                const quint8 subSize = quint8(data[pos]);
                ++pos;
                if (subSize == 0)
                {
                    break;
                }
                pos += subSize;
            }
            continue;
        }
        ++pos;
    }
    out->gifFrames = frames;
    out->gifLoop = loop;

    const auto countArray = [](const QString& path)
    {
        QFile file(path);
        if (!file.open(QIODevice::ReadOnly))
        {
            return -1;
        }
        const QByteArray body = file.readAll();
        return int(body.count("\"type\""));
    };
    QDir dir(recordDirectory);
    out->mouseMoveEvents = countArray(dir.filePath(QStringLiteral("mousemoves-0.json")));
    out->mouseClickEvents = countArray(dir.filePath(QStringLiteral("mouseclicks-0.json")));
    out->keyEvents = countArray(dir.filePath(QStringLiteral("keys-0.json")));

    out->ok = out->mp4Frames > 5 && out->gifFrames > 5 && out->mp4DurationMs > 1000 &&
              out->mouseMoveEvents > 0 && out->mouseClickEvents > 0 && out->keyEvents > 0;
    if (!out->ok && error && error->isEmpty())
    {
        *error = QStringLiteral("产物校验未达标");
    }
    return out->ok;
}

}
