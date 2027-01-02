// @Author      ：幸运锦鲤
// @Time        : 2026-12-20
// @version     : C++
// @Update time : 2026-12-23
// @Description : 翻译结果窗口

#pragma once

#include <snapcove/SnapCoveOcrTypes.h>
#include <snapcove/SnapCoveTranslateTypes.h>

#include <QImage>
#include <QPointer>
#include <QPixmap>
#include <QWidget>

#include <functional>

class QComboBox;
class QPaintEvent;
class QResizeEvent;
class QFrame;
class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QScrollArea;
class QShowEvent;
class QTimer;
class QToolButton;

namespace snapcove
{

class SnapCoveConfigServiceInterface;
class SnapCoveOcrService;
class SnapCoveTranslationInterface;
class SnapCoveTranslateHost;
class SnapCoveTranslateService;

class SnapCoveTranslateWindow final : public QWidget
{
    Q_OBJECT

  public:
    enum class Mode
    {
        Text,
        Image
    };

    SnapCoveTranslateWindow(SnapCoveTranslateService* service, SnapCoveOcrService* ocrService,
                            SnapCoveConfigServiceInterface* config,
                            SnapCoveTranslationInterface* translation, Mode mode,
                            QWidget* parent = nullptr);
    ~SnapCoveTranslateWindow() override;

    void snapCoveSetImage(const QImage& image, const QString& sourceText = {});
    void snapCoveSetText(const QString& text, bool focus = true);
    void snapCoveStartImageTranslation();
    void snapCoveStartTextTranslation();
    void snapCoveActivateSource();
    void snapCoveRefreshSettings();
    void snapCoveSetOpenSettingsCallback(std::function<void()> callback);
    void snapCoveSetRetakeCallback(std::function<bool()> callback);
    void snapCoveSetStayOnTop(bool stayOnTop);
    bool snapCoveIsHosted() const;
    QRect snapCoveGlobalGeometry() const;
    void snapCoveSetGlobalGeometry(const QRect& geometry);
    void snapCoveMoveGlobal(const QPoint& topLeft);
    void snapCoveApplyGlobalGeometry();
    QString snapCoveSourceText() const;
    QString snapCoveTranslatedText() const;
    QString snapCoveStatusText() const;
    bool snapCoveBusy() const;

  protected:
    bool eventFilter(QObject* watched, QEvent* event) override;
    void closeEvent(QCloseEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void showEvent(QShowEvent* event) override;

  private:
    void snapCoveBuildUi();
    void snapCoveApplyTheme();
    void snapCoveReloadConfig();
    void snapCoveUpdateImagePreview();
    void snapCoveSetBusy(bool busy, const QString& status = {});
    void snapCoveSetError(const QString& error);
    void snapCoveSetStatus(const QString& status, bool error = false);
    void snapCoveResetResultState();
    void snapCoveScheduleAutoTranslate();
    void snapCoveCancelCurrent();
    void snapCoveBeginOcr();
    void snapCoveBeginImageRequest();
    void snapCoveBeginTextRequest(const QString& sourceText, bool fallbackFromImage);
    void snapCoveOnOcrFinished(const QString& jobId, quint64 generation,
                               const snapcove::SnapCoveOcrResult& result);
    void snapCoveOnOcrFailed(const QString& jobId, quint64 generation, const QString& error);
    void snapCoveOnOcrCanceled(const QString& jobId, quint64 generation);
    void snapCoveOnTranslationFinished(const snapcove::SnapCoveTranslateResult& result);
    void snapCoveHandleImageSuccess(const snapcove::SnapCoveTranslateResult& result);
    void snapCoveHandleTextSuccess(const snapcove::SnapCoveTranslateResult& result);
    void snapCoveTryFallbackAfterOcr();
    void snapCoveSwapLanguages();
    void snapCoveCopyResult();
    void snapCoveSaveRenderedImage();
    void snapCoveOpenSettings();
    void snapCoveUpdateProviderHint();
    void snapCoveRetranslate();
    QString snapCoveSourceLanguage() const;
    QString snapCoveTargetLanguage() const;
    QString snapCoveProviderKey() const;
    QString snapCoveSceneKey() const;
    const char* snapCoveProviderConfigKey() const;
    QString snapCoveScreenshotMode() const;
    QString snapCoveConfigString(const QString& key, const QString& fallback = {}) const;
    bool snapCoveConfigBool(const QString& key, bool fallback = false) const;
    QString snapCoveText(const QString& key, const QString& fallback) const;
    void snapCoveSetConfigValue(const QString& key, const QVariant& value);

    SnapCoveTranslateService* snapCoveService_ = nullptr;
    SnapCoveOcrService* snapCoveOcrService_ = nullptr;
    SnapCoveConfigServiceInterface* snapCoveConfig_ = nullptr;
    SnapCoveTranslationInterface* snapCoveTranslation_ = nullptr;
    Mode snapCoveMode_ = Mode::Text;
    QImage snapCoveSourceImage_;
    QImage snapCoveRenderedImage_;
    SnapCoveOcrResult snapCoveOcrResult_;
    QString snapCovePendingOcrJob_;
    quint64 snapCoveOcrGeneration_ = 0;
    QString snapCovePendingTranslationRequest_;
    QString snapCoveLastTranslatedRequest_;
    QString snapCoveDetectedSourceLanguage_;
    QString snapCoveError_;
    bool snapCoveBusy_ = false;
    bool snapCoveLoading_ = false;
    bool snapCoveOcrFinished_ = false;
    bool snapCoveImageRequestFinished_ = false;
    bool snapCoveImageRequestAttempted_ = false;
    bool snapCoveImageSucceeded_ = false;
    bool snapCoveTextRequestInFlight_ = false;
    bool snapCoveFallbackAttempted_ = false;
    bool snapCoveShowRenderedImage_ = false;
    bool snapCoveSourceEdited_ = false;
    bool snapCoveClosing_ = false;
    qint64 snapCovePreviewSourceKey_ = 0;
    QSize snapCovePreviewTargetSize_;
    QPixmap snapCovePreviewPixmap_;
    QTimer* snapCoveAutoTimer_ = nullptr;

    QComboBox* snapCoveProviderCombo_ = nullptr;
    QComboBox* snapCoveSceneCombo_ = nullptr;
    QComboBox* snapCoveSourceCombo_ = nullptr;
    QComboBox* snapCoveTargetCombo_ = nullptr;
    QPushButton* snapCoveSwapButton_ = nullptr;
    QPushButton* snapCoveSettingsButton_ = nullptr;
    QFrame* snapCoveImageCard_ = nullptr;
    QScrollArea* snapCoveImageScroll_ = nullptr;
    QLabel* snapCoveImageLabel_ = nullptr;
    QToolButton* snapCoveOriginalImageButton_ = nullptr;
    QToolButton* snapCoveTranslatedImageButton_ = nullptr;
    QPushButton* snapCoveRetakeButton_ = nullptr;
    QPlainTextEdit* snapCoveSourceEdit_ = nullptr;
    QPlainTextEdit* snapCoveResultEdit_ = nullptr;
    QLabel* snapCoveSourceMeta_ = nullptr;
    QLabel* snapCoveStatusLabel_ = nullptr;
    QLabel* snapCoveProviderHint_ = nullptr;
    QProgressBar* snapCoveProgress_ = nullptr;
    QPushButton* snapCoveRetryButton_ = nullptr;
    QPushButton* snapCoveCopyButton_ = nullptr;
    QPushButton* snapCoveSaveImageButton_ = nullptr;
    QPushButton* snapCoveClearButton_ = nullptr;
    std::function<void()> snapCoveOpenSettingsCallback_;
    std::function<bool()> snapCoveRetakeCallback_;
    QRect snapCoveGlobalRect_;
    bool snapCoveDragActive_ = false;
    QPoint snapCoveDragOffset_;
};

} // namespace snapcove
