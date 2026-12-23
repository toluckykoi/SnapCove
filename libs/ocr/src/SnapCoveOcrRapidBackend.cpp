// @Author      ：幸运锦鲤
// @Time        : 2026-12-05
// @version     : C++
// @Update time : 2026-12-23
// @Description : RapidOCR OCR 后端实现

#include "SnapCoveOcrBackend.h"

#include <QtGlobal>

#include <exception>

namespace snapcove
{

namespace
{

class SnapCoveRapidOcrBackend final : public SnapCoveOcrBackend
{
  public:
    SnapCoveRapidOcrBackend(const SnapCoveOcrBackendConfig& config, const rpocr::Options& options,
                            rpocr::Backend backend)
        : ocr_(std::make_unique<rpocr::OCR>(config.detModel.toStdString(),
                                            config.recModel.toStdString(),
                                            config.dictModel.toStdString(), options))
    {
        Q_UNUSED(backend);
    }

    std::vector<rpocr::Result> recognize(const rpocr::Image& image) override
    {
        return ocr_->Recognize(image);
    }

    QString name() const override
    {
        switch (ocr_->ActiveBackend())
        {
        case rpocr::Backend::gpu_only:
            return QStringLiteral("Vulkan GPU");
        case rpocr::Backend::hybrid:
            return QStringLiteral("Vulkan GPU + CPU 混合");
        case rpocr::Backend::metal:
            return QStringLiteral("Metal GPU");
        case rpocr::Backend::cpu_only:
        default:
            return QStringLiteral("CPU");
        }
    }

    QString note() const override
    {
        return QString::fromStdString(ocr_->BackendNote());
    }

    bool gpuActive() const override
    {
        return ocr_->ActiveBackend() != rpocr::Backend::cpu_only;
    }

    bool cpuOnly() const override
    {
        return ocr_->ActiveBackend() == rpocr::Backend::cpu_only;
    }

  private:
    std::unique_ptr<rpocr::OCR> ocr_;
};

}

std::unique_ptr<SnapCoveOcrBackend>
snapCoveCreateRapidOcrBackend(const SnapCoveOcrBackendConfig& config, const rpocr::Options& options,
                              rpocr::Backend backend, QString* error)
{
    rpocr::Options effective = options;
    effective.backend = backend;
    if (backend == rpocr::Backend::gpu_only)
    {

        effective.rec_batch_size = 1;

        effective.use_cls = false;
    }
    else if (backend == rpocr::Backend::hybrid &&
             qEnvironmentVariableIsSet("PPOCR_ENABLE_HYBRID_GPU_GRAPH"))
    {
        effective.use_cls = false;
    }
    try
    {
        return std::make_unique<SnapCoveRapidOcrBackend>(config, effective, backend);
    }
    catch (const std::exception& exception)
    {
        if (error)
        {
            *error = QString::fromUtf8(exception.what());
        }
        return nullptr;
    }
}

}
