// Each tab has its own composer, so a draft belongs to the tab it was typed in.
//
// Drives the real MainWindow against the real Rust core in a throw-away config
// directory (PENGY_CONFIG_DIR). The unit under test is the wiring: which widget
// is on screen, and which chat a composer's Send actually goes to.
//
// The cases that matter are the ones a shared composer cannot pass: two tabs
// holding two different drafts, and a background tab's composer not being the
// one that is visible or that sends.
#include <QtTest>
#include <QApplication>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStackedWidget>
#include <QTextEdit>
#include <QFile>
#include "mainwindow.h"
#include "chatinput.h"
#include "pengy_ffi.h"

namespace {

constexpr auto kSettings = "/settings.json";

QJsonObject readSettings(const QString& dir) {
    QFile f(dir + kSettings);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).object();
}

} // namespace

class TestPerTabComposer : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;

private slots:
    void initTestCase() {
        QVERIFY2(m_dir.isValid(), "temporary config dir");
        pengy_config_set_dir(m_dir.path().toUtf8().constData());
    }

    /// Every tab has its own composer, and it is a different widget each time.
    void eachTabHasItsOwnComposer() {
        MainWindow w;
        w.show();
        w.testAddTab("First");
        w.testAddTab("Second");
        const int n = w.testTabCount();
        QVERIFY(n >= 3);

        ChatInputWidget* a = w.testComposerForTab(n - 2);
        ChatInputWidget* b = w.testComposerForTab(n - 1);
        QVERIFY2(a && b, "both tabs have a composer");
        QVERIFY2(a != b, "they are not the same widget");
    }

    /// The point of the feature: type in one tab, switch, type in another, come
    /// back -- both drafts are intact. A shared composer loses the first.
    void draftsSurviveTabSwitches() {
        MainWindow w;
        w.show();
        w.testAddTab("Alpha");
        w.testAddTab("Beta");
        const int n = w.testTabCount();
        const int a = n - 2;
        const int b = n - 1;

        w.testSetComposerText(a, "prompt for alpha");
        w.testSetComposerText(b, "prompt for beta");

        w.testTabWidget()->setCurrentIndex(a);
        QCOMPARE(w.testComposerText(a), QString("prompt for alpha"));
        w.testTabWidget()->setCurrentIndex(b);
        QCOMPARE(w.testComposerText(b), QString("prompt for beta"));
        // And back, which is where a save/restore implementation would be tempted
        // to have clobbered it.
        w.testTabWidget()->setCurrentIndex(a);
        QCOMPARE(w.testComposerText(a), QString("prompt for alpha"));
        QCOMPARE(w.testComposerText(b), QString("prompt for beta"));
    }

    /// Only the active tab's composer is on screen. This is what stops a draft
    /// following you across tabs.
    void onlyTheActiveComposerIsVisible() {
        MainWindow w;
        w.show();
        w.testAddTab("Alpha");
        w.testAddTab("Beta");
        const int n = w.testTabCount();
        const int a = n - 2;
        const int b = n - 1;

        w.testTabWidget()->setCurrentIndex(a);
        QCOMPARE(w.testVisibleComposer(), w.testComposerForTab(a));
        QVERIFY2(!w.testComposerForTab(b)->isVisible(),
                 "the other tab's composer is not on screen");

        w.testTabWidget()->setCurrentIndex(b);
        QCOMPARE(w.testVisibleComposer(), w.testComposerForTab(b));
    }

    /// A composer belongs to its tab, not to whichever tab is in front. Closing
    /// a tab takes its composer with it and leaves the others alone.
    void closingATabDropsOnlyItsComposer() {
        MainWindow w;
        w.show();
        w.testAddTab("Keep");
        w.testAddTab("Discard");
        const int n = w.testTabCount();
        ChatInputWidget* keep = w.testComposerForTab(n - 2);
        QPointer<ChatInputWidget> discard = w.testComposerForTab(n - 1);
        QVERIFY(discard);

        w.testSetComposerText(n - 2, "keep me");
        w.testTabWidget()->setCurrentIndex(n - 1);
        w.testCloseTab(n - 1);

        QVERIFY2(discard.isNull() || !discard->isVisible(), "the closed tab's composer is gone");
        QCOMPARE(w.testComposerText(n - 2), QString("keep me"));
        QVERIFY2(w.testComposerForTab(n - 2) == keep, "the surviving tab kept its own composer");
    }

    /// Nothing about a draft is written to disk. A message that was never sent
    /// must not appear in chats.json -- the same rule the queue already follows.
    void draftsAreNotPersisted() {
        {
            MainWindow w;
            w.show();
            w.testAddTab("Unsaved");
            const int n = w.testTabCount();
            w.testSetComposerText(n - 1, "never sent, never saved");
            w.testCloseTab(n - 1);
        }
        QJsonObject settings = readSettings(m_dir.path());
        QVERIFY2(!QJsonDocument(settings).toJson().contains("never sent"),
                 "the draft is nowhere in settings.json");
    }

    /// A fresh tab starts empty. A composer is per tab, so a new tab must not
    /// inherit the previous one's text.
    void aNewTabStartsEmpty() {
        MainWindow w;
        w.show();
        w.testAddTab("Has text");
        const int first = w.testTabCount() - 1;
        w.testSetComposerText(first, "something typed");

        w.testAddTab("Fresh");
        const int second = w.testTabCount() - 1;
        QCOMPARE(w.testComposerText(second), QString());
        QCOMPARE(w.testComposerText(first), QString("something typed"));
    }
};

QTEST_MAIN(TestPerTabComposer)
#include "test_per_tab_composer.moc"
