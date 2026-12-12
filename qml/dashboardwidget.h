// The only object supplied to the Qt Quick dashboard. It has no motion API.
#pragma once

#include <QImage>
#include <QQuickWidget>
#include <QStringList>
#include <QUrl>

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
    Q_PROPERTY(QStringList videoSources READ videoSources NOTIFY videoSourcesChanged)
    Q_PROPERTY(int activeVideoSource READ activeVideoSource NOTIFY videoSourcesChanged)
    Q_PROPERTY(QUrl frameUrl READ frameUrl NOTIFY frameChanged)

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
    QStringList videoSources() const { return videoSources_; }
    int activeVideoSource() const { return activeVideoSource_; }
    QUrl frameUrl() const { return frameUrl_; }
    QSize videoSize() const;

    void setTelemetry(const QString &robot, const QString &base, const QString &baseDetails,
                      const QString &battery, double fraction, bool charging, const QString &format);
    void setBatteryDetails(const QString &details);
    void setRobotDetails(const QString &details);
    void setVideoSources(const QStringList &sources, int index);
    void setFrame(const QImage &frame);

    Q_INVOKABLE void requestVideoSource(int index);

signals:
    void telemetryChanged();
    void batteryDetailsChanged();
    void robotDetailsChanged();
    void videoSourcesChanged();
    void frameChanged();
    void navigationRequested();
    void connectionRequested();
    void joystickRequested();
    void robotInfoRequested();
    void calibrationRequested();
    void videoSourceRequested(int index);

private:
    QString robotStatus_, baseStatus_, baseDetails_;
    QString batteryText_ = QStringLiteral("—");
    double batteryFraction_ = -1;
    bool batteryCharging_ = false;
    QString batteryDetails_, robotDetails_, videoFormat_;
    QStringList videoSources_;
    int activeVideoSource_ = -1;
    DashboardFrameProvider *frames_ = nullptr; // Owned by the QML engine.
    QUrl frameUrl_;
    quint64 frameRevision_ = 0;
};
