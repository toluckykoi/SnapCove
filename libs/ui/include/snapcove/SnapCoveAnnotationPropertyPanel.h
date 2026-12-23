// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注属性面板

#pragma once

#include <snapcove/SnapCoveAnnotationTypes.h>
#include <snapcove/SnapCoveUiTheme.h>

#include <QPair>
#include <QVector>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QEvent;
class QFontComboBox;
class QFormLayout;
class QHBoxLayout;
class QLabel;
class QPushButton;
class QSlider;
class QSpinBox;
class QToolButton;

namespace snapcove
{

class SnapCoveTranslationInterface;

class SnapCoveAnnotationPropertyPanel final : public QWidget
{
    Q_OBJECT

  public:
    explicit SnapCoveAnnotationPropertyPanel(SnapCoveTranslationInterface* translation,
                                             QWidget* parent = nullptr, bool compact = false);

    void setContext(const SnapCoveAnnotationStyle& style, quint32 capabilities, bool hasSelection);
    void setShapeTools(const QString& currentToolId, const QStringList& toolIds);
    void setPixelateTool(const QString& toolId);

  signals:
    void styleEdited(const SnapCoveAnnotationStyle& style);
    void resetRequested();
    void shapeToolRequested(const QString& toolId);
    void pixelateModeRequested(bool mosaic);
    void compactLayoutChanged();

  protected:
    void changeEvent(QEvent* event) override;

  private:
    using SnapCoveTheme = SnapCoveUiTheme;

    SnapCoveTheme snapCoveCurrentTheme() const;
    QString snapCoveBuildStyleSheet(const SnapCoveTheme& theme) const;
    void snapCoveApplyTheme();
    void snapCoveRefreshThemedIcons();

    QWidget* snapCoveCreateFontRow();
    QWidget* snapCoveCreateStrokeStyleRow();
    QWidget* snapCoveCreateOutlineRow();
    QWidget* snapCoveCreateArrowRow();
    QString snapCoveStrokeStyleText(int style) const;
    QString snapCoveArrowPresetText(int preset) const;
    QPushButton* snapCoveCreateColorButton(const QString& labelKey, const QColor& initial);
    void snapCoveApplyColorButton(QPushButton* button, const QColor& color) const;
    void snapCoveAddRow(quint32 capability, const QString& labelKey, QWidget* field);
    void snapCoveUpdateRowVisibility(quint32 capabilities);
    void snapCoveUpdateControls(const SnapCoveAnnotationStyle& style);
    void snapCoveUpdateStrokeStyleControls();
    void snapCoveEmitStyle();
    QString snapCoveText(const QString& key, const QString& fallback) const;
    void snapCovePickColor(QPushButton* button);
    QWidget* snapCoveBuildCompactBar();
    QWidget* snapCoveBuildColorSwatchRow();
    QWidget* snapCoveBuildMosaicRow();
    QWidget* snapCoveBuildMagnifierRow();
    void snapCoveEnsureShapeButtons();
    void snapCoveApplyCompactColor(const QColor& color);
    void snapCoveDeriveFillFromStroke(const QColor& color);
    QWidget* snapCoveCompactRow(quint32 capability);

    SnapCoveTranslationInterface* snapCoveTranslation_ = nullptr;
    SnapCoveAnnotationStyle snapCoveStyle_;
    quint32 snapCoveCapabilities_ = 0;
    bool snapCoveUpdating_ = false;
    bool snapCoveApplyingTheme_ = false;
    SnapCoveTheme snapCoveTheme_;

    QLabel* snapCoveContextLabel_ = nullptr;
    QFormLayout* snapCoveForm_ = nullptr;
    QVector<QPair<quint32, int>> snapCoveRows_;
    bool snapCoveCompact_ = false;
    QHBoxLayout* snapCoveCompactLayout_ = nullptr;
    struct SnapCoveCompactRowInfo
    {
        quint32 capability = 0;
        QWidget* row = nullptr;
        QWidget* divider = nullptr;
    };
    QVector<SnapCoveCompactRowInfo> snapCoveCompactRows_;

    QPushButton* snapCoveStrokeColor_ = nullptr;
    QPushButton* snapCoveFillColor_ = nullptr;
    QCheckBox* snapCoveFillEnabled_ = nullptr;
    QSpinBox* snapCoveWidth_ = nullptr;
    QSpinBox* snapCoveOpacity_ = nullptr;
    QFontComboBox* snapCoveFontFamily_ = nullptr;
    QSpinBox* snapCoveFontSize_ = nullptr;
    QToolButton* snapCoveBold_ = nullptr;
    QToolButton* snapCoveItalic_ = nullptr;
    QSpinBox* snapCoveOutlineWidth_ = nullptr;
    QPushButton* snapCoveOutlineColor_ = nullptr;
    QSpinBox* snapCoveMosaicBlock_ = nullptr;
    QSpinBox* snapCoveBlurRadius_ = nullptr;
    QDoubleSpinBox* snapCoveMagnifierScale_ = nullptr;
    QComboBox* snapCoveArrowStyleCombo_ = nullptr;
    QCheckBox* snapCoveNumberSquare_ = nullptr;

    QWidget* snapCoveCompactFillRow_ = nullptr;
    QWidget* snapCoveCompactShapeRow_ = nullptr;
    QWidget* snapCoveCompactShapeDivider_ = nullptr;
    QVector<QPair<QString, QToolButton*>> snapCoveCompactShapeButtons_;
    QString snapCoveShapeToolId_;
    QStringList snapCoveShapeToolIds_;
    QWidget* snapCoveCompactWidthRow_ = nullptr;
    QWidget* snapCoveCompactColorRow_ = nullptr;
    QWidget* snapCoveCompactOpacityRow_ = nullptr;
    QWidget* snapCoveCompactBar_ = nullptr;
    QToolButton* snapCoveCompactFillToggle_ = nullptr;
    QLabel* snapCoveCompactWidthIcon_ = nullptr;
    QSpinBox* snapCoveCompactWidthSpin_ = nullptr;
    QSpinBox* snapCoveCompactOpacitySpin_ = nullptr;
    QToolButton* snapCoveCompactColorCurrent_ = nullptr;
    QVector<QToolButton*> snapCoveCompactColorSwatches_;
    QVector<QColor> snapCoveCompactSwatchColors_;
    QLabel* snapCoveCompactOpacityIcon_ = nullptr;

    QWidget* snapCoveCompactMosaicRow_ = nullptr;
    QToolButton* snapCoveCompactMosaicModeButton_ = nullptr;
    QSpinBox* snapCoveCompactMosaicSpin_ = nullptr;
    QString snapCovePixelateToolId_;

    QWidget* snapCoveCompactMagnifierRow_ = nullptr;
    QLabel* snapCoveCompactMagnifierIcon_ = nullptr;
    QDoubleSpinBox* snapCoveCompactMagnifierSpin_ = nullptr;

    QSpinBox* snapCoveCornerRadius_ = nullptr;
    QComboBox* snapCoveStrokeStyleCombo_ = nullptr;
    QWidget* snapCoveCompactStrokeStyleRow_ = nullptr;
    QWidget* snapCoveCompactCornerRadiusRow_ = nullptr;
    QToolButton* snapCoveCompactCornerRadiusButton_ = nullptr;
    QToolButton* snapCoveCompactCornerRadiusChevron_ = nullptr;
    QSpinBox* snapCoveCompactCornerRadiusSpin_ = nullptr;
};

}
