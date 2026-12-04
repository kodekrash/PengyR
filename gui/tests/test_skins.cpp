// Skins: loading, fallback, substitution, and what a skin can actually reach.
//
// The loader is deliberately free of widget state, so most of this is testable
// without a window. The last case drives the real MainWindow, because the thing
// that can silently break is the wiring -- a skin that loads but is never
// applied looks exactly like a skin that does not work.
#include <QtTest>
#include <QApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QJsonDocument>
#include <QJsonObject>
#include "skin.h"
#include "themehelper.h"

namespace {

// moc's lexer counts braces inside string literals, and mishandles an escaped
// quote, so a literal { or } in a string anywhere in a Q_OBJECT class stops the
// class being moc'd -- with no error, just an empty .moc and a link failure.
// These are built from characters so the source contains no literal brace in a
// string. (This bit me for a while; the note is here so it does not bite again.)
const QString OB = QString(QChar(0x7B)) + QChar(0x7B);   // "{{"
const QString CB = QString(QChar(0x7D)) + QChar(0x7D);   // "}}"
const QString OC = QString(QChar(0x7B));                 // "{"
const QString CC = QString(QChar(0x7D));                 // "}"

/// Write a skin into the user's skins directory. The loader reads from a fixed
/// path (beside the config), so a test cannot inject a directory -- it writes the
/// skin where the app would find it, and removes it afterwards.
struct TempSkin {
    QString dir;
    explicit TempSkin(const QString& name) {
        dir = PengySkin::skinPath(name);
        QDir().mkpath(dir);
    }
    void write(const QString& file, const QString& content) {
        QFile f(dir + "/" + file);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(content.toUtf8());
    }
    ~TempSkin() { QDir(dir).removeRecursively(); }
};

} // namespace

class TestSkins : public QObject {
    Q_OBJECT

    // Skins are written into the user's skins directory and removed again, so
    // each case leaves nothing behind for the next one.
    QTemporaryDir m_unused;

private slots:
    /// A name from config cannot escape the skins directory. Without this a
    /// config value like "../../etc" would read files anywhere.
    void namesCannotEscapeTheSkinsDirectory() {
        QVERIFY(PengySkin::skinPath("../../etc").isEmpty());
        QVERIFY(PengySkin::skinPath("a/b").isEmpty());
        QVERIFY(PengySkin::skinPath("..").isEmpty());
        QVERIFY(PengySkin::skinPath("").isEmpty());
        QVERIFY(!PengySkin::skinPath("my-skin").isEmpty());
    }

    /// The three shipped skins are all available, and they are genuinely
    /// different from each other -- which is the point of shipping three.
    void theBundledSkinsAreAllAvailable() {
        for (const QString& name : {"default", "latte", "example"}) {
            QVERIFY2(PengySkin::exists(name), qPrintable(name + " exists"));
            QVERIFY2(PengySkin::available().contains(name), qPrintable(name + " is listed"));
            QVERIFY2(!PengySkin::widgetQss(name).isEmpty(), qPrintable(name + " has a stylesheet"));
        }

        // No two of them may converge. `example` exists so "is the skin applied?"
        // is answerable by looking, and `latte` exists so the light look is not a
        // hand-made approximation -- a future edit quietly turning either into a
        // recolour of `default` would defeat both.
        const QString d = PengySkin::widgetQss("default");
        QVERIFY2(PengySkin::widgetQss("latte") != d, "latte is its own stylesheet");
        QVERIFY2(PengySkin::widgetQss("example") != d, "example is its own stylesheet");
        QVERIFY2(!PengySkin::widgetQss("example").contains("border-radius:8px"),
                 "the example does not share the default's radii");
    }

    /// A user skin with a bundled skin's name wins, so shipping a skin never
    /// takes the name away from someone who already has it.
    void aDiskSkinShadowsABundledOne() {
        TempSkin mine("example");
        mine.write("skin.json", OC + "\"bg\":\"#010203\"" + CC);
        const QMap<QString, QString> colors = PengySkin::readColors("example");
        QCOMPARE(colors.value("bg"), QString("#010203"));
        // And it appears once in the list, not twice.
        QCOMPARE(PengySkin::available().count("example"), 1);
    }

    /// An unknown or unset skin falls back to the default rather than to
    /// nothing: a deleted skin must not leave the user with an unstyled window.
    void unknownSkinsFallBackToTheDefault() {
        QCOMPARE(PengySkin::resolve(""), QString("default"));
        QCOMPARE(PengySkin::resolve("no-such-skin-exists"), QString("default"));
        QCOMPARE(PengySkin::resolve("default"), QString("default"));
    }

    /// The default skin ships in the binary, so it exists with no skins
    /// directory at all -- a fresh install, a throw-away --config-dir.
    void theDefaultIsCompiledIn() {
        QVERIFY2(!PengySkin::bundledDefault("skin.json").isEmpty(), "bundled skin.json");
        QVERIFY2(!PengySkin::bundledDefault("skin.qss").isEmpty(), "bundled skin.qss");
        QVERIFY2(!PengySkin::bundledDefault("chat.css").isEmpty(), "bundled chat.css");
        // And it parses as colours.
        const QMap<QString, QString> colors = PengySkin::readColorsFrom(":/skins/default/skin.json");
        QVERIFY2(colors.size() > 20, "the default skin declares its colours");
        QVERIFY(colors.contains("bg"));
        QVERIFY(!colors.contains("_comment"));   // keys starting with _ are prose
    }

    /// A skin's colours override the base theme, and keys it omits keep theirs.
    /// This is what makes a two-line skin valid.
    void skinColorsOverrideAndFallBack() {
        TempSkin skin("test-partial");
        skin.write("skin.json", OC + "\"bg\":\"#123456\"" + CC);

        const Theme base = makeTheme("dark", "default");
        const Theme skinned = makeTheme("dark", "default", "test-partial");
        QCOMPARE(skinned["bg"], QString("#123456"));
        // Everything the skin did not set is unchanged, key by key.
        QCOMPARE(skinned["fg"], base["fg"]);
        QCOMPARE(skinned["panel"], base["panel"]);
        QCOMPARE(skinned["primary"], base["primary"]);
    }

    /// Token substitution replaces known keys and leaves unknown ones alone, so
    /// a typo is visible rather than silently removing a rule.
    void substitutionLeavesUnknownTokensVisible() {
        QMap<QString, QString> values;
        values["bg"] = "#000000";
        values["fg"] = "#ffffff";
        QCOMPARE(PengySkin::substitute("color:" + OB + "bg" + CB + ";", values), QString("color:#000000;"));
        QCOMPARE(PengySkin::substitute("a " + OB + "fg" + CB + " b " + OB + "bg" + CB, values),
                 QString("a #ffffff b #000000"));
        // Unknown: left as-is, deliberately.
        QCOMPARE(PengySkin::substitute("border:" + OB + "bordr" + CB + ";", values),
                 QString("border:" + OB + "bordr" + CB + ";"));
        // Whitespace inside the braces is tolerated.
        QCOMPARE(PengySkin::substitute(OB + " bg " + CB, values), QString("#000000"));
        // An unclosed token does not eat the rest of the file. The braces are
        // built rather than written literally: moc's lexer counts { and } even
        // inside string literals, so a literal unbalanced brace here stops the
        // class being moc'd at all.
        QCOMPARE(PengySkin::substitute("x " + OB + "bg", values), "x " + OB + "bg");
    }

    /// A skin with a stylesheet gets it, with tokens resolved; a skin without one
    /// falls back to the built-in stylesheet rather than to an unstyled window.
    void stylesheetComesFromTheSkinOrFallsBack() {
        TempSkin with("test-qss");
        with.write("skin.json", OC + "\"bg\":\"#0a0a0a\"" + CC);
        with.write("skin.qss", "QWidget " + OC + " background-color:" + OB + "bg" + CB + "; " + CC);
        const Theme t = makeTheme("dark", "default", "test-qss");
        const QString qss = appStyleSheet(t, 100, "test-qss");
        QVERIFY2(qss.contains("#0a0a0a"), "the skin's colour reached the stylesheet");
        QVERIFY2(!qss.contains(OB), "no token was left unresolved");

        TempSkin without("test-noqss");
        without.write("skin.json", OC + "\"bg\":\"#0a0a0a\"" + CC);
        const QString builtin = appStyleSheet(makeTheme("dark", "default", "test-no-qss"), 100,
                                              "test-no-qss");
        QVERIFY2(!builtin.isEmpty(), "fell back to the built-in stylesheet");
        QVERIFY2(builtin.contains("QTabBar"), "and it is the real one");
    }

    /// Every class the app sets has a rule, so a skin can reach it. This is the
    /// guard against the failure mode of this refactor: converting an inline
    /// style to a class that no stylesheet mentions, which silently drops the
    /// styling instead of moving it.
    void everyClassUsedHasARule() {
        const QString qss = PengySkin::bundledDefault("skin.qss");
        QVERIFY(!qss.isEmpty());
        // Kept in step with the pengyClass() calls in gui/*.cpp. A new class
        // added without a rule fails here rather than in a screenshot.
        const QStringList classes = {
            "muted", "muted-italic", "muted-small", "bold", "body", "hint",
            "transparent", "pad8", "pad4", "pad-h", "bold-pad4", "status-text",
            "chip-label", "panel-bg", "chip", "tool-card", "close-tab",
            "chip-remove", "danger-button", "primary-button", "warning-button",
            "dialog-title", "dialog", "question-group", "transcript",
            "chat-list", "result-list", "sidebar", "row-button", "queue-strip",
            "drop-hint", "attach-button", "skill-button", "composer",
        };
        for (const QString& cls : classes) {
            // Built with a character rather than an escaped quote: moc's lexer
            // mishandles \" inside a string literal and then mis-counts the
            // braces in the list above, which stops the class being moc'd.
            const QString needle = QString("pengyClass=") + QChar('"') + cls + QChar('"');
            QVERIFY2(qss.contains(needle), qPrintable("no rule for class: " + cls));
        }
    }

    /// The transcript has its own stylesheet, because it is HTML and the widget
    /// stylesheet cannot reach it.
    void theTranscriptGetsItsOwnStylesheet() {
        TempSkin skin("test-chatcss");
        skin.write("skin.json", OC + "\"bg\":\"#0a0a0a\"" + CC);
        skin.write("chat.css", "body " + OC + " background-color:" + OB + "bg" + CB + "; " + CC);
        const QString css = chatStyleSheet(makeTheme("dark", "default", "test-chatcss"), "test-chatcss");
        QVERIFY2(css.contains("#0a0a0a"), "the transcript stylesheet resolved its token");

        // Every bundled skin ships a transcript stylesheet, and none leaves a
        // token unresolved.
        for (const QString& name : {"default", "latte", "example"}) {
            const QString css = chatStyleSheet(makeTheme("dark", "default"), name);
            QVERIFY2(!css.isEmpty(), qPrintable(name + " has a transcript stylesheet"));
            QVERIFY2(!css.contains(OB), qPrintable(name + " has no unresolved tokens"));
        }
    }

    /// The default skin is a usable starting point: it is the shipped look, so
    /// copying it and changing one value is a valid skin.
    void theDefaultSkinMatchesTheShippedLook() {
        const Theme builtin = makeTheme("dark", "default");
        const Theme skinned = makeTheme("dark", "default", "default");
        // The default skin's colours come from the bundle; on a dark/default
        // base they are the same values, so the look does not change.
        for (const QString& key : {"bg", "fg", "panel", "border", "muted"})
            QCOMPARE(skinned[key], builtin[key]);
    }
};

QTEST_MAIN(TestSkins)
#include "test_skins.moc"
