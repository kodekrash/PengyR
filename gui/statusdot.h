// Shared painter for sidebar and per-tab status indicators.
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
inline QColor blendWithWhite(const QColor& c,double a){auto m=[&](int x){return qRound(x+(255-x)*a);};return QColor(m(c.red()),m(c.green()),m(c.blue()),c.alpha());}
inline QColor blendWithBlack(const QColor& c,double a){auto m=[&](int x){return qRound(x*(1-a));};return QColor(m(c.red()),m(c.green()),m(c.blue()),c.alpha());}
inline QColor boostSaturation(const QColor& c,double f){int h=0,s=0,v=0,a=0;c.getHsv(&h,&s,&v,&a);return QColor::fromHsv(h,qMin(255,qRound(s*f)),v,a);}
inline QColor gateAndBoost(const QColor& c,double f){int mx=qMax(qMax(c.red(),c.green()),c.blue()),mn=qMin(qMin(c.red(),c.green()),c.blue());return mx-mn<=40?c:boostSaturation(c,f);}
inline QColor withAlpha(const QColor& c,int a){QColor x=c;x.setAlpha(a);return x;}
inline void paintGelBead(QPainter* p,int big,const QColor& base,const QString& mode){bool dark=mode!="light";QColor tint=gateAndBoost(base,dark?1.6:1.3);qreal m=big*.02;QRectF bead(m,m,big-2*m,big-2*m);QLinearGradient g(0,bead.top(),0,bead.bottom());g.setColorAt(0,withAlpha(blendWithWhite(tint,dark?.30:.18),dark?238:226));g.setColorAt(.55,withAlpha(tint,dark?238:226));g.setColorAt(1,withAlpha(blendWithBlack(tint,dark?.22:.15),dark?238:226));p->setBrush(g);p->setPen(Qt::NoPen);p->drawEllipse(bead);p->setClipping(true);QPainterPath path;path.addEllipse(bead);p->setClipPath(path);QRadialGradient glint(big*.38,big*.24,big*.30);glint.setColorAt(0,withAlpha(QColor(255,255,255),dark?130:160));glint.setColorAt(1,QColor(255,255,255,0));p->setBrush(glint);p->drawRect(QRectF(0,0,big,big));QRadialGradient bounce(big*.5,big*.84,big*.32);bounce.setColorAt(0,withAlpha(QColor(255,255,255),dark?26:36));bounce.setColorAt(1,QColor(255,255,255,0));p->setBrush(bounce);p->drawRect(QRectF(0,0,big,big));}
inline QPixmap render(int diameter,qreal dpr,const QColor& color,const QString& style,const QString& mode){int px=qMax(1,qRound(diameter*dpr));QPixmap pm(px,px);pm.setDevicePixelRatio(dpr);pm.fill(Qt::transparent);if(color.isValid()&&color.alpha()>0){int big=qMax(px,qRound(px*4.0));QImage b(big,big,QImage::Format_ARGB32_Premultiplied);b.fill(Qt::transparent);QPainter p(&b);p.setRenderHint(QPainter::Antialiasing,true);p.setPen(Qt::NoPen);if(style=="gel")paintGelBead(&p,big,color,mode);else{p.setBrush(color);qreal m=big*.02;p.drawEllipse(QRectF(m,m,big-2*m,big-2*m));}p.end();pm=QPixmap::fromImage(b.scaled(px,px,Qt::IgnoreAspectRatio,Qt::SmoothTransformation));pm.setDevicePixelRatio(dpr);}return pm;}
inline QIcon fixedIcon(const QPixmap& p){QIcon i;for(QIcon::Mode m:{QIcon::Normal,QIcon::Disabled,QIcon::Active,QIcon::Selected})for(QIcon::State s:{QIcon::Off,QIcon::On})i.addPixmap(p,m,s);return i;}
inline qreal devicePixelRatioFor(const QWidget* w){const QScreen* s=w?w->screen():nullptr;if(!s)s=QGuiApplication::primaryScreen();return s?s->devicePixelRatio():1.0;}
}
