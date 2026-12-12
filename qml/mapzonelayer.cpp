#include "mapzonelayer.h"

#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <algorithm>

MapZoneLayer::MapZoneLayer(QQuickItem *parent) : QQuickPaintedItem(parent)
{
    setAcceptedMouseButtons(Qt::NoButton);
    setAntialiasing(true);
    setFillColor(Qt::transparent);
}

void MapZoneLayer::setMapRect(const QRectF &rect)
{
    if (mapRect_==rect) return;
    mapRect_=rect;
    emit mapRectChanged();
    update();
}

void MapZoneLayer::setLayers(const QVariantMap &value)
{
    if (layers_==value) return;
    layers_=value;
    emit layersChanged();
    update();
}

void MapZoneLayer::changeLayer(bool &current,bool wanted)
{
    if (current==wanted) return;
    current=wanted;
    emit visibilityChanged();
    update();
}

void MapZoneLayer::setShowContours(bool on) { changeLayer(contours_,on); }
void MapZoneLayer::setShowFill(bool on) { changeLayer(fill_,on); }
void MapZoneLayer::setShowNames(bool on) { changeLayer(names_,on); }
void MapZoneLayer::setShowPassages(bool on) { changeLayer(passages_,on); }

void MapZoneLayer::paint(QPainter *p)
{
    const auto clip=boundingRect().intersected(mapRect_);
    if (clip.isEmpty() || !(contours_ || fill_ || names_ || passages_)) return;
    const auto screen=[&](QPointF pt) {
        return QPointF(mapRect_.x()+pt.x()*mapRect_.width(),mapRect_.y()+pt.y()*mapRect_.height());
    };
    const auto geometry=[&](const QVariant &data) {
        const auto points=data.toList();
        QPolygonF polygon;
        polygon.reserve(points.size());
        for (const auto &point:points) polygon << screen(point.toPointF());
        return polygon;
    };

    p->save();
    p->setClipRect(clip);
    p->setRenderHint(QPainter::Antialiasing,true);

    const auto zones=layers_.value(QStringLiteral("zones")).toList();
    if (contours_ || fill_) for (const auto &element:zones) {
        const auto zone=element.toMap();
        const auto poly=geometry(zone.value(QStringLiteral("polygon")));
        if (!poly.boundingRect().intersects(clip)) continue;
        const auto color=zone.value(QStringLiteral("color")).value<QColor>();
        auto tint=color.darker(132);
        tint.setAlpha(106);
        auto stroke=color.darker(180);
        stroke.setAlpha(235);
        if (contours_) p->setPen(QPen(stroke,1.5));
        else p->setPen(Qt::NoPen);
        if (fill_) p->setBrush(tint);
        else p->setBrush(Qt::NoBrush);
        p->drawPolygon(poly,Qt::OddEvenFill);
    }

    if (passages_) for (const auto &element:layers_.value(QStringLiteral("passages")).toList()) {
        const auto opening=geometry(element.toMap().value(QStringLiteral("geometry")));
        if (opening.isEmpty() || !clip.intersects(opening.boundingRect().adjusted(-6,-6,6,6))) continue;
        const QColor border(36,26,10), gold(255,189,50);
        if (opening.size()>1) {
            p->setPen(QPen(border,4.5,Qt::SolidLine,Qt::RoundCap));
            p->drawPolyline(opening);
            p->setPen(QPen(gold,2.5,Qt::SolidLine,Qt::RoundCap));
            p->drawPolyline(opening);
        }
        const auto a=opening.size()>1 ? (opening[0]+opening[1])*.5 : opening[0];
        QPolygonF marker;
        marker << a+QPointF(0,-5) << a+QPointF(5,0) << a+QPointF(0,5) << a+QPointF(-5,0);
        p->setBrush(gold);
        p->setPen(QPen(border,1.2));
        p->drawPolygon(marker);
    }

    if (names_) {
        const QFontMetrics metrics(p->font());
        QVector<QRectF> placed;
        for (const auto &element:zones) {
            const auto zone=element.toMap();
            const auto title=zone.value(QStringLiteral("name")).toString();
            const auto anchor=zone.value(QStringLiteral("labelAt"));
            if (!anchor.isValid() || title.isEmpty()) continue;
            const auto poly=geometry(zone.value(QStringLiteral("polygon")));
            const auto bounds=poly.boundingRect();
            if (!bounds.intersects(clip) || bounds.width()<40 || bounds.height()<metrics.height()+6) continue;
            const auto label=metrics.elidedText(title,Qt::ElideRight,int(std::min(220.,bounds.width()-8.)));
            const QSizeF size(metrics.horizontalAdvance(label)+8,metrics.height()+6);
            const auto pt=screen(anchor.toPointF());
            const QRectF box(pt-QPointF(size.width()*.5,size.height()*.5),size);
            if (!clip.contains(box) || std::any_of(placed.cbegin(),placed.cend(),
                                                   [&](const QRectF &r) { return r.intersects(box); })) continue;
            QPainterPath interior;
            interior.addPolygon(poly);
            interior.closeSubpath();
            if (!interior.contains(box)) continue;
            p->setPen(Qt::NoPen);
            p->setBrush(QColor(22,25,31,224));
            p->drawRoundedRect(box,3,3);
            p->setPen(Qt::white);
            p->drawText(box,Qt::AlignCenter,label);
            placed.append(box.adjusted(-3,-3,3,3));
        }
    }
    p->restore();
}
