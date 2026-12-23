// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 贴图数据存储实现

#include <snapcove/SnapCovePinStore.h>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QSet>
#include <QUuid>

#include <utility>

namespace snapcove
{

namespace
{

QJsonObject snapCoveRecordToJson(const SnapCovePinRecord& record)
{
    QJsonObject object;
    object.insert(QStringLiteral("id"), record.id);
    object.insert(QStringLiteral("groupId"), record.groupId);
    object.insert(QStringLiteral("x"), record.geometryDip.x());
    object.insert(QStringLiteral("y"), record.geometryDip.y());
    object.insert(QStringLiteral("width"), record.geometryDip.width());
    object.insert(QStringLiteral("height"), record.geometryDip.height());
    object.insert(QStringLiteral("opacity"), record.opacity);
    object.insert(QStringLiteral("rotation"), record.rotation);
    object.insert(QStringLiteral("flipHorizontal"), record.flipHorizontal);
    object.insert(QStringLiteral("flipVertical"), record.flipVertical);
    object.insert(QStringLiteral("locked"), record.locked);
    object.insert(QStringLiteral("mouseThrough"), record.mouseThrough);
    object.insert(QStringLiteral("alwaysOnTop"), record.alwaysOnTop);
    object.insert(QStringLiteral("visible"), record.visible);
    object.insert(QStringLiteral("keepRatio"), record.keepRatio);
    object.insert(QStringLiteral("imageFile"), record.imageFile);
    object.insert(QStringLiteral("displayFile"), record.displayFile);
    object.insert(QStringLiteral("annotationJson"), record.annotationJson);
    object.insert(QStringLiteral("ocrJson"), record.ocrJson);
    object.insert(QStringLiteral("createdAtMs"), record.createdAtMs);
    object.insert(QStringLiteral("kind"),
                  record.kind.isEmpty() ? QStringLiteral("image") : record.kind);
    object.insert(QStringLiteral("title"), record.title);
    object.insert(QStringLiteral("sourceText"), record.sourceText);
    object.insert(QStringLiteral("filePath"), record.filePath);
    object.insert(QStringLiteral("animationPath"), record.animationPath);
    object.insert(QStringLiteral("grayscale"), record.grayscale);
    object.insert(QStringLiteral("invert"), record.invert);
    object.insert(QStringLiteral("brightness"), record.brightness);
    object.insert(QStringLiteral("closedAtMs"), record.closedAtMs);
    return object;
}

SnapCovePinRecord snapCoveRecordFromJson(const QJsonObject& object)
{
    SnapCovePinRecord record;
    record.id = object.value(QStringLiteral("id")).toString();
    record.groupId = object.value(QStringLiteral("groupId")).toString(QStringLiteral("default"));
    if (record.groupId.isEmpty())
    {
        record.groupId = QStringLiteral("default");
    }
    record.geometryDip =
        QRect(object.value(QStringLiteral("x")).toInt(), object.value(QStringLiteral("y")).toInt(),
              object.value(QStringLiteral("width")).toInt(),
              object.value(QStringLiteral("height")).toInt());
    record.opacity = object.value(QStringLiteral("opacity")).toDouble(1.0);
    record.rotation = object.value(QStringLiteral("rotation")).toInt(0);
    record.flipHorizontal = object.value(QStringLiteral("flipHorizontal")).toBool(false);
    record.flipVertical = object.value(QStringLiteral("flipVertical")).toBool(false);
    record.locked = object.value(QStringLiteral("locked")).toBool(false);
    record.mouseThrough = object.value(QStringLiteral("mouseThrough")).toBool(false);
    record.alwaysOnTop = object.value(QStringLiteral("alwaysOnTop")).toBool(true);
    record.visible = object.value(QStringLiteral("visible")).toBool(true);
    record.keepRatio = object.value(QStringLiteral("keepRatio")).toBool(true);
    record.imageFile = object.value(QStringLiteral("imageFile")).toString();
    record.displayFile = object.value(QStringLiteral("displayFile")).toString();
    record.annotationJson = object.value(QStringLiteral("annotationJson")).toString();
    record.ocrJson = object.value(QStringLiteral("ocrJson")).toString();
    record.createdAtMs =
        static_cast<qint64>(object.value(QStringLiteral("createdAtMs")).toDouble(0.0));
    record.kind = object.value(QStringLiteral("kind")).toString();
    if (record.kind.isEmpty())
    {
        record.kind = QStringLiteral("image");
    }
    record.title = object.value(QStringLiteral("title")).toString();
    record.sourceText = object.value(QStringLiteral("sourceText")).toString();
    record.filePath = object.value(QStringLiteral("filePath")).toString();
    record.animationPath = object.value(QStringLiteral("animationPath")).toString();
    record.grayscale = object.value(QStringLiteral("grayscale")).toBool(false);
    record.invert = object.value(QStringLiteral("invert")).toBool(false);
    record.brightness = object.value(QStringLiteral("brightness")).toInt(0);
    record.closedAtMs =
        static_cast<qint64>(object.value(QStringLiteral("closedAtMs")).toDouble(0.0));
    return record;
}

}

SnapCovePinStore::SnapCovePinStore(QString dataDir) : snapCoveDataDir_(std::move(dataDir)) {}

QString SnapCovePinStore::dataDir() const
{
    return snapCoveDataDir_;
}

QString SnapCovePinStore::imagesDir() const
{
    return QDir(snapCoveDataDir_).filePath(QStringLiteral("images"));
}

QString SnapCovePinStore::absoluteImagePath(const QString& relativeFile) const
{
    if (relativeFile.isEmpty())
    {
        return {};
    }
    const QString fileName = QFileInfo(relativeFile).fileName();
    return QDir(imagesDir()).filePath(fileName);
}

QString SnapCovePinStore::relativeImagePath(const QString& absoluteFile) const
{
    return QFileInfo(absoluteFile).fileName();
}

bool SnapCovePinStore::load(SnapCovePinDocument* document, QString* error) const
{
    if (!document)
    {
        if (error)
        {
            *error = QStringLiteral("输出参数为空");
        }
        return false;
    }
    *document = SnapCovePinDocument{};

    const QString path = QDir(snapCoveDataDir_).filePath(QStringLiteral("pins.json"));
    QFile file(path);
    if (!file.exists())
    {
        return true;
    }
    bool loadFailed = false;
    QString failureReason;
    if (!file.open(QIODevice::ReadOnly))
    {
        failureReason = QStringLiteral("无法读取贴图状态: %1").arg(file.errorString());
        loadFailed = true;
    }

    QJsonParseError parseError;
    QJsonDocument json;
    if (!loadFailed)
    {
        json = QJsonDocument::fromJson(file.readAll(), &parseError);
        if (parseError.error != QJsonParseError::NoError || !json.isObject())
        {
            failureReason =
                QStringLiteral("贴图状态 JSON 解析失败: %1").arg(parseError.errorString());
            loadFailed = true;
        }
    }

    if (loadFailed)
    {
        const QString backupPath =
            QStringLiteral("%1.bad-%2")
                .arg(path,
                     QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz")));
        file.close();
        if (QFile::rename(path, backupPath))
        {
            failureReason += QStringLiteral("；原文件已备份为 %1").arg(backupPath);
        }
        if (error)
        {
            *error = failureReason;
        }
        return false;
    }

    const QJsonObject root = json.object();
    document->version = root.value(QStringLiteral("version")).toInt(1);
    document->activeGroupId = root.value(QStringLiteral("activeGroupId")).toString();

    const auto readArray = [](const QJsonArray& array)
    {
        QVector<SnapCovePinRecord> records;
        records.reserve(array.size());
        QSet<QString> seenIds;
        for (const QJsonValue& value : array)
        {
            if (!value.isObject())
            {
                continue;
            }
            const SnapCovePinRecord record = snapCoveRecordFromJson(value.toObject());
            if (!record.id.isEmpty() && !seenIds.contains(record.id))
            {
                seenIds.insert(record.id);
                records.append(record);
            }
        }
        return records;
    };
    document->pins = readArray(root.value(QStringLiteral("pins")).toArray());
    document->closed = readArray(root.value(QStringLiteral("closed")).toArray());
    return true;
}

bool SnapCovePinStore::save(const SnapCovePinDocument& document, QString* error) const
{
    if (!QDir().mkpath(snapCoveDataDir_))
    {
        if (error)
        {
            *error = QStringLiteral("无法创建贴图数据目录: %1").arg(snapCoveDataDir_);
        }
        return false;
    }

    QJsonArray pins;
    for (const SnapCovePinRecord& record : document.pins)
    {
        pins.append(snapCoveRecordToJson(record));
    }
    QJsonArray closed;
    for (const SnapCovePinRecord& record : document.closed)
    {
        closed.append(snapCoveRecordToJson(record));
    }

    QJsonObject root;
    root.insert(QStringLiteral("version"), document.version);
    root.insert(QStringLiteral("activeGroupId"), document.activeGroupId);
    root.insert(QStringLiteral("pins"), pins);
    root.insert(QStringLiteral("closed"), closed);

    QSaveFile file(QDir(snapCoveDataDir_).filePath(QStringLiteral("pins.json")));
    if (!file.open(QIODevice::WriteOnly))
    {
        if (error)
        {
            *error = QStringLiteral("无法写入贴图状态: %1").arg(file.errorString());
        }
        return false;
    }
    const QByteArray payload = QJsonDocument(root).toJson(QJsonDocument::Indented);
    if (file.write(payload) != payload.size() || !file.commit())
    {
        file.cancelWriting();
        if (error)
        {
            *error = QStringLiteral("保存贴图状态失败: %1").arg(file.errorString());
        }
        return false;
    }
    return true;
}

QString SnapCovePinStore::newId()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}

QString SnapCovePinStore::defaultGroupId()
{
    return QStringLiteral("default");
}

}
