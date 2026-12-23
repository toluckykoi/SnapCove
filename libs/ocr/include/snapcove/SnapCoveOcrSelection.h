// @Author      ：幸运锦鲤
// @Time        : 2026-12-05
// @version     : C++
// @Update time : 2026-12-23
// @Description : OCR 字符选取、范围查询与文本提取

#pragma once

#include <snapcove/SnapCoveOcrTypes.h>

#include <QPointF>
#include <QRectF>
#include <QString>
#include <QVector>

namespace snapcove
{

struct SnapCoveOcrCharRef
{
    int line = -1;
    int character = -1;
    QRectF box;
    QString text;
};

QVector<SnapCoveOcrCharRef> snapCoveOcrCharsInRect(const SnapCoveOcrResult& result,
                                                   const QRectF& rect);
QVector<SnapCoveOcrCharRef> snapCoveOcrCharsInRange(const SnapCoveOcrResult& result,
                                                    const QPointF& anchorPoint,
                                                    const QPointF& focusPoint);
QVector<SnapCoveOcrCharRef> snapCoveOcrWordAt(const SnapCoveOcrResult& result,
                                              const QPointF& point);
QString snapCoveOcrTextForChars(const SnapCoveOcrResult& result,
                                const QVector<SnapCoveOcrCharRef>& chars);
bool snapCoveOcrContainsTextAt(const SnapCoveOcrResult& result, const QPointF& point);

}
