// The window's geometry survives a close/reopen cycle.
//
// This drives the real MainWindow against the real Rust core, but in a throw-away
// config directory (PENGY_CONFIG_DIR), so nothing touches the user's chats or
// settings. The constructor reads only local files -- the model list comes from
// the on-disk cache -- so no endpoint is needed.
#include <QtTest>
#include <QApplication>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QScreen>
#include <QFile>
#include "mainwindow.h"
#include "pengy_ffi.h"

namespace {

// Mirrors kWindowGeometryKey in mainwindow.cpp, which is file-static on purpose.
constexpr auto kGeometryKey = "window_geometry";

QJsonObject readSettings(const QString& dir) {
    QFile f(dir + "/settings.json");
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

} // namespace

class TestWindowGeometry : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;

    /// A size that fits this display, so restoreGeometry has no reason to clamp
    /// it -- on the offscreen platform the "screen" is small and a fixed size
    /// would be adjusted, which would look like a failure.
    QSize usableSize() const {
        const QRect avail = QApplication::primaryScreen()->availableGeometry();
        return QSize(qMax(320, avail.width() * 3 / 4), qMax(240, avail.height() * 3 / 4));
    }

private slots:
    void initTestCase() {
        QVERIFY2(m_dir.isValid(), "temporary config dir");
        pengy_config_set_dir(m_dir.path().toUtf8().constData());
        // A fresh directory means defaults, which is what "first run" means here.
        QVERIFY(!QFile::exists(m_dir.path() + "/settings.json"));
    }

    /// First run: nothing saved, so the shipped default size stands.
    void firstRunUsesTheDefaultSize() {
        MainWindow w;
        QCOMPARE(w.size(), QSize(1100, 700));
        QVERIFY(!readSettings(m_dir.path()).contains(kGeometryKey));
    }

    /// Closing writes a base64 blob, and it is Qt's own geometry format rather
    /// than a hand-rolled rect: restoreGeometry is the only reader.
    void closingSavesGeometry() {
        const QSize target = usableSize();
        {
            MainWindow w;
            w.resize(target);
            QCOMPARE(w.size(), target);
            w.close();
        }

        const QJsonValue v = readSettings(m_dir.path()).value(kGeometryKey);
        QVERIFY2(v.isString(), "window_geometry must be a string");
        const QByteArray blob = QByteArray::fromBase64(v.toString().toLatin1());
        QVERIFY2(blob.size() > 8, "saved geometry should not be empty");
        QVERIFY2(blob.startsWith("\x01"), "not QWidget::saveGeometry output");

        // The blob is opaque, so the assertion that matters is round-tripping it.
        MainWindow reopened;
        QCOMPARE(reopened.restoreGeometry(blob), true);
        QCOMPARE(reopened.size(), target);
    }

    /// The point of the feature: a second launch comes back at the saved size,
    /// without the test calling restoreGeometry itself.
    void reopeningRestoresSize() {
        const QSize target = usableSize();
        {
            MainWindow w;
            w.resize(target);
            w.close();
        }

        MainWindow reopened;
        QCOMPARE(reopened.size(), target);
    }

    /// A maximized window reopens maximized: saveGeometry carries the window
    /// state, which is the half a size-only implementation would drop. The
    /// reopened window is shown normally -- if the state were not restored it
    /// would come back unmaximized, so this cannot pass by accident.
    void maximizedStateSurvives() {
        {
            MainWindow w;
            w.showMaximized();
            QVERIFY(w.isMaximized());
            w.close();
        }

        MainWindow reopened;
        reopened.show();
        QVERIFY(reopened.isMaximized());
        reopened.close();
    }

    /// Junk in the key is ignored rather than trusted: no crash, no weird size.
    void malformedGeometryFallsBackToTheDefault() {
        QJsonObject settings = readSettings(m_dir.path());
        settings[kGeometryKey] = "not base64 at all!!!";
        QFile f(m_dir.path() + "/settings.json");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(settings).toJson(QJsonDocument::Compact));
        f.close();

        MainWindow w;
        QCOMPARE(w.size(), QSize(1100, 700));
    }

    /// A non-string is ignored too (an older or hand-edited settings.json).
    void nonStringGeometryFallsBackToTheDefault() {
        QJsonObject settings = readSettings(m_dir.path());
        settings[kGeometryKey] = 42;
        QFile f(m_dir.path() + "/settings.json");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(settings).toJson(QJsonDocument::Compact));
        f.close();

        MainWindow w;
        QCOMPARE(w.size(), QSize(1100, 700));
    }

    /// Keys the GUI does not own must survive a geometry save -- the whole
    /// config object is rewritten on close. `open_tabs` is deliberately not one
    /// of them: saveOpenTabs() owns that key and rewrites it from the live tabs
    /// (asserted below, so a clobber-to-empty would still be caught).
    void savingGeometryKeepsOtherSettings() {
        QJsonObject settings = readSettings(m_dir.path());
        settings["open_tabs"] = QJsonArray{"stale-id-that-is-not-open"};
        settings["skills_dir"] = "~/Pengy/skills";
        settings["future_setting"] = QJsonObject{{"keep", "me"}};
        QFile f(m_dir.path() + "/settings.json");
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(QJsonDocument(settings).toJson(QJsonDocument::Compact));
        f.close();

        {
            MainWindow w;
            w.close();
        }

        const QJsonObject after = readSettings(m_dir.path());
        QCOMPARE(after.value("skills_dir").toString(), QString("~/Pengy/skills"));
        QCOMPARE(after.value("future_setting").toObject().value("keep").toString(),
                 QString("me"));
        QVERIFY(after.contains(kGeometryKey));

        // open_tabs is rewritten from the live tabs, and the stale id is gone.
        const QJsonArray tabs = after.value("open_tabs").toArray();
        QVERIFY(!tabs.isEmpty());
        for (const QJsonValue& t : tabs)
            QVERIFY(t.toString() != "stale-id-that-is-not-open");
    }
};

QTEST_MAIN(TestWindowGeometry)
#include "test_mainwindow_geometry.moc"
