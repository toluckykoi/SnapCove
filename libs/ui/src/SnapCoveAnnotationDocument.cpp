// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注文档序列化、偏移与加载实现

#include <snapcove/SnapCoveAnnotationDocument.h>

#include <snapcove/SnapCoveAnnotationItem.h>
#include <snapcove/SnapCoveAnnotationRegistryInterface.h>
#include <snapcove/SnapCoveAnnotationScene.h>
#include <snapcove/SnapCoveLog.h>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QUndoStack>

#include <algorithm>

namespace snapcove
{

namespace
{

QUndoStack* findUndoStack(const SnapCoveAnnotationScene* scene)
{
    if (!scene)
    {
        return nullptr;
    }
    return scene->findChild<QUndoStack*>();
}

QJsonObject snapCoveShiftItemJson(QJsonObject object, const QPointF& offset)
{
    if (offset.isNull())
    {
        return object;
    }
    const QJsonValue geometryValue = object.value(QStringLiteral("geometry"));
    if (geometryValue.isArray())
    {
        QJsonArray geometry = geometryValue.toArray();
        if (geometry.size() == 4)
        {
            geometry[0] = geometry.at(0).toDouble() + offset.x();
            geometry[1] = geometry.at(1).toDouble() + offset.y();
            object.insert(QStringLiteral("geometry"), geometry);
        }
    }
    const QJsonValue pointsValue = object.value(QStringLiteral("points"));
    if (pointsValue.isArray())
    {
        QJsonArray points = pointsValue.toArray();
        for (int index = 0; index < points.size(); ++index)
        {
            QJsonArray point = points.at(index).toArray();
            if (point.size() != 2)
            {
                continue;
            }
            point[0] = point.at(0).toDouble() + offset.x();
            point[1] = point.at(1).toDouble() + offset.y();
            points[index] = point;
        }
        object.insert(QStringLiteral("points"), points);
    }
    return object;
}

bool snapCoveLoadedItemIsRenderable(const SnapCoveAnnotationItem& item)
{
    const QString typeId = item.typeId();
    const QRectF geometry = item.geometryRect();
    if (typeId.endsWith(QStringLiteral(".text")) && item.textContent().isEmpty())
    {
        return false;
    }
    if (item.supportsTextEditing() && item.textContent().isEmpty() &&
        typeId.endsWith(QStringLiteral(".watermark")))
    {
        return false;
    }
    if (typeId.endsWith(QStringLiteral(".rect")) || typeId.endsWith(QStringLiteral(".ellipse")) ||
        typeId.endsWith(QStringLiteral(".mosaic")) ||
        typeId.endsWith(QStringLiteral(".autoMosaic")) ||
        typeId.endsWith(QStringLiteral(".blur")) ||
        typeId.endsWith(QStringLiteral(".rectEraser")) ||
        typeId.endsWith(QStringLiteral(".magnifier")) ||
        typeId.endsWith(QStringLiteral(".watermark")) || typeId.endsWith(QStringLiteral(".number")))
    {
        return geometry.width() > 0.0 && geometry.height() > 0.0;
    }
    return geometry.width() > 0.0 || geometry.height() > 0.0;
}

}

bool snapCoveSerializeAnnotationScene(const SnapCoveAnnotationScene& scene, QJsonObject* document,
                                      QString* error)
{
    const QImage& background = scene.backgroundImage();
    if (background.isNull())
    {
        if (document)
        {
            *document = {};
        }
        if (error)
        {
            *error = QStringLiteral("底图为空，无法序列化");
        }
        return false;
    }
    return snapCoveSerializeAnnotationScene(scene, document, error, QRectF(background.rect()));
}

bool snapCoveSerializeAnnotationScene(const SnapCoveAnnotationScene& scene, QJsonObject* document,
                                      QString* error, const QRectF& sourceRect)
{
    if (!document)
    {
        if (error)
        {
            *error = QStringLiteral("输出文档为空");
        }
        return false;
    }
    const QImage& background = scene.backgroundImage();
    if (background.isNull())
    {
        if (error)
        {
            *error = QStringLiteral("底图为空，无法序列化");
        }
        return false;
    }
    const QRect source = sourceRect.toAlignedRect().intersected(background.rect());
    if (source.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("导出区域为空");
        }
        return false;
    }

    QJsonObject canvas;
    canvas.insert(QStringLiteral("width"), source.width());
    canvas.insert(QStringLiteral("height"), source.height());

    const QPointF offset(-source.x(), -source.y());
    QJsonArray items;
    for (SnapCoveAnnotationItem* item : scene.annotationItems())
    {
        if (item)
        {
            items.append(snapCoveShiftItemJson(item->toJson(), offset));
        }
    }

    QJsonObject result;
    result.insert(QStringLiteral("version"), SNAPCOVE_ANNOTATION_DOCUMENT_VERSION);
    result.insert(QStringLiteral("canvas"), canvas);
    result.insert(QStringLiteral("items"), items);
    *document = result;
    return true;
}

bool snapCoveShiftAnnotationDocument(QJsonObject* document, const QPointF& offset,
                                     const QSize& canvasSize)
{
    if (!document)
    {
        return false;
    }
    if (!offset.isNull())
    {
        QJsonArray items = document->value(QStringLiteral("items")).toArray();
        for (int index = 0; index < items.size(); ++index)
        {
            if (items.at(index).isObject())
            {
                items[index] = snapCoveShiftItemJson(items.at(index).toObject(), offset);
            }
        }
        document->insert(QStringLiteral("items"), items);
    }
    if (canvasSize.isValid() && canvasSize.width() > 0 && canvasSize.height() > 0)
    {
        QJsonObject canvas = document->value(QStringLiteral("canvas")).toObject();
        canvas.insert(QStringLiteral("width"), canvasSize.width());
        canvas.insert(QStringLiteral("height"), canvasSize.height());
        document->insert(QStringLiteral("canvas"), canvas);
    }
    return true;
}

bool snapCoveLoadAnnotationScene(SnapCoveAnnotationScene& scene, const QJsonObject& document,
                                 SnapCoveAnnotationRegistryInterface* registry, QString* error)
{
    if (!registry)
    {
        if (error)
        {
            *error = QStringLiteral("标注工具注册表不可用");
        }
        return false;
    }

    const int version = document.value(QStringLiteral("version")).toInt(-1);
    if (version != SNAPCOVE_ANNOTATION_DOCUMENT_VERSION)
    {
        if (error)
        {
            *error = QStringLiteral("不支持的标注文档版本: %1").arg(version);
        }
        return false;
    }

    const QImage& background = scene.backgroundImage();
    const QJsonObject canvas = document.value(QStringLiteral("canvas")).toObject();
    const int canvasWidth = canvas.value(QStringLiteral("width")).toInt();
    const int canvasHeight = canvas.value(QStringLiteral("height")).toInt();
    if (!background.isNull() &&
        (canvasWidth != background.width() || canvasHeight != background.height()))
    {
        if (error)
        {
            *error = QStringLiteral("标注画布 %1x%2 与图片 %3x%4 不一致")
                         .arg(canvasWidth)
                         .arg(canvasHeight)
                         .arg(background.width())
                         .arg(background.height());
        }
        return false;
    }

    const QVector<SnapCoveAnnotationItem*> existing = scene.annotationItems();
    if (!existing.isEmpty())
    {
        if (auto* undoStack = findUndoStack(&scene))
        {
            undoStack->clear();
        }
        for (SnapCoveAnnotationItem* item : existing)
        {
            scene.removeAnnotationItem(item);
            delete item;
        }
    }

    const QJsonArray items = document.value(QStringLiteral("items")).toArray();
    int skipped = 0;
    for (const QJsonValue& value : items)
    {
        const QJsonObject object = value.toObject();
        const QString typeId = object.value(QStringLiteral("type")).toString();
        if (typeId.isEmpty())
        {
            ++skipped;
            continue;
        }
        std::unique_ptr<SnapCoveAnnotationToolInterface> tool = registry->createTool(typeId);
        if (!tool)
        {
            SNAPCOVE_LOG_WARN(logcategory::Ui, QStringLiteral("跳过未知标注类型: %1").arg(typeId));
            ++skipped;
            continue;
        }
        std::unique_ptr<SnapCoveAnnotationItem> item = tool->createItemFromJson(object);
        if (!item || !snapCoveLoadedItemIsRenderable(*item))
        {
            ++skipped;
            continue;
        }
        scene.addAnnotationItem(item.release());
    }

    if (skipped > 0)
    {
        SNAPCOVE_LOG_WARN(logcategory::Ui,
                          QStringLiteral("标注载入时跳过 %1 个未知/无效图元").arg(skipped));
    }
    return true;
}

QString snapCoveAnnotationSidecarPath(const QString& imagePath)
{
    if (imagePath.isEmpty())
    {
        return {};
    }
    return imagePath + QStringLiteral(".snapcove.json");
}

bool snapCoveWriteAnnotationSidecar(const QString& imagePath, const QJsonObject& document,
                                    QString* error)
{
    const QString path = snapCoveAnnotationSidecarPath(imagePath);
    if (path.isEmpty())
    {
        if (error)
        {
            *error = QStringLiteral("图片路径为空，无法写入标注");
        }
        return false;
    }

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
    {
        if (error)
        {
            *error = QStringLiteral("无法写入标注文件: %1").arg(file.errorString());
        }
        return false;
    }
    const QByteArray payload = QJsonDocument(document).toJson(QJsonDocument::Indented);
    if (file.write(payload) != payload.size())
    {
        if (error)
        {
            *error = QStringLiteral("写入标注文件失败: %1").arg(file.errorString());
        }
        return false;
    }
    if (!file.commit())
    {
        if (error)
        {
            *error = QStringLiteral("提交标注文件失败: %1").arg(file.errorString());
        }
        return false;
    }
    return true;
}

bool snapCoveReadAnnotationSidecar(const QString& imagePath, QJsonObject* document, bool* found,
                                   QString* error)
{
    if (found)
    {
        *found = false;
    }
    const QString path = snapCoveAnnotationSidecarPath(imagePath);
    if (path.isEmpty() || !QFile::exists(path))
    {
        return true;
    }

    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
    {
        if (error)
        {
            *error = QStringLiteral("无法读取标注文件: %1").arg(file.errorString());
        }
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument parsed = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !parsed.isObject())
    {
        if (error)
        {
            *error = QStringLiteral("标注文件格式错误: %1").arg(parseError.errorString());
        }
        return false;
    }
    if (document)
    {
        *document = parsed.object();
    }
    if (found)
    {
        *found = true;
    }
    return true;
}

}
