// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 主题服务

#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

class QApplication;
class QProcess;

namespace snapcove
{

class SnapCoveThemeService final : public QObject
{
    Q_OBJECT

  public:
    explicit SnapCoveThemeService(QApplication* application, QObject* parent = nullptr);
    ~SnapCoveThemeService() override;

    void applyMode(const QString& mode);
    QString mode() const;

    bool isDark() const;

    static QStringList supportedModes();
    static bool isDarkSystemTheme();

  signals:
    void snapCoveDarkChanged(bool dark);

  private:
    void snapCoveApply(bool dark);
    void snapCoveStartSystemThemeMonitor();

    QApplication* snapCoveApplication_ = nullptr;
    QProcess* snapCoveThemeMonitor_ = nullptr;
    QString snapCoveMode_ = QStringLiteral("system");
    bool snapCoveDark_ = false;
    bool snapCoveDarkApplied_ = false;
};

}
