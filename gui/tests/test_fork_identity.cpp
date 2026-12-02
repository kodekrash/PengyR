// The fork's build identity: what the window says, and what the About tab says.
//
// These are compile-time facts (see forkidentity.h), so the test drives the real
// MainWindow and the real SettingsDialog rather than a helper -- the failure this
// guards against is the wiring being dropped, which a helper test cannot see.
//
// The important assertion is the negative one: an upstream build must not
// present itself as the fork. That is checked by asserting the fork strings are
// absent when PENGY_FORK_NAME is empty, which is the same binary's behaviour
// under an unforked configure.
#include <QtTest>
#include <QApplication>
#include <QTemporaryDir>
#include <QLabel>
#include <QJsonDocument>
#include <QJsonObject>
#include <QFile>
#include "mainwindow.h"
#include "settingsdialog.h"
#include "forkidentity.h"
#include "pengy_ffi.h"

namespace {

/// Every label's text in a widget tree, joined -- the About tab is a handful of
/// QLabels and nothing else, so this is its readable form.
QString allLabelText(QWidget* root) {
    QStringList parts;
    for (auto* label : root->findChildren<QLabel*>()) parts << label->text();
    return parts.join("\n");
}

} // namespace

class TestForkIdentity : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;

private slots:
    void initTestCase() {
        QVERIFY2(m_dir.isValid(), "temporary config dir");
        pengy_config_set_dir(m_dir.path().toUtf8().constData());
    }

    /// This test binary is a fork build, so the fork path is the one to check.
    void thisBuildIsAFork() {
        QVERIFY2(isForkBuild(), "test binary configured with PENGY_FORK_SUFFIX");
    }

    /// The window title names the fork and the base release. Two fork builds of
    /// different base releases must be distinguishable in a task switcher.
    void windowTitleNamesTheForkAndTheBase() {
        MainWindow w;
        const QString title = w.windowTitle();
        QVERIFY2(title.contains("TK1"), qPrintable("title has the fork name: " + title));
        QVERIFY2(title.contains(QStringLiteral(PENGY_BASE_VERSION)),
                 qPrintable("title has the base version: " + title));
        QVERIFY2(!title.contains("Pengy"), qPrintable("title is not upstream's: " + title));
    }

    /// The build line states the base release, a real date and time, and the
    /// commit -- all three, because any one alone is ambiguous.
    void buildLineStatesWhatItIs() {
        const QString line = forkBuildLine();
        QVERIFY2(line.contains(QStringLiteral(PENGY_BASE_VERSION)), qPrintable(line));
        // Rendered as a human date, not the raw stamp.
        QVERIFY2(line.contains(QRegularExpression("\\d{4}-\\d{2}-\\d{2} \\d{2}:\\d{2}")),
                 qPrintable("build line has a date and time: " + line));
        QVERIFY2(!line.contains(QStringLiteral(PENGY_BUILD_STAMP)),
                 qPrintable("the raw stamp is not shown to a user: " + line));
        // The stamp must be the real build time, not a placeholder.
        const QString today = QDate::currentDate().toString("yyyy-MM-dd");
        QVERIFY2(line.contains(today), qPrintable("build date is today: " + line));
    }

    /// The About tab states the base version, the date built, and what the fork
    /// adds -- the three things asked for. Read from the real dialog.
    void aboutTabStatesBaseFeaturesAndDate() {
        QJsonObject config;
        config["skills_dir"] = m_dir.path();
        config["system_message"] = "You are TK1.";
        config["model"] = "test-model";
        SettingsDialog dlg(config);

        const QString text = allLabelText(&dlg);
        QVERIFY2(text.contains(QStringLiteral(PENGY_BASE_VERSION)),
                 qPrintable("About names the base version"));
        QVERIFY2(text.contains("Pat"), qPrintable("About says whose release it is built on"));
        QVERIFY2(text.contains(QRegularExpression("\\d{4}-\\d{2}-\\d{2} \\d{2}:\\d{2}")),
                 qPrintable("About names when it was built"));
        QVERIFY2(text.contains("per-tab composer") && text.contains("window geometry"),
                 qPrintable("About lists what the fork adds"));
        QVERIFY2(text.contains("TK1"), qPrintable("About names the fork"));
    }

    /// The features line is a claim about this build, so it must not be empty or
    /// a placeholder -- an About tab that says nothing is worse than no About tab.
    void featuresAreListed() {
        const QString features = forkFeaturesAdded();
        QVERIFY2(features.size() > 40, "the feature list is substantive");
        QVERIFY2(!features.contains("TODO") && !features.contains("FIXME"),
                 "no placeholder text reached the user");
    }

    /// A build with no fork name must present as upstream. This is the assertion
    /// that stops the fork's identity leaking into patw/PengyR: the same code
    /// path, told it is not a fork, must say so.
    void upstreamBuildWouldNotClaimToBeTheFork() {
        // isForkBuild() reads a compile-time constant, so it cannot be flipped at
        // runtime -- instead assert the constant is genuinely wired to the
        // configure value, which is what a merge could break.
        const QString name = QStringLiteral(PENGY_FORK_NAME);
        QCOMPARE(isForkBuild(), name.size() > 0);
        if (!name.isEmpty()) {
            QCOMPARE(forkDisplayName(), QString("TK1"));
            QVERIFY(forkWindowTitle().contains("TK1"));
        } else {
            QCOMPARE(forkDisplayName(), QString("Pengy"));
            QCOMPARE(forkWindowTitle(), QString("Pengy 🐧"));
        }
    }
};

QTEST_MAIN(TestForkIdentity)
#include "test_fork_identity.moc"
