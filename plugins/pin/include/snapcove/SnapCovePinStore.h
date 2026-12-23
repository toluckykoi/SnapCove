// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 贴图数据存储

#pragma once

#include <QImage>
#include <QRect>
#include <QString>
#include <QVector>

namespace snapcove
{

struct SnapCovePinRecord
{
    QString id;
    QString groupId = QStringLiteral("default");
    QRect geometryDip;
    qreal opacity = 1.0;
    int rotation = 0;
    bool flipHorizontal = false;
    bool flipVertical = false;
    bool locked = false;
    bool mouseThrough = false;
    bool alwaysOnTop = true;
    bool visible = true;
    bool keepRatio = true;
    QString imageFile;
    QString displayFile;
    QString annotationJson;
    QString ocrJson;
    qint64 createdAtMs = 0;

    QString kind = QStringLiteral("image");
    QString title;
    QString sourceText;
    QString filePath;
    QString animationPath;

    bool grayscale = false;
    bool invert = false;
    int brightness = 0;

    qint64 closedAtMs = 0;
};

struct SnapCovePinDocument
{
    int version = 1;
    QString activeGroupId;
    QVector<SnapCovePinRecord> pins;
    QVector<SnapCovePinRecord> closed;
};

class SnapCovePinStore
{
  public:
    explicit SnapCovePinStore(QString dataDir);

    QString dataDir() const;
    QString imagesDir() const;
    QString absoluteImagePath(const QString& relativeFile) const;
    QString relativeImagePath(const QString& absoluteFile) const;

    bool load(SnapCovePinDocument* document, QString* error) const;
    bool save(const SnapCovePinDocument& document, QString* error) const;

    static QString newId();
    static QString defaultGroupId();

  private:
    QString snapCoveDataDir_;
};

}
