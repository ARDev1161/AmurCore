// The only object supplied to the Qt Quick dashboard. It has no motion API.
#pragma once

#include "mapzones.h"

#include <QImage>
#include <QQuickWidget>
#include <QStringList>
#include <QUrl>
#include <chrono>
#include <optional>

class DashboardFrameProvider;

class DashboardWidget final : public QQuickWidget
{
    Q_OBJECT
    Q_PROPERTY(QString robotStatus READ robotStatus NOTIFY telemetryChanged)
    Q_PROPERTY(QString baseStatus READ baseStatus NOTIFY telemetryChanged)
    Q_PROPERTY(QString baseDetails READ baseDetails NOTIFY telemetryChanged)
    Q_PROPERTY(QString batteryText READ batteryText NOTIFY telemetryChanged)
    Q_PROPERTY(double batteryFraction READ batteryFraction NOTIFY telemetryChanged)
    Q_PROPERTY(bool batteryCharging READ batteryCharging NOTIFY telemetryChanged)
    Q_PROPERTY(QString batteryDetails READ batteryDetails NOTIFY batteryDetailsChanged)
    Q_PROPERTY(QString robotDetails READ robotDetails NOTIFY robotDetailsChanged)
    Q_PROPERTY(QString videoFormat READ videoFormat NOTIFY telemetryChanged)
    Q_PROPERTY(QString videoEncoderTarget READ videoEncoderTarget NOTIFY telemetryChanged)
    Q_PROPERTY(QString cameraReception READ cameraReception NOTIFY cameraReceptionChanged)
    Q_PROPERTY(QStringList videoSources READ videoSources NOTIFY videoSourcesChanged)
    Q_PROPERTY(int activeVideoSource READ activeVideoSource NOTIFY videoSourcesChanged)
    Q_PROPERTY(bool authenticatedMode READ authenticatedMode NOTIFY discoveryChanged)
    Q_PROPERTY(QStringList discoveryEndpoints READ discoveryEndpoints NOTIFY discoveryChanged)
    Q_PROPERTY(QString discoveryFeedback READ discoveryFeedback NOTIFY discoveryChanged)
    Q_PROPERTY(QVariantMap savedRobots READ savedRobots NOTIFY savedRobotsChanged)
    Q_PROPERTY(QUrl frameUrl READ frameUrl NOTIFY frameChanged)
    Q_PROPERTY(QUrl mapUrl READ mapUrl NOTIFY mapPreviewChanged)
    Q_PROPERTY(double mapWidthMeters READ mapWidthMeters NOTIFY mapMetricScaleChanged)
    Q_PROPERTY(QString mapCoordinateFrame READ mapCoordinateFrame NOTIFY mapCoordinateFrameChanged)
    Q_PROPERTY(QVariantMap mapPose READ mapPose NOTIFY mapPreviewChanged)
    Q_PROPERTY(QVariantMap mapLayers READ mapLayers NOTIFY mapLayersChanged)
    Q_PROPERTY(QVariantMap mapWaypoints READ mapWaypoints NOTIFY mapWaypointsChanged)
    Q_PROPERTY(QString draftClearRevision READ draftClearRevision NOTIFY draftClearRevisionChanged)
    Q_PROPERTY(QString draftEditRevision READ draftEditRevision NOTIFY draftEditRevisionChanged)
    Q_PROPERTY(QString draftCoordinateRevision READ draftCoordinateRevision NOTIFY draftCoordinateRevisionChanged)
    Q_PROPERTY(QString draftAppendRevision READ draftAppendRevision NOTIFY draftAppendRevisionChanged)
    Q_PROPERTY(QString draftUndoRevision READ draftUndoRevision NOTIFY draftHistoryChanged)
    Q_PROPERTY(QString draftRedoRevision READ draftRedoRevision NOTIFY draftHistoryChanged)
    Q_PROPERTY(QString navigationStatus READ navigationStatus NOTIFY navigationStatusChanged)
    Q_PROPERTY(QString joystickStatus READ joystickStatus NOTIFY joystickStatusChanged)
    Q_PROPERTY(QString localDeadmanStatus READ localDeadmanStatus NOTIFY localDeadmanStatusChanged)
    Q_PROPERTY(QString leaseObservation READ leaseObservation NOTIFY leaseObservationChanged)
    Q_PROPERTY(QString joystickInputDetails READ joystickInputDetails NOTIFY joystickInputDetailsChanged)
    Q_PROPERTY(QString savedJoystickProfiles READ savedJoystickProfiles NOTIFY savedJoystickProfilesChanged)

public:
    explicit DashboardWidget(QWidget *parent = nullptr);
    QString robotStatus() const { return robotStatus_; }
    QString baseStatus() const { return baseStatus_; }
    QString baseDetails() const { return baseDetails_; }
    QString batteryText() const { return batteryText_; }
    double batteryFraction() const { return batteryFraction_; }
    bool batteryCharging() const { return batteryCharging_; }
    QString batteryDetails() const { return batteryDetails_; }
    QString robotDetails() const { return robotDetails_; }
    QString videoFormat() const { return videoFormat_; }
    QString videoEncoderTarget() const { return videoEncoderTarget_; }
    QString cameraReception() const;
    void setCameraReception(bool configured, std::optional<std::chrono::milliseconds> age);
    QStringList videoSources() const { return videoSources_; }
    int activeVideoSource() const { return activeVideoSource_; }
    bool authenticatedMode() const { return authenticatedMode_; }
    QStringList discoveryEndpoints() const { return discoveryEndpoints_; }
    QString discoveryFeedback() const { return discoveryFeedback_; }
    static constexpr int SavedRobotPreviewLimit = 100;
    QVariantMap savedRobots() const { return savedRobots_; }
    void setSavedRobots(const std::optional<QStringList> &labels);
    QUrl frameUrl() const { return frameUrl_; }
    QSize videoSize() const;
    QUrl mapUrl() const { return mapUrl_; }
    double mapWidthMeters() const;
    QVariantMap mapPose() const { return mapPose_; }
    const QByteArray &mapCells() const { return grid_.cells; }
    QVariantMap mapLayers() const { return mapLayers_; }
    QVariantMap mapWaypoints() const { return mapWaypoints_; }
    QString draftClearRevision() const { return draftClearRevision_; }
    QString draftClearSource(const QString &revision) const;
    QString draftEditRevision() const { return draftEditRevision_; }
    QString draftCoordinateRevision() const { return draftCoordinateRevision_; }
    QString draftAppendRevision() const { return draftAppendRevision_; }
    QString draftAppendSourceRevision() const { return draftAppendSourceRevision_; }
    QString draftUndoRevision() const { return draftUndoRevision_; }
    QString draftRedoRevision() const { return draftRedoRevision_; }
    QString draftHistorySource(bool redo, const QString &revision) const;
    QString navigationStatus() const { return navigationStatus_; }
    void setNavigationStatus(const QString &status);
    QString joystickStatus() const { return joystickStatus_; }
    void setJoystickStatus(const QString &status);
    QString localDeadmanStatus() const { return localDeadmanStatus_; }
    void setLocalDeadmanStatus(const QString &status);
    QString leaseObservation() const { return leaseObservation_; }
    void setLeaseObservation(const QString &status);
    QString joystickInputDetails() const { return joystickInputDetails_; }
    bool monitoringJoystickInput() const { return monitoringJoystickInput_; }
    void setJoystickInputDetails(const QString &details);
    Q_INVOKABLE void setJoystickInputVisible(bool visible);
    QString savedJoystickProfiles() const { return savedJoystickProfiles_; }
    void setSavedJoystickProfiles(const QString &summary);
    void setMapPreview(const MapPreview::Grid &grid,const MapPreview::Pose &pose,
                       MapPreview::Zones zones={},const QVector<QPointF> &draft={},
                       const QString &draftRevision={}, const QString &appendRevision={},
                       const MapPreview::DraftHistoryChoice &undo={}, const MapPreview::DraftHistoryChoice &redo={});

    void setTelemetry(const QString &robot, const QString &base, const QString &baseDetails,
                      const QString &battery, double fraction, bool charging, const QString &format,
                      const QString &encoderTarget = {});
    void setBatteryDetails(const QString &details);
    void setRobotDetails(const QString &details);
    void setVideoSources(const QStringList &sources, int index);
    void setFrame(const QImage &frame);

    Q_INVOKABLE void requestDraftClear(const QString &revision);
    Q_INVOKABLE void requestDraftHistory(bool redo, const QString &revision);
    QString mapCoordinateFrame() const { return QString::number(appendMapEpoch_); }
    Q_INVOKABLE QVariantMap mapCoordinateAt(double u, double v, const QString &frame) const;
    Q_INVOKABLE QVariantMap draftPointFromMap(double u, double v, const QString &revision) const;
    Q_INVOKABLE bool requestDraftWaypointAppend(double x, double y, const QString &revision);
    bool allowsDraftWaypointAppend(double x, double y, const QString &revision) const;
    Q_INVOKABLE void requestDraftWaypointRemove(int ordinal, const QString &revision);
    Q_INVOKABLE bool requestDraftWaypointEdit(int ordinal, double x, double y, const QString &revision);
    bool allowsDraftWaypointEdit(int ordinal, double x, double y, const QString &revision) const;
    Q_INVOKABLE void requestDraftWaypointReorder(int ordinal, int direction, const QString &revision);
    Q_INVOKABLE void requestVideoSource(int index);
    Q_INVOKABLE void requestDiscoveryInvite(const QString &endpoint);
    void setAuthenticatedMode(bool value);
    void setDiscoveryEndpoints(const QStringList &endpoints);
    void setDiscoveryFeedback(const QString &feedback);

signals:
    void telemetryChanged();
    void batteryDetailsChanged();
    void robotDetailsChanged();
    void videoSourcesChanged();
    void cameraReceptionChanged();
    void frameChanged();
    void navigationRequested();
    void mapPreviewChanged();
    void mapCoordinateFrameChanged();
    void mapMetricScaleChanged();
    void mapLayersChanged();
    void mapWaypointsChanged();
    void navigationStatusChanged();
    void navigationSummaryRefreshRequested();
    void draftEditRevisionChanged();
    void draftCoordinateRevisionChanged();
    void draftClearRevisionChanged();
    void draftClearRequested(const QString &revision);
    void draftAppendRevisionChanged();
    void draftHistoryChanged();
    void draftHistoryRequested(bool redo, const QString &revision);
    void draftWaypointAppendRequested(double x, double y, const QString &revision);
    void draftWaypointRemoveRequested(int ordinal, const QString &revision);
    void draftWaypointEditRequested(int ordinal, double x, double y, const QString &revision);
    void draftWaypointReorderRequested(int ordinal, int direction, const QString &revision);
    void draftWaypointReordered(int ordinal, const QString &revision);
    void mapPreviewRefreshRequested();
    void connectionRequested();
    void discoveryChanged();
    void discoveryRefreshRequested();
    void savedRobotsChanged();
    void savedRobotsRefreshRequested();
    void discoveryInviteRequested(const QString &endpoint);
    void joystickStatusChanged();
    void localDeadmanStatusChanged();
    void leaseObservationChanged();
    void joystickInputDetailsChanged();
    void savedJoystickProfilesChanged();
    void savedJoystickProfilesRequested();
    void joystickRequested();
    void robotInfoRequested();
    void calibrationRequested();
    void videoSourceRequested(int index);

private:
    QString robotStatus_, baseStatus_, baseDetails_;
    QString batteryText_ = QStringLiteral("—");
    double batteryFraction_ = -1;
    bool batteryCharging_ = false;
    bool authenticatedMode_ = false;
    QStringList discoveryEndpoints_;
    QString discoveryFeedback_;
    QVariantMap savedRobots_{{QStringLiteral("available"), false},
                             {QStringLiteral("more"), false},
                             {QStringLiteral("rows"), QStringList{}}};
    QString batteryDetails_, robotDetails_, videoFormat_, videoEncoderTarget_, navigationStatus_;
    QString joystickStatus_, savedJoystickProfiles_, joystickInputDetails_, localDeadmanStatus_, leaseObservation_;
    bool monitoringJoystickInput_ = false;
    QStringList videoSources_;
    int activeVideoSource_ = -1;
    enum class CameraReception { Unconfigured, Waiting, Recent, Stale };
    CameraReception cameraReception_ = CameraReception::Unconfigured;
    DashboardFrameProvider *frames_ = nullptr; // Owned by the QML engine.
    QUrl frameUrl_;
    quint64 frameRevision_ = 0;
    DashboardFrameProvider *occupancy_ = nullptr;
    QUrl mapUrl_;
    QVariantMap mapPose_{{QStringLiteral("valid"),false}};
    QVariantMap mapWaypoints_{{QStringLiteral("points"),QVariantList{}},{QStringLiteral("more"),false}};
    QString draftEditRevision_, draftCoordinateRevision_, draftClearRevision_;
    QString draftAppendRevision_;
    QString draftAppendSourceRevision_;
    QString draftUndoRevision_, draftRedoRevision_;
    QString draftUndoSource_, draftRedoSource_;
    quint64 appendMapEpoch_{0};
    MapPreview::Grid grid_;
    MapPreview::Zones zones_;
    QVariantMap mapLayers_;
    quint64 mapRevision_ = 0;
};
