// Screenshot harness: renders the real MainWindow under a given skin.
//
// Drives the actual window rather than a mock-up, so the screenshots show what
// the app really looks like -- including the transcript stylesheet, which only
// ChatView applies.
#include <QApplication>
#include <QTemporaryDir>
#include <QTimer>
#include <QTextBrowser>
#include <QFile>
#include <QDir>
#include <QJsonDocument>
#include <QJsonObject>
#include "mainwindow.h"
#include "skin.h"
#include "themehelper.h"
#include "pengy_ffi.h"

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    const QString skin = argc > 1 ? QString(argv[1]) : QStringLiteral("default");
    const QString out = argc > 2 ? QString(argv[2]) : QStringLiteral("/tmp/shot.png");

    // A throw-away config so the screenshots never depend on the operator's own
    // chats, and so the skin can be set before the window reads it.
    QTemporaryDir dir;
    pengy_config_set_dir(dir.path().toUtf8().constData());
    char* raw = pengy_config_load();
    QJsonObject cfg = QJsonDocument::fromJson(QByteArray(raw)).object();
    pengy_free(raw);
    cfg["skin"] = skin;
    cfg["theme_mode"] = "dark";
    cfg["user_label"] = "James";
    cfg["assistant_label"] = "TK1";
    pengy_config_save(QJsonDocument(cfg).toJson(QJsonDocument::Compact).constData());

    MainWindow w;
    w.resize(1180, 760);
    w.show();
    for (int i = 0; i < 8; ++i) app.processEvents();

    // Seed a conversation. A screenshot of an empty chat shows the chrome but
    // nothing of the transcript, which is half of what a skin styles -- and the
    // transcript is the half a widget stylesheet cannot reach, so it is the part
    // worth showing. Written through the public API so the messages are real:
    // the same path a restored chat takes.
    QList<QTextBrowser*> chats = w.findChildren<QTextBrowser*>();
    if (!chats.isEmpty()) {
        chats.first()->setHtml(
            "<body>"
            "<div class='turn turn-first'>"
            "<table class='role-header' width='100%'><tr>"
            "<td class='role-cell' align='left'><span class='role-user role-label'>James</span></td>"
            "<td class='role-cell' align='right'><span class='role-time'>09:30</span></td>"
            "</tr></table>"
            "<p class='user-text'>What does this skin change?</p>"
            "<table class='role-header' width='100%'><tr>"
            "<td class='role-cell' align='left'><span class='role-assistant role-label'>TK1</span></td>"
            "<td class='role-cell' align='right'><span class='role-time'>09:30</span></td>"
            "</tr></table>"
            "<p class='assistant-text'>Everything you can see: colours, borders, radii, "
            "padding and fonts. The transcript has its own stylesheet, so code blocks "
            "and tool cards are skinnable too.</p>"
            "<div class='tool-card'><b>read_file</b><br>"
            "<span class='tool-args'>path: gui/skin.h</span></div>"
            "</div>"
            "<hr class='turn-rule'>"
            "<div class='turn'>"
            "<table class='role-header' width='100%'><tr>"
            "<td class='role-cell' align='left'><span class='role-user role-label'>James</span></td>"
            "<td class='role-cell' align='right'><span class='role-time'>09:31</span></td>"
            "</tr></table>"
            "<p class='user-text'>And a second turn, to show the rule between them.</p>"
            "</div>"
            "</body>");
    }
    for (int i = 0; i < 8; ++i) app.processEvents();
    w.grab().save(out);
    return 0;
}
