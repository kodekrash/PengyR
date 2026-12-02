#pragma once

#include <QColorSpace>
#include <QIcon>
#include <QImage>
#include <QPixmap>

// The fork's own avatar. Chosen at compile time, not runtime: an upstream build
// must never be able to pick this up, and a fork build must never fall back to
// upstream's penguin, so the decision belongs in the build rather than in a
// setting a user could flip (or a merge could lose).
#ifdef PENGY_FORK_SUFFIX
inline QIcon pengyApplicationIcon() { return QIcon(QStringLiteral(":/assets/fork/fork.png")); }
#else
inline QIcon pengyApplicationIcon() {
#ifdef Q_OS_MACOS
    // Qt 6.11.1's QImage::toCGImage can pass an invalid CGColorSpace to
    // CoreGraphics for this PNG's embedded profile (macOS 26.7.3, arm64).
    // Drop only the profile metadata, leaving pixels/alpha unchanged, so
    // Qt's native icon conversion uses its default RGB color space instead.
    QImage image(QStringLiteral(":/pengy.png"));
    image.setColorSpace(QColorSpace());
    return QIcon(QPixmap::fromImage(image));
#else
    return QIcon(QStringLiteral(":/pengy.png"));
#endif
}
#endif
