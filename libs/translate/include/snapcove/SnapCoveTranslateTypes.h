// @Author      ：幸运锦鲤
// @Time        : 2026-12-20
// @version     : C++
// @Update time : 2026-12-23
// @Description : 翻译提供方、类型与语言定义

#pragma once

#include <QImage>
#include <QMetaType>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QVector>

namespace snapcove
{

namespace translateconfig
{

inline constexpr char Provider[] = "snapcove.translate.provider";
inline constexpr char TextProvider[] = "snapcove.translate.textProvider";
inline constexpr char ScreenshotMode[] = "snapcove.translate.screenshotMode";
inline constexpr char SourceLanguage[] = "snapcove.translate.sourceLanguage";
inline constexpr char TargetLanguage[] = "snapcove.translate.targetLanguage";
inline constexpr char Scene[] = "snapcove.translate.scene";
inline constexpr char AutoTranslate[] = "snapcove.translate.autoTranslate";
inline constexpr char TimeoutSeconds[] = "snapcove.translate.timeoutSeconds";

inline constexpr char YoudaoBaseUrl[] = "snapcove.translate.youdao.baseUrl";
inline constexpr char YoudaoAppKey[] = "snapcove.translate.youdao.appKey";
inline constexpr char YoudaoAppSecret[] = "snapcove.translate.youdao.appSecret";

inline constexpr char BaiduBaseUrl[] = "snapcove.translate.baidu.baseUrl";
inline constexpr char BaiduAppId[] = "snapcove.translate.baidu.appId";
inline constexpr char BaiduAppSecret[] = "snapcove.translate.baidu.appSecret";

inline constexpr char CloudBaseUrl[] = "snapcove.translate.cloud.baseUrl";
inline constexpr char CloudProvider[] = "snapcove.translate.cloud.provider";
inline constexpr char CloudEmail[] = "snapcove.translate.cloud.email";
inline constexpr char CloudPassword[] = "snapcove.translate.cloud.password";
inline constexpr char CloudAccessToken[] = "snapcove.translate.cloud.accessToken";

} // namespace translateconfig

enum class SnapCoveTranslateProvider
{
    Youdao,
    Baidu,
    SelfHosted
};

enum class SnapCoveTranslateKind
{
    Text,
    Image
};

QString snapCoveTranslateProviderKey(SnapCoveTranslateProvider provider);
SnapCoveTranslateProvider snapCoveTranslateProviderFromKey(const QString& key);
QString snapCoveTranslateProviderLabelKey(SnapCoveTranslateProvider provider);

struct SnapCoveTranslateLanguage
{
    QString code;
    QString labelKey;
};

QVector<SnapCoveTranslateLanguage> snapCoveTranslateLanguages(bool includeAuto);
QString snapCoveTranslateLanguageLabelKey(const QString& code);
QString snapCoveCanonicalTranslateLanguage(const QString& code);
QString snapCoveOppositeTranslateLanguage(const QString& language);
QString snapCoveResolveTranslateTargetLanguage(const QString& sourceLanguage,
                                               const QString& targetLanguage);
QString snapCoveNormalizeTranslateLanguage(const QString& code, SnapCoveTranslateProvider provider,
                                           bool targetLanguage);
QStringList snapCoveTranslateSceneKeys();
QString snapCoveNormalizeTranslateScene(const QString& scene);

struct SnapCoveTranslatedBlock
{
    QRectF box;
    QString sourceText;
    QString translatedText;
};

struct SnapCoveTranslateResult
{
    bool ok = false;
    QString requestId;
    SnapCoveTranslateKind kind = SnapCoveTranslateKind::Text;
    SnapCoveTranslateProvider provider = SnapCoveTranslateProvider::Youdao;
    QString sourceText;
    QString translatedText;
    QString sourceLanguage;
    QString targetLanguage;
    QVector<SnapCoveTranslatedBlock> blocks;
    QImage renderedImage;
    QString error;
    qint64 elapsedMs = 0;
};

QImage snapCoveRenderTranslatedImage(const QImage& sourceImage,
                                     const QVector<SnapCoveTranslatedBlock>& blocks);
QString snapCoveTranslateImageResultTopic();

} // namespace snapcove

Q_DECLARE_METATYPE(snapcove::SnapCoveTranslatedBlock)
Q_DECLARE_METATYPE(snapcove::SnapCoveTranslateResult)
