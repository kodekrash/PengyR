// What this build calls itself.
//
// The fork does not bump Cargo.toml's version -- that number is upstream's, and
// it is how you tell which patw/PengyR release a build sits on. So the fork's
// identity is a *name* plus a build stamp, not a version of its own:
//
//   Pengy, upstream build      -> "Pengy 🐧"
//   the fork, at 1.16.2        -> "TK1 🐧 — 1.16.2"
//
// Everything here is compile-time (see version.h), so an upstream build cannot
// acquire the fork's name or icon by configuration, and a fork build cannot lose
// them by a merge.
#pragma once

#include <QString>
#include "version.h"

/// True when this binary was configured as the fork. PENGY_FORK_NAME is the
/// CMake cache value PENGY_FORK_SUFFIX, empty in any other build.
inline bool isForkBuild() {
    return QStringLiteral(PENGY_FORK_NAME).size() > 0;
}

/// The name the window and the About tab present. "TK1" is the fork's own
/// identity -- the assistant's name in this build -- while "Pengy" stays
/// upstream's product name.
inline QString forkDisplayName() {
    return isForkBuild() ? QStringLiteral("TK1") : QStringLiteral("Pengy");
}

/// The window title. The base version is on it because two builds of the fork
/// otherwise look identical in a task switcher, and "which upstream release is
/// this on" is the first question when something behaves unexpectedly.
inline QString forkWindowTitle() {
    if (!isForkBuild()) return QStringLiteral("Pengy 🐧");
    return QStringLiteral("TK1 🐧 — %1").arg(QStringLiteral(PENGY_BASE_VERSION));
}

/// "1.16.2, built 2026-12-02 11:45 (0b9d9c9)" -- the base release, when this
/// build was made, and the commit it was made from. The commit is omitted when
/// git could not be asked, rather than shown empty or guessed at.
inline QString forkBuildLine() {
    QString when = QStringLiteral(PENGY_BUILD_STAMP);
    if (when.size() == 13) {   // YYYYMMDD-HHMM -> YYYY-MM-DD HH:MM
        when = QStringLiteral("%1-%2-%3 %4:%5")
                   .arg(when.mid(0, 4), when.mid(4, 2), when.mid(6, 2),
                        when.mid(9, 2), when.mid(11, 2));
    }
    QString line = QStringLiteral("%1, built %2").arg(QStringLiteral(PENGY_BASE_VERSION), when);
    const QString sha = QStringLiteral(PENGY_BUILD_SHA);
    if (!sha.isEmpty()) line += QStringLiteral(" (%1)").arg(sha);
    return line;
}

/// What the fork adds on top of the base release, in the order it was built.
/// Stated as features, not as commit hashes: the About tab is read by someone
/// deciding whether to keep this build, not by someone reading the log.
inline QString forkFeaturesAdded() {
    return QStringLiteral(
        "window geometry persistence; per-turn timestamps with turn separation; "
        "per-tab status dots; per-tab composer; fork binary/AppImage naming; "
        "portable AppImage Qt6 paths");
}
