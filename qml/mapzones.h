// Read-only zone snapshot and projection. No Qt Quick or transport ownership.
#pragma once

#include "mappreview.h"

#include <QColor>
#include <QHash>
#include <QPointF>
#include <QPolygonF>
#include <QSet>
#include <QVector>
#include <algorithm>
#include <cstddef>
#include <optional>
#include <utility>

namespace MapPreview {
struct Passage {
    quint64 targetId = 0;
    QPolygonF geometry;
    bool operator==(const Passage &other) const {
        return targetId == other.targetId && geometry == other.geometry;
    }
};

struct Zone {
    quint64 id = 0;
    QString name;
    QColor color;
    QPolygonF polygon;
    std::optional<QPointF> centroid;
    QVector<Passage> passages;
    bool operator==(const Zone &other) const {
        return id == other.id && name == other.name && color == other.color &&
            polygon == other.polygon && centroid == other.centroid && passages == other.passages;
    }
};
using Zones = QVector<Zone>;

constexpr int maxZones = 512;
constexpr int maxZonePoints = 2048;
constexpr int maxPassagePoints = 128;
constexpr int maxPassagesPerZone = 64;
constexpr int maxSnapshotPoints = 32768;
constexpr int maxSnapshotPassages = 1024;

// Called within the existing map mutex: bounded copy only. Projection and
// painting are performed after the mutex is released. The template keeps
// this view helper independent of the generated protobuf target.
template <class ZoneMap>
Zones snapshotZones(const ZoneMap &input)
{
    if (input.zones_size() > maxZones) return {};
    Zones output;
    output.reserve(input.zones_size());
    int pointBudget=maxSnapshotPoints, passageBudget=maxSnapshotPassages;
    const auto channel=[](quint32 n) { return int(std::min(n,quint32(255))); };
    const auto pointCopy=[&](const auto &points,int maxCount) {
        QPolygonF geometry;
        if (points.size()>maxCount || points.size()>pointBudget) return geometry;
        pointBudget-=points.size();
        geometry.reserve(points.size());
        for (const auto &p:points) {
            if (!std::isfinite(p.x()) || !std::isfinite(p.y())) return QPolygonF{};
            geometry << QPointF(p.x(),p.y());
        }
        return geometry;
    };
    for (const auto &src:input.zones()) {
        if (src.chain_code_size()>pointBudget || src.passages_size()>passageBudget) return {};
        if (src.id()==0 || src.passages_size()>maxPassagesPerZone) continue;
        Zone zone;
        zone.id=src.id();
        zone.polygon=pointCopy(src.chain_code(),maxZonePoints);
        if (zone.polygon.size()<3) continue;
        zone.name=QString::fromUtf8(src.name().data(),int(std::min<std::size_t>(src.name().size(),256))).simplified();
        zone.color=QColor(channel(src.color().r()), channel(src.color().g()), channel(src.color().b()));
        if (src.has_centroid() && std::isfinite(src.centroid().x()) && std::isfinite(src.centroid().y()))
            zone.centroid=QPointF(src.centroid().x(),src.centroid().y());
        passageBudget-=src.passages_size();
        for (const auto &ns:src.passages()) {
            if (ns.chain_code_size()>pointBudget) return {};
            auto geometry=pointCopy(ns.chain_code(),maxPassagePoints);
            if (!geometry.isEmpty()) zone.passages.push_back({ns.to_id(),std::move(geometry)});
        }
        output.push_back(std::move(zone));
    }
    return output;
}

inline bool sameTransform(const Grid &a,const Grid &b)
{
    return a.width==b.width && a.height==b.height && a.resolution==b.resolution &&
           a.x==b.x && a.y==b.y && a.yaw==b.yaw;
}

inline std::optional<QPointF> labelAnchor(const QPolygonF &polygon,const std::optional<QPointF> &hint)
{
    if (hint && polygon.containsPoint(*hint,Qt::OddEvenFill)) return hint;
    const auto bounds=polygon.boundingRect();
    if (polygon.containsPoint(bounds.center(),Qt::OddEvenFill)) return bounds.center();
    // A concave room can have its bounding-box center outside: use the
    // center of a wide interior scanline instead.
    double bestWidth=0.;
    std::optional<QPointF> best;
    for (int row=1;row<10;++row) {
        const double y=bounds.top()+bounds.height()*row/10.;
        QVector<double> crossings;
        for (int i=0;i<polygon.size();++i) {
            const auto a=polygon[i], b=polygon[(i+1)%polygon.size()];
            if ((a.y()>y)!=(b.y()>y))
                crossings.push_back(a.x()+(b.x()-a.x())*(y-a.y())/(b.y()-a.y()));
        }
        std::sort(crossings.begin(),crossings.end());
        for (int i=1;i<crossings.size();i+=2) {
            const auto width=crossings[i]-crossings[i-1];
            const QPointF candidate((crossings[i]+crossings[i-1])*.5,y);
            if (width>bestWidth) {
                bestWidth=width;
                best=candidate;
            }
        }
    }
    return best && polygon.containsPoint(*best,Qt::OddEvenFill) ? best : std::nullopt;
}

inline QVariantMap projectZones(const Grid &grid,const Zones &source)
{
    QVariantList zones, passages;
    if (!grid.valid() || source.size()>maxZones)
        return {{QStringLiteral("zones"),zones},{QStringLiteral("passages"),passages}};

    const double c=std::cos(grid.yaw), s=std::sin(grid.yaw),
                 width=grid.width*grid.resolution, height=grid.height*grid.resolution;
    const auto normalize=[&](QPointF p) -> std::optional<QPointF> {
        const double dx=p.x()-grid.x, dy=p.y()-grid.y;
        const QPointF q((c*dx+s*dy)/width,1-(-s*dx+c*dy)/height);
        // Permit sensible contours crossing the grid border; clip at paint
        // time. Reject extreme/malformed coordinates before entering Qt.
        if (!std::isfinite(q.x()) || !std::isfinite(q.y()) ||
            std::abs(q.x())>8 || std::abs(q.y())>8) return {};
        return q;
    };
    const auto convert=[&](const QPolygonF &points) {
        QPolygonF out;
        out.reserve(points.size());
        for (const auto &p:points) {
            const auto q=normalize(p);
            if (!q) return QPolygonF{};
            out << *q;
        }
        return out;
    };
    const auto individuals=[](const QPolygonF &poly) {
        QVariantList out;
        out.reserve(poly.size());
        for (const auto &p:poly) out.push_back(p);
        return out;
    };

    QHash<quint64,int> count;
    for (const auto &z:source) ++count[z.id];
    QSet<quint64> admitted;
    const QRectF gridRect(0,0,1,1);
    for (const auto &z:source) {
        if (!z.id || count.value(z.id)!=1 || z.polygon.size()>maxZonePoints) continue;
        const auto poly=convert(z.polygon);
        if (poly.size()<3 || !gridRect.intersects(poly.boundingRect())) continue;
        const auto anchor=labelAnchor(poly,z.centroid ? normalize(*z.centroid) : std::nullopt);
        QVariantMap row{
            {QStringLiteral("id"),QString::number(z.id)}, // no JS Number coercion
            {QStringLiteral("name"),z.name},{QStringLiteral("color"),z.color},
            {QStringLiteral("polygon"),individuals(poly)}};
        if (anchor) row.insert(QStringLiteral("labelAt"),*anchor);
        zones.push_back(row);
        admitted.insert(z.id);
    }
    for (const auto &z:source) {
        if (!admitted.contains(z.id)) continue;
        for (const auto &link:z.passages) {
            if (z.id==link.targetId || !admitted.contains(link.targetId) ||
                link.geometry.size()>maxPassagePoints) continue;
            const auto geometry=convert(link.geometry);
            if (geometry.isEmpty()) continue;
            passages.push_back(QVariantMap{{QStringLiteral("zoneId"),QString::number(z.id)},
                {QStringLiteral("targetId"),QString::number(link.targetId)},
                {QStringLiteral("geometry"),individuals(geometry)}});
        }
    }
    return {{QStringLiteral("zones"),zones},{QStringLiteral("passages"),passages}};
}
} // namespace MapPreview
