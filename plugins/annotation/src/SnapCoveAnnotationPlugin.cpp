// @Author      ：幸运锦鲤
// @Time        : 2026-11-12
// @version     : C++
// @Update time : 2026-12-23
// @Description : 标注插件入口与插件生命周期实现

#include <snapcove/SnapCoveAnnotationPlugin.h>

#include <snapcove/SnapCoveAnnotationRegistryInterface.h>
#include <snapcove/SnapCoveAnnotationTools.h>
#include <snapcove/SnapCoveConfigServiceInterface.h>
#include <snapcove/SnapCoveLoggerInterface.h>
#include <snapcove/SnapCovePluginContext.h>
#include <snapcove/SnapCoveStaticPluginRegistry.h>

namespace snapcove
{

SnapCoveAnnotationPlugin::SnapCoveAnnotationPlugin() = default;

SnapCoveAnnotationPlugin::~SnapCoveAnnotationPlugin() = default;

SnapCovePluginManifest SnapCoveAnnotationPlugin::staticManifest()
{
    SnapCovePluginManifest manifest;
    manifest.id = QStringLiteral("com.snapcove.annotation");
    manifest.name = QStringLiteral("SnapCove Annotation");
    manifest.version = QStringLiteral("1.0.0");
    manifest.apiVersion = SNAPCOVE_PLUGIN_API_VERSION;
    manifest.minAppVersion = QStringLiteral("0.1.0");
    manifest.capabilities = {QStringLiteral("annotation")};
    return manifest;
}

bool SnapCoveAnnotationPlugin::initialize(SnapCovePluginContext* context, QString* error)
{
    if (!context)
    {
        if (error)
        {
            *error = QStringLiteral("插件上下文为空");
        }
        return false;
    }

    snapCoveContext_ = context;
    snapCoveLogger_ = context->logger();
    snapCoveConfig_ = context->config();
    snapCoveAnnotations_ = context->annotations();
    if (!snapCoveLogger_ || !snapCoveConfig_ || !snapCoveAnnotations_)
    {
        if (error)
        {
            *error = QStringLiteral("标注插件缺少必需服务");
        }
        return false;
    }

    QString registrationError;
    if (!snapCoveRegisterConfig(&registrationError))
    {
        if (error)
        {
            *error = registrationError;
        }
        return false;
    }
    if (!snapCoveRegisterBuiltinAnnotationTools(snapCoveAnnotations_, context->configKey(QString()),
                                                &registrationError))
    {
        if (error)
        {
            *error = registrationError;
        }
        return false;
    }

    snapCoveLogger_->info(QStringLiteral("标注插件初始化完成"));
    return true;
}

bool SnapCoveAnnotationPlugin::start(QString* error)
{
    Q_UNUSED(error)
    snapCoveStarted_ = true;
    return true;
}

bool SnapCoveAnnotationPlugin::stop(QString* error)
{
    Q_UNUSED(error)
    snapCoveStarted_ = false;
    return true;
}

void SnapCoveAnnotationPlugin::shutdown() noexcept
{
    try
    {
        snapCoveStarted_ = false;
        snapCoveContext_ = nullptr;
        snapCoveLogger_ = nullptr;
        snapCoveConfig_ = nullptr;
        snapCoveAnnotations_ = nullptr;
    }
    catch (...)
    {
    }
}

bool SnapCoveAnnotationPlugin::snapCoveRegisterConfig(QString* error)
{
    if (!snapCoveConfig_ || !snapCoveContext_)
    {
        if (error)
        {
            *error = QStringLiteral("配置服务不可用");
        }
        return false;
    }

    QVector<SnapCoveConfigItemSchema> items;

    SnapCoveConfigItemSchema constrain;
    constrain.key = snapCoveContext_->configKey(QStringLiteral("constrainToCanvas"));
    constrain.type = SnapCoveConfigType::Bool;
    constrain.defaultValue = true;
    constrain.page = QStringLiteral("annotation");
    constrain.group = QStringLiteral("behavior");
    constrain.labelKey = QStringLiteral("annotation.config.constrainToCanvas");
    constrain.descriptionKey = QStringLiteral("annotation.config.constrainToCanvas.description");
    items.append(constrain);

    SnapCoveConfigItemSchema defaultColor;
    defaultColor.key = snapCoveContext_->configKey(QStringLiteral("defaultColor"));
    defaultColor.type = SnapCoveConfigType::Color;
    defaultColor.defaultValue = QStringLiteral("#ffff3b30");
    defaultColor.page = QStringLiteral("annotation");
    defaultColor.group = QStringLiteral("defaults");
    defaultColor.labelKey = QStringLiteral("annotation.config.defaultColor");
    items.append(defaultColor);

    SnapCoveConfigItemSchema defaultWidth;
    defaultWidth.key = snapCoveContext_->configKey(QStringLiteral("defaultLineWidth"));
    defaultWidth.type = SnapCoveConfigType::Int;
    defaultWidth.defaultValue = 3;
    defaultWidth.page = QStringLiteral("annotation");
    defaultWidth.group = QStringLiteral("defaults");
    defaultWidth.labelKey = QStringLiteral("annotation.config.defaultLineWidth");
    defaultWidth.constraints.insert(QStringLiteral("min"), 1);
    defaultWidth.constraints.insert(QStringLiteral("max"), 20);
    items.append(defaultWidth);

    SnapCoveConfigItemSchema defaultFont;
    defaultFont.key = snapCoveContext_->configKey(QStringLiteral("defaultFontSize"));
    defaultFont.type = SnapCoveConfigType::Int;
    defaultFont.defaultValue = 24;
    defaultFont.page = QStringLiteral("annotation");
    defaultFont.group = QStringLiteral("defaults");
    defaultFont.labelKey = QStringLiteral("annotation.config.defaultFontSize");
    defaultFont.constraints.insert(QStringLiteral("min"), 8);
    defaultFont.constraints.insert(QStringLiteral("max"), 72);
    items.append(defaultFont);

    SnapCoveConfigItemSchema mosaicBlock;
    mosaicBlock.key = snapCoveContext_->configKey(QStringLiteral("mosaicBlockSize"));
    mosaicBlock.type = SnapCoveConfigType::Int;
    mosaicBlock.defaultValue = 14;
    mosaicBlock.page = QStringLiteral("annotation");
    mosaicBlock.group = QStringLiteral("defaults");
    mosaicBlock.labelKey = QStringLiteral("annotation.config.mosaicBlockSize");
    mosaicBlock.constraints.insert(QStringLiteral("min"), 4);
    mosaicBlock.constraints.insert(QStringLiteral("max"), 64);
    items.append(mosaicBlock);

    SnapCoveConfigItemSchema blurRadius;
    blurRadius.key = snapCoveContext_->configKey(QStringLiteral("blurRadius"));
    blurRadius.type = SnapCoveConfigType::Int;
    blurRadius.defaultValue = 10;
    blurRadius.page = QStringLiteral("annotation");
    blurRadius.group = QStringLiteral("defaults");
    blurRadius.labelKey = QStringLiteral("annotation.config.blurRadius");
    blurRadius.constraints.insert(QStringLiteral("min"), 2);
    blurRadius.constraints.insert(QStringLiteral("max"), 50);
    items.append(blurRadius);

    for (const SnapCoveAnnotationToolDescriptor& descriptor :
         snapCoveBuiltinAnnotationDescriptors(snapCoveContext_->configKey(QString())))
    {
        if (descriptor.styleConfigKey.isEmpty())
        {
            continue;
        }
        SnapCoveConfigItemSchema style;
        style.key = descriptor.styleConfigKey;
        style.type = SnapCoveConfigType::String;
        style.defaultValue = QStringLiteral("{}");
        style.page = QStringLiteral("annotation");
        style.group = QStringLiteral("styleMemory");
        style.labelKey = QStringLiteral("annotation.config.styleMemory");
        style.widget = QStringLiteral("hidden");
        items.append(style);
    }

    QString registerError;
    if (!snapCoveConfig_->registerSchema(items, &registerError))
    {
        if (error)
        {
            *error = QStringLiteral("标注插件配置 Schema 注册失败: %1").arg(registerError);
        }
        return false;
    }
    return true;
}

}

SNAPCOVE_REGISTER_STATIC_PLUGIN(SnapCoveAnnotationPlugin, snapcove::SnapCoveAnnotationPlugin)
