// @Author      ：幸运锦鲤
// @Time        : 2026-12-05
// @version     : C++
// @Update time : 2026-12-23
// @Description : OCR 字符、行与结果数据结构

#pragma once

#include <QJsonObject>
#include <QRectF>
#include <QSize>
#include <QString>
#include <QVector>

namespace snapcove
{

struct SnapCoveOcrChar
{
    QRectF box;
    QString text;
    float confidence = 0.0F;
};

struct SnapCoveOcrLine
{
    QRectF box;
    QString text;
    float confidence = 0.0F;
    QVector<SnapCoveOcrChar> chars;
};

struct SnapCoveOcrResult
{
    QSize sourceSize;
    QVector<SnapCoveOcrLine> lines;
    bool inverted = false;

    bool isEmpty() const;
    QString fullText() const;

    QJsonObject toJson() const;
    QString toJsonString() const;
    static SnapCoveOcrResult fromJson(const QJsonObject& object, bool* ok = nullptr);
    static SnapCoveOcrResult fromJsonString(const QString& json, bool* ok = nullptr);
};

void snapCoveOcrSortReadingOrder(SnapCoveOcrResult* result);

}
