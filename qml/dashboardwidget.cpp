#include "dashboardwidget.h"
#include "mapzonelayer.h"

#include <QCoreApplication>
#include <QMutex>
#include <QMutexLocker>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickImageProvider>
#include <QQuickItem>
#include <algorithm>
#include <cmath>

class DashboardFrameProvider final : public QQuickImageProvider
{
public:
    DashboardFrameProvider() : QQuickImageProvider(QQuickImageProvider::Image) {}

    void publish(const QImage &frame)
    {
        QMutexLocker lock(&mutex_);
        // The producer may be a view of short-lived OpenCV storage.
        frame_ = frame.copy();
    }

    QImage requestImage(const QString &, QSize *size, const QSize &) override
    {
        QMutexLocker lock(&mutex_);
        if (size) *size = frame_.size();
        return frame_;
    }

private:
    QMutex mutex_;
    QImage frame_;
};

DashboardWidget::DashboardWidget(QWidget *parent) : QQuickWidget(parent)
{
    setObjectName(QStringLiteral("qmlDashboard"));
    setResizeMode(QQuickWidget::SizeRootObjectToView);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    rootContext()->setContextProperty(QStringLiteral("dashboard"), this);
    frames_ = new DashboardFrameProvider;
    engine()->addImageProvider(QStringLiteral("preview"), frames_);
    occupancy_ = new DashboardFrameProvider;
    engine()->addImageProvider(QStringLiteral("occupancy"), occupancy_);
    static const int layerType=qmlRegisterType<MapZoneLayer>("AmurCore.MapView",1,0,"MapZoneLayer");
    Q_UNUSED(layerType);
    setSource(QUrl(QStringLiteral("qrc:/amurcore/qml/Dashboard.qml")));
}

QSize DashboardWidget::videoSize() const
{
    const auto *item = rootObject() ? rootObject()->findChild<QQuickItem *>("videoViewport") : nullptr;
    return item ? QSize(qRound(item->width()), qRound(item->height())) : QSize{};
}

void DashboardWidget::setTelemetry(const QString &robot, const QString &base, const QString &baseDetails,
                                   const QString &battery, double fraction, bool charging, const QString &format,
                                   const QString &encoderTarget)
{
    fraction = std::isfinite(fraction) && fraction >= 0 && fraction <= 1 ? fraction : -1;
    if (robotStatus_ == robot && baseStatus_ == base && baseDetails_ == baseDetails &&
        batteryText_ == battery && batteryFraction_ == fraction && batteryCharging_ == charging &&
        videoFormat_ == format && videoEncoderTarget_ == encoderTarget) return;
    robotStatus_ = robot;
    baseStatus_ = base;
    baseDetails_ = baseDetails;
    batteryText_ = battery;
    batteryFraction_ = fraction;
    batteryCharging_ = charging;
    videoFormat_ = format;
    videoEncoderTarget_ = encoderTarget;
    emit telemetryChanged();
}

void DashboardWidget::setBatteryDetails(const QString &details)
{
    if (batteryDetails_ == details) return;
    batteryDetails_ = details;
    emit batteryDetailsChanged();
}

void DashboardWidget::setSavedRobots(const std::optional<QStringList> &labels)
{
    const QVariantMap next{{QStringLiteral("available"), labels.has_value()},
                           {QStringLiteral("more"), labels && labels->size() > SavedRobotPreviewLimit},
                           {QStringLiteral("rows"), labels ? QStringList(labels->mid(0, SavedRobotPreviewLimit)) : QStringList{}}};
    if (next == savedRobots_)
        return;
    savedRobots_ = next;
    emit savedRobotsChanged();
}

void DashboardWidget::setRobotDetails(const QString &details)
{
    if (robotDetails_ == details) return;
    robotDetails_ = details;
    emit robotDetailsChanged();
}

void DashboardWidget::setVideoSources(const QStringList &sources, int index)
{
    if (index < 0 || index >= sources.size()) index = -1;
    if (videoSources_ == sources && activeVideoSource_ == index) return;
    videoSources_ = sources;
    activeVideoSource_ = index;
    emit videoSourcesChanged();
}

void DashboardWidget::requestVideoSource(int index)
{
    if (index > 0 && index < videoSources_.size()) emit videoSourceRequested(index);
}

QString DashboardWidget::cameraReception() const
{
    switch (cameraReception_) {
    case CameraReception::Unconfigured: return QCoreApplication::translate("Dashboard", "No camera stream");
    case CameraReception::Waiting: return QCoreApplication::translate("Dashboard", "Waiting for camera frames");
    case CameraReception::Stale: return QCoreApplication::translate("Dashboard", "No recent frames. Showing the last image.");
    case CameraReception::Recent: return {};
    }
    return {};
}

void DashboardWidget::setCameraReception(bool configured, std::optional<std::chrono::milliseconds> age)
{
    constexpr std::chrono::milliseconds staleAfter{1500};
    auto next = CameraReception::Unconfigured;
    if (configured) {
        if (!age || *age < std::chrono::milliseconds{0})
            next = CameraReception::Waiting;
        else
            next = *age < staleAfter ? CameraReception::Recent : CameraReception::Stale;
    }
    if (next == cameraReception_)
        return;
    cameraReception_ = next;
    emit cameraReceptionChanged();
}

void DashboardWidget::setFrame(const QImage &frame)
{
    if (frame.isNull() && frameUrl_.isEmpty()) return;
    frames_->publish(frame);
    frameUrl_ = frame.isNull() ? QUrl{} : QUrl(QStringLiteral("image://preview/%1").arg(++frameRevision_));
    emit frameChanged();
}


void DashboardWidget::setAuthenticatedMode(bool value)
{
    if (authenticatedMode_ == value) return;
    authenticatedMode_ = value;
    if (authenticatedMode_) {
        discoveryEndpoints_.clear();
        discoveryFeedback_.clear();
    }
    emit discoveryChanged();
}

void DashboardWidget::setDiscoveryEndpoints(const QStringList &endpoints)
{
    if (authenticatedMode_ || discoveryEndpoints_ == endpoints) return;
    discoveryEndpoints_ = endpoints;
    emit discoveryChanged();
}

void DashboardWidget::setDiscoveryFeedback(const QString &feedback)
{
    if (authenticatedMode_ || discoveryFeedback_ == feedback) return;
    discoveryFeedback_ = feedback;
    emit discoveryChanged();
}

void DashboardWidget::requestDiscoveryInvite(const QString &endpoint)
{
    if (!authenticatedMode_ && !endpoint.trimmed().isEmpty())
        emit discoveryInviteRequested(endpoint.trimmed());
}


double DashboardWidget::mapWidthMeters() const
{
    const double width = grid_.width * grid_.resolution;
    return std::isfinite(width) && width > 0. ? width : 0.;
}

void DashboardWidget::setMapPreview(const MapPreview::Grid &incoming,const MapPreview::Pose &pose,
                                    MapPreview::Zones zones,const QVector<QPointF> &draft,
                                    const QString &draftRevision,const QString &appendRevision,
                                    const MapPreview::DraftHistoryChoice &undo,
                                    const MapPreview::DraftHistoryChoice &redo)
{
    const auto grid = incoming.valid() ? incoming : MapPreview::Grid{};
    const auto point = MapPreview::project(grid,pose);
    const bool rasterChanged = !grid_.sameRaster(grid);
    const bool poseChanged = mapPose_ != point;
    if (!grid.valid()) zones.clear();
    const bool transformChanged = !MapPreview::sameTransform(grid_,grid);
    const bool refreshLayers = transformChanged || zones_ != zones;
    if (rasterChanged || transformChanged) ++appendMapEpoch_;
    zones_=std::move(zones);
    const auto previousMapWidth = mapWidthMeters();
    grid_=grid;
    if (rasterChanged) {
        occupancy_->publish(MapPreview::image(grid));
        mapUrl_=grid.cells.isEmpty() ? QUrl{} : QUrl(QStringLiteral("image://occupancy/%1").arg(++mapRevision_));
    }
    if (rasterChanged || transformChanged) emit mapCoordinateFrameChanged();
    mapPose_=point;
    if (refreshLayers) {
        const auto layers=MapPreview::projectZones(grid_,zones_);
        if (mapLayers_!=layers) {
            mapLayers_=layers;
            emit mapLayersChanged();
        }
    }
    const auto waypoints=MapPreview::projectWaypoints(grid_,draft);
    if (mapWaypoints_!=waypoints) {
        mapWaypoints_=waypoints;
        emit mapWaypointsChanged();
    }
    // Only offer edits when the entire draft is shown, with no omitted rows.
    const auto displayedPoints=waypoints.value(QStringLiteral("points")).toList();
    const auto displayedCount=displayedPoints.size();
    const auto revision=displayedCount > 0 && displayedCount == draft.size() ? draftRevision : QString{};
    if (draftEditRevision_ != revision) {
        draftEditRevision_ = revision;
        emit draftEditRevisionChanged();
    }
    // Keep a typed map-frame snapshot for append, even when the draft is empty.
    draftAppendSourceRevision_ = grid.valid() && displayedCount == draft.size() &&
                                 displayedCount < MapPreview::WaypointPreviewLimit ? appendRevision : QString{};
    const auto appendToken = draftAppendSourceRevision_.isEmpty() ? QString{} :
        draftAppendSourceRevision_ + QLatin1Char(':') + QString::number(appendMapEpoch_);
    if (draftAppendRevision_ != appendToken) {
        draftAppendRevision_ = appendToken;
        emit draftAppendRevisionChanged();
    }
    const auto validHistory = [&](const MapPreview::DraftHistoryChoice &choice) {
        if (!grid.valid() || displayedCount != draft.size() || displayedCount > MapPreview::WaypointPreviewLimit ||
            choice.revision.isEmpty() || choice.target.size() > MapPreview::WaypointPreviewLimit)
            return QString{};
        for (const auto &p : choice.target)
            if (!MapPreview::project(grid,{true,p.x(),p.y()}).value(QStringLiteral("valid")).toBool())
                return QString{};
        return choice.revision;
    };
    draftUndoSource_ = validHistory(undo);
    draftRedoSource_ = validHistory(redo);
    const auto mapBound = [this](const QString &source) {
        return source.isEmpty() ? QString{} : source + QLatin1Char(':') + QString::number(appendMapEpoch_);
    };
    // In-place coordinate edits are bound to the map frame actually shown.
    const auto coordinateToken = mapBound(draftEditRevision_);
    if (draftCoordinateRevision_ != coordinateToken) {
        draftCoordinateRevision_ = coordinateToken;
        emit draftCoordinateRevisionChanged();
    }
    // Clearing must be one reversible edit. Do not offer it if existing points
    // cannot be restored by the map-bound Undo path.
    const auto clearToken = grid.valid() && displayedCount <= MapPreview::WaypointPreviewLimit &&
        std::all_of(displayedPoints.cbegin(),displayedPoints.cend(),[](const QVariant &point) {
            return point.toMap().value(QStringLiteral("valid")).toBool();
        }) ? mapBound(draftEditRevision_) : QString{};
    if (draftClearRevision_ != clearToken) {
        draftClearRevision_ = clearToken;
        emit draftClearRevisionChanged();
    }
    const auto undoToken = mapBound(draftUndoSource_);
    const auto redoToken = mapBound(draftRedoSource_);
    if (draftUndoRevision_ != undoToken || draftRedoRevision_ != redoToken) {
        draftUndoRevision_ = undoToken;
        draftRedoRevision_ = redoToken;
        emit draftHistoryChanged();
    }
    if (rasterChanged || poseChanged) emit mapPreviewChanged();
    if (previousMapWidth != mapWidthMeters()) emit mapMetricScaleChanged();
}

QString DashboardWidget::draftHistorySource(bool redo, const QString &revision) const
{
    if (revision.isEmpty() || revision != (redo ? draftRedoRevision_ : draftUndoRevision_))
        return {};
    return redo ? draftRedoSource_ : draftUndoSource_;
}

QString DashboardWidget::draftClearSource(const QString &revision) const
{
    return revision.isEmpty() || revision != draftClearRevision_ ? QString{} : draftEditRevision_;
}

void DashboardWidget::requestDraftClear(const QString &revision)
{
    if (!draftClearSource(revision).isEmpty())
        emit draftClearRequested(revision);
}

void DashboardWidget::requestDraftHistory(bool redo, const QString &revision)
{
    if (!draftHistorySource(redo,revision).isEmpty())
        emit draftHistoryRequested(redo,revision);
}

void DashboardWidget::requestDraftWaypointReorder(int ordinal, int direction, const QString &revision)
{
    const auto count = mapWaypoints_.value(QStringLiteral("points")).toList().size();
    if (revision.isEmpty() || revision != draftEditRevision_ ||
        ordinal < 1 || ordinal > count || (direction != -1 && direction != 1) ||
        ordinal + direction < 1 || ordinal + direction > count) return;
    emit draftWaypointReorderRequested(ordinal, direction, revision);
}

bool DashboardWidget::allowsDraftWaypointAppend(double x, double y, const QString &revision) const
{
    return !revision.isEmpty() && revision == draftAppendRevision_ &&
        MapPreview::project(grid_, {true,x,y}).value(QStringLiteral("valid")).toBool();
}

QVariantMap DashboardWidget::mapCoordinateAt(double u, double v, const QString &frame) const
{
    // v grows toward the bottom of the vertically flipped occupancy raster.
    if (!grid_.valid() || frame != mapCoordinateFrame() ||
        !(u >= 0. && u < 1. && v > 0. && v <= 1.)) return {};
    const double east = u * grid_.width * grid_.resolution;
    const double north = (1. - v) * grid_.height * grid_.resolution;
    const double c = std::cos(grid_.yaw), s = std::sin(grid_.yaw);
    const double x = grid_.x + c*east - s*north;
    const double y = grid_.y + s*east + c*north;
    if (!MapPreview::project(grid_, {true,x,y}).value(QStringLiteral("valid")).toBool()) return {};
    return {{QStringLiteral("x"),x},{QStringLiteral("y"),y}};
}

QVariantMap DashboardWidget::draftPointFromMap(double u, double v, const QString &revision) const
{
    if (revision.isEmpty() || revision != draftAppendRevision_) return {};
    const auto point = mapCoordinateAt(u,v,mapCoordinateFrame());
    if (point.isEmpty() || !allowsDraftWaypointAppend(point.value(QStringLiteral("x")).toDouble(),
                                                    point.value(QStringLiteral("y")).toDouble(), revision))
        return {};
    return point;
}

bool DashboardWidget::requestDraftWaypointAppend(double x, double y, const QString &revision)
{
    if (!allowsDraftWaypointAppend(x,y,revision)) return false;
    // The direct GUI-thread handler refreshes the snapshot and validates again.
    emit draftWaypointAppendRequested(x,y,revision);
    return true;
}

void DashboardWidget::requestDraftWaypointRemove(int ordinal, const QString &revision)
{
    const auto count = mapWaypoints_.value(QStringLiteral("points")).toList().size();
    if (revision.isEmpty() || revision != draftEditRevision_ || ordinal < 1 || ordinal > count) return;
    emit draftWaypointRemoveRequested(ordinal, revision);
}

bool DashboardWidget::allowsDraftWaypointEdit(int ordinal, double x, double y, const QString &revision) const
{
    const auto count = mapWaypoints_.value(QStringLiteral("points")).toList().size();
    if (revision.isEmpty() || revision != draftCoordinateRevision_ || ordinal < 1 || ordinal > count)
        return false;
    return MapPreview::project(grid_, {true,x,y}).value(QStringLiteral("valid")).toBool();
}

bool DashboardWidget::requestDraftWaypointEdit(int ordinal, double x, double y, const QString &revision)
{
    if (!allowsDraftWaypointEdit(ordinal,x,y,revision)) return false;
    emit draftWaypointEditRequested(ordinal,x,y,revision);
    return true;
}

void DashboardWidget::setNavigationStatus(const QString &status)
{
    if (navigationStatus_ == status) return;
    navigationStatus_ = status;
    emit navigationStatusChanged();
}

void DashboardWidget::setJoystickStatus(const QString &status)
{
    if (joystickStatus_ == status) return;
    joystickStatus_ = status;
    emit joystickStatusChanged();
}

void DashboardWidget::setLeaseObservation(const QString &status)
{
    if (leaseObservation_ == status) return;
    leaseObservation_ = status;
    emit leaseObservationChanged();
}

void DashboardWidget::setLocalDeadmanStatus(const QString &status)
{
    if (localDeadmanStatus_ == status) return;
    localDeadmanStatus_ = status;
    emit localDeadmanStatusChanged();
}

void DashboardWidget::setJoystickInputVisible(bool visible)
{
    monitoringJoystickInput_ = visible;
    if (!visible) setJoystickInputDetails({});
}

void DashboardWidget::setJoystickInputDetails(const QString &details)
{
    if ((!monitoringJoystickInput_ && !details.isEmpty()) || joystickInputDetails_ == details)
        return;
    joystickInputDetails_ = details;
    emit joystickInputDetailsChanged();
}

void DashboardWidget::setSavedJoystickProfiles(const QString &summary)
{
    if (savedJoystickProfiles_ == summary) return;
    savedJoystickProfiles_ = summary;
    emit savedJoystickProfilesChanged();
}
