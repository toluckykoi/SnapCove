// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 形状、箭头、折线、画笔、文字、马赛克等标注工具

#pragma once

#include <snapcove/SnapCoveAnnotationRegistryInterface.h>
#include <snapcove/SnapCoveArrowAnnotationItem.h>
#include <snapcove/SnapCoveMagnifierAnnotationItem.h>
#include <snapcove/SnapCoveNumberAnnotationItem.h>
#include <snapcove/SnapCovePathPixelateAnnotationItem.h>
#include <snapcove/SnapCovePixelateAnnotationItem.h>
#include <snapcove/SnapCovePolylineAnnotationItem.h>
#include <snapcove/SnapCoveShapeAnnotationItem.h>
#include <snapcove/SnapCoveStrokeAnnotationItem.h>
#include <snapcove/SnapCoveTextAnnotationItem.h>
#include <snapcove/SnapCoveWatermarkAnnotationItem.h>

#include <QVector>

namespace snapcove
{

class SnapCoveShapeTool final : public SnapCoveAnnotationToolInterface
{
  public:
    SnapCoveShapeTool(SnapCoveAnnotationToolDescriptor descriptor,
                      SnapCoveShapeAnnotationItem::Shape shape,
                      SnapCoveAnnotationStyle defaultStyle);

    SnapCoveAnnotationToolDescriptor descriptor() const override;
    SnapCoveAnnotationStyle defaultStyle() const override;
    std::unique_ptr<SnapCoveAnnotationItem>
    createItem(const SnapCoveAnnotationStyle& style) override;
    std::unique_ptr<SnapCoveAnnotationItem> createItemFromJson(const QJsonObject& object) override;
    void updateItemGeometry(SnapCoveAnnotationItem& item, const QPointF& start,
                            const QPointF& current) override;

  private:
    SnapCoveAnnotationToolDescriptor snapCoveDescriptor_;
    SnapCoveShapeAnnotationItem::Shape snapCoveShape_;
    SnapCoveAnnotationStyle snapCoveDefaultStyle_;
};

class SnapCoveArrowTool final : public SnapCoveAnnotationToolInterface
{
  public:
    SnapCoveArrowTool(SnapCoveAnnotationToolDescriptor descriptor, QString typeId,
                      SnapCoveAnnotationStyle defaultStyle);

    SnapCoveAnnotationToolDescriptor descriptor() const override;
    SnapCoveAnnotationStyle defaultStyle() const override;
    std::unique_ptr<SnapCoveAnnotationItem>
    createItem(const SnapCoveAnnotationStyle& style) override;
    std::unique_ptr<SnapCoveAnnotationItem> createItemFromJson(const QJsonObject& object) override;
    void updateItemGeometry(SnapCoveAnnotationItem& item, const QPointF& start,
                            const QPointF& current) override;

  private:
    SnapCoveAnnotationToolDescriptor snapCoveDescriptor_;
    QString snapCoveTypeId_;
    SnapCoveAnnotationStyle snapCoveDefaultStyle_;
};

class SnapCovePolylineTool final : public SnapCoveAnnotationToolInterface
{
  public:
    SnapCovePolylineTool(SnapCoveAnnotationToolDescriptor descriptor,
                         SnapCoveAnnotationStyle defaultStyle);

    SnapCoveAnnotationToolDescriptor descriptor() const override;
    SnapCoveAnnotationStyle defaultStyle() const override;
    std::unique_ptr<SnapCoveAnnotationItem>
    createItem(const SnapCoveAnnotationStyle& style) override;
    std::unique_ptr<SnapCoveAnnotationItem> createItemFromJson(const QJsonObject& object) override;
    void updateItemGeometry(SnapCoveAnnotationItem& item, const QPointF& start,
                            const QPointF& current) override;
    void appendPoint(SnapCoveAnnotationItem& item, const QPointF& point) override;
    void setPreviewPoint(SnapCoveAnnotationItem& item, const QPointF& point) override;

  private:
    SnapCoveAnnotationToolDescriptor snapCoveDescriptor_;
    SnapCoveAnnotationStyle snapCoveDefaultStyle_;
};

class SnapCoveStrokeTool final : public SnapCoveAnnotationToolInterface
{
  public:
    SnapCoveStrokeTool(SnapCoveAnnotationToolDescriptor descriptor,
                       SnapCoveStrokeAnnotationItem::Mode mode,
                       SnapCoveAnnotationStyle defaultStyle);

    SnapCoveAnnotationToolDescriptor descriptor() const override;
    SnapCoveAnnotationStyle defaultStyle() const override;
    std::unique_ptr<SnapCoveAnnotationItem>
    createItem(const SnapCoveAnnotationStyle& style) override;
    std::unique_ptr<SnapCoveAnnotationItem> createItemFromJson(const QJsonObject& object) override;
    void updateItemGeometry(SnapCoveAnnotationItem& item, const QPointF& start,
                            const QPointF& current) override;
    void appendPoint(SnapCoveAnnotationItem& item, const QPointF& point) override;

  private:
    SnapCoveAnnotationToolDescriptor snapCoveDescriptor_;
    SnapCoveStrokeAnnotationItem::Mode snapCoveMode_;
    SnapCoveAnnotationStyle snapCoveDefaultStyle_;
};

class SnapCoveTextTool final : public SnapCoveAnnotationToolInterface
{
  public:
    SnapCoveTextTool(SnapCoveAnnotationToolDescriptor descriptor,
                     SnapCoveAnnotationStyle defaultStyle);

    SnapCoveAnnotationToolDescriptor descriptor() const override;
    SnapCoveAnnotationStyle defaultStyle() const override;
    std::unique_ptr<SnapCoveAnnotationItem>
    createItem(const SnapCoveAnnotationStyle& style) override;
    std::unique_ptr<SnapCoveAnnotationItem> createItemFromJson(const QJsonObject& object) override;
    void updateItemGeometry(SnapCoveAnnotationItem& item, const QPointF& start,
                            const QPointF& current) override;

  private:
    SnapCoveAnnotationToolDescriptor snapCoveDescriptor_;
    SnapCoveAnnotationStyle snapCoveDefaultStyle_;
};

class SnapCovePixelateTool final : public SnapCoveAnnotationToolInterface
{
  public:
    SnapCovePixelateTool(SnapCoveAnnotationToolDescriptor descriptor,
                         SnapCovePixelateAnnotationItem::Mode mode,
                         SnapCoveAnnotationStyle defaultStyle);

    SnapCoveAnnotationToolDescriptor descriptor() const override;
    SnapCoveAnnotationStyle defaultStyle() const override;
    std::unique_ptr<SnapCoveAnnotationItem>
    createItem(const SnapCoveAnnotationStyle& style) override;
    std::unique_ptr<SnapCoveAnnotationItem> createItemFromJson(const QJsonObject& object) override;
    void updateItemGeometry(SnapCoveAnnotationItem& item, const QPointF& start,
                            const QPointF& current) override;

  private:
    SnapCoveAnnotationToolDescriptor snapCoveDescriptor_;
    SnapCovePixelateAnnotationItem::Mode snapCoveMode_;
    SnapCoveAnnotationStyle snapCoveDefaultStyle_;
};

class SnapCovePathPixelateTool final : public SnapCoveAnnotationToolInterface
{
  public:
    SnapCovePathPixelateTool(SnapCoveAnnotationToolDescriptor descriptor,
                             SnapCovePathPixelateAnnotationItem::Mode mode,
                             SnapCoveAnnotationStyle defaultStyle);

    SnapCoveAnnotationToolDescriptor descriptor() const override;
    SnapCoveAnnotationStyle defaultStyle() const override;
    std::unique_ptr<SnapCoveAnnotationItem>
    createItem(const SnapCoveAnnotationStyle& style) override;
    std::unique_ptr<SnapCoveAnnotationItem> createItemFromJson(const QJsonObject& object) override;
    void updateItemGeometry(SnapCoveAnnotationItem& item, const QPointF& start,
                            const QPointF& current) override;
    void appendPoint(SnapCoveAnnotationItem& item, const QPointF& point) override;

  private:
    SnapCoveAnnotationToolDescriptor snapCoveDescriptor_;
    SnapCovePathPixelateAnnotationItem::Mode snapCoveMode_;
    SnapCoveAnnotationStyle snapCoveDefaultStyle_;
};

class SnapCoveMagnifierTool final : public SnapCoveAnnotationToolInterface
{
  public:
    SnapCoveMagnifierTool(SnapCoveAnnotationToolDescriptor descriptor,
                          SnapCoveAnnotationStyle defaultStyle);

    SnapCoveAnnotationToolDescriptor descriptor() const override;
    SnapCoveAnnotationStyle defaultStyle() const override;
    std::unique_ptr<SnapCoveAnnotationItem>
    createItem(const SnapCoveAnnotationStyle& style) override;
    std::unique_ptr<SnapCoveAnnotationItem> createItemFromJson(const QJsonObject& object) override;
    void updateItemGeometry(SnapCoveAnnotationItem& item, const QPointF& start,
                            const QPointF& current) override;

  private:
    SnapCoveAnnotationToolDescriptor snapCoveDescriptor_;
    SnapCoveAnnotationStyle snapCoveDefaultStyle_;
};

class SnapCoveWatermarkTool final : public SnapCoveAnnotationToolInterface
{
  public:
    SnapCoveWatermarkTool(SnapCoveAnnotationToolDescriptor descriptor,
                          SnapCoveAnnotationStyle defaultStyle);

    SnapCoveAnnotationToolDescriptor descriptor() const override;
    SnapCoveAnnotationStyle defaultStyle() const override;
    std::unique_ptr<SnapCoveAnnotationItem>
    createItem(const SnapCoveAnnotationStyle& style) override;
    std::unique_ptr<SnapCoveAnnotationItem> createItemFromJson(const QJsonObject& object) override;
    void updateItemGeometry(SnapCoveAnnotationItem& item, const QPointF& start,
                            const QPointF& current) override;

  private:
    SnapCoveAnnotationToolDescriptor snapCoveDescriptor_;
    SnapCoveAnnotationStyle snapCoveDefaultStyle_;
};

class SnapCoveNumberTool final : public SnapCoveAnnotationToolInterface
{
  public:
    SnapCoveNumberTool(SnapCoveAnnotationToolDescriptor descriptor,
                       SnapCoveAnnotationStyle defaultStyle);

    SnapCoveAnnotationToolDescriptor descriptor() const override;
    SnapCoveAnnotationStyle defaultStyle() const override;
    std::unique_ptr<SnapCoveAnnotationItem>
    createItem(const SnapCoveAnnotationStyle& style) override;
    std::unique_ptr<SnapCoveAnnotationItem> createItemFromJson(const QJsonObject& object) override;
    void updateItemGeometry(SnapCoveAnnotationItem& item, const QPointF& start,
                            const QPointF& current) override;
    void setItemSequence(SnapCoveAnnotationItem& item, int sequence) override;

  private:
    SnapCoveAnnotationToolDescriptor snapCoveDescriptor_;
    SnapCoveAnnotationStyle snapCoveDefaultStyle_;
};

class SnapCoveEraserTool final : public SnapCoveAnnotationToolInterface
{
  public:
    explicit SnapCoveEraserTool(SnapCoveAnnotationToolDescriptor descriptor);

    SnapCoveAnnotationToolDescriptor descriptor() const override;
    SnapCoveAnnotationStyle defaultStyle() const override;
    std::unique_ptr<SnapCoveAnnotationItem>
    createItem(const SnapCoveAnnotationStyle& style) override;
    std::unique_ptr<SnapCoveAnnotationItem> createItemFromJson(const QJsonObject& object) override;
    void updateItemGeometry(SnapCoveAnnotationItem& item, const QPointF& start,
                            const QPointF& current) override;

  private:
    SnapCoveAnnotationToolDescriptor snapCoveDescriptor_;
};

QVector<SnapCoveAnnotationToolDescriptor>
snapCoveBuiltinAnnotationDescriptors(const QString& styleKeyPrefix);

bool snapCoveRegisterBuiltinAnnotationTools(SnapCoveAnnotationRegistryInterface* registry,
                                            const QString& styleKeyPrefix, QString* error);

}
