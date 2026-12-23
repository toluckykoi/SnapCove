// @Author      ：幸运锦鲤
// @Time        : 2026-12-02
// @version     : C++
// @Update time : 2026-12-23
// @Description : 异步复制与历史写入辅助

#pragma once

#include <snapcove/SnapCoveHistoryTypes.h>

#include <QImage>
#include <QString>

namespace snapcove
{

class SnapCoveHistoryServiceInterface;
class SnapCoveOutputServiceInterface;

struct SnapCoveAsyncCopyRequest
{
    QImage image;
    QImage historyImage;
    QString annotationJson;
    SnapCoveHistorySnapshot historySnapshot;
    qint64 historyRecordId = 0;
    QString sourceId;

    bool addToHistory = false;
    bool autoSave = false;
    QString autoSaveDirectory;
    QString autoSaveFormat;
    QString autoSaveFilenameTemplate;
    QString autoSaveConflictPolicy;
    int autoSaveQuality = -1;
    bool openFolderAfterSave = false;

    QString copyAsFileFormat;
    int copyAsFileQuality = 90;

    qint64 clickToHideMs = 0;
    qint64 renderMs = 0;

    QString successMessage;
    QString copyFailurePrefix;
    QString historyFailurePrefix;
    QString autoSaveFailurePrefix;
};

void snapCoveStartAsyncCopy(const SnapCoveAsyncCopyRequest& request,
                            SnapCoveHistoryServiceInterface* history,
                            SnapCoveOutputServiceInterface* output);

void snapCoveStartAsyncHistoryWrite(SnapCoveHistoryServiceInterface* history, qint64 recordId,
                                    const QImage& image, const QString& sourceId,
                                    const QString& annotationJson,
                                    const SnapCoveHistorySnapshot& snapshot);

void snapCoveWaitForAsyncCopies(int timeoutMs = 5000);

}
