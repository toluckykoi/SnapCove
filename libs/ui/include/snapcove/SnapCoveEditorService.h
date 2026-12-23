// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 编辑器服务实现

#pragma once

#include <snapcove/SnapCoveEditorServiceInterface.h>

#include <QObject>
#include <QPointer>
#include <QVector>

namespace snapcove
{

class SnapCoveAnnotationRegistryInterface;
class SnapCoveConfigServiceInterface;
class SnapCoveEditorWindow;
class SnapCoveEventBusInterface;
class SnapCoveHistoryServiceInterface;
class SnapCoveOutputServiceInterface;
class SnapCoveTranslationInterface;

class SnapCoveEditorService final : public QObject, public SnapCoveEditorServiceInterface
{
    Q_OBJECT

  public:
    SnapCoveEditorService(SnapCoveAnnotationRegistryInterface* registry,
                          SnapCoveOutputServiceInterface* output,
                          SnapCoveConfigServiceInterface* config,
                          SnapCoveTranslationInterface* translation,
                          SnapCoveHistoryServiceInterface* history = nullptr,
                          SnapCoveEventBusInterface* events = nullptr, QObject* parent = nullptr);
    ~SnapCoveEditorService() override;

    bool openEditor(const SnapCoveEditorRequest& request, QString* error) override;
    bool openEditorForFile(const QString& imagePath, QString* error) override;
    int editorCount() const override;
    void closeAll() override;
    bool navigateShotHistory(int delta, QString* error = nullptr) override;
    void closeForSource(const QString& sourceId) override;

  private:
    void snapCovePrune();

    SnapCoveAnnotationRegistryInterface* snapCoveRegistry_ = nullptr;
    SnapCoveOutputServiceInterface* snapCoveOutput_ = nullptr;
    SnapCoveConfigServiceInterface* snapCoveConfig_ = nullptr;
    SnapCoveTranslationInterface* snapCoveTranslation_ = nullptr;
    SnapCoveHistoryServiceInterface* snapCoveHistory_ = nullptr;
    SnapCoveEventBusInterface* snapCoveEvents_ = nullptr;
    QVector<QPointer<SnapCoveEditorWindow>> snapCoveWindows_;
};

}
