// @Author      ：幸运锦鲤
// @Time        : 2026-11-30
// @version     : C++
// @Update time : 2026-12-23
// @Description : 剪贴板往返流程测试

#include <snapcove/SnapCoveClipboardCapture.h>
#include <snapcove/SnapCoveClipboardHotkeys.h>
#include <snapcove/SnapCoveClipboardPaste.h>
#include <snapcove/SnapCoveClipboardService.h>
#include <snapcove/SnapCoveClipboardStorage.h>
#include <snapcove/SnapCoveClipboardTypes.h>
#include <snapcove/SnapCoveOutputService.h>

#include <QApplication>
#include <QClipboard>
#include <QColor>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QProcess>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTimer>
#include <QtTest>

#if defined(Q_OS_WIN)
#include <windows.h>
#endif

using namespace snapcove;

#if defined(Q_OS_LINUX) || defined(Q_OS_MACOS)
#define SNAPCOVE_TEST_CLIP_HOTKEY_PRIMARY "Ctrl+Alt+Shift+F9"
#define SNAPCOVE_TEST_CLIP_HOTKEY_SECONDARY "Ctrl+Alt+Shift+F10"
#else
#define SNAPCOVE_TEST_CLIP_HOTKEY_PRIMARY "Ctrl+Alt+Shift+F23"
#define SNAPCOVE_TEST_CLIP_HOTKEY_SECONDARY "Ctrl+Alt+Shift+F24"
#endif

namespace
{

SnapCoveClipboardFormat snapCoveUnicode(const QString& text)
{
    SnapCoveClipboardFormat format;
    format.name = QStringLiteral("CF_UNICODETEXT");
    format.data = QByteArray(reinterpret_cast<const char*>(text.utf16()), (text.size() + 1) * 2);
    return format;
}

SnapCoveClipboardFormat snapCoveAnsi(const QString& text)
{
    SnapCoveClipboardFormat format;
    format.name = QStringLiteral("CF_TEXT");
    QByteArray data = text.toLocal8Bit();
    data.append('\0');
    format.data = data;
    return format;
}

bool snapCoveSetClipboardExternally(const QString& text)
{
#if defined(Q_OS_LINUX)
    QApplication::clipboard()->setText(text);
    return true;
#elif defined(Q_OS_MACOS)

    QProcess process;
    process.start(QStringLiteral("pbcopy"), {});
    if (!process.waitForStarted(3000))
    {
        return false;
    }
    process.write(text.toUtf8());
    process.closeWriteChannel();
    return process.waitForFinished(5000) && process.exitStatus() == QProcess::NormalExit &&
           process.exitCode() == 0;
#else
    QProcess process;
    process.start(QStringLiteral("powershell.exe"),
                  {QStringLiteral("-NoProfile"), QStringLiteral("-NonInteractive"),
                   QStringLiteral("-Command"),
                   QStringLiteral("Set-Clipboard -Value '%1'").arg(text)});
    if (!process.waitForStarted(3000))
    {
        return false;
    }
    return process.waitForFinished(5000) && process.exitStatus() == QProcess::NormalExit &&
           process.exitCode() == 0;
#endif
}

QString snapCoveReadNativeClipboardTextOnce()
{
#if defined(Q_OS_WIN)
    if (::OpenClipboard(nullptr))
    {
        QString text;
        if (HANDLE handle = ::GetClipboardData(CF_UNICODETEXT))
        {
            if (const auto* data = static_cast<const wchar_t*>(::GlobalLock(handle)))
            {
                text = QString::fromWCharArray(data);
                ::GlobalUnlock(handle);
            }
        }
        ::CloseClipboard();
        return text;
    }
    return QString();
#else
    return QApplication::clipboard()->text();
#endif
}

QString snapCoveWaitForNativeClipboardText(const QString& expected)
{

    QString actual;
    for (int attempt = 0; attempt < 100; ++attempt)
    {
        actual = snapCoveReadNativeClipboardTextOnce();
        if (actual == expected)
        {
            return actual;
        }
        QTest::qWait(10);
    }
    return actual;
}

}

class TestClipboardRoundtrip : public QObject
{
    Q_OBJECT

  private slots:
    void initTestCase();
    void pasteWritesTextAndIgnoreMarker();
    void captureReceivesExternalClipboardUpdate();
    void captureReceivesOwnImageUpdate();
    void serviceStorageAndCopy();
    void clipHotkeyPersistence();
    void hotkeyRegistrationRoundtrip();
};

void TestClipboardRoundtrip::initTestCase()
{
    qRegisterMetaType<SnapCoveClipboardItem>("snapcove::SnapCoveClipboardItem");
    qRegisterMetaType<SnapCoveClipboardFormat>("snapcove::SnapCoveClipboardFormat");
}

void TestClipboardRoundtrip::pasteWritesTextAndIgnoreMarker()
{
    SnapCoveClipboardPaste paste;
    paste.setPasteDelayMs(0);
    SnapCoveClipboardPaste::clearSnapCoveIgnoreMarker();

    const QString text =
        QStringLiteral("SnapCove paste roundtrip %1").arg(QDateTime::currentMSecsSinceEpoch());
    QString error;
    QVERIFY2(paste.writeToClipboard({snapCoveUnicode(text), snapCoveAnsi(text)}, false, &error),
             qPrintable(error));
    QCOMPARE(snapCoveWaitForNativeClipboardText(text), text);
    QVERIFY(SnapCoveClipboardPaste::clipboardHasSnapCoveIgnoreMarker());

    SnapCoveClipboardPaste::clearSnapCoveIgnoreMarker();
    QTRY_VERIFY_WITH_TIMEOUT(!SnapCoveClipboardPaste::clipboardHasSnapCoveIgnoreMarker(), 1000);
}

void TestClipboardRoundtrip::captureReceivesExternalClipboardUpdate()
{
    SnapCoveClipboardCapture capture;
    capture.setDebounceMs(20);
    capture.setIncludeApplications({QStringLiteral("*")});
    QString error;
    QVERIFY2(capture.start(&error), qPrintable(error));

    QSignalSpy spy(&capture, &SnapCoveClipboardCapture::snapCoveClipboardCaptured);
    QSignalSpy skipped(&capture, &SnapCoveClipboardCapture::snapCoveClipboardCaptureSkipped);
    QSignalSpy failed(&capture, &SnapCoveClipboardCapture::snapCoveClipboardCaptureFailed);
    const QString text =
        QStringLiteral("SnapCove external clipboard %1").arg(QDateTime::currentMSecsSinceEpoch());
    QVERIFY(snapCoveSetClipboardExternally(text));
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() > 0 || skipped.count() > 0 || failed.count() > 0, 5000);
    if (spy.count() == 0)
    {
        capture.requestCaptureNow();
        QTest::qWait(300);
    }
    if (spy.count() == 0)
    {
        for (const QList<QVariant>& arguments : skipped)
        {
            qWarning() << "capture skipped:" << arguments;
        }
        for (const QList<QVariant>& arguments : failed)
        {
            qWarning() << "capture failed:" << arguments;
        }
    }
    QTRY_VERIFY_WITH_TIMEOUT(spy.count() > 0, 3000);

    const QList<QVariant> arguments = spy.takeFirst();
    QVERIFY(!arguments.isEmpty());
    const auto item = arguments.first().value<SnapCoveClipboardItem>();
    QVERIFY2(item.text.contains(text), qPrintable(item.text));
    QVERIFY(!item.formats.isEmpty());
    QCOMPARE(snapCoveClipboardTextFromFormats(item.formats), text);
    capture.stop();
}

void TestClipboardRoundtrip::captureReceivesOwnImageUpdate()
{
    SnapCoveClipboardPaste::clearSnapCoveIgnoreMarker();

    SnapCoveClipboardCapture capture;
    capture.setDebounceMs(20);
    capture.setIncludeApplications({QStringLiteral("*")});
    QString error;
    QVERIFY2(capture.start(&error), qPrintable(error));
    QSignalSpy spy(&capture, &SnapCoveClipboardCapture::snapCoveClipboardCaptured);

    QImage image(48, 32, QImage::Format_RGB32);
    image.fill(QColor(24, 160, 220));
    SnapCoveOutputService output(nullptr);
    QVERIFY2(output.copyImage(image, &error), qPrintable(error));

    QTRY_VERIFY_WITH_TIMEOUT(spy.count() > 0, 3000);
    const QList<QVariant> arguments = spy.takeFirst();
    QVERIFY(!arguments.isEmpty());
    const auto item = arguments.first().value<SnapCoveClipboardItem>();
    const QImage decoded = snapCoveClipboardImageFromFormats(item.formats);
    QCOMPARE(decoded.size(), image.size());
#if !defined(Q_OS_MACOS)
    QCOMPARE(item.sourceApp, QFileInfo(QCoreApplication::applicationFilePath()).fileName());
#endif
    capture.stop();
}

void TestClipboardRoundtrip::serviceStorageAndCopy()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());

    SnapCoveClipboardService service(nullptr, nullptr);
    QString error;
    QVERIFY2(service.initialize(directory.path(), &error), qPrintable(error));
    QCOMPARE(QFileInfo(service.databasePath()).fileName(), QStringLiteral("snapcove_cut.db"));
    service.setMonitoringPaused(true);

    const qint64 first =
        service.createTextClip(QStringLiteral("first clip"), QStringLiteral("f1"), &error);
    const qint64 second =
        service.createTextClip(QStringLiteral("second clip"), QStringLiteral("f2"), &error);
    QVERIFY2(first > 0, qPrintable(error));
    QVERIFY2(second > 0, qPrintable(error));
    QCOMPARE(service.plainText(first), QStringLiteral("first clip"));

    QImage image(96, 48, QImage::Format_RGB32);
    image.fill(QColor(220, 32, 32));
    const qint64 imageId = service.createImageClip(image, &error);
    QVERIFY2(imageId > 0, qPrintable(error));
    const auto imageItem = service.storage()->item(imageId, true, &error);
    QVERIFY(imageItem.has_value());
    const QImage decoded = snapCoveClipboardImageFromFormats(imageItem->formats);
    QCOMPARE(decoded.size(), image.size());

    service.copyClip(first, &error);
    QCOMPARE(snapCoveWaitForNativeClipboardText(QStringLiteral("first clip")),
             QStringLiteral("first clip"));
    QVERIFY2(service.copyTextToClipboard(QStringLiteral("aggregate\nclip"), &error),
             qPrintable(error));
    QCOMPARE(snapCoveWaitForNativeClipboardText(QStringLiteral("aggregate\nclip")),
             QStringLiteral("aggregate\nclip"));

    service.shutdown();
}

void TestClipboardRoundtrip::clipHotkeyPersistence()
{
    QTemporaryDir directory;
    QVERIFY(directory.isValid());
    SnapCoveClipboardService service(nullptr, nullptr);
    QString error;
    QVERIFY2(service.initialize(directory.path(), &error), qPrintable(error));
    service.setMonitoringPaused(true);

    const qint64 clipId = service.createTextClip(QStringLiteral("hotkey clip"), QString(), &error);
    QVERIFY2(clipId > 0, qPrintable(error));
    const QKeySequence sequence(QStringLiteral(SNAPCOVE_TEST_CLIP_HOTKEY_PRIMARY));
    QVERIFY2(service.registerClipHotkey(clipId, sequence, &error), qPrintable(error));
    auto item = service.storage()->item(clipId, false, &error);
    QVERIFY(item.has_value());
    QCOMPARE(service.decodeClipHotkey(item->shortcut), sequence);

    service.unregisterClipHotkey(clipId);
    item = service.storage()->item(clipId, false, &error);
    QVERIFY(item.has_value());
    QCOMPARE(item->shortcut, qint64(0));
    service.shutdown();
}

void TestClipboardRoundtrip::hotkeyRegistrationRoundtrip()
{
    SnapCoveClipboardHotkeys hotkeys;
    QString error;
    QVERIFY2(hotkeys.initialize(&error), qPrintable(error));
    const QKeySequence sequence(QStringLiteral(SNAPCOVE_TEST_CLIP_HOTKEY_SECONDARY));
    QVERIFY2(hotkeys.registerHotkey(4242, sequence, &error), qPrintable(error));
    QVERIFY(hotkeys.registeredIds().contains(4242));
    hotkeys.unregisterHotkey(4242);
    QVERIFY(!hotkeys.registeredIds().contains(4242));
    hotkeys.shutdown();
}

#if defined(Q_OS_MACOS)
int main(int argc, char** argv)
{
    QApplication application(argc, argv);
    TestClipboardRoundtrip test;
    int status = 0;
    QTimer::singleShot(0, &application,
                       [&]
                       {
                           status = QTest::qExec(&test, argc, argv);
                           QCoreApplication::quit();
                       });
    QCoreApplication::exec();
    return status;
}
#else
QTEST_MAIN(TestClipboardRoundtrip)
#endif

#include "test_clipboard_roundtrip.moc"
