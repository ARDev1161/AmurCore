#pragma once

#include <QByteArray>
#include <QImage>
#include <QVariantMap>
#include <QVector>
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace MapPreview {
struct Grid {
    quint32 width = 0, height = 0;
    double resolution = 0, x = 0, y = 0, yaw = 0;
    QByteArray cells;

    static bool validSize(quint32 w, quint32 h, quint64 n)
    {
        const auto area = quint64(w)*h;
        return w && h && w <= 4096 && h <= 4096 && area <= 4194304 && area == n;
    }

    bool valid() const
    {
        return validSize(width,height,cells.size()) && resolution > 0 &&
               std::isfinite(resolution) && std::isfinite(x) && std::isfinite(y) && std::isfinite(yaw);
    }

    bool sameRaster(const Grid &other) const
    {
        return width == other.width && height == other.height && cells == other.cells;
    }
};

struct DraftHistoryChoice {
    QString revision;
    QVector<QPointF> target;
};

struct Pose {
    bool present = false;
    double x = 0, y = 0;
    bool hasHeading = false;
    double yaw = 0;
};

inline QImage image(const Grid &g)
{
    if (!g.valid()) return {};
    QImage result(int(g.width),int(g.height),QImage::Format_Grayscale8);
    if (result.isNull()) return {};
    for (quint32 y=0; y<g.height; ++y) {
        auto *out = result.scanLine(int(g.height-1-y));
        const auto *in = reinterpret_cast<const unsigned char *>(g.cells.constData()+y*g.width);
        for (quint32 x=0; x<g.width; ++x)
            out[x] = in[x] <= 100 ? 255 - int(in[x])*255/100 : 128;
    }
    return result;
}

inline QVariantMap project(const Grid &g,const Pose &p)
{
    if (!g.valid() || !p.present || !std::isfinite(p.x) || !std::isfinite(p.y))
        return {{QStringLiteral("valid"),false}};
    const double dx=p.x-g.x, dy=p.y-g.y, c=std::cos(g.yaw), s=std::sin(g.yaw);
    const double x=(c*dx+s*dy)/g.resolution, y=(-s*dx+c*dy)/g.resolution;
    if (!(x>=0 && x<g.width && y>=0 && y<g.height))
        return {{QStringLiteral("valid"),false}};
    const bool heading=p.hasHeading && std::isfinite(p.yaw);
    return {{QStringLiteral("valid"),true},
            {QStringLiteral("u"),x/g.width}, {QStringLiteral("v"),1-y/g.height},
            {QStringLiteral("heading"),heading},
            {QStringLiteral("degrees"),heading ? (g.yaw-p.yaw)*57.29577951308232 : 0.}};
}

inline constexpr int WaypointPreviewLimit=128;

inline QVariantMap projectWaypoints(const Grid &grid,const QVector<QPointF> &draft)
{
    QVariantList points;
    if (!grid.valid()) return {{QStringLiteral("points"),points},{QStringLiteral("more"),false}};
    const int count=std::min(WaypointPreviewLimit,draft.size());
    points.reserve(count);
    for (int i=0;i<count;++i) {
        const auto &source=draft[i];
        if (!std::isfinite(source.x()) || !std::isfinite(source.y())) continue;
        auto point=project(grid,{true,source.x(),source.y()});
        point.insert(QStringLiteral("ordinal"),i+1);
        point.insert(QStringLiteral("x"),source.x());
        point.insert(QStringLiteral("y"),source.y());
        points.push_back(point);
    }
    return {{QStringLiteral("points"),points},{QStringLiteral("more"),draft.size()>WaypointPreviewLimit}};
}
} // namespace MapPreview
