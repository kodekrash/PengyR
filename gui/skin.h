// Skins: the whole look, loaded from disk.
//
// A theme today is one of sixteen fixed (mode, accent) pairs. A skin is a
// directory the user writes, so the look is data rather than a hardcoded table:
//
//   ~/.config/pengy/skins/<name>/
//     skin.json   named colors; any subset, missing keys fall back to the base
//     skin.qss    widget stylesheet, applied over the app stylesheet
//     chat.css    transcript stylesheet (the transcript is HTML, not widgets)
//
// All three are optional. A directory with only skin.json is a recolour; with
// all three it is a different application.
//
// Why this is a header-only loader: it reads files and returns strings. The
// decision of what to do with them lives in applyTheme(), where every surface is
// already walked -- keeping the loader free of Qt widget state is what makes it
// testable without a window.
#pragma once

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QString>
#include <QStringList>

namespace PengySkin {

/// The skin that ships as the built-in default. Its values are the current
/// design, so "no skin selected" and "the default skin" are the same look --
/// which is what makes the default skin a usable starting point to copy rather
/// than a special case.
inline constexpr auto kDefaultName = "default";

/// Where skins live. Beside the config file, so a user finds it without being
/// told, and so it travels with a --config-dir.
inline QString skinsDir() {
    return QDir::homePath() + "/.config/pengy/skins";
}

/// Directory for one skin. Empty when `name` is not a safe single path segment,
/// so a name from config cannot escape the skins directory.
inline QString skinPath(const QString& name) {
    if (name.isEmpty() || name.contains('/') || name.contains('\\')
        || name == "." || name == "..")
        return {};
    return skinsDir() + "/" + name;
}

/// The skins present on disk, alphabetically. The built-in default is not
/// included: it is compiled in and always available, so listing it here would
/// imply it can be deleted.
inline QStringList available() {
    QDir dir(skinsDir());
    if (!dir.exists()) return {};
    QStringList names;
    for (const QFileInfo& info : dir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
        if (QFileInfo(info.absoluteFilePath() + "/skin.json").exists()
            || QFileInfo(info.absoluteFilePath() + "/skin.qss").exists())
            names << info.fileName();
    names.sort();
    return names;
}

/// Read a file from a skin directory. Empty when absent -- every skin file is
/// optional, so a missing one is a normal answer rather than an error.
inline QString readSkinFile(const QString& name, const QString& fileName) {
    const QString dir = skinPath(name);
    if (dir.isEmpty()) return {};
    QFile f(dir + "/" + fileName);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.readAll());
}

/// Read colours from an arbitrary file (used for the bundled default, which is
/// a resource path rather than a skin directory).
inline QMap<QString, QString> readColorsFrom(const QString& path) {
    QMap<QString, QString> out;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return out;
    const QJsonObject obj = QJsonDocument::fromJson(f.readAll()).object();
    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it)
        if (it.value().isString() && !it.key().startsWith('_')) out[it.key()] = it.value().toString();
    return out;
}

/// The color overrides a skin declares, as name -> value. Values are used
/// verbatim as Qt color strings, so any form QColor accepts works ("#rrggbb",
/// "#aarrggbb", "rgba(...)", a named color). A malformed or non-string entry is
/// skipped rather than failing the load: one bad key should not blank the UI.
inline QMap<QString, QString> readColors(const QString& name) {
    QMap<QString, QString> out;
    const QString json = readSkinFile(name, "skin.json");
    if (json.isEmpty()) return out;
    const QJsonObject obj = QJsonDocument::fromJson(json.toUtf8()).object();
    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
        if (it.value().isString() && !it.key().startsWith('_')) out[it.key()] = it.value().toString();
    }
    return out;
}

/// The widget stylesheet, if the skin has one.
inline QString widgetQss(const QString& name) {
    return readSkinFile(name, "skin.qss");
}

/// The transcript stylesheet, if the skin has one. The transcript is HTML with
/// its own generated CSS, so it cannot be reached by the widget stylesheet and
/// gets a file of its own rather than a second mechanism.
inline QString chatCss(const QString& name) {
    return readSkinFile(name, "chat.css");
}

/// Whether a skin exists on disk. Used to reject a stale name from config rather
/// than rendering an empty UI when someone deletes a skin they were using.
inline bool exists(const QString& name) {
    if (name.isEmpty()) return false;
    const QString dir = skinPath(name);
    if (dir.isEmpty() || !QDir(dir).exists()) return false;
    return QFileInfo(dir + "/skin.json").exists() || QFileInfo(dir + "/skin.qss").exists();
}

/// The skin to use, given a configured name. An unknown or unset name falls back
/// to the built-in default, so a deleted or misspelled skin degrades to the
/// shipped look instead of to nothing.
inline QString resolve(const QString& configured) {
    if (configured.isEmpty() || configured == kDefaultName) return QString::fromLatin1(kDefaultName);
    return exists(configured) ? configured : QString::fromLatin1(kDefaultName);
}

/// Replace {{token}} with its value in a stylesheet.
///
/// An unknown token is left untouched rather than replaced with nothing: a rule
/// reading `border:1px solid {{bordr}}` fails to parse and is visibly wrong,
/// while the same rule with an empty value parses and silently loses its border.
/// Making the typo loud is the point.
inline QString substitute(const QString& text, const QMap<QString, QString>& values) {
    QString out;
    out.reserve(text.size());
    int i = 0;
    while (i < text.size()) {
        const int open = text.indexOf(QLatin1String("{{"), i);
        if (open < 0) {
            out += text.mid(i);
            break;
        }
        const int close = text.indexOf(QLatin1String("}}"), open + 2);
        if (close < 0) {
            out += text.mid(i);
            break;
        }
        out += text.mid(i, open - i);
        const QString key = text.mid(open + 2, close - open - 2).trimmed();
        const auto it = values.constFind(key);
        out += (it == values.constEnd()) ? text.mid(open, close - open + 2) : it.value();
        i = close + 2;
    }
    return out;
}

/// The built-in default skin's files, compiled into the binary.
///
/// The default has to exist even with no skins directory -- a fresh install, a
/// throw-away --config-dir, a user who deleted it -- so it cannot come from disk
/// alone. It is read from the resource bundle and treated exactly like a skin on
/// disk, which is what keeps one code path rather than two.
inline QString bundledDefault(const QString& fileName) {
    QFile f(QStringLiteral(":/skins/default/") + fileName);
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QString::fromUtf8(f.readAll());
}

}  // namespace PengySkin
