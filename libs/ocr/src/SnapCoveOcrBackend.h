// @Author      ：幸运锦鲤
// @Time        : 2026-12-05
// @version     : C++
// @Update time : 2026-12-23
// @Description : OCR 后端配置及 RapidOCR / DirectML 后端创建

#pragma once

#include <rapidocrlite/rapidocrlite.hpp>

#include <QString>

#include <memory>
#include <vector>

namespace snapcove
{

struct SnapCoveOcrBackendConfig
{
    QString detModel;
    QString recModel;
    QString clsModel;
    QString dictModel;
    int threads = 4;
    int detLimitSideLen = 2000;
    float detThreshold = 0.18F;
    float detBoxThreshold = 0.40F;
    float detUnclipRatio = 1.55F;
    bool detUseDilation = true;
    bool useCls = true;
    int recHeight = 48;
    int recMaxWidth = 3200;
};

class SnapCoveOcrBackend
{
  public:
    virtual ~SnapCoveOcrBackend() = default;

    virtual std::vector<rpocr::Result> recognize(const rpocr::Image& image) = 0;
    virtual QString name() const = 0;
    virtual QString note() const = 0;
    virtual bool gpuActive() const = 0;
    virtual bool cpuOnly() const = 0;
};

std::unique_ptr<SnapCoveOcrBackend>
snapCoveCreateRapidOcrBackend(const SnapCoveOcrBackendConfig& config, const rpocr::Options& options,
                              rpocr::Backend backend, QString* error);

std::unique_ptr<SnapCoveOcrBackend>
snapCoveCreateDirectMlOcrBackend(const SnapCoveOcrBackendConfig& config, QString* error);

}
