// @Author      ：幸运锦鲤
// @Time        : 2026-12-05
// @version     : C++
// @Update time : 2026-12-23
// @Description : OCR 引擎实现，包含模型目录与可用性检查

#include <snapcove/SnapCoveOcrEngine.h>

#include <snapcove/SnapCoveLog.h>

#include "SnapCoveOcrBackend.h"

#include <rapidocrlite/rapidocrlite.hpp>

#include <QColor>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QFontDatabase>
#include <QJsonDocument>
#include <QJsonObject>
#include <QPainter>
#include <QSet>
#include <QSize>
#include <QStandardPaths>
#include <QStringList>
#include <QVector>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <exception>
#include <thread>

#if defined(Q_OS_WIN)
#include <dxgi1_2.h>
#include <windows.h>
#endif

namespace snapcove
{

namespace
{

constexpr int snapCoveOcrTileSize = 1800;
constexpr int snapCoveOcrTileOverlap = 192;
constexpr int snapCoveOcrMaxSingleSide = 3200;

#if defined(Q_OS_WIN)
bool snapCoveOcrHasHardwareGpu()
{
    IDXGIFactory1* factory = nullptr;
    if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory))) ||
        !factory)
    {
        return false;
    }

    bool hasHardwareAdapter = false;
    for (UINT index = 0;; ++index)
    {
        IDXGIAdapter1* adapter = nullptr;
        const HRESULT result = factory->EnumAdapters1(index, &adapter);
        if (result == DXGI_ERROR_NOT_FOUND)
        {
            break;
        }
        if (FAILED(result) || !adapter)
        {
            break;
        }

        DXGI_ADAPTER_DESC1 description{};
        const bool described = SUCCEEDED(adapter->GetDesc1(&description));
        adapter->Release();
        if (!described || (description.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) != 0 ||
            description.VendorId == 0x1414)
        {
            continue;
        }
        hasHardwareAdapter = true;
        break;
    }
    factory->Release();
    return hasHardwareAdapter;
}
#else
bool snapCoveOcrHasHardwareGpu()
{
    return true;
}
#endif

QString snapCoveOcrJoin(const QString& directory, const QString& fileName)
{
    return QDir(directory).filePath(fileName);
}

bool snapCoveOcrFileUsable(const QString& path)
{
    const QFileInfo info(path);
    return info.exists() && info.isFile() && info.size() > 1024;
}

bool snapCoveOcrSupportedImage(const QImage& image)
{
    return !image.isNull() && image.width() > 0 && image.height() > 0;
}

QImage snapCoveOcrToRgbImage(const QImage& image)
{
    if (image.format() == QImage::Format_RGB888)
    {
        return image;
    }
    return image.convertToFormat(QImage::Format_RGB888);
}

QImage snapCoveOcrInvertRgb(QImage image)
{
    if (image.format() != QImage::Format_RGB888)
    {
        image = image.convertToFormat(QImage::Format_RGB888);
    }
    for (int y = 0; y < image.height(); ++y)
    {
        auto* line = image.scanLine(y);
        for (int x = 0; x < image.width() * 3; ++x)
        {
            line[x] = static_cast<uchar>(255 - line[x]);
        }
    }
    return image;
}

bool snapCoveOcrImageIsDark(const QImage& image)
{
    if (!snapCoveOcrSupportedImage(image))
    {
        return false;
    }
    const QImage sample = image.scaled(64, 64, Qt::KeepAspectRatio, Qt::FastTransformation)
                              .convertToFormat(QImage::Format_RGB32);
    if (sample.isNull())
    {
        return false;
    }
    qint64 total = 0;
    qint64 count = 0;
    for (int y = 0; y < sample.height(); ++y)
    {
        const auto* line = reinterpret_cast<const QRgb*>(sample.constScanLine(y));
        for (int x = 0; x < sample.width(); ++x)
        {
            total += qGray(line[x]);
            ++count;
        }
    }
    return count > 0 && (double(total) / double(count)) < 100.0;
}

rpocr::Image snapCoveOcrToRpocrImage(const QImage& image)
{
    const QImage rgb = snapCoveOcrToRgbImage(image);
    rpocr::Image output;
    output.width = rgb.width();
    output.height = rgb.height();
    output.rgb.resize(static_cast<std::size_t>(rgb.width()) *
                      static_cast<std::size_t>(rgb.height()) * 3U);
    const int rowBytes = rgb.width() * 3;
    for (int y = 0; y < rgb.height(); ++y)
    {
        std::memcpy(output.rgb.data() + static_cast<std::size_t>(y) * rowBytes,
                    rgb.constScanLine(y), static_cast<std::size_t>(rowBytes));
    }
    return output;
}

QRectF snapCoveOcrBoxFromQuad(const std::array<std::array<int, 2>, 4>& quad)
{
    int minX = quad[0][0];
    int minY = quad[0][1];
    int maxX = quad[0][0];
    int maxY = quad[0][1];
    for (const auto& point : quad)
    {
        minX = std::min(minX, point[0]);
        minY = std::min(minY, point[1]);
        maxX = std::max(maxX, point[0]);
        maxY = std::max(maxY, point[1]);
    }
    return QRectF(minX, minY, std::max(0, maxX - minX), std::max(0, maxY - minY));
}

bool snapCoveOcrNoiseText(const QString& text, float confidence)
{
    static const QString noise = QStringLiteral("•·-—–_|/\\~^`'\".,:;!?");
    if (text.size() == 1 && noise.contains(text) && confidence < 0.92F)
    {
        return true;
    }
    return false;
}

bool snapCoveOcrHasMeaningfulText(const QString& text)
{
    const QVector<uint> codepoints = text.toUcs4();
    for (uint codepoint : codepoints)
    {
        if (codepoint > 0xFFFF)
        {
            return true;
        }
        const QChar character = QChar(static_cast<ushort>(codepoint));
        if (character.isLetterOrNumber())
        {
            return true;
        }
    }
    return false;
}

double snapCoveOcrIoU(const QRectF& a, const QRectF& b)
{
    const QRectF intersection = a.intersected(b);
    if (!intersection.isValid())
    {
        return 0.0;
    }
    const double intersectionArea = intersection.width() * intersection.height();
    const double unionArea = a.width() * a.height() + b.width() * b.height() - intersectionArea;
    return unionArea > 0.0 ? intersectionArea / unionArea : 0.0;
}

void snapCoveOcrDeduplicateLines(QVector<SnapCoveOcrLine>* lines)
{
    if (!lines || lines->size() < 2)
    {
        return;
    }
    QVector<SnapCoveOcrLine> unique;
    unique.reserve(lines->size());
    for (const SnapCoveOcrLine& candidate : *lines)
    {
        bool merged = false;
        for (SnapCoveOcrLine& existing : unique)
        {
            const double iou = snapCoveOcrIoU(existing.box, candidate.box);
            if (iou < 0.55)
            {
                continue;
            }
            const QString left = existing.text.trimmed();
            const QString right = candidate.text.trimmed();
            const bool similarText = left == right || left.contains(right) || right.contains(left);
            const double verticalOverlap =
                std::max(0.0, std::min(existing.box.bottom(), candidate.box.bottom()) -
                                  std::max(existing.box.top(), candidate.box.top()));
            const double verticalRatio =
                verticalOverlap /
                std::max(1.0, std::min(existing.box.height(), candidate.box.height()));
            const bool geometricOverlap = iou > 0.65 && verticalRatio > 0.6;
            if (!similarText && !geometricOverlap)
            {
                continue;
            }
            const bool longerText = right.size() > left.size();
            if ((longerText && candidate.confidence >= existing.confidence - 0.15F) ||
                candidate.confidence > existing.confidence)
            {
                existing = candidate;
            }
            merged = true;
            break;
        }
        if (!merged)
        {
            unique.append(candidate);
        }
    }
    *lines = unique;
}

QImage snapCoveOcrProbeImage()
{
    QImage image(760, 220, QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    QFont font = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
    font.setPixelSize(48);
    font.setBold(true);
    painter.setFont(font);
    painter.setPen(Qt::black);
    painter.drawText(image.rect().adjusted(30, 30, -30, -30), Qt::AlignLeft | Qt::AlignTop,
                     QStringLiteral("SnapCove GPU OCR 2026"));
    return image;
}

QString snapCoveOcrGpuCachePath()
{
    QString directory = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    if (directory.isEmpty())
    {
        directory = QDir::tempPath();
    }
    return QDir(directory).filePath(QStringLiteral("ocr-gpu-cache.json"));
}

QString snapCoveOcrModelFingerprint(const QString& modelDirectory)
{
    QStringList parts;
    for (const QString& name : snapCoveOcrModelFileNames())
    {
        parts.append(QStringLiteral("%1:%2").arg(name).arg(
            QFileInfo(snapCoveOcrJoin(modelDirectory, name)).size()));
    }
    return parts.join(QLatin1Char('|'));
}

struct SnapCoveOcrGpuCacheEntry
{
    bool valid = false;
    bool usable = false;
    QString reason;
};

QString snapCoveOcrCacheReason(const QString& reason)
{
    QString text = reason.simplified();
    if (text.size() > 160)
    {
        text = text.left(157) + QStringLiteral("...");
    }
    return text;
}

SnapCoveOcrGpuCacheEntry snapCoveOcrReadGpuCache(const QString& device, const QString& fingerprint)
{
    SnapCoveOcrGpuCacheEntry entry;
    if (qEnvironmentVariableIsSet("SNAPCOVE_OCR_REPROBE_GPU"))
    {
        return entry;
    }
    if (device.isEmpty() || fingerprint.isEmpty())
    {
        return entry;
    }
    QFile file(snapCoveOcrGpuCachePath());
    if (!file.open(QIODevice::ReadOnly))
    {
        return entry;
    }
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll());
    file.close();
    if (!document.isObject())
    {
        return entry;
    }
    const QJsonObject object = document.object();
    if (object.value(QStringLiteral("device")).toString() != device ||
        object.value(QStringLiteral("model")).toString() != fingerprint)
    {
        return entry;
    }
    const qint64 timestamp = static_cast<qint64>(object.value(QStringLiteral("time")).toDouble());
    const qint64 now = QDateTime::currentSecsSinceEpoch();
    if (timestamp <= 0 || now - timestamp > 7 * 24 * 3600)
    {
        return entry;
    }
    entry.valid = true;
    entry.usable = object.value(QStringLiteral("usable")).toBool(false);
    entry.reason = object.value(QStringLiteral("reason")).toString();
    return entry;
}

void snapCoveOcrWriteGpuCache(const QString& device, const QString& fingerprint, bool usable,
                              const QString& reason = QString())
{
    if (device.isEmpty() || fingerprint.isEmpty())
    {
        return;
    }
    QJsonObject object;
    object.insert(QStringLiteral("device"), device);
    object.insert(QStringLiteral("model"), fingerprint);
    object.insert(QStringLiteral("usable"), usable);
    const QString detail = snapCoveOcrCacheReason(reason);
    if (!detail.isEmpty())
    {
        object.insert(QStringLiteral("reason"), detail);
    }
    object.insert(QStringLiteral("time"), double(QDateTime::currentSecsSinceEpoch()));
    QFile file(snapCoveOcrGpuCachePath());
    if (!QDir().mkpath(QFileInfo(file.fileName()).absolutePath()))
    {
        return;
    }
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
    {
        return;
    }
    file.write(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

}

struct SnapCoveOcrEngine::Impl
{
    SnapCoveOcrEngineSettings settings;
    SnapCoveOcrBackendConfig backendConfig;
    std::unique_ptr<SnapCoveOcrBackend> runtime;
    QString lastError;
    QString backendHint;
    QString detModel;
    QString recModel;
    QString dictModel;
    QString clsModel;
    rpocr::Options options;
    QString gpuCacheDevice;
    QString gpuCacheFingerprint;
};

SnapCoveOcrEngine::SnapCoveOcrEngine() : impl_(std::make_unique<Impl>()) {}

SnapCoveOcrEngine::~SnapCoveOcrEngine() = default;

QStringList snapCoveOcrModelFileNames()
{
    return {QStringLiteral("PP-OCRv6_det_medium.onnx"), QStringLiteral("PP-OCRv6_rec_medium.onnx"),
            QStringLiteral("ppocrv6_dict.txt"),
            QStringLiteral("ch_PP-LCNet_x1_0_textline_ori_cls_server.onnx")};
}

QString snapCoveOcrDefaultModelDirectory()
{
    QStringList candidates;
    const QString environment = qEnvironmentVariable("SNAPCOVE_OCR_MODELS").trimmed();
    if (!environment.isEmpty())
    {
        candidates.append(environment);
    }

    const QString applicationDir = QCoreApplication::applicationDirPath();
    if (!applicationDir.isEmpty())
    {
        candidates.append(QDir(applicationDir).filePath(QStringLiteral("models/rapidocr")));
        candidates.append(QDir(applicationDir).filePath(QStringLiteral("../models/rapidocr")));
        candidates.append(
            QDir(applicationDir).filePath(QStringLiteral("../Resources/models/rapidocr")));
        candidates.append(
            QDir(applicationDir)
                .filePath(QStringLiteral("../../../third_party/ocr-models/rapidocr")));
        candidates.append(
            QDir(applicationDir)
                .filePath(QStringLiteral("../../../../third_party/ocr-models/rapidocr")));
    }

#ifdef SNAPCOVE_OCR_MODEL_SOURCE_DIR
    candidates.append(QString::fromUtf8(SNAPCOVE_OCR_MODEL_SOURCE_DIR));
#endif

    for (const QString& candidate : candidates)
    {
        if (snapCoveOcrModelsAvailable(candidate))
        {
            return QDir(candidate).absolutePath();
        }
    }
    return candidates.isEmpty() ? QString() : QDir(candidates.constFirst()).absolutePath();
}

bool snapCoveOcrModelsAvailable(const QString& directory, QString* error)
{
    if (directory.trimmed().isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("OCR 模型目录为空");
        }
        return false;
    }
    for (const QString& name : snapCoveOcrModelFileNames())
    {
        const QString path = snapCoveOcrJoin(directory, name);
        if (!snapCoveOcrFileUsable(path))
        {
            if (error)
            {
                *error = QStringLiteral("缺少 OCR 模型文件: %1").arg(path);
            }
            return false;
        }
    }
    return true;
}

bool SnapCoveOcrEngine::load(const SnapCoveOcrEngineSettings& settings, QString* error)
{
    impl_->lastError.clear();
    impl_->settings = settings;
    if (impl_->settings.modelDirectory.trimmed().isEmpty())
    {
        impl_->settings.modelDirectory = snapCoveOcrDefaultModelDirectory();
    }

    QString modelError;
    if (!snapCoveOcrModelsAvailable(impl_->settings.modelDirectory, &modelError))
    {
        impl_->lastError = modelError;
        if (error)
        {
            *error = modelError;
        }
        return false;
    }

    const int hardwareThreads = std::max(1u, std::thread::hardware_concurrency());
    const int threads =
        impl_->settings.threads > 0 ? impl_->settings.threads : std::clamp(hardwareThreads, 2, 8);

    rpocr::Options options;
    options.model_type = rpocr::ModelType::ppocr;
    options.det_threshold = 0.18F;
    options.det_box_threshold = 0.40F;
    options.det_unclip_ratio = 1.55F;
    options.det_limit_side_len = std::clamp(settings.detLimitSideLen, 960, 4096);
    options.det_limit_type = 0;
    options.det_use_dilation = 1;
    options.det_batch_size = 1;
    options.rec_height = 48;
    options.rec_max_width = 3200;
    options.rec_batch_size = 4;
    options.rec_parallelism = threads;
    options.rec_fast_mode = false;
    options.use_cls = settings.useCls;
    impl_->clsModel =
        snapCoveOcrJoin(impl_->settings.modelDirectory,
                        QStringLiteral("ch_PP-LCNet_x1_0_textline_ori_cls_server.onnx"));
    options.cls_model = impl_->clsModel.toStdString();
    options.cls_thresh = 0.9F;
    options.cls_height = 80;
    options.cls_width = 160;
    options.cls_crop_long_lines = false;
    impl_->detModel =
        snapCoveOcrJoin(impl_->settings.modelDirectory, QStringLiteral("PP-OCRv6_det_medium.onnx"));
    impl_->recModel =
        snapCoveOcrJoin(impl_->settings.modelDirectory, QStringLiteral("PP-OCRv6_rec_medium.onnx"));
    impl_->dictModel =
        snapCoveOcrJoin(impl_->settings.modelDirectory, QStringLiteral("ppocrv6_dict.txt"));
    impl_->options = options;

    impl_->backendConfig.detModel = impl_->detModel;
    impl_->backendConfig.recModel = impl_->recModel;
    impl_->backendConfig.clsModel = impl_->clsModel;
    impl_->backendConfig.dictModel = impl_->dictModel;
    impl_->backendConfig.threads = threads;
    impl_->backendConfig.detLimitSideLen = options.det_limit_side_len;
    impl_->backendConfig.detThreshold = options.det_threshold;
    impl_->backendConfig.detBoxThreshold = options.det_box_threshold;
    impl_->backendConfig.detUnclipRatio = options.det_unclip_ratio;
    impl_->backendConfig.detUseDilation = options.det_use_dilation != 0;
    impl_->backendConfig.useCls = options.use_cls;
    impl_->backendConfig.recHeight = options.rec_height;
    impl_->backendConfig.recMaxWidth = options.rec_max_width;

    impl_->gpuCacheFingerprint = snapCoveOcrModelFingerprint(impl_->settings.modelDirectory);
    const bool hardwareGpuAvailable = snapCoveOcrHasHardwareGpu();
    if (hardwareGpuAvailable && !qEnvironmentVariableIsSet("SNAPCOVE_OCR_CPU") &&
        !qEnvironmentVariableIsSet("SNAPCOVE_OCR_RAPID_VULKAN"))
    {
        QString directMlError;
        impl_->runtime = snapCoveCreateDirectMlOcrBackend(impl_->backendConfig, &directMlError);
        if (impl_->runtime)
        {
            impl_->backendHint = QStringLiteral("DirectML GPU");
            impl_->gpuCacheDevice = QStringLiteral("directml");
            snapCoveOcrWriteGpuCache(impl_->gpuCacheDevice, impl_->gpuCacheFingerprint, true);
            return true;
        }
        if (!directMlError.isEmpty())
        {
            SNAPCOVE_LOG_WARN(logcategory::App,
                              QStringLiteral("OCR DirectML 初始化失败，尝试 RapidOCR 后端: %1")
                                  .arg(directMlError));
        }
    }

    rpocr::Backend preferred = rpocr::Backend::cpu_only;
    QString backendHint = hardwareGpuAvailable ? QStringLiteral("CPU（未检测到可用 GPU 后端）")
                                               : QStringLiteral("CPU（未检测到硬件 GPU）");
    if (hardwareGpuAvailable && qEnvironmentVariableIsSet("SNAPCOVE_OCR_CPU"))
    {
        backendHint = QStringLiteral("CPU（由 SNAPCOVE_OCR_CPU 强制）");
    }
    else if (hardwareGpuAvailable && rpocr::MetalAvailable())
    {
        impl_->gpuCacheDevice = QStringLiteral("metal");
        const SnapCoveOcrGpuCacheEntry cache =
            snapCoveOcrReadGpuCache(impl_->gpuCacheDevice, impl_->gpuCacheFingerprint);
        if (cache.valid && !cache.usable)
        {
            backendHint = cache.reason.isEmpty()
                              ? QStringLiteral("CPU（Metal 预检缓存不兼容）")
                              : QStringLiteral("CPU（Metal 预检缓存不兼容：%1）").arg(cache.reason);
            SNAPCOVE_LOG_WARN(
                logcategory::App,
                QStringLiteral("OCR GPU 预检缓存命中不可用记录，跳过 Metal GPU: %1")
                    .arg(cache.reason));
        }
        else
        {
            preferred = rpocr::Backend::metal;
            backendHint = QStringLiteral("Metal GPU");
        }
    }
    else if (hardwareGpuAvailable)
    {
        try
        {
            const rpocr::BackendInfo info = rpocr::QueryBackendInfo();
            impl_->gpuCacheDevice = QString::fromStdString(info.device_name);
            if (impl_->gpuCacheDevice.trimmed().isEmpty())
            {
                impl_->gpuCacheDevice = QStringLiteral("vulkan");
            }
            const SnapCoveOcrGpuCacheEntry cache =
                snapCoveOcrReadGpuCache(impl_->gpuCacheDevice, impl_->gpuCacheFingerprint);
            const bool forceHybrid = qEnvironmentVariableIsSet("SNAPCOVE_OCR_HYBRID");
            if (cache.valid && !cache.usable && !forceHybrid)
            {
                backendHint = cache.reason.isEmpty()
                                  ? QStringLiteral("CPU（此 GPU 预检缓存不兼容）")
                                  : QStringLiteral("CPU（此 GPU 预检缓存不兼容：%1）")
                                        .arg(cache.reason);
                SNAPCOVE_LOG_WARN(
                    logcategory::App,
                    QStringLiteral("OCR GPU 预检缓存命中不可用记录，跳过 Vulkan GPU: %1")
                        .arg(cache.reason));
            }
            else if (info.full_graph_gpu_available && !forceHybrid)
            {
                preferred = rpocr::Backend::gpu_only;
                backendHint = QStringLiteral("Vulkan GPU");
            }
            else if (info.vulkan_compute_available && forceHybrid)
            {
                preferred = rpocr::Backend::hybrid;
                backendHint = QStringLiteral("Vulkan GPU + CPU 混合");
            }
            else
            {
                backendHint = QStringLiteral("CPU（GPU 不支持完整 OCR 图）");
            }
        }
        catch (const std::exception&)
        {
            backendHint = QStringLiteral("CPU（GPU 后端检测失败）");
        }
    }

    QVector<rpocr::Backend> attempts;
    if (preferred == rpocr::Backend::hybrid)
    {
        qputenv("PPOCR_ENABLE_HYBRID_GPU_GRAPH", "1");
    }
    attempts.append(preferred);
    if (preferred == rpocr::Backend::gpu_only)
    {
        if (qEnvironmentVariableIsSet("SNAPCOVE_OCR_HYBRID"))
        {
            attempts.append(rpocr::Backend::hybrid);
        }
        attempts.append(rpocr::Backend::cpu_only);
    }
    else if (preferred == rpocr::Backend::hybrid || preferred == rpocr::Backend::metal)
    {
        attempts.append(rpocr::Backend::cpu_only);
    }

    QString firstError;
    QString gpuInitError;
    for (rpocr::Backend backend : attempts)
    {
        QString creationError;
        impl_->runtime = snapCoveCreateRapidOcrBackend(impl_->backendConfig, impl_->options,
                                                       backend, &creationError);
        if (!impl_->runtime)
        {
            if (backend != rpocr::Backend::cpu_only && gpuInitError.isEmpty())
            {
                gpuInitError = creationError;
            }
            if (firstError.isEmpty())
            {
                firstError = creationError;
            }
            continue;
        }

        if (impl_->runtime->name() == QStringLiteral("CPU") &&
            preferred != rpocr::Backend::cpu_only)
        {
            impl_->backendHint = QStringLiteral("CPU（GPU 初始化失败后回退）");
        }
        else if (impl_->runtime->name().contains(QStringLiteral("混合")) &&
                 preferred == rpocr::Backend::gpu_only)
        {
            impl_->backendHint = QStringLiteral("Vulkan GPU + CPU 混合（GPU 全图不可用）");
        }
        else
        {
            impl_->backendHint = backendHint;
        }
        break;
    }
    if (!impl_->runtime)
    {
        impl_->lastError = QStringLiteral("OCR 引擎初始化失败: %1").arg(firstError);
        if (error)
        {
            *error = impl_->lastError;
        }
        return false;
    }

    QString gpuFailureReason;
    if (impl_->runtime->gpuActive())
    {
        bool gpuUsable = false;
        try
        {
            const QImage probe = snapCoveOcrProbeImage();
            gpuUsable = !impl_->runtime->recognize(snapCoveOcrToRpocrImage(probe)).empty();
            if (!gpuUsable)
            {
                gpuFailureReason = QStringLiteral("GPU 预检未识别到文本");
            }
        }
        catch (const std::exception& exception)
        {
            gpuUsable = false;
            gpuFailureReason = QString::fromUtf8(exception.what());
            SNAPCOVE_LOG_WARN(
                logcategory::App,
                QStringLiteral("OCR GPU 预检失败: %1").arg(gpuFailureReason));
        }
        if (!gpuUsable)
        {
            QString fallbackError;
            auto cpu = snapCoveCreateRapidOcrBackend(impl_->backendConfig, impl_->options,
                                                     rpocr::Backend::cpu_only, &fallbackError);
            if (cpu)
            {
                impl_->runtime = std::move(cpu);
                impl_->backendHint = QStringLiteral("CPU（GPU 预检失败后回退）");
            }
            else
            {
                SNAPCOVE_LOG_WARN(logcategory::App,
                                  QStringLiteral("OCR CPU 回退初始化失败: %1").arg(fallbackError));
            }
        }
    }
    else if (preferred != rpocr::Backend::cpu_only)
    {
        gpuFailureReason = !gpuInitError.isEmpty() ? gpuInitError : impl_->runtime->note();
    }

    if (!impl_->gpuCacheDevice.isEmpty() && preferred != rpocr::Backend::cpu_only)
    {
        const bool gpuActive = impl_->runtime->gpuActive();
        QString cacheReason;
        if (!gpuActive)
        {
            cacheReason = !gpuFailureReason.isEmpty() ? gpuFailureReason : impl_->backendHint;
        }
        snapCoveOcrWriteGpuCache(impl_->gpuCacheDevice, impl_->gpuCacheFingerprint, gpuActive,
                                 cacheReason);
    }
    return true;
}

bool SnapCoveOcrEngine::isLoaded() const
{
    return impl_ && impl_->runtime != nullptr;
}

void SnapCoveOcrEngine::unload()
{
    if (impl_)
    {
        impl_->runtime.reset();
        impl_->backendHint.clear();
        impl_->lastError.clear();
        impl_->gpuCacheDevice.clear();
        impl_->gpuCacheFingerprint.clear();
    }
}

QString SnapCoveOcrEngine::lastError() const
{
    return impl_ ? impl_->lastError : QString();
}

QString SnapCoveOcrEngine::backendName() const
{
    if (!impl_ || !impl_->runtime)
    {
        return QStringLiteral("未加载");
    }
    return impl_->runtime->name();
}

QString SnapCoveOcrEngine::backendNote() const
{
    if (!impl_ || !impl_->runtime)
    {
        return {};
    }
    const QString runtimeNote = impl_->runtime->note();
    if (runtimeNote.isEmpty())
    {
        return impl_->backendHint;
    }
    return QStringLiteral("%1 / %2").arg(impl_->backendHint, runtimeNote);
}

bool SnapCoveOcrEngine::gpuActive() const
{
    if (!impl_ || !impl_->runtime)
    {
        return false;
    }
    return impl_->runtime->gpuActive();
}

const SnapCoveOcrEngineSettings& SnapCoveOcrEngine::settings() const
{
    return impl_->settings;
}

SnapCoveOcrResult SnapCoveOcrEngine::snapCoveRecognizeSingle(const QImage& image,
                                                             const QPointF& offset,
                                                             QString* error) const
{
    SnapCoveOcrResult result;
    result.sourceSize = image.size();
    if (!snapCoveOcrSupportedImage(image))
    {
        return result;
    }

    QImage processed = snapCoveOcrToRgbImage(image);
    bool inverted = false;
    if (impl_->settings.invertDarkImages && snapCoveOcrImageIsDark(processed))
    {
        processed = snapCoveOcrInvertRgb(processed);
        inverted = true;
    }

    auto run = [this, &processed](std::vector<rpocr::Result>* out, QString* runError)
    {
        for (;;)
        {
            try
            {
                *out = impl_->runtime->recognize(snapCoveOcrToRpocrImage(processed));
                return true;
            }
            catch (const std::exception& exception)
            {
                if (runError)
                {
                    *runError = QString::fromUtf8(exception.what());
                }
                SNAPCOVE_LOG_WARN(logcategory::App, QStringLiteral("OCR GPU 推理失败: %1")
                                                        .arg(QString::fromUtf8(exception.what())));
                if (impl_->runtime->cpuOnly())
                {
                    return false;
                }
                rpocr::Backend fallback = rpocr::Backend::cpu_only;
                if (qEnvironmentVariableIsSet("SNAPCOVE_OCR_HYBRID") &&
                    impl_->runtime->name().contains(QStringLiteral("Vulkan")))
                {
                    fallback = rpocr::Backend::hybrid;
                }
                QString fallbackError;
                auto replacement = snapCoveCreateRapidOcrBackend(
                    impl_->backendConfig, impl_->options, fallback, &fallbackError);
                if (!replacement)
                {
                    if (runError)
                    {
                        *runError = fallbackError;
                    }
                    SNAPCOVE_LOG_WARN(
                        logcategory::App,
                        QStringLiteral("OCR 回退后端初始化失败: %1").arg(fallbackError));
                    return false;
                }
                impl_->runtime = std::move(replacement);
                impl_->backendHint =
                    fallback == rpocr::Backend::hybrid
                        ? QStringLiteral("Vulkan GPU + CPU 混合（GPU-only 失败后回退）")
                        : QStringLiteral("CPU（GPU 识别失败后回退）");
                if (!impl_->gpuCacheDevice.isEmpty() && !impl_->runtime->gpuActive())
                {
                    snapCoveOcrWriteGpuCache(impl_->gpuCacheDevice, impl_->gpuCacheFingerprint,
                                             false, QString::fromUtf8(exception.what()));
                }
                continue;
            }
        }
    };

    std::vector<rpocr::Result> raw;
    QString runError;
    if (!run(&raw, &runError))
    {
        const QString message = QStringLiteral("OCR 识别失败: %1").arg(runError);
        if (error)
        {
            *error = message;
        }
        return result;
    }
    if (raw.empty() && std::min(processed.width(), processed.height()) < 700 &&
        std::max(processed.width(), processed.height()) * 2 <= 5200)
    {
        processed = processed.scaled(processed.width() * 2, processed.height() * 2,
                                     Qt::KeepAspectRatio, Qt::SmoothTransformation);
        if (!run(&raw, &runError))
        {
            const QString message = QStringLiteral("OCR 识别失败: %1").arg(runError);
            if (error)
            {
                *error = message;
            }
            return result;
        }
    }

    const QString runtimeNote = impl_->runtime->note();
    if (!impl_->runtime->cpuOnly() &&
        runtimeNote.contains(QStringLiteral("falling back to CPU"), Qt::CaseInsensitive))
    {
        QString fallbackError;
        auto cpu = snapCoveCreateRapidOcrBackend(impl_->backendConfig, impl_->options,
                                                 rpocr::Backend::cpu_only, &fallbackError);
        if (cpu)
        {
            impl_->runtime = std::move(cpu);
            impl_->backendHint = QStringLiteral("CPU（GPU 图不可用后回退）");
            if (!impl_->gpuCacheDevice.isEmpty())
            {
                snapCoveOcrWriteGpuCache(impl_->gpuCacheDevice, impl_->gpuCacheFingerprint, false,
                                         runtimeNote);
            }
        }
        else
        {
            SNAPCOVE_LOG_WARN(logcategory::App,
                              QStringLiteral("OCR CPU 回退初始化失败: %1").arg(fallbackError));
        }
    }

    const double scale = processed.width() > 0 && image.width() > 0
                             ? double(image.width()) / double(processed.width())
                             : 1.0;
    result.sourceSize = image.size();
    result.inverted = inverted;
    result.lines.reserve(int(raw.size()));
    for (const rpocr::Result& rawLine : raw)
    {
        const QString text =
            QString::fromUtf8(rawLine.text.data(), int(rawLine.text.size())).trimmed();
        if (text.isEmpty() || rawLine.confidence < impl_->settings.minConfidence ||
            snapCoveOcrNoiseText(text, rawLine.confidence) || !snapCoveOcrHasMeaningfulText(text))
        {
            continue;
        }

        SnapCoveOcrLine line;
        line.text = text;
        line.confidence = rawLine.confidence;
        line.box = snapCoveOcrBoxFromQuad(rawLine.box);
        if (line.box.width() <= 0.0 || line.box.height() <= 0.0)
        {
            line.box = QRectF(rawLine.bbox[0], rawLine.bbox[1], rawLine.bbox[2], rawLine.bbox[3]);
        }
        if (line.box.width() * line.box.height() < 36.0)
        {
            continue;
        }
        if (scale != 1.0)
        {
            line.box = QRectF(line.box.x() * scale, line.box.y() * scale, line.box.width() * scale,
                              line.box.height() * scale);
        }
        line.box.translate(offset);

        const std::vector<rpocr::Word> words = rpocr::WordBoxes(rawLine, true);
        line.chars.reserve(int(words.size()));
        for (const rpocr::Word& word : words)
        {
            const QString characterText =
                QString::fromUtf8(word.text.data(), int(word.text.size()));
            if (characterText.isEmpty())
            {
                continue;
            }
            SnapCoveOcrChar character;
            character.text = characterText;
            character.confidence = float(word.confidence);
            character.box = snapCoveOcrBoxFromQuad(word.box);
            if (character.box.width() <= 0.0 || character.box.height() <= 0.0)
            {
                continue;
            }
            if (scale != 1.0)
            {
                character.box =
                    QRectF(character.box.x() * scale, character.box.y() * scale,
                           character.box.width() * scale, character.box.height() * scale);
            }
            character.box.translate(offset);
            line.chars.append(character);
        }
        std::sort(line.chars.begin(), line.chars.end(),
                  [](const SnapCoveOcrChar& a, const SnapCoveOcrChar& b)
                  { return a.box.left() < b.box.left(); });
        result.lines.append(line);
    }
    return result;
}

SnapCoveOcrResult SnapCoveOcrEngine::snapCoveRecognizeTiles(const QImage& image,
                                                            QString* error) const
{
    SnapCoveOcrResult result;
    result.sourceSize = image.size();
    const bool vertical = image.height() >= image.width();
    const int total = vertical ? image.height() : image.width();
    const int step = std::max(1, snapCoveOcrTileSize - snapCoveOcrTileOverlap);
    for (int start = 0; start < total; start += step)
    {
        const int length = std::min(snapCoveOcrTileSize, total - start);
        if (length <= 0)
        {
            break;
        }
        const QRect tileRect = vertical ? QRect(0, start, image.width(), length)
                                        : QRect(start, 0, length, image.height());
        const QImage tile = image.copy(tileRect);
        const SnapCoveOcrResult tileResult =
            snapCoveRecognizeSingle(tile, QPointF(tileRect.topLeft()), error);
        if (!tileResult.lines.isEmpty())
        {
            result.lines.append(tileResult.lines);
            result.inverted = result.inverted || tileResult.inverted;
        }
        if (start + length >= total)
        {
            break;
        }
    }
    snapCoveOcrDeduplicateLines(&result.lines);
    snapCoveOcrSortReadingOrder(&result);
    return result;
}

SnapCoveOcrResult SnapCoveOcrEngine::recognize(const QImage& image, QString* error) const
{
    if (!isLoaded())
    {
        if (error)
        {
            *error = QStringLiteral("OCR 引擎尚未加载");
        }
        return {};
    }
    if (!snapCoveOcrSupportedImage(image))
    {
        if (error)
        {
            *error = QStringLiteral("OCR 输入图片为空");
        }
        return {};
    }

    const int maxSide = std::max(image.width(), image.height());
    if (maxSide > snapCoveOcrMaxSingleSide)
    {
        if (!impl_->runtime->cpuOnly())
        {
            QString fallbackError;
            auto cpu = snapCoveCreateRapidOcrBackend(impl_->backendConfig, impl_->options,
                                                     rpocr::Backend::cpu_only, &fallbackError);
            if (cpu)
            {
                impl_->runtime = std::move(cpu);
                impl_->backendHint = QStringLiteral("CPU（大图自动回退）");
                SNAPCOVE_LOG_INFO(logcategory::App,
                                  QStringLiteral("OCR 大图超过 %1px，已切换 CPU 后端")
                                      .arg(snapCoveOcrMaxSingleSide));
            }
            else
            {
                SNAPCOVE_LOG_WARN(
                    logcategory::App,
                    QStringLiteral("OCR 大图 CPU 回退初始化失败: %1").arg(fallbackError));
            }
        }
        return snapCoveRecognizeTiles(image, error);
    }

    SnapCoveOcrResult result = snapCoveRecognizeSingle(image, QPointF(), error);
    snapCoveOcrDeduplicateLines(&result.lines);
    snapCoveOcrSortReadingOrder(&result);
    result.sourceSize = image.size();
    return result;
}

}
