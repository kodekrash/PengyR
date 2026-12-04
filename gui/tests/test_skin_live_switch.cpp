// Changing the skin re-themes the running window, and the skin is honoured by
// every surface.
//
// The loader and substitution are covered by pengy_skins_test without a window.
// What this checks is the wiring, which is the part that can be silently broken:
// a skin that loads but is never applied looks exactly like a skin that does not
// work, and the only way to tell is to drive the real window.
#include <QtTest>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QLabel>
#include <QTabWidget>
#include "mainwindow.h"
#include "chatview.h"
#include "skin.h"
#include "themehelper.h"
#include "pengy_ffi.h"

namespace {

const QString OB = QString(QChar(0x7B)) + QChar(0x7B);   // "{{"
const QString CB = QString(QChar(0x7D)) + QChar(0x7D);   // "}}"
const QString OC = QString(QChar(0x7B));
const QString CC = QString(QChar(0x7D));

/// A skin written where the app reads skins from, removed on destruction.
struct TempSkin {
    QString dir;
    TempSkin(const QString& name, const QString& qss, const QString& chatCss = QString()) {
        dir = PengySkin::skinPath(name);
        QDir().mkpath(dir);
        QFile j(dir + "/skin.json");
        QVERIFY(j.open(QIODevice::WriteOnly));
        j.write((OC + "\"bg\":\"#101010\"" + CC).toUtf8());
        QFile q(dir + "/skin.qss");
        QVERIFY(q.open(QIODevice::WriteOnly));
        q.write(qss.toUtf8());
        if (!chatCss.isEmpty()) {
            QFile c(dir + "/chat.css");
            QVERIFY(c.open(QIODevice::WriteOnly));
            c.write(chatCss.toUtf8());
        }
    }
    ~TempSkin() { QDir(dir).removeRecursively(); }
};

} // namespace

class TestSkinLiveSwitch : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;

private slots:
    void initTestCase() {
        QVERIFY2(m_dir.isValid(), "temporary config dir");
        pengy_config_set_dir(m_dir.path().toUtf8().constData());
    }

    /// The window picks the skin up at startup, from config.
    void theWindowUsesTheConfiguredSkin() {
        TempSkin skin("live-start", "QWidget { background-color:{{bg}}; }");
        // Point config at the skin before the window is built.
        char* raw = pengy_config_load();
        QJsonObject cfg = QJsonDocument::fromJson(QByteArray(raw)).object();
        pengy_free(raw);
        cfg["skin"] = "live-start";
        pengy_config_save(QJsonDocument(cfg).toJson(QJsonDocument::Compact).constData());

        MainWindow w;
        QVERIFY2(activeSkin() == QString("live-start"),
                 qPrintable("active skin after startup: " + activeSkin()));
        QVERIFY2(qApp->styleSheet().contains("#101010"),
                 "the skin's colour reached the application stylesheet");
    }

    /// A skin that no longer exists falls back rather than leaving the UI
    /// unstyled -- a user who deletes a skin they were using must still get a
    /// usable window.
    void aDeletedSkinFallsBackToTheDefault() {
        {
            TempSkin gone("live-deleted", "QWidget { background-color:{{bg}}; }");
            QVERIFY(PengySkin::exists("live-deleted"));
        }
        QVERIFY2(!PengySkin::exists("live-deleted"), "the skin is gone");
        QCOMPARE(PengySkin::resolve("live-deleted"), QString("default"));
        QVERIFY2(!appStyleSheet(makeTheme("dark", "default"), 100, "live-deleted").isEmpty(),
                 "still got a stylesheet");
    }

    /// Switching skins at runtime changes the stylesheet, which is what makes the
    /// Settings dropdown live rather than restart-only.
    void switchingSkinsChangesTheStylesheet() {
        TempSkin a("live-a", "QWidget { background-color:{{bg}}; }");
        TempSkin b("live-b", "QWidget { background-color:{{primary}}; }");

        setActiveSkin("live-a");
        const QString first = appStyleSheet(makeTheme("dark", "default"), 100, activeSkin());
        setActiveSkin("live-b");
        const QString second = appStyleSheet(makeTheme("dark", "default"), 100, activeSkin());
        QVERIFY2(first != second, "the two skins produced different stylesheets");
        QVERIFY2(activeSkin() == QString("live-b"), "the active skin followed the change");
    }

    /// The transcript gets the skin's CSS appended, not substituted -- so a skin
    /// that sets only radii keeps the built-in attachment and table rules.
    void theTranscriptKeepsTheBuiltinRules() {
        // The transcript reads chat.css, not skin.qss -- they are two surfaces.
        TempSkin skin("live-chat", "QWidget { background-color:{{bg}}; }",
                      "body { margin:20px; }");
        // ChatView reads the active skin, not a parameter -- so the test has to
        // set it the way the app does.
        setActiveSkin("live-chat");
        ChatView view;
        view.applyTheme(makeTheme("dark", "default"), 100);
        const QString css = view.testBuildCss();
        QVERIFY2(css.contains("attachment-gallery"),
                 "the built-in attachment rules survived the skin");
        QVERIFY2(css.contains("margin:20px"), "the skin's own rule is present too");
        setActiveSkin("default");
    }
};

QTEST_MAIN(TestSkinLiveSwitch)
#include "test_skin_live_switch.moc"
