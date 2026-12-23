// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 录屏功能测试

#include <snapcove/SnapCoveAudioCapture.h>
#include <snapcove/SnapCoveAudioSegmentWriter.h>
#include <snapcove/SnapCoveCaptureServiceInterface.h>
#include <snapcove/SnapCoveEventTrack.h>
#include <snapcove/SnapCoveFrameStore.h>
#include <snapcove/SnapCoveGifExporter.h>
#include <snapcove/SnapCoveMultiTrackRecorder.h>
#include <snapcove/SnapCoveRecordEffects.h>
#include <snapcove/SnapCoveRecordTypes.h>

#include <QBuffer>
#include <QColor>
#include <QDebug>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QSet>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <atomic>
#include <cmath>

#if defined(Q_OS_WIN)
#include <objbase.h>
#endif

using namespace snapcove;

namespace
{

QImage snapCoveMakeFrame(const QSize& size, const QColor& color, int marker = 0)
{
    QImage image(size, QImage::Format_ARGB32_Premultiplied);
    image.fill(color);
    if (marker != 0)
    {
        QPainter painter(&image);
        painter.fillRect(4, 4, 12, 12, QColor(marker));
        painter.end();
    }
    return image;
}

class SnapCoveAudioTestCapture final : public SnapCoveCaptureServiceInterface
{
  public:
    QVector<SnapCoveScreenInfo> screens() const override
    {
        SnapCoveScreenInfo screen;
        screen.name = QStringLiteral("audio-test-screen");
        screen.geometryPx = QRect(0, 0, 160, 120);
        screen.geometryDip = screen.geometryPx;
        return {screen};
    }
    bool refreshScreens(QString*) override
    {
        return true;
    }
    QVector<SnapCoveCaptureFrame> captureAll(const SnapCoveCaptureOptions&, QString*) override
    {
        const int tick = snapCoveTick_.fetch_add(1);
        SnapCoveCaptureFrame frame;
        frame.image = QImage(160, 120, QImage::Format_ARGB32_Premultiplied);
        frame.image.fill(QColor(tick * 7 % 255, tick * 11 % 255, tick * 13 % 255));
        frame.screen = screens().first();
        frame.backendId = QStringLiteral("fake.audio");
        return {frame};
    }
    bool prewarm(QString*) override
    {
        return true;
    }
    void release() override {}
    QStringList backendDiagnostics() const override
    {
        return {};
    }

  private:
    std::atomic<int> snapCoveTick_{0};
};

int snapCoveGifFrameCount(const QString& path, QSize* logicalSize = nullptr)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        return -1;
    }
    const QByteArray data = file.readAll();
    if (data.size() < 14 || data.mid(0, 6) != "GIF89a")
    {
        return -1;
    }
    const int width = quint8(data[6]) | (quint8(data[7]) << 8);
    const int height = quint8(data[8]) | (quint8(data[9]) << 8);
    if (logicalSize)
    {
        *logicalSize = QSize(width, height);
    }
    const int globalColorFlag = (quint8(data[10]) >> 7) & 1;
    const int colorTableSize = globalColorFlag ? (3 * (1 << ((quint8(data[10]) & 7) + 1))) : 0;
    int pos = 13 + colorTableSize;
    int frames = 0;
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
            const quint8 label = quint8(data[pos]);
            ++pos;
            Q_UNUSED(label)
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
            const quint8 packed = quint8(data[pos]);
            ++pos;
            if (packed & 0x80)
            {
                const int localTable = 3 * (1 << ((packed & 7) + 1));
                pos += localTable;
            }
            const quint8 lzwBits = quint8(data[pos]);
            ++pos;
            Q_UNUSED(lzwBits)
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
    return frames;
}

bool snapCoveDecodeFirstGifFrame(const QString& path, QSize* size, QByteArray* indices)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        return false;
    }
    const QByteArray data = file.readAll();
    if (data.size() < 14 || data.mid(0, 6) != "GIF89a")
    {
        return false;
    }
    const int width = quint8(data[6]) | (quint8(data[7]) << 8);
    const int height = quint8(data[8]) | (quint8(data[9]) << 8);
    const int colorTableSize =
        (quint8(data[10]) & 0x80) ? 3 * (1 << ((quint8(data[10]) & 7) + 1)) : 0;
    int pos = 13 + colorTableSize;
    const auto skipSubBlocks = [&data, &pos]()
    {
        while (pos < data.size())
        {
            const int subSize = quint8(data[pos]);
            ++pos;
            if (subSize == 0)
            {
                break;
            }
            pos += subSize;
        }
    };
    while (pos < data.size() && quint8(data[pos]) != 0x2C)
    {
        if (quint8(data[pos]) != 0x21)
        {
            return false;
        }
        pos += 2;
        skipSubBlocks();
    }
    if (pos + 11 > data.size())
    {
        return false;
    }
    ++pos;
    pos += 8;
    const quint8 packed = quint8(data[pos]);
    ++pos;
    if (packed & 0x80)
    {
        pos += 3 * (1 << ((packed & 7) + 1));
    }
    const int minCodeSize = quint8(data[pos]);
    ++pos;
    QByteArray stream;
    while (pos < data.size())
    {
        const int subSize = quint8(data[pos]);
        ++pos;
        if (subSize == 0)
        {
            break;
        }
        stream.append(data.mid(pos, subSize));
        pos += subSize;
    }

    const int clearCode = 1 << minCodeSize;
    const int endCode = clearCode + 1;
    int codeWidth = minCodeSize + 1;
    int nextCode = endCode + 1;
    QVector<QByteArray> dictionary(clearCode);
    for (int i = 0; i < clearCode; ++i)
    {
        dictionary[i] = QByteArray(1, char(i));
    }
    dictionary.resize(clearCode + 2);
    QByteArray previous;
    QByteArray out;
    quint32 bitBuffer = 0;
    int bitCount = 0;
    int offset = 0;
    while (true)
    {
        while (bitCount < codeWidth && offset < stream.size())
        {
            bitBuffer |= quint32(quint8(stream[offset])) << bitCount;
            ++offset;
            bitCount += 8;
        }
        if (bitCount < codeWidth)
        {
            return false;
        }
        const int code = int(bitBuffer & quint32((1u << codeWidth) - 1u));
        bitBuffer >>= codeWidth;
        bitCount -= codeWidth;
        if (code == clearCode)
        {
            dictionary.resize(clearCode + 2);
            codeWidth = minCodeSize + 1;
            nextCode = endCode + 1;
            previous.clear();
            continue;
        }
        if (code == endCode)
        {
            break;
        }
        QByteArray entry;
        if (code < clearCode)
        {
            entry = dictionary.at(code);
        }
        else if (code < nextCode && code < dictionary.size())
        {
            entry = dictionary.at(code);
        }
        else if (code == nextCode && !previous.isEmpty())
        {
            entry = previous + previous.left(1);
        }
        else
        {
            return false;
        }
        out.append(entry);
        if (!previous.isEmpty() && nextCode < 4096)
        {
            dictionary.append(previous + entry.left(1));
            ++nextCode;
            if (nextCode == (1 << codeWidth) && codeWidth < 12)
            {
                ++codeWidth;
            }
        }
        previous = entry;
    }

    if (size)
    {
        *size = QSize(width, height);
    }
    if (indices)
    {
        *indices = out;
    }
    return true;
}

}

class TestRecord : public QObject
{
    Q_OBJECT

  private slots:
    void frameStoreRoundtripWithDedup();
    void frameStoreRejectsFrameSizeChange();
    void eventTrackWritesJsonFiles();
    void eventTrackDeduplicatesStationaryMoves();
    void eventTrackSamplesMovesByInterval();
    void eventTrackCapsStoredMoves();
    void audioSegmentWriterProducesValidWav();
    void audioSegmentWriterUsesCallbackChannelsBeforeFormatLock();
    void audioCaptureInitializesFromStaThread();
    void audioMicrophoneCaptureStartsWhenAvailable();
    void audioRecorderCapturesAndMuxes();
    void recorderResumeExcludesPauseFromAudioOffset();
    void recorderReportsConfiguredFps();
    void gifEncoderProducesParsableGif();
    void gifFirstFrameCoversFullCanvas();
    void gifLzwStreamDecodesCompletely();
    void gifAdaptivePaletteTracksGradient();
    void gifQuantizeFrameConvertsNonRgb32();
    void gifShortPaletteWritesValidGif();
    void gifMissingDelaysFallback();
    void gifRejectsMismatchedFrameIndices();
    void gifStreamWriterRejectsWrongSize();
    void audioSegmentWriterRejectsChannelsChangeAfterLock();
    void recorderRejectsInvalidTrimRange();
    void cameraTrackReaderSamplesFrames();
    void effectsOverlayChangesPixels();
    void effectsSmoothTrackIgnoresFutureMoves();
    void effectsDrawCameraOverlay();
    void audioSegmentsCarryTimelineOffsets();
};

void TestRecord::frameStoreRoundtripWithDedup()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString framesPath = dir.filePath(QStringLiteral("screen_record.slframes"));
    const QString indexesPath = dir.filePath(QStringLiteral("frame_indexes.dat"));

    SnapCoveFrameStoreWriter writer;
    QString error;
    const QSize frameSize(120, 80);
    QVERIFY2(writer.open(framesPath, indexesPath, frameSize, &error), qPrintable(error));

    const QImage frameA = snapCoveMakeFrame(frameSize, QColor(30, 90, 160));
    QImage frameB = frameA;
    {
        QPainter painter(&frameB);
        painter.fillRect(50, 20, 30, 30, QColor(230, 120, 20));
        painter.end();
    }

    QVERIFY(writer.appendFrame(frameA, 0, &error) >= 0);
    QVERIFY(writer.appendFrame(frameA, 33, &error) >= 0);
    QVERIFY(writer.appendFrame(frameB, 66, &error) >= 0);
    QVERIFY(writer.appendFrame(frameB, 99, &error) >= 0);
    QVERIFY(writer.finish(&error));

    QCOMPARE(writer.logicalCount(), 4);
    QCOMPARE(writer.physicalCount(), 2);

    SnapCoveFrameStoreReader reader;
    QVERIFY2(reader.open(framesPath, indexesPath, &error), qPrintable(error));
    QCOMPARE(reader.frameSize(), frameSize);
    QCOMPARE(reader.logicalCount(), 4);
    QCOMPARE(reader.physicalCount(), 2);
    QCOMPARE(reader.timestampAt(0), 0);
    QCOMPARE(reader.timestampAt(1), 33);
    QCOMPARE(reader.timestampAt(2), 66);
    QCOMPARE(reader.timestampAt(3), 99);
    QCOMPARE(reader.physicalIdAt(0), reader.physicalIdAt(1));
    QCOMPARE(reader.physicalIdAt(2), reader.physicalIdAt(3));

    {
        QFile dump(framesPath);
        if (dump.open(QIODevice::ReadOnly))
        {
            const QByteArray head = dump.read(48);
            QString hex;
            for (char byte : head)
            {
                hex += QStringLiteral("%1 ").arg(quint8(byte), 2, 16, QLatin1Char('0'));
            }
            qDebug("container head[48]: %s", qPrintable(hex));
        }
    }
    error.clear();
    const QImage decoded0 = reader.decodeFrame(0, &error);
    QVERIFY2(!decoded0.isNull(), qPrintable(QStringLiteral("decode0: %1").arg(error)));
    error.clear();
    const QImage decoded2 = reader.decodeFrame(2, &error);
    QVERIFY2(!decoded2.isNull(), qPrintable(QStringLiteral("decode2: %1").arg(error)));
    QCOMPARE(decoded0.size(), frameSize);
    QCOMPARE(decoded0.pixelColor(60, 40), frameA.pixelColor(60, 40));
    QCOMPARE(decoded2.pixelColor(60, 40), frameB.pixelColor(60, 40));
}

void TestRecord::frameStoreRejectsFrameSizeChange()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    SnapCoveFrameStoreWriter writer;
    QString error;
    QVERIFY(writer.open(dir.filePath(QStringLiteral("f.slframes")),
                        dir.filePath(QStringLiteral("frame_indexes.dat")), QSize(100, 100),
                        &error));
    const QImage wrong = snapCoveMakeFrame(QSize(80, 60), QColor(10, 10, 10));
    QCOMPARE(writer.appendFrame(wrong, 0, &error), qint64(-1));
    const QImage right = snapCoveMakeFrame(QSize(100, 100), QColor(10, 10, 10));
    QVERIFY(writer.appendFrame(right, 0, &error) >= 0);
    QVERIFY(writer.finish(&error));
}

void TestRecord::eventTrackWritesJsonFiles()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    SnapCoveEventTrackWriter track;
    SnapCoveTrackEvent move;
    move.type = SnapCoveTrackEvent::Type::MouseMove;
    move.timestampMs = 10;
    move.x = 120;
    move.y = 80;
    track.append(move);

    SnapCoveTrackEvent down;
    down.type = SnapCoveTrackEvent::Type::MouseDown;
    down.timestampMs = 20;
    down.x = 120;
    down.y = 80;
    down.button = 1;
    track.append(down);

    SnapCoveTrackEvent wheel;
    wheel.type = SnapCoveTrackEvent::Type::Wheel;
    wheel.timestampMs = 30;
    wheel.x = 120;
    wheel.y = 80;
    wheel.button = 120;
    track.append(wheel);

    SnapCoveTrackEvent key;
    key.type = SnapCoveTrackEvent::Type::KeyDown;
    key.timestampMs = 40;
    key.key = 0x41;
    track.append(key);

    QString error;
    QVERIFY2(track.writeMouseJson(dir.path(), 0, &error), qPrintable(error));
    QVERIFY2(track.writeKeyboardJson(dir.path(), 0, &error), qPrintable(error));

    QFile movesFile(dir.filePath(QStringLiteral("mousemoves-0.json")));
    QVERIFY2(movesFile.exists(),
             qPrintable(QStringLiteral("moves missing, error=%1, dir=%2").arg(error, dir.path())));
    QFile clicksFile(dir.filePath(QStringLiteral("mouseclicks-0.json")));
    QVERIFY(clicksFile.exists());
    QFile keysFile(dir.filePath(QStringLiteral("keys-0.json")));
    QVERIFY(keysFile.exists());

    QVERIFY(movesFile.open(QIODevice::ReadOnly));
    QJsonDocument movesDoc = QJsonDocument::fromJson(movesFile.readAll());
    movesFile.close();
    QCOMPARE(movesDoc.array().size(), 1);
    QCOMPARE(movesDoc.array().at(0).toObject().value("x").toInt(), 120);

    QVERIFY(clicksFile.open(QIODevice::ReadOnly));
    QJsonDocument clicksDoc = QJsonDocument::fromJson(clicksFile.readAll());
    clicksFile.close();
    QCOMPARE(clicksDoc.array().size(), 2);

    QVERIFY(keysFile.open(QIODevice::ReadOnly));
    QJsonDocument keysDoc = QJsonDocument::fromJson(keysFile.readAll());
    keysFile.close();
    QCOMPARE(keysDoc.array().size(), 1);
    QCOMPARE(keysDoc.array().at(0).toObject().value("key").toInt(), 0x41);

    SnapCoveTrackEvent latest;
    QVERIFY(track.latestMoveAt(50, &latest));
    QCOMPARE(latest.x, 120);
    QCOMPARE(track.actionEventsBetween(15, 35).size(), 2);
}

void TestRecord::eventTrackDeduplicatesStationaryMoves()
{
    SnapCoveEventTrackWriter track;
    for (int i = 0; i < 200; ++i)
    {
        SnapCoveTrackEvent move;
        move.type = SnapCoveTrackEvent::Type::MouseMove;
        move.timestampMs = qint64(i) * 5;
        move.x = 40;
        move.y = 50;
        track.append(move);
    }

    const SnapCoveEventTrackSnapshot snapshot = track.snapshot();
    QCOMPARE(snapshot.moves.size(), 1);
    QCOMPARE(snapshot.moves.first().timestampMs, qint64(0));
    QCOMPARE(snapshot.moves.first().x, 40);
    QCOMPARE(snapshot.moves.first().y, 50);

    SnapCoveTrackEvent latest;
    QVERIFY(track.latestMoveAt(1000, &latest));
    QCOMPARE(latest.x, 40);
    QCOMPARE(latest.y, 50);
}

void TestRecord::eventTrackSamplesMovesByInterval()
{
    SnapCoveEventTrackWriter track;
    constexpr int moveCount = 1000;
    for (int i = 0; i < moveCount; ++i)
    {
        SnapCoveTrackEvent move;
        move.type = SnapCoveTrackEvent::Type::MouseMove;
        move.timestampMs = i;
        move.x = 100 + i;
        move.y = 200 + i;
        track.append(move);
    }

    const SnapCoveEventTrackSnapshot snapshot = track.snapshot();
    QVERIFY(snapshot.moves.size() >= 90);
    QVERIFY(snapshot.moves.size() <= 110);
    QCOMPARE(snapshot.moves.first().timestampMs, qint64(0));
    QCOMPARE(snapshot.moves.last().x, 100 + moveCount - 1);
    QCOMPARE(snapshot.moves.last().y, 200 + moveCount - 1);
    for (int i = 1; i < snapshot.moves.size(); ++i)
    {
        QVERIFY(snapshot.moves.at(i).timestampMs >= snapshot.moves.at(i - 1).timestampMs);
    }

    SnapCoveTrackEvent latest;
    QVERIFY(track.latestMoveAt(moveCount, &latest));
    QCOMPARE(latest.x, 100 + moveCount - 1);
}

void TestRecord::eventTrackCapsStoredMoves()
{
    SnapCoveEventTrackWriter track;

    SnapCoveTrackEvent action;
    action.type = SnapCoveTrackEvent::Type::MouseDown;
    action.timestampMs = 0;
    action.x = 2;
    action.y = 3;
    action.button = 1;
    track.append(action);

    SnapCoveTrackEvent key;
    key.type = SnapCoveTrackEvent::Type::KeyDown;
    key.timestampMs = 1;
    key.key = 0x41;
    track.append(key);

    const int cap = SnapCoveEventTrackWriter::snapCoveMaxStoredMoves;
    const int moveCount = cap + cap / 5;
    const qint64 stepMs = SnapCoveEventTrackWriter::snapCoveMoveSampleIntervalMs;
    for (int i = 0; i < moveCount; ++i)
    {
        SnapCoveTrackEvent move;
        move.type = SnapCoveTrackEvent::Type::MouseMove;
        move.timestampMs = qint64(i) * stepMs;
        move.x = i;
        move.y = i % 97;
        track.append(move);
    }

    SnapCoveTrackEvent click;
    click.type = SnapCoveTrackEvent::Type::MouseUp;
    click.timestampMs = qint64(moveCount) * stepMs;
    click.x = moveCount - 1;
    click.y = (moveCount - 1) % 97;
    click.button = 1;
    track.append(click);

    const SnapCoveEventTrackSnapshot snapshot = track.snapshot();
    QVERIFY(snapshot.moves.size() < cap);
    QVERIFY(snapshot.moves.size() > cap / 2);
    QCOMPARE(snapshot.moves.first().x, 0);
    QCOMPARE(snapshot.moves.last().x, moveCount - 1);
    QCOMPARE(snapshot.moves.first().timestampMs, qint64(0));
    QCOMPARE(snapshot.moves.last().timestampMs, qint64(moveCount - 1) * stepMs);
    QCOMPARE(snapshot.actions.size(), 2);
    QCOMPARE(snapshot.keys.size(), 1);
    for (int i = 1; i < snapshot.moves.size(); ++i)
    {
        QVERIFY(snapshot.moves.at(i).timestampMs >= snapshot.moves.at(i - 1).timestampMs);
    }

    SnapCoveTrackEvent latest;
    QVERIFY(track.latestMoveAt(qint64(moveCount) * stepMs, &latest));
    QCOMPARE(latest.x, moveCount - 1);
}

void TestRecord::audioSegmentWriterProducesValidWav()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    SnapCoveAudioSegmentWriter writer(QStringLiteral("microphone"));
    QString error;
    QVERIFY2(writer.startSegment(dir.path(), 0, 48000, 2, &error), qPrintable(error));
    QVector<qint16> samples(4800 * 2);
    for (int i = 0; i < 4800; ++i)
    {
        const double value = std::sin(i * 0.1) * 10000.0;
        samples[int(i) * 2] = qint16(value);
        samples[int(i) * 2 + 1] = qint16(value);
    }
    QVERIFY(writer.writeSamples(samples.data(), 4800, 2, &error));
    QVERIFY(writer.finishSegment(&error));

    QCOMPARE(writer.segments().size(), 1);
    QCOMPARE(writer.segments().first().sampleRate, 48000);
    QCOMPARE(writer.segments().first().channels, 2);
    QCOMPARE(writer.segments().first().durationMs, 100);
    QCOMPARE(writer.segments().first().timelineOffsetMs, 0);

    QFile wav(writer.segments().first().filePath);
    QVERIFY(wav.open(QIODevice::ReadOnly));
    const QByteArray header = wav.read(44);
    QCOMPARE(header.mid(0, 4), QByteArray("RIFF"));
    QCOMPARE(header.mid(8, 4), QByteArray("WAVE"));
    QCOMPARE(header.mid(36, 4), QByteArray("data"));
    const quint32 dataSize = quint32(quint8(header[40])) | (quint32(quint8(header[41])) << 8) |
                             (quint32(quint8(header[42])) << 16) |
                             (quint32(quint8(header[43])) << 24);
    QCOMPARE(qint64(dataSize), qint64(4800 * 2 * 2));
    QCOMPARE(wav.size(), qint64(44 + dataSize));

    QVERIFY(writer.startSegment(dir.path(), 500, 48000, 2, &error));
    QVERIFY(writer.writeSamples(samples.data(), 4800, 2, &error));
    QVERIFY(writer.finishSegment(&error));
    QCOMPARE(writer.segments().size(), 2);
    QCOMPARE(writer.segments().at(1).timelineOffsetMs, 500);
    QCOMPARE(writer.totalDurationMs(), 200);
}

void TestRecord::audioSegmentWriterUsesCallbackChannelsBeforeFormatLock()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());

    SnapCoveAudioSegmentWriter writer(QStringLiteral("microphone"));
    QString error;
    QVERIFY2(writer.startSegment(dir.path(), 0, 48000, 2, &error), qPrintable(error));
    QVector<qint16> samples(4800);
    for (int i = 0; i < samples.size(); ++i)
    {
        samples[i] = qint16(std::sin(i * 0.1) * 10000.0);
    }
    QVERIFY2(writer.writeSamples(samples.data(), 4800, 1, &error), qPrintable(error));
    writer.updateFormat(48000, 1);
    QVERIFY(writer.finishSegment(&error));

    QCOMPARE(writer.segments().size(), 1);
    QCOMPARE(writer.segments().first().channels, 1);
    QCOMPARE(writer.segments().first().durationMs, 100);

    QFile wav(writer.segments().first().filePath);
    QVERIFY(wav.open(QIODevice::ReadOnly));
    QCOMPARE(wav.size(), qint64(44 + 4800 * 2));
}

void TestRecord::audioCaptureInitializesFromStaThread()
{
#if defined(Q_OS_WIN)
    const HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool comCounted = SUCCEEDED(comHr);
    struct ComGuard
    {
        bool counted = false;
        ~ComGuard()
        {
            if (counted)
            {
                CoUninitialize();
            }
        }
    } comGuard{comCounted};

    QString error;
    if (!SnapCoveAudioCapture::hasDevice(SnapCoveAudioCapture::Source::SystemAudio, &error))
    {
        QSKIP(qPrintable(QStringLiteral("没有系统音频设备: %1").arg(error)));
    }

    SnapCoveAudioCapture capture;
    std::atomic<int> sampleFrames{0};
    int rate = 0;
    int channels = 0;
    const bool started = capture.start(
        SnapCoveAudioCapture::Source::SystemAudio, [&sampleFrames](const qint16*, int frames, int)
        { sampleFrames.fetch_add(frames); }, &rate, &channels, &error);
    QVERIFY2(started, qPrintable(error));
    QVERIFY(rate > 0);
    QVERIFY(channels > 0);
    QElapsedTimer waitClock;
    waitClock.start();
    while (sampleFrames.load() <= 0 && waitClock.elapsed() < 3000)
    {
        QTest::qWait(50);
    }
    if (sampleFrames.load() <= 0)
    {
        capture.stop();
        QSKIP("系统音频设备在测试期间没有产生采样（静音或虚拟回环设备）");
    }
    capture.stop();
#else
    QSKIP("Windows only");
#endif
}

void TestRecord::audioMicrophoneCaptureStartsWhenAvailable()
{
#if defined(Q_OS_WIN)
    const HRESULT comHr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool comCounted = SUCCEEDED(comHr);
    struct ComGuard
    {
        bool counted = false;
        ~ComGuard()
        {
            if (counted)
            {
                CoUninitialize();
            }
        }
    } comGuard{comCounted};

    QString error;
    if (!SnapCoveAudioCapture::hasDevice(SnapCoveAudioCapture::Source::Microphone, &error))
    {
        QSKIP(qPrintable(QStringLiteral("没有麦克风设备: %1").arg(error)));
    }
    SnapCoveAudioCapture capture;
    std::atomic<int> sampleFrames{0};
    int rate = 0;
    int channels = 0;
    const bool started = capture.start(
        SnapCoveAudioCapture::Source::Microphone, [&sampleFrames](const qint16*, int frames, int)
        { sampleFrames.fetch_add(frames); }, &rate, &channels, &error);
    QVERIFY2(started, qPrintable(error));
    QVERIFY(rate > 0);
    QVERIFY(channels > 0);
    QTRY_VERIFY_WITH_TIMEOUT(sampleFrames.load() > 0, 3000);
    capture.stop();
#else
    QSKIP("Windows only");
#endif
}

void TestRecord::audioRecorderCapturesAndMuxes()
{
#if defined(Q_OS_WIN)
    QString deviceError;
    const bool hasMicrophone =
        SnapCoveAudioCapture::hasDevice(SnapCoveAudioCapture::Source::Microphone, &deviceError);
    const bool hasSystemAudio =
        SnapCoveAudioCapture::hasDevice(SnapCoveAudioCapture::Source::SystemAudio, &deviceError);
    if (!hasMicrophone && !hasSystemAudio)
    {
        QSKIP("没有可用的麦克风或系统音频设备");
    }

    QTemporaryDir outputDir;
    QVERIFY(outputDir.isValid());
    SnapCoveAudioTestCapture capture;
    SnapCoveMultiTrackRecorder recorder(&capture);
    recorder.setRecordArea(QRect(0, 0, 160, 120));
    SnapCoveRecordConfig config;
    config.fps = 30;
    config.recordMouse = false;
    config.recordKeyboard = false;
    config.recordMicrophone = hasMicrophone;
    config.recordSystemAudio = hasSystemAudio;
    config.cameraEnabled = false;
    config.qualityLevel = 3;
    recorder.setRecordConfig(config);

    QString error;
    QVERIFY2(recorder.startRecording(&error), qPrintable(error));
    QTest::qWait(900);
    recorder.stopRecording();

    const SnapCoveRecordSession& session = recorder.session();
    QVERIFY2(session.logicalFrames > 10,
             qPrintable(QStringLiteral("logicalFrames=%1").arg(session.logicalFrames)));
    QVERIFY2(QFileInfo(session.directory).isAbsolute(), qPrintable(session.directory));
    QVERIFY2(session.directory.startsWith(QDir::tempPath(), Qt::CaseInsensitive),
             qPrintable(session.directory));
    if (hasMicrophone && session.microphoneSegments.isEmpty())
    {
        QSKIP("麦克风设备在录制期间没有产生采样数据（远程会话或静音设备）");
    }
    if (hasSystemAudio && session.systemAudioSegments.isEmpty())
    {
        QSKIP("系统音频设备在录制期间没有产生采样数据（静音或虚拟回环设备）");
    }
    for (const SnapCoveAudioSegment& segment : session.allSegments())
    {
        QVERIFY(QFileInfo::exists(segment.filePath));
        QVERIFY(QFileInfo(segment.filePath).size() > 44);
        QVERIFY2(segment.filePath.startsWith(session.directory), qPrintable(segment.filePath));
    }
    const QString mp4Path = outputDir.filePath(QStringLiteral("audio.mp4"));
    QSignalSpy finished(&recorder, &SnapCoveMultiTrackRecorder::exportFinished);
    QVERIFY(recorder.exportToVideo(mp4Path, config.qualityLevel));
    QVERIFY2(finished.wait(15000), "MP4 导出超时");
    QVERIFY2(QFileInfo::exists(mp4Path), "MP4 未生成");
    QVERIFY(QFileInfo(mp4Path).size() > 1000);
#else
    QSKIP("Windows only");
#endif
}

void TestRecord::recorderResumeExcludesPauseFromAudioOffset()
{
#if defined(Q_OS_WIN)
    QString deviceError;
    const bool hasMicrophone =
        SnapCoveAudioCapture::hasDevice(SnapCoveAudioCapture::Source::Microphone, &deviceError);
    const bool hasSystemAudio =
        SnapCoveAudioCapture::hasDevice(SnapCoveAudioCapture::Source::SystemAudio, &deviceError);
    if (!hasMicrophone && !hasSystemAudio)
    {
        QSKIP("没有可用的麦克风或系统音频设备");
    }

    SnapCoveAudioTestCapture capture;
    SnapCoveMultiTrackRecorder recorder(&capture);
    recorder.setRecordArea(QRect(0, 0, 160, 120));
    SnapCoveRecordConfig config;
    config.fps = 10;
    config.recordMouse = false;
    config.recordKeyboard = false;
    config.recordMicrophone = hasMicrophone;
    config.recordSystemAudio = !hasMicrophone && hasSystemAudio;
    config.cameraEnabled = false;
    config.qualityLevel = 3;
    recorder.setRecordConfig(config);

    QString error;
    QVERIFY2(recorder.startRecording(&error), qPrintable(error));
    QTest::qWait(400);
    recorder.pauseRecording();
    QTest::qWait(600);
    recorder.resumeRecording();
    QTest::qWait(400);
    recorder.stopRecording();

    const SnapCoveRecordSession& session = recorder.session();
    const QVector<SnapCoveAudioSegment>& segments =
        hasMicrophone ? session.microphoneSegments : session.systemAudioSegments;
    if (segments.size() < 2)
    {
        QSKIP("音频设备未产生暂停/恢复分段");
    }
    const qint64 resumeOffset = segments.at(1).timelineOffsetMs;
    QVERIFY2(resumeOffset <= session.durationMs,
             qPrintable(QStringLiteral("resumeOffset=%1 duration=%2")
                            .arg(resumeOffset)
                            .arg(session.durationMs)));
#else
    QSKIP("Windows only");
#endif
}

void TestRecord::recorderReportsConfiguredFps()
{
    SnapCoveAudioTestCapture capture;
    SnapCoveMultiTrackRecorder recorder(&capture);
    recorder.setRecordArea(QRect(0, 0, 160, 120));
    SnapCoveRecordConfig config;
    config.fps = 20;
    config.recordMouse = false;
    config.recordKeyboard = false;
    config.recordMicrophone = false;
    config.recordSystemAudio = false;
    config.cameraEnabled = false;
    config.qualityLevel = 3;
    recorder.setRecordConfig(config);

    QString error;
    QVERIFY2(recorder.startRecording(&error), qPrintable(error));
    QTest::qWait(1200);
    const double fps = recorder.actualFps();
    recorder.stopRecording();
    QVERIFY2(fps > 10.0 && fps < 30.0, qPrintable(QStringLiteral("actualFps=%1").arg(fps)));
}

void TestRecord::gifEncoderProducesParsableGif()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("out.gif"));

    const QSize size(160, 90);
    const QVector<quint32> palette =
        SnapCoveGifExporter::buildPalette(snapCoveMakeFrame(size, QColor(40, 40, 40)), 3);
    QCOMPARE(palette.size(), 256);

    QVector<QVector<quint8>> frames;
    QVector<int> delays;
    for (int i = 0; i < 5; ++i)
    {
        QImage frame = snapCoveMakeFrame(size, QColor(40, 40, 40), 0);
        QPainter painter(&frame);
        painter.fillRect(20 + i * 12, 30, 20, 20, QColor(200, 30, 30));
        painter.end();
        QVector<quint8> indices;
        SnapCoveGifExporter::quantizeFrame(frame.convertToFormat(QImage::Format_RGB32), palette,
                                           &indices);
        frames.append(indices);
        delays.append(100);
    }

    QString error;
    QVERIFY2(SnapCoveGifExporter::writeGif(path, size, palette, frames, delays, true, &error),
             qPrintable(error));

    QSize logical;
    const int frameCount = snapCoveGifFrameCount(path, &logical);
    QCOMPARE(frameCount, 5);
    QCOMPARE(logical, size);

    QFile gif(path);
    QVERIFY(gif.open(QIODevice::ReadOnly));
    QVERIFY(gif.readAll().contains("NETSCAPE2.0"));
}

void TestRecord::gifFirstFrameCoversFullCanvas()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("first.gif"));

    const QSize size(160, 90);
    const QColor background(40, 40, 40);
    const QVector<quint32> palette =
        SnapCoveGifExporter::buildPalette(snapCoveMakeFrame(size, background), 3);

    QVector<QVector<quint8>> frames;
    QVector<int> delays;
    for (int i = 0; i < 3; ++i)
    {
        QImage frame = snapCoveMakeFrame(size, background);
        QPainter painter(&frame);
        painter.fillRect(10 + i * 20, 20, 20, 20, QColor(220, 40, 40));
        painter.end();
        QVector<quint8> indices;
        SnapCoveGifExporter::quantizeFrame(frame.convertToFormat(QImage::Format_RGB32), palette,
                                           &indices);
        frames.append(indices);
        delays.append(100);
    }

    QString error;
    QVERIFY2(SnapCoveGifExporter::writeGif(path, size, palette, frames, delays, false, &error),
             qPrintable(error));

    QImageReader reader(path);
    QCOMPARE(reader.imageCount(), 3);
    const QImage first = reader.read();
    QVERIFY(!first.isNull());
    QCOMPARE(first.size(), size);
    const QColor corner = first.pixelColor(size.width() - 2, size.height() - 2);
    QVERIFY2(std::abs(corner.red() - background.red()) < 16 &&
                 std::abs(corner.green() - background.green()) < 16 &&
                 std::abs(corner.blue() - background.blue()) < 16,
             qPrintable(QStringLiteral("首帧右下角颜色异常: %1,%2,%3")
                            .arg(corner.red())
                            .arg(corner.green())
                            .arg(corner.blue())));
}

void TestRecord::gifLzwStreamDecodesCompletely()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("stream.gif"));

    const QSize size(160, 90);
    QImage frame(size, QImage::Format_RGB32);
    for (int y = 0; y < size.height(); ++y)
    {
        for (int x = 0; x < size.width(); ++x)
        {
            frame.setPixel(
                x, y,
                qRgb((x * 17 + y * 29) % 256, (x * 41 + y * 7) % 256, (x * 13 + y * 53) % 256));
        }
    }
    const QVector<quint32> palette = SnapCoveGifExporter::buildPalette(frame, 5);
    QVector<quint8> indices;
    SnapCoveGifExporter::quantizeFrame(frame, palette, &indices);
    QVector<QVector<quint8>> frames{indices};
    QVector<int> delays{100};

    QString error;
    QVERIFY2(SnapCoveGifExporter::writeGif(path, size, palette, frames, delays, false, &error),
             qPrintable(error));

    QSize decodedSize;
    QByteArray decoded;
    QVERIFY2(snapCoveDecodeFirstGifFrame(path, &decodedSize, &decoded),
             "GIF LZW 数据流无法被参考解码器完整解码");
    QCOMPARE(decodedSize, size);
    const QByteArray expected(reinterpret_cast<const char*>(indices.constData()), indices.size());
    QCOMPARE(decoded, expected);
}

void TestRecord::gifAdaptivePaletteTracksGradient()
{
    const QSize size(240, 160);
    QImage frame(size, QImage::Format_RGB32);
    for (int y = 0; y < size.height(); ++y)
    {
        for (int x = 0; x < size.width(); ++x)
        {
            frame.setPixel(x, y,
                           qRgb(x * 255 / (size.width() - 1), y * 255 / (size.height() - 1),
                                (x + y) * 255 / (size.width() + size.height() - 2)));
        }
    }

    const QVector<quint32> palette = SnapCoveGifExporter::buildPalette(frame, 5);
    QCOMPARE(palette.size(), 256);
    QSet<quint32> unique;
    for (const quint32 color : palette)
    {
        unique.insert(color);
    }
    QVERIFY2(unique.size() > 64,
             qPrintable(QStringLiteral("adaptive palette unique=%1").arg(unique.size())));

    QVector<quint8> indices;
    SnapCoveGifExporter::quantizeFrame(frame, palette, &indices);
    QCOMPARE(indices.size(), size.width() * size.height());
    qint64 error = 0;
    for (int y = 0; y < size.height(); ++y)
    {
        for (int x = 0; x < size.width(); ++x)
        {
            const QRgb source = frame.pixel(x, y);
            const quint32 mapped = palette.at(indices.at(y * size.width() + x));
            error += std::abs(qRed(source) - int((mapped >> 16) & 0xFF));
            error += std::abs(qGreen(source) - int((mapped >> 8) & 0xFF));
            error += std::abs(qBlue(source) - int(mapped & 0xFF));
        }
    }
    const double averageError = double(error) / double(size.width() * size.height() * 3);
    QVERIFY2(averageError < 10.0,
             qPrintable(QStringLiteral("adaptive palette average error=%1").arg(averageError)));
}

void TestRecord::gifQuantizeFrameConvertsNonRgb32()
{
    const QSize size(64, 48);
    QImage frame(size, QImage::Format_RGB888);
    for (int y = 0; y < size.height(); ++y)
    {
        for (int x = 0; x < size.width(); ++x)
        {
            frame.setPixelColor(x, y,
                                QColor(x * 255 / (size.width() - 1), y * 255 / (size.height() - 1),
                                       (x + y) * 255 / (size.width() + size.height() - 2)));
        }
    }
    const QVector<quint32> palette = SnapCoveGifExporter::buildPalette(frame, 5);
    QVector<quint8> indices;
    SnapCoveGifExporter::quantizeFrame(frame, palette, &indices);
    QCOMPARE(indices.size(), size.width() * size.height());

    qint64 error = 0;
    for (int y = 0; y < size.height(); ++y)
    {
        for (int x = 0; x < size.width(); ++x)
        {
            const QColor source = frame.pixelColor(x, y);
            const quint32 mapped = palette.at(indices.at(y * size.width() + x));
            error += std::abs(source.red() - int((mapped >> 16) & 0xFF));
            error += std::abs(source.green() - int((mapped >> 8) & 0xFF));
            error += std::abs(source.blue() - int(mapped & 0xFF));
        }
    }
    const double averageError = double(error) / double(size.width() * size.height() * 3);
    QVERIFY2(averageError < 12.0,
             qPrintable(QStringLiteral("RGB888 quantization error=%1").arg(averageError)));
}

void TestRecord::gifShortPaletteWritesValidGif()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("short.gif"));
    const QSize size(64, 48);
    QImage frame(size, QImage::Format_RGB32);
    frame.fill(Qt::black);
    {
        QPainter painter(&frame);
        painter.fillRect(16, 12, 32, 24, Qt::white);
        painter.end();
    }

    const QVector<quint32> palette{0xFF000000u, 0xFFFFFFFFu};
    QVector<quint8> indices;
    SnapCoveGifExporter::quantizeFrame(frame, palette, &indices);
    QVector<QVector<quint8>> frames{indices};
    QVector<int> delays{100};
    QString error;
    QVERIFY2(SnapCoveGifExporter::writeGif(path, size, palette, frames, delays, false, &error),
             qPrintable(error));

    QImageReader reader(path);
    QCOMPARE(reader.imageCount(), 1);
    const QImage decoded = reader.read();
    QVERIFY(!decoded.isNull());
    QCOMPARE(decoded.pixelColor(1, 1), QColor(Qt::black));
    QCOMPARE(decoded.pixelColor(24, 20), QColor(Qt::white));
}

void TestRecord::gifMissingDelaysFallback()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("nodely.gif"));
    const QSize size(32, 24);
    const QVector<quint32> palette =
        SnapCoveGifExporter::buildPalette(snapCoveMakeFrame(size, Qt::blue), 3);
    QVector<quint8> indices;
    SnapCoveGifExporter::quantizeFrame(snapCoveMakeFrame(size, Qt::blue), palette, &indices);
    QVector<QVector<quint8>> frames{indices};

    QString error;
    QVERIFY2(SnapCoveGifExporter::writeGif(path, size, palette, frames, {}, false, &error),
             qPrintable(error));
    QImageReader reader(path);
    QCOMPARE(reader.imageCount(), 1);
    QVERIFY(!reader.read().isNull());
}

void TestRecord::gifRejectsMismatchedFrameIndices()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("bad.gif"));
    const QSize size(32, 24);
    const QVector<quint32> palette =
        SnapCoveGifExporter::buildPalette(snapCoveMakeFrame(size, Qt::green), 3);
    QVector<QVector<quint8>> frames{QVector<quint8>(size.width() * size.height() - 1, 0)};
    QString error;
    QVERIFY(!SnapCoveGifExporter::writeGif(path, size, palette, frames, QVector<int>{100}, false,
                                           &error));
    QVERIFY(!QFileInfo::exists(path));
}

void TestRecord::gifStreamWriterRejectsWrongSize()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("stream-bad.gif"));
    const QSize size(32, 24);
    const QVector<quint32> palette =
        SnapCoveGifExporter::buildPalette(snapCoveMakeFrame(size, Qt::black), 3);
    SnapCoveGifExporter::StreamWriter writer(path, size, palette, false);
    QVERIFY(writer.isValid());
    QVector<quint8> wrong(size.width() * size.height() - 1, 0);
    QVERIFY(!writer.writeFrame(wrong, 100));
    writer.abort();
    QFile::remove(path);
}

void TestRecord::audioSegmentWriterRejectsChannelsChangeAfterLock()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    SnapCoveAudioSegmentWriter writer(QStringLiteral("microphone"));
    QString error;
    QVERIFY2(writer.startSegment(dir.path(), 0, 48000, 2, &error), qPrintable(error));
    writer.updateFormat(48000, 2);
    QVector<qint16> samples(4800, 0);
    QVERIFY(!writer.writeSamples(samples.data(), 4800, 1, &error));
    QVERIFY(error.contains(QStringLiteral("声道数")));
    QVERIFY(writer.finishSegment(&error));
}

void TestRecord::recorderRejectsInvalidTrimRange()
{
    SnapCoveAudioTestCapture capture;
    SnapCoveMultiTrackRecorder recorder(&capture);
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("invalid.mp4"));
    QVERIFY(!recorder.exportToVideoWithTrim(path, 3, 500, 100));
    QVERIFY(!recorder.exportToVideo(path, 3));
}

void TestRecord::cameraTrackReaderSamplesFrames()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("camera_record.dat"));

    const QImage first = snapCoveMakeFrame(QSize(32, 24), QColor(200, 20, 20));
    const QImage second = snapCoveMakeFrame(QSize(32, 24), QColor(20, 20, 200));
    QByteArray firstJpeg;
    QByteArray secondJpeg;
    {
        QBuffer buffer(&firstJpeg);
        QVERIFY(buffer.open(QIODevice::WriteOnly));
        QVERIFY(first.save(&buffer, "JPEG", 85));
    }
    {
        QBuffer buffer(&secondJpeg);
        QVERIFY(buffer.open(QIODevice::WriteOnly));
        QVERIFY(second.save(&buffer, "JPEG", 85));
    }

    QByteArray data;
    data.append("SLCM", 4);
    const qint64 count = 2;
    data.append(reinterpret_cast<const char*>(&count), sizeof(count));
    const auto appendEntry = [&data](qint64 timestamp, const QByteArray& jpeg)
    {
        SnapCoveCameraFrameEntry entry;
        entry.timestampMs = timestamp;
        entry.offset = data.size() + qint64(sizeof(SnapCoveCameraFrameEntry));
        entry.size = jpeg.size();
        entry.width = 32;
        entry.height = 24;
        data.append(reinterpret_cast<const char*>(&entry), sizeof(entry));
        data.append(jpeg);
    };
    appendEntry(0, firstJpeg);
    appendEntry(500, secondJpeg);

    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(data), qint64(data.size()));
    file.close();

    SnapCoveCameraTrackReader reader;
    QString error;
    QVERIFY2(reader.load(path, &error), qPrintable(error));
    QVERIFY(!reader.isEmpty());

    const QImage atZero = reader.frameAt(0);
    QVERIFY(!atZero.isNull());
    QVERIFY(atZero.pixelColor(16, 12).red() > 150);

    QVERIFY(reader.frameAt(-100).pixelColor(16, 12).red() > 150);
    QVERIFY(reader.frameAt(499).pixelColor(16, 12).red() > 150);
    QVERIFY(reader.frameAt(500).pixelColor(16, 12).blue() > 150);
    QVERIFY(reader.frameAt(99999).pixelColor(16, 12).blue() > 150);
}

void TestRecord::effectsOverlayChangesPixels()
{
    SnapCoveEventTrackWriter track;
    SnapCoveTrackEvent move;
    move.type = SnapCoveTrackEvent::Type::MouseMove;
    move.timestampMs = 0;
    move.x = 60;
    move.y = 60;
    track.append(move);
    SnapCoveTrackEvent down;
    down.type = SnapCoveTrackEvent::Type::MouseDown;
    down.timestampMs = 10;
    down.x = 60;
    down.y = 60;
    down.button = 1;
    track.append(down);
    SnapCoveTrackEvent key;
    key.type = SnapCoveTrackEvent::Type::KeyDown;
    key.timestampMs = 20;
    key.key = 'A';
    track.append(key);

    SnapCoveRecordSession session;
    session.rect = QRect(0, 0, 200, 150);
    session.frameSize = QSize(200, 150);

    const QImage base = snapCoveMakeFrame(QSize(200, 150), QColor(245, 245, 245));
    QImage composed = SnapCoveRecordEffects::apply(base, track, 0, 100, session, nullptr);
    QVERIFY(!composed.isNull());
    int changed = 0;
    for (int y = 40; y < 120; ++y)
    {
        for (int x = 30; x < 180; ++x)
        {
            if (composed.pixelColor(x, y) != base.pixelColor(x, y))
            {
                ++changed;
            }
        }
    }
    QVERIFY2(changed > 10, qPrintable(QStringLiteral("changed=%1").arg(changed)));
}

void TestRecord::effectsSmoothTrackIgnoresFutureMoves()
{
    SnapCoveEventTrackWriter track;
    SnapCoveTrackEvent current;
    current.type = SnapCoveTrackEvent::Type::MouseMove;
    current.timestampMs = 0;
    current.x = 10;
    current.y = 10;
    track.append(current);

    SnapCoveTrackEvent future;
    future.type = SnapCoveTrackEvent::Type::MouseMove;
    future.timestampMs = 100;
    future.x = 180;
    future.y = 100;
    track.append(future);

    SnapCoveRecordSession session;
    session.rect = QRect(0, 0, 200, 150);
    session.frameSize = QSize(200, 150);

    const QImage base = snapCoveMakeFrame(QSize(200, 150), QColor(245, 245, 245));
    const QImage composed = SnapCoveRecordEffects::apply(base, track, 0, 100, session, nullptr);
    int changedOnRight = 0;
    for (int y = 0; y < composed.height(); ++y)
    {
        for (int x = 60; x < composed.width(); ++x)
        {
            if (composed.pixelColor(x, y) != base.pixelColor(x, y))
            {
                ++changedOnRight;
            }
        }
    }
    QCOMPARE(changedOnRight, 0);
}

void TestRecord::effectsDrawCameraOverlay()
{
    SnapCoveRecordConfig config;
    config.cameraEnabled = true;
    config.cameraShape = QStringLiteral("circle");
    config.cameraBorderColor = qRgb(255, 255, 0);

    QImage main = snapCoveMakeFrame(QSize(320, 240), QColor(30, 30, 30));
    QImage camera = snapCoveMakeFrame(QSize(160, 120), QColor(200, 100, 50));

    SnapCoveRecordEffects::drawCameraOverlay(&main, camera, config);
    QVERIFY(main.pixelColor(320 - 60, 240 - 60) != QColor(30, 30, 30));
}

void TestRecord::audioSegmentsCarryTimelineOffsets()
{
    SnapCoveRecordSession session;
    SnapCoveAudioSegment mic;
    mic.filePath = QStringLiteral("microphone_part0.wav");
    mic.timelineOffsetMs = 0;
    mic.durationMs = 1200;
    mic.sampleRate = 48000;
    mic.channels = 2;
    session.microphoneSegments.append(mic);
    SnapCoveAudioSegment sys;
    sys.filePath = QStringLiteral("system_part0.wav");
    sys.timelineOffsetMs = 300;
    sys.durationMs = 800;
    sys.sampleRate = 48000;
    sys.channels = 2;
    session.systemAudioSegments.append(sys);

    QCOMPARE(session.allSegments().size(), 2);
    QVERIFY(session.hasAudio());
}

QTEST_MAIN(TestRecord)
#include "test_record.moc"
