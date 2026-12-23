// @Author      ：幸运锦鲤
// @Time        : 2026-11-17
// @version     : C++
// @Update time : 2026-12-23
// @Description : 长截图编码实现

#include <snapcove/SnapCoveLongShotEncoder.h>

#include <snapcove/SnapCoveLongShotStitcher.h>

#include <QCoreApplication>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QImageWriter>
#include <QRandomGenerator>
#include <QScopeGuard>
#include <QVector>

#include <csetjmp>
#include <cstdio>
#include <cstring>
#include <vector>

#if defined(Q_OS_WIN)
#include <windows.h>
#endif

#include <QtJpeg/jpeglib.h>
#include <QtPng/png.h>

namespace snapcove
{

namespace
{

constexpr int snapCoveJpegMaxDimension = 65000;
constexpr int snapCovePngMaxDimension = 1000000;
constexpr qint64 snapCovePngMaxPixels = qint64(1) << 29;
constexpr int snapCoveSuperLongThreshold = 29000;

class SnapCoveRowSource
{
  public:
    explicit SnapCoveRowSource(const SnapCoveLongShotStitcher& stitcher)
    {
        const int count = stitcher.tileCount();
        snapCoveSegments_.reserve(count);
        for (int index = 0; index < count; ++index)
        {
            const int from = stitcher.tileValidFrom(index);
            const int to = stitcher.tileValidTo(index);
            if (to <= from)
            {
                continue;
            }
            SnapCoveSegment segment;
            segment.image = stitcher.tileImage(index);
            segment.from = from;
            segment.rows = to - from;
            snapCoveSegments_.append(segment);
        }
    }

    int rowCount() const
    {
        int total = 0;
        for (const SnapCoveSegment& segment : snapCoveSegments_)
        {
            total += segment.rows;
        }
        return total;
    }

    const uchar* rowPointer(int row) const
    {
        for (const SnapCoveSegment& segment : snapCoveSegments_)
        {
            if (row < segment.rows)
            {
                return segment.image.constScanLine(segment.from + row);
            }
            row -= segment.rows;
        }
        return nullptr;
    }

    void writeColumn(int column, int outputWidth, std::vector<uchar>& target) const
    {
        target.assign(size_t(outputWidth) * 3, 0);
        if (column < 0 || snapCoveSegments_.isEmpty() ||
            column >= snapCoveSegments_.first().image.width())
        {
            return;
        }
        int outputX = 0;
        for (const SnapCoveSegment& segment : snapCoveSegments_)
        {
            if (outputX >= outputWidth)
            {
                break;
            }
            const int rows = std::min(segment.rows, outputWidth - outputX);
            for (int row = 0; row < rows; ++row)
            {
                const uchar* pixel =
                    segment.image.constScanLine(segment.from + row) + size_t(column) * 4;
                uchar* out = target.data() + size_t(outputX + row) * 3;
                out[0] = pixel[2];
                out[1] = pixel[1];
                out[2] = pixel[0];
            }
            outputX += rows;
        }
    }

  private:
    struct SnapCoveSegment
    {
        QImage image;
        int from = 0;
        int rows = 0;
    };

    QVector<SnapCoveSegment> snapCoveSegments_;
};

void snapCoveRowToRgb(const uchar* source, int width, std::vector<uchar>& target)
{
    target.resize(size_t(width) * 3);
    uchar* out = target.data();
    for (int x = 0; x < width; ++x)
    {
        out[0] = source[2];
        out[1] = source[1];
        out[2] = source[0];
        out += 3;
        source += 4;
    }
}

struct SnapCovePngSink
{
    FILE* file = nullptr;
    bool failed = false;
};

void snapCovePngWriteCallback(png_structp png, png_bytep data, png_size_t length)
{
    auto* sink = static_cast<SnapCovePngSink*>(png_get_io_ptr(png));
    if (!sink || !sink->file)
    {
        return;
    }
    if (std::fwrite(data, 1, size_t(length), sink->file) != size_t(length))
    {
        sink->failed = true;
        png_error(png, "write failed");
    }
}

void snapCovePngFlushCallback(png_structp png)
{
    auto* sink = static_cast<SnapCovePngSink*>(png_get_io_ptr(png));
    if (sink && sink->file)
    {
        std::fflush(sink->file);
    }
}

void snapCovePngErrorCallback(png_structp png, png_const_charp message)
{
    Q_UNUSED(message)
    png_longjmp(png, 1);
}

void snapCovePngWarningCallback(png_structp png, png_const_charp message)
{
    Q_UNUSED(png)
    Q_UNUSED(message)
}

#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4324)
#endif
struct SnapCoveJpegErrorManager
{
    jpeg_error_mgr manager;
    jmp_buf jump;
    char message[JMSG_LENGTH_MAX] = {};
};
#if defined(_MSC_VER)
#pragma warning(pop)
#endif

void snapCoveJpegErrorExit(j_common_ptr cinfo)
{
    auto* handler = reinterpret_cast<SnapCoveJpegErrorManager*>(cinfo->err);
    (*cinfo->err->format_message)(cinfo, handler->message);
    longjmp(handler->jump, 1);
}

void snapCoveJpegOutputMessage(j_common_ptr cinfo)
{
    Q_UNUSED(cinfo)
}

FILE* snapCoveOpenFileForWrite(const QString& path)
{
#if defined(Q_OS_WIN)
    return _wfopen(reinterpret_cast<const wchar_t*>(path.utf16()), L"wb");
#else
    return std::fopen(QFile::encodeName(path).constData(), "wb");
#endif
}

}

QSize SnapCoveLongShotEncoder::snapCoveOutputSize(const SnapCoveLongShotStitcher& stitcher,
                                                  bool horizontal)
{
    const QSize internal = stitcher.size();
    if (!horizontal)
    {
        return internal;
    }
    return QSize(internal.height(), internal.width());
}

bool SnapCoveLongShotEncoder::snapCoveFormatForPath(const QString& path, Format* format)
{
    if (!format)
    {
        return false;
    }
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QStringLiteral("png"))
    {
        *format = Format::Png;
        return true;
    }
    if (suffix == QStringLiteral("jpg") || suffix == QStringLiteral("jpeg"))
    {
        *format = Format::Jpeg;
        return true;
    }
    if (suffix == QStringLiteral("webp"))
    {
        *format = Format::WebP;
        return true;
    }
    return false;
}

bool SnapCoveLongShotEncoder::snapCoveSupportsStreaming(Format format)
{
    return format == Format::Png || format == Format::Jpeg;
}

bool SnapCoveLongShotEncoder::snapCoveIsSuperLong(int width, int height)
{
    return width >= snapCoveSuperLongThreshold || height >= snapCoveSuperLongThreshold;
}

bool SnapCoveLongShotEncoder::snapCoveCheckSize(Format format, int width, int height,
                                                QString* error)
{
    if (width <= 0 || height <= 0)
    {
        if (error)
        {
            *error = QStringLiteral("长图尺寸无效（%1×%2）").arg(width).arg(height);
        }
        return false;
    }
    switch (format)
    {
    case Format::Jpeg:
        if (width > snapCoveJpegMaxDimension || height > snapCoveJpegMaxDimension)
        {
            if (error)
            {
                *error = QStringLiteral("JPEG 不支持当前长度（%1×%2，单边上限 %3 像素），"
                                        "请改用 PNG 保存")
                             .arg(width)
                             .arg(height)
                             .arg(snapCoveJpegMaxDimension);
            }
            return false;
        }
        return true;
    case Format::Png:
        if (width > snapCovePngMaxDimension || height > snapCovePngMaxDimension)
        {
            if (error)
            {
                *error = QStringLiteral("PNG 不支持当前尺寸（%1×%2）").arg(width).arg(height);
            }
            return false;
        }
        if (qint64(width) * qint64(height) > snapCovePngMaxPixels)
        {
            if (error)
            {
                *error = QStringLiteral("PNG 不支持当前尺寸（%1×%2 超过约 %3 百万像素上限），"
                                        "请缩小选区")
                             .arg(width)
                             .arg(height)
                             .arg(snapCovePngMaxPixels / 1000000);
            }
            return false;
        }

        return true;
    case Format::WebP:
        if (width > 16383 || height > 16383)
        {
            if (error)
            {
                *error = QStringLiteral("WebP 不支持当前尺寸（%1×%2，单边上限 16383）")
                             .arg(width)
                             .arg(height);
            }
            return false;
        }
        return true;
    }
    return false;
}

bool SnapCoveLongShotEncoder::snapCoveEncodeToFile(const SnapCoveLongShotStitcher& stitcher,
                                                   const QString& path, Format format, int quality,
                                                   bool horizontal, QString* error)
{
    if (stitcher.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("拼接结果为空");
        }
        return false;
    }

    const QSize internal = stitcher.size();
    const QSize output = snapCoveOutputSize(stitcher, horizontal);
    if (!snapCoveCheckSize(format, output.width(), output.height(), error))
    {
        return false;
    }

    SnapCoveRowSource source(stitcher);
    const int internalRows = source.rowCount();
    if (internalRows != internal.height())
    {
        if (error)
        {
            *error = QStringLiteral("拼接缓冲不完整（%1 行，应为 %2 行）")
                         .arg(internalRows)
                         .arg(internal.height());
        }
        return false;
    }

    const QString tempPath = QStringLiteral("%1.snapcove-tmp-%2-%3")
                                 .arg(path, QString::number(QCoreApplication::applicationPid()),
                                      QString::number(QRandomGenerator::global()->generate(), 16));
    auto removeTemp = qScopeGuard([&tempPath] { QFile::remove(tempPath); });
    auto replaceTarget = [&tempPath, &path]() -> bool
    {
#if defined(Q_OS_WIN)
        if (!QFile::exists(tempPath))
        {
            return false;
        }
        return MoveFileExW(reinterpret_cast<const wchar_t*>(tempPath.utf16()),
                           reinterpret_cast<const wchar_t*>(path.utf16()),
                           MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != FALSE;
#else
        if (QFile::exists(path) && !QFile::remove(path))
        {
            return false;
        }
        return QFile::rename(tempPath, path);
#endif
    };

    const int outputWidth = output.width();
    const int outputHeight = output.height();
    std::vector<uchar> rowBuffer;
    auto fillRow = [&](int y)
    {
        if (horizontal)
        {
            source.writeColumn(internal.width() - 1 - y, outputWidth, rowBuffer);
            return;
        }
        const uchar* line = source.rowPointer(y);
        if (!line)
        {
            rowBuffer.assign(size_t(outputWidth) * 3, 0);
            return;
        }
        snapCoveRowToRgb(line, outputWidth, rowBuffer);
    };

    FILE* file = snapCoveOpenFileForWrite(tempPath);
    if (!file)
    {
        if (error)
        {
            *error = QStringLiteral("无法写入临时文件：%1").arg(tempPath);
        }
        return false;
    }

    bool ok = false;
    if (format == Format::Png)
    {
        png_structp png = png_create_write_struct(
            PNG_LIBPNG_VER_STRING, nullptr, snapCovePngErrorCallback, snapCovePngWarningCallback);
        if (!png)
        {
            std::fclose(file);
            if (error)
            {
                *error = QStringLiteral("初始化 PNG 编码器失败");
            }
            return false;
        }
        png_infop info = png_create_info_struct(png);
        if (!info)
        {
            png_destroy_write_struct(&png, nullptr);
            std::fclose(file);
            if (error)
            {
                *error = QStringLiteral("初始化 PNG 编码器失败");
            }
            return false;
        }
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4611)
#endif
        if (setjmp(png_jmpbuf(png)))
        {
            png_destroy_write_struct(&png, &info);
            std::fclose(file);
            if (error)
            {
                *error = QStringLiteral("PNG 编码失败");
            }
            return false;
        }
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
        SnapCovePngSink sink;
        sink.file = file;
        png_set_write_fn(png, &sink, snapCovePngWriteCallback, snapCovePngFlushCallback);
        png_set_IHDR(png, info, png_uint_32(outputWidth), png_uint_32(outputHeight), 8,
                     PNG_COLOR_TYPE_RGB, PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT,
                     PNG_FILTER_TYPE_DEFAULT);
        png_write_info(png, info);
        for (int y = 0; y < outputHeight; ++y)
        {
            fillRow(y);
            png_write_row(png, rowBuffer.data());
        }
        png_write_end(png, info);
        png_destroy_write_struct(&png, &info);
        ok = true;
    }
    else if (format == Format::Jpeg)
    {
        jpeg_compress_struct cinfo{};
        SnapCoveJpegErrorManager jpegError{};
        cinfo.err = jpeg_std_error(&jpegError.manager);
        jpegError.manager.error_exit = snapCoveJpegErrorExit;
        jpegError.manager.output_message = snapCoveJpegOutputMessage;
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4611)
#endif
        if (setjmp(jpegError.jump))
        {
            jpeg_destroy_compress(&cinfo);
            std::fclose(file);
            if (error)
            {
                *error =
                    QStringLiteral("JPEG 编码失败：%1").arg(QString::fromLatin1(jpegError.message));
            }
            return false;
        }
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
        jpeg_create_compress(&cinfo);
        jpeg_stdio_dest(&cinfo, file);
        cinfo.image_width = JDIMENSION(outputWidth);
        cinfo.image_height = JDIMENSION(outputHeight);
        cinfo.input_components = 3;
        cinfo.in_color_space = JCS_RGB;
        jpeg_set_defaults(&cinfo);
        jpeg_set_quality(&cinfo, qBound(1, quality, 100), TRUE);
        jpeg_start_compress(&cinfo, TRUE);
        while (cinfo.next_scanline < cinfo.image_height)
        {
            const int y = int(cinfo.next_scanline);
            fillRow(y);
            JSAMPROW rows[1] = {rowBuffer.data()};
            jpeg_write_scanlines(&cinfo, rows, 1);
        }
        jpeg_finish_compress(&cinfo);
        jpeg_destroy_compress(&cinfo);
        ok = true;
    }
    else
    {
        std::fclose(file);
        file = nullptr;
        const QImage whole = stitcher.image();
        if (whole.isNull())
        {
            if (error)
            {
                *error = QStringLiteral("拼接结果为空");
            }
            return false;
        }
        {
            QImageWriter writer(tempPath, "webp");
            writer.setQuality(qBound(1, quality, 100));
            if (!writer.write(whole))
            {
                if (error)
                {
                    *error = QStringLiteral("WebP 编码失败：%1").arg(writer.errorString());
                }
                return false;
            }
        }
        if (!replaceTarget())
        {
            if (error)
            {
                *error = QStringLiteral("写入文件失败：%1").arg(path);
            }
            return false;
        }
        removeTemp.dismiss();
        return true;
    }

    if (file)
    {
        if (std::fflush(file) != 0)
        {
            ok = false;
        }
        if (std::fclose(file) != 0)
        {
            ok = false;
        }
    }
    if (!ok)
    {
        if (error && error->isEmpty())
        {
            *error = QStringLiteral("写入文件失败：%1").arg(path);
        }
        return false;
    }
    if (!replaceTarget())
    {
        if (error)
        {
            *error = QStringLiteral("写入文件失败：%1").arg(path);
        }
        return false;
    }
    removeTemp.dismiss();
    return true;
}

}
