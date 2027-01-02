// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 设置对话框

#pragma once

#include <snapcove/SnapCoveConfigTypes.h>

#include <QDialog>
#include <QHash>
#include <QRect>
#include <QString>
#include <QVector>

#include <functional>

class QLineEdit;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QShowEvent;
class QStackedWidget;
class QWidget;

namespace snapcove
{

struct SnapCoveUiTheme;

class SnapCoveConfigServiceInterface;
class SnapCoveClipboardService;
class SnapCoveTranslationInterface;
class SnapCoveSettingsHost;
class SnapCoveSettingsTestBridge;
class SnapCoveTranslateService;

class SnapCoveSettingsDialog final : public QDialog
{
    Q_OBJECT

  public:
    SnapCoveSettingsDialog(SnapCoveConfigServiceInterface* config,
                           SnapCoveTranslationInterface* translation, QWidget* parent = nullptr,
                           SnapCoveClipboardService* clipboard = nullptr);
    ~SnapCoveSettingsDialog() override;

    bool snapCoveIsHosted() const;
    QRect snapCoveGlobalGeometry() const;
    void snapCoveSetGlobalGeometry(const QRect& geometry);
    void snapCoveApplyGlobalGeometry();

  protected:
    void accept() override;
    bool event(QEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;
    void showEvent(QShowEvent* event) override;

  private:
    struct Binding
    {
        SnapCoveConfigItemSchema schema;
        QWidget* rowWidget = nullptr;
        QWidget* fieldWidget = nullptr;
        std::function<QVariant()> read;
        std::function<void(const QVariant&)> write;
    };

    struct RowFilter
    {
        QString searchText;
        QWidget* label = nullptr;
        QWidget* field = nullptr;
        QWidget* groupLabel = nullptr;
    };

    struct PageFilter
    {
        QString page;
        QString searchText;
        QListWidgetItem* item = nullptr;
        QWidget* widget = nullptr;
        QVector<RowFilter> rows;
    };

    void snapCoveRebuild();
    QWidget* snapCoveCreatePage(const QString& page, const QVector<SnapCoveConfigItemSchema>& items,
                                QVector<Binding>* bindings, PageFilter* filter);
    QWidget* snapCoveCreateAboutPage();
    QWidget* snapCoveCreateClipboardStatsPage();
    QWidget* snapCoveCreateEditor(const SnapCoveConfigItemSchema& schema, const QVariant& value,
                                  std::function<QVariant()>* read,
                                  std::function<void(const QVariant&)>* write);
    QString snapCoveText(const QString& key, const QString& fallback) const;
    void snapCoveApplyTheme();
    void snapCoveRefreshIconButtons();
    void snapCoveResetCurrentPage();
    void snapCoveResetAll();
    void snapCoveApplySearch(const QString& text);
    void snapCoveRefreshClipboardStats();
    void snapCoveExportDiagnostics(QWidget* parent);
    void snapCoveRunTranslationTest(const QString& group, QWidget* footer);
    void snapCoveShowTestResult(QWidget* footer, const QString& state, const QString& text);
    void snapCoveRefreshTestResultStyles();

    SnapCoveConfigServiceInterface* snapCoveConfig_ = nullptr;
    SnapCoveTranslationInterface* snapCoveTranslation_ = nullptr;
    SnapCoveClipboardService* snapCoveClipboard_ = nullptr;
    QLineEdit* snapCoveSearchEdit_ = nullptr;
    QListWidget* snapCovePageList_ = nullptr;
    QListWidgetItem* snapCovePageSeparator_ = nullptr;
    QStackedWidget* snapCoveStack_ = nullptr;
    QVector<Binding> snapCoveBindings_;
    QVector<PageFilter> snapCovePages_;
    QLineEdit* snapCoveStatsOverallSince_ = nullptr;
    QLabel* snapCoveStatsOverallCopies_ = nullptr;
    QLabel* snapCoveStatsOverallPastes_ = nullptr;
    QLineEdit* snapCoveStatsSessionSince_ = nullptr;
    QLabel* snapCoveStatsSessionCopies_ = nullptr;
    QLabel* snapCoveStatsSessionPastes_ = nullptr;
    QLabel* snapCoveStatsSavedItems_ = nullptr;
    QLabel* snapCoveStatsSavedData_ = nullptr;
    QLabel* snapCoveStatsLastLaunch_ = nullptr;
    QLabel* snapCoveStatsDatabaseSize_ = nullptr;
    QLabel* snapCoveStatsSentClips_ = nullptr;
    QLabel* snapCoveStatsReceivedClips_ = nullptr;
    QLabel* snapCoveStatsError_ = nullptr;
    SnapCoveSettingsTestBridge* snapCoveTestBridge_ = nullptr;
    SnapCoveTranslateService* snapCoveTestService_ = nullptr;
    QString snapCoveTestRequestId_;
    QWidget* snapCoveTestFooter_ = nullptr;
    QRect snapCoveGlobalRect_;
    bool snapCoveDragActive_ = false;
    QPoint snapCoveDragOffset_;
    bool snapCoveApplyingTheme_ = false;
};

}
