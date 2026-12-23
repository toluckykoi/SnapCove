// @Author      ：幸运锦鲤
// @Time        : 2026-12-05
// @version     : C++
// @Update time : 2026-12-23
// @Description : OCR 引擎封装、模型目录与可用性检查

#pragma once

#include <snapcove/SnapCoveOcrTypes.h>

#include <QImage>
#include <QString>
#include <QStringList>

#include <memory>

namespace rpocr
{
class OCR;
}

namespace snapcove
{

struct SnapCoveOcrEngineSettings
{
    QString modelDirectory;
    int detLimitSideLen = 2000;
    int threads = 0;
    float minConfidence = 0.5F;
    bool useCls = true;
    bool invertDarkImages = true;
};

QString snapCoveOcrDefaultModelDirectory();
QStringList snapCoveOcrModelFileNames();
bool snapCoveOcrModelsAvailable(const QString& directory, QString* error = nullptr);

class SnapCoveOcrEngine
{
  public:
    SnapCoveOcrEngine();
    ~SnapCoveOcrEngine();

    SnapCoveOcrEngine(const SnapCoveOcrEngine&) = delete;
    SnapCoveOcrEngine& operator=(const SnapCoveOcrEngine&) = delete;

    bool load(const SnapCoveOcrEngineSettings& settings, QString* error);
    void unload();
    bool isLoaded() const;
    SnapCoveOcrResult recognize(const QImage& image, QString* error) const;
    QString lastError() const;
    QString backendName() const;
    QString backendNote() const;
    bool gpuActive() const;
    const SnapCoveOcrEngineSettings& settings() const;

  private:
    SnapCoveOcrResult snapCoveRecognizeSingle(const QImage& image, const QPointF& offset,
                                              QString* error) const;
    SnapCoveOcrResult snapCoveRecognizeTiles(const QImage& image, QString* error) const;

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
