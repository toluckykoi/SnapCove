// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注文档序列化、偏移与加载

#pragma once

#include <QJsonObject>
#include <QPointF>
#include <QRectF>
#include <QSize>
#include <QString>

namespace snapcove
{

class SnapCoveAnnotationRegistryInterface;
class SnapCoveAnnotationScene;

constexpr int SNAPCOVE_ANNOTATION_DOCUMENT_VERSION = 1;

bool snapCoveSerializeAnnotationScene(const SnapCoveAnnotationScene& scene, QJsonObject* document,
                                      QString* error);

bool snapCoveSerializeAnnotationScene(const SnapCoveAnnotationScene& scene, QJsonObject* document,
                                      QString* error, const QRectF& sourceRect);

bool snapCoveShiftAnnotationDocument(QJsonObject* document, const QPointF& offset,
                                     const QSize& canvasSize = QSize());

bool snapCoveLoadAnnotationScene(SnapCoveAnnotationScene& scene, const QJsonObject& document,
                                 SnapCoveAnnotationRegistryInterface* registry, QString* error);

QString snapCoveAnnotationSidecarPath(const QString& imagePath);

bool snapCoveWriteAnnotationSidecar(const QString& imagePath, const QJsonObject& document,
                                    QString* error);

bool snapCoveReadAnnotationSidecar(const QString& imagePath, QJsonObject* document, bool* found,
                                   QString* error);

}
