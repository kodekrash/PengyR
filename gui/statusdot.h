// The status dot, drawn.
//
// One painter, two surfaces: the sidebar's Status row and each tab's own
// indicator. A second copy would be a second thing to keep in step with the
// theme and the DPI, and the two are meant to look identical -- a tab dot that
// is subtly a different green than the sidebar's reads as a bug.
//
// Extracted from chathistory.cpp, where this code was file-static, so the tab
// bar can draw the same dot without linking the whole sidebar.
#pragma once

#include <QColor>
#include <QGuiApplication>
#include <QIcon>
#include <QImage>
#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QRadialGradient>
#include <QRectF>
#include <QScreen>
#include <QString>
#include <QWidget>

namespace PengyStatusDot {

inline QColor blendWithWhite(const QColor& c, double amount) {
    auto mix = [&](int channel) { return qRound(channel + (255 - channel) * amount); };
    return QColor(mix(c.red()), mix(c.green()), mix(c.blue()), c.alpha());
}

inline QColor blendWithBlack(const QColor& c, double amount) {
    auto mix = [&](int channel) { return qRound(channel * (1.0 - amount)); };
    return QColor(mix(c.red()), mix(c.green()), mix(c.blue()), c.alpha());
}

// Scale HSV saturation by `factor`, clamped. Preserves hue/value/alpha.
inline QColor boostSaturation(const QColor& c, double factor) {
    int h = 0, s = 0, v = 0, a = 0;
    c.getHsv(&h, &s, &v, &a);
    s = qMin(255, qRound(s * factor));
    return QColor::fromHsv(h, s, v, a);
}

// Chroma gate: only boost saturation when the tint has enough chroma to read
// as a color at all. A neutral tint (e.g. the grey `muted` indicator) stays
// neutral -- an ungated boost pushed it into a false blue.
inline QColor gateAndBoost(const QColor& base, double boost) {
    int mx = qMax(qMax(base.red(), base.green()), base.blue());
    int mn = qMin(qMin(base.red(), base.green()), base.blue());
    if (mx - mn <= 40) return base;
    return boostSaturation(base, boost);
}

inline QColor withAlpha(const QColor& c, int alpha) {
    QColor x = c;
    x.setAlpha(alpha);
    return x;
}

// Paint the dot as a translucent "gel" bead: a vertical gradient (light gel
// cap up top, darker bottom edge), a specular glint at the top-left, and a
// faint bounce highlight along the bottom edge. Parameters are per theme
// mode: the bead reads systematically paler on a light panel than on dark, so
// a single set is not honesty. Constants are mine, not the issue's -- the
// issue only described the design and left the values to the author.
inline void paintGelBead(QPainter* painter, int big, const QColor& base,
                         const QString& themeMode) {
    const bool isDark = themeMode != "light";
    const qreal satBoost    = isDark ? 1.6  : 1.3;
    const qreal capBoost    = isDark ? 0.30 : 0.18;
    const qreal bounceBoost = isDark ? 0.22 : 0.15;
    const int beadAlpha     = isDark ? 238 : 226;
    const int glintAlpha    = isDark ? 130 : 160;
    const int bounceAlpha   = isDark ? 26  : 36;

    const QColor tint = gateAndBoost(base, satBoost);

    const qreal m = big * 0.02;   // outer AA margin
    const QRectF bead(m, m, big - 2*m, big - 2*m);

    QLinearGradient grad(0, bead.top(), 0, bead.bottom());
    grad.setColorAt(0.0, withAlpha(blendWithWhite(tint, capBoost), beadAlpha));
    grad.setColorAt(0.55, withAlpha(tint, beadAlpha));
    grad.setColorAt(1.0, withAlpha(blendWithBlack(tint, bounceBoost), beadAlpha));
    painter->setBrush(grad);
    painter->setPen(Qt::NoPen);
    painter->drawEllipse(bead);

    // Highlights clip to the bead outline so they never bleed past the edge.
    painter->setClipping(true);
    QPainterPath beadPath;
    beadPath.addEllipse(bead);
    painter->setClipPath(beadPath);

    // Specular glint at the top-left: a soft radial fade, not a box.
    QRadialGradient glint(big*0.38, big*0.24, big*0.30);
    glint.setColorAt(0.0, withAlpha(QColor(255, 255, 255), glintAlpha));
    glint.setColorAt(1.0, withAlpha(QColor(255, 255, 255), 0));
    painter->setBrush(glint);
    painter->drawRect(QRectF(0, 0, big, big));

    // Faint bounce along the bottom edge: same idea, very low alpha.
    QRadialGradient bounce(big*0.5, big*0.84, big*0.32);
    bounce.setColorAt(0.0, withAlpha(QColor(255, 255, 255), bounceAlpha));
    bounce.setColorAt(1.0, withAlpha(QColor(255, 255, 255), 0));
    painter->setBrush(bounce);
    painter->drawRect(QRectF(0, 0, big, big));
}

// A circle (or gel bead) of `diameter` logical pixels, transparent when
// `color` is invalid or fully transparent -- which is what the sidebar's
// blink-off phase passes. A transparent pixmap is a real state here, not an
// error, so callers can leave the slot empty rather than special-case it.
//
// 4x supersampled and scaled back down with a smooth filter: the edge is a
// clean arc at any DPI rather than the stair-stepped edge a flat 1x fill
// produces.
inline QPixmap render(int diameter, qreal dpr, const QColor& color,
                      const QString& style, const QString& themeMode) {
    const int px = qMax(1, qRound(diameter * dpr));
    QPixmap pm(px, px);
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);

    if (color.isValid() && color.alpha() > 0) {
        const qreal ss = 4.0;
        const int big = qMax(px, qRound(px * ss));
        QImage buf(big, big, QImage::Format_ARGB32_Premultiplied);
        buf.fill(Qt::transparent);
        QPainter painter(&buf);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.setPen(Qt::NoPen);
        if (style == QLatin1String("gel")) {
            paintGelBead(&painter, big, color, themeMode);
        } else {
            painter.setBrush(color);
            const qreal m = big * 0.02;              // outer AA margin
            painter.drawEllipse(QRectF(m, m, big - 2*m, big - 2*m));
        }
        painter.end();

        pm = QPixmap::fromImage(
            buf.scaled(px, px, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
        pm.setDevicePixelRatio(dpr);
    }
    return pm;
}

// A QIcon whose pixmap is used verbatim in every mode and state.
//
// This is not belt-and-braces. A QIcon built from a single pixmap gets Qt-
// generated variants, and QTabBar asks for the *selected* and *disabled* modes:
// the active tab's dot came back tinted with the palette's highlight blue, and
// the inactive ones washed out -- so a green "idle" dot rendered blue on the tab
// you were looking at. The dot's color is the whole point of the feature, so it
// is pinned for all eight combinations.
inline QIcon fixedIcon(const QPixmap& pm) {
    QIcon icon;
    for (QIcon::Mode mode : {QIcon::Normal, QIcon::Disabled, QIcon::Active, QIcon::Selected})
        for (QIcon::State state : {QIcon::Off, QIcon::On})
            icon.addPixmap(pm, mode, state);
    return icon;
}

// The display density to draw at. `widget` may be null or unparented (the tab
// bar's dots are built during setup, before the window is shown), in which
// case the primary screen is the honest answer -- drawing at 1x there would be
// a blurry dot on a HiDPI display for no reason.
inline qreal devicePixelRatioFor(const QWidget* widget) {
    const QScreen* scr = widget ? widget->screen() : nullptr;
    if (!scr) scr = QGuiApplication::primaryScreen();
    return scr ? scr->devicePixelRatio() : 1.0;
}

}  // namespace PengyStatusDot
