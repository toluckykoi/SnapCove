// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : GIF 导出

#pragma once

#include <snapcove/SnapCoveRecordTypes.h>

#include <QFile>
#include <QImage>

#include <functional>

namespace snapcove
{

class SnapCoveEventTrackWriter;

class SnapCoveGifExporter final
{
  public:
    static bool exportGif(const QString& path, int qualityLevel, bool playLoop, int targetFps,
                          const SnapCoveRecordSession& session,
                          const SnapCoveEventTrackWriter& eventTrack,
                          const SnapCoveRecordConfig& config,
                          const std::function<bool(int, int)>& progress,
                          const std::function<bool()>& cancelled, QString* error);

    static QVector<quint32> buildPalette(const QImage& frame, int qualityLevel);
    static void quantizeFrame(const QImage& frame, const QVector<quint32>& palette,
                              QVector<quint8>* indices, QVector<quint8>* lookupTable = nullptr);
    static bool writeGif(const QString& path, const QSize& size, const QVector<quint32>& palette,
                         const QVector<QVector<quint8>>& indexedFrames,
                         const QVector<int>& delaysMs, bool playLoop, QString* error);

    class StreamWriter final
    {
      public:
        StreamWriter(const QString& path, const QSize& size, const QVector<quint32>& palette,
                     bool playLoop);
        ~StreamWriter();
        StreamWriter(StreamWriter&& other) noexcept;
        StreamWriter& operator=(StreamWriter&& other) noexcept;
        StreamWriter(const StreamWriter&) = delete;
        StreamWriter& operator=(const StreamWriter&) = delete;

        bool isValid() const
        {
            return file_ && file_->isOpen();
        }
        bool writeFrame(const QVector<quint8>& indices, int delayMs);
        bool finish(QString* error);
        void abort();

      private:
        QFile* file_ = nullptr;
        QSize size_;
        QVector<quint8> previous_;
        bool hasPrevious_ = false;
        bool failed_ = false;
    };
};

}
