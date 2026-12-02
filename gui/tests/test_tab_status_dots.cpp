// Each tab carries its own status dot, colored from that tab's live state.
//
// This drives the real MainWindow against the real Rust core in a throw-away
// config directory (PENGY_CONFIG_DIR), so nothing touches the user's chats or
// settings. The dot is drawn by the same helper the sidebar uses, so the two
// surfaces cannot disagree about what "running" looks like.
//
// The interesting cases are the ones a per-tab dot is *for*: a tab that is not
// the active one, and two tabs in different states at the same time. A single
// shared indicator cannot express either.
#include <QtTest>
#include <QApplication>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTabBar>
#include <QTabWidget>
#include <QFile>
#include "mainwindow.h"
#include "pengy_ffi.h"

namespace {

// The theme colors the dots are drawn from. Mirrors makeTheme()'s fixed set --
// these are not accent-dependent, so they are safe to assert against.
const QColor kDanger  ("#d20f39");  // thinking
const QColor kRunning ("#fab387");  // tool running
const QColor kIdle    ("#a6e3a1");  // success_soft

/// The most common opaque color in a dot pixmap -- the dot's own fill, ignoring
/// the antialiased rim and any gel-bead highlight.
QColor dominantColor(const QPixmap& pm) {
    const QImage img = pm.toImage();
    QHash<QRgb, int> counts;
    for (int y = 0; y < img.height(); y++) {
        for (int x = 0; x < img.width(); x++) {
            const QRgb px = img.pixel(x, y);
            if (qAlpha(px) > 200) counts[px]++;
        }
    }
    QRgb best = 0;
    int bestCount = 0;
    for (auto it = counts.constBegin(); it != counts.constEnd(); ++it) {
        if (it.value() > bestCount) { bestCount = it.value(); best = it.key(); }
    }
    return QColor(best);
}

int inkPixels(const QPixmap& pm) {
    const QImage img = pm.toImage();
    int count = 0;
    for (int y = 0; y < img.height(); y++)
        for (int x = 0; x < img.width(); x++)
            if (qAlpha(img.pixel(x, y)) > 8) count++;
    return count;
}

/// Is this dot's fill the expected theme color? The dot is 4x supersampled and
/// scaled down, so the edge pixels blend; the *dominant* fill is what matters,
/// and it is compared by hue with a tolerance, not by exact RGB -- a shade off
/// is not a wrong color.
bool isColorNear(const QColor& got, const QColor& want) {
    if (got.hue() < 0 || want.hue() < 0)   // achromatic: compare lightness
        return qAbs(got.lightness() - want.lightness()) <= 12;
    int dh = qAbs(got.hue() - want.hue());
    dh = qMin(dh, 360 - dh);               // hue is a circle
    return dh <= 8;
}

/// How many pixels are fully opaque. The flat circle is a solid fill, so most of
/// its ink is alpha 255; the gel bead is capped below full alpha (its gradient
/// tops out at 238/226) plus a translucent glint, so it can never be.
int opaquePixels(const QPixmap& pm) {
    const QImage img = pm.toImage();
    int count = 0;
    for (int y = 0; y < img.height(); y++)
        for (int x = 0; x < img.width(); x++)
            if (qAlpha(img.pixel(x, y)) == 255) count++;
    return count;
}

} // namespace

class TestTabStatusDots : public QObject {
    Q_OBJECT
    QTemporaryDir m_dir;

private slots:
    void initTestCase() {
        QVERIFY2(m_dir.isValid(), "temporary config dir");
        pengy_config_set_dir(m_dir.path().toUtf8().constData());
    }

    /// Every tab has a dot from the moment it exists -- an indicator that only
    /// appears once something goes wrong is an indicator nobody looks for.
    void everyTabHasADot() {
        MainWindow w;
        w.show();
        const int before = w.testTabCount();
        QVERIFY(before >= 1);
        for (int i = 0; i < before; ++i)
            QVERIFY2(inkPixels(w.testTabDot(i)) > 90, "tab dot is drawn");

        w.testAddTab();
        QCOMPARE(w.testTabCount(), before + 1);
        QVERIFY2(inkPixels(w.testTabDot(w.testTabCount() - 1)) > 90,
                 "a new tab's dot is drawn too");
    }

    /// The three states, in the same colors the sidebar uses.
    void colorsMatchTheState() {
        MainWindow w;
        w.show();
        w.testAddTab();

        const int idle = w.testTabCount() - 1;
        QVERIFY2(isColorNear(dominantColor(w.testTabDot(idle)), kIdle), "idle is green");

        w.testSetTabState(idle, true, false);
        QVERIFY2(isColorNear(dominantColor(w.testTabDot(idle)), kDanger), "thinking is red");

        w.testSetTabState(idle, true, true);
        QVERIFY2(isColorNear(dominantColor(w.testTabDot(idle)), kRunning), "tool running is orange");

        w.testSetTabState(idle, false, false);
        QVERIFY2(isColorNear(dominantColor(w.testTabDot(idle)), kIdle), "back to idle is green");
    }

    /// The point of the feature: two tabs, two states, both visible at once
    /// without switching to either.
    void tabsAreIndependent() {
        MainWindow w;
        w.show();
        w.testAddTab();
        w.testAddTab();
        const int a = w.testTabCount() - 2;
        const int b = w.testTabCount() - 1;

        w.testSetTabState(a, true, false);   // thinking
        w.testSetTabState(b, true, true);    // running a tool

        QVERIFY2(isColorNear(dominantColor(w.testTabDot(a)), kDanger), "tab A is red");
        QVERIFY2(isColorNear(dominantColor(w.testTabDot(b)), kRunning), "tab B is orange");
        // Whichever tab is current, neither dot changed because of it.
        w.testTabWidget()->setCurrentIndex(a);
        QVERIFY2(isColorNear(dominantColor(w.testTabDot(b)), kRunning), "B stays orange while A is active");
    }

    /// The status is also written down, because a color alone is not readable
    /// to everyone and a 13px dot has no room for words.
    void tooltipNamesTheStatus() {
        MainWindow w;
        w.show();
        w.testAddTab();
        const int idx = w.testTabCount() - 1;

        QVERIFY2(w.testTabTooltip(idx).contains("Idle"), "idle tooltip");
        w.testSetTabState(idx, true, false);
        QVERIFY2(w.testTabTooltip(idx).contains("Thinking"), "thinking tooltip");
        w.testSetTabState(idx, true, true);
        QVERIFY2(w.testTabTooltip(idx).contains("Running Tool"), "running tooltip");
    }

    /// The thinking prefix used to be glued into the tab title ("●  Chat"). The
    /// dot replaces it, so the title is the title again.
    void titleIsNotDecorated() {
        MainWindow w;
        w.show();
        w.testAddTab();
        const int idx = w.testTabCount() - 1;
        w.testSetTabState(idx, true, false);
        QVERIFY2(!w.testTabText(idx).contains(QChar(0x25CF)), "no ● in the tab title");
    }

    /// The dot follows the configured shape, so a gel-bead user gets gel beads
    /// on the tabs too rather than a flat circle that contradicts the sidebar.
    /// The bead is a vertical gradient with a white glint, so its most common
    /// fill is lighter than the flat circle's -- that difference is the proof
    /// the tab asked the sidebar for the style instead of assuming "circle".
    void dotStyleFollowsTheSidebar() {
        MainWindow w;
        w.show();
        w.testAddTab();
        const int idx = w.testTabCount() - 1;
        w.testSetTabState(idx, true, true);

        w.testSetDotStyle("circle");
        const QPixmap circlePix = w.testTabDot(idx);
        QVERIFY2(inkPixels(circlePix) > 90, "circle dot has ink");
        QVERIFY2(isColorNear(dominantColor(circlePix), kRunning), "circle dot is the running color");
        QVERIFY2(opaquePixels(circlePix) > 90, "the flat circle is a solid fill");

        w.testSetDotStyle("gel");
        const QPixmap gelPix = w.testTabDot(idx);
        QVERIFY2(inkPixels(gelPix) > 90, "gel dot has ink");
        QVERIFY2(isColorNear(dominantColor(gelPix), kRunning), "gel dot is the running color too");
        // A translucent bead is never a solid fill -- which is what proves the
        // tab asked the sidebar for the style rather than assuming "circle".
        QCOMPARE(opaquePixels(gelPix), 0);
        QVERIFY2(gelPix.toImage() != circlePix.toImage(), "the two styles draw differently");

        // And back, so an unknown value cannot leave a tab stuck on gel.
        w.testSetDotStyle("whatever");
        QVERIFY2(isColorNear(dominantColor(w.testTabDot(idx)), kRunning), "still the running color");
    }

    /// The dot must not be tinted by Qt's icon modes. QTabBar draws the active
    /// tab's icon in the Selected mode, and a QIcon made from one pixmap gets a
    /// generated Selected variant that is recolored with the palette's highlight
    /// -- which turned the green idle dot blue on exactly the tab the user was
    /// looking at. The dot's color *is* the feature, so every mode has to agree.
    void dotIsNotTintedByTheIconMode() {
        MainWindow w;
        w.show();
        w.testAddTab();
        const int idx = w.testTabCount() - 1;
        w.testSetTabState(idx, false, false);   // idle: the case that went blue
        w.testTabWidget()->setCurrentIndex(idx);

        const QPixmap normal = w.testTabDot(idx);
        const QPixmap selected = w.testTabDotSelected(idx);
        QVERIFY2(inkPixels(selected) > 90, "the selected-mode dot is drawn");
        QVERIFY2(isColorNear(dominantColor(selected), kIdle),
                 "the selected tab's dot is still idle green, not the highlight color");
        QCOMPARE(selected.toImage(), normal.toImage());

        // And the same for a running tab, so this is not a coincidence of green.
        w.testSetTabState(idx, true, true);
        QVERIFY2(isColorNear(dominantColor(w.testTabDotSelected(idx)), kRunning),
                 "the selected tab's dot is still running orange");
    }

    /// Switching tabs does not change any dot: the indicator describes the
    /// chat, not the selection.
    void switchingTabsLeavesDotsAlone() {
        MainWindow w;
        w.show();
        w.testAddTab();
        w.testAddTab();
        const int a = w.testTabCount() - 2;
        const int b = w.testTabCount() - 1;
        w.testSetTabState(a, true, false);
        const QPixmap before = w.testTabDot(a);

        w.testTabWidget()->setCurrentIndex(b);
        const QPixmap after = w.testTabDot(a);
        QCOMPARE(after.toImage(), before.toImage());
        QVERIFY2(isColorNear(dominantColor(after), kDanger), "A is still red");
    }
};

QTEST_MAIN(TestTabStatusDots)
#include "test_tab_status_dots.moc"
