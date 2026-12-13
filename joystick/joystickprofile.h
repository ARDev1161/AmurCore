#pragma once

#include "axisresponse.h"
#include "deadman.h"
#include "motionmap.h"
#include <QString>
#include <QVector>
#include <QJsonObject>

namespace joystick {

struct DeviceIdentity {
    QString name;
    QString guid;
    int vendorId = 0;
    int productId = 0;
    QString serial;
    int axes = -1;
    int buttons = -1;
    int hats = -1;

    bool valid() const;
    QString key() const;
    QString legacyKey() const;
    bool sameDevice(const DeviceIdentity &other) const;
    bool sameLayout(const DeviceIdentity &other) const;
};

struct Profile {
    QString id;
    QString name;
    DeviceIdentity device;
    QVector<AxisResponse> axes;
    DeadmanBinding deadman; ///< Optional "deadman" JSON object; absent = Disabled.
    MotionMapping motion;   ///< Optional "motion" JSON object; absent = automatic mapping.
};

bool sameResponses(const QVector<AxisResponse> &a, const QVector<AxisResponse> &b);
QVector<AxisResponse> defaultResponses(int count);

struct ProfileSummary {
    QString name;
    QString deviceName;
    int axes, buttons, hats;
};

struct ProfilePreview {
    QVector<ProfileSummary> rows;
    bool available = true;
    bool more = false;
};

class ProfileStore {
public:
    explicit ProfileStore(const QString &root = {});
    QString root() const { return root_; }
    QVector<Profile> profiles() const;
    // Bounded display-only scan; never makes or reads default bindings.
    static constexpr int PreviewFileLimit = 48;
    ProfilePreview previewProfiles() const;
    Profile profile(const QString &id) const;
    Profile defaultProfile(const DeviceIdentity &device) const;
    bool save(Profile &profile, QString *error = nullptr) const;
    bool remove(const QString &id, QString *error = nullptr) const;
    bool setDefault(const DeviceIdentity &device, const QString &id, QString *error = nullptr) const;
    bool importFile(const QString &path, Profile &profile, QString *error = nullptr) const;
    bool exportFile(const Profile &profile, const QString &path, QString *error = nullptr) const;
    // One-time migration of the old per-GUID QSettings calibration.
    bool migrateLegacy(const DeviceIdentity &device, QString *error = nullptr) const;

    static QJsonObject encode(const Profile &profile);
    static bool decode(const QJsonObject &json, Profile &profile, QString *error = nullptr);
private:
    QString root_;
    QString profilePath(const QString &id) const;
    bool readBindings(QJsonObject &bindings, QString *error) const;
    bool writeBindings(const QJsonObject &bindings, QString *error) const;
};

} // namespace joystick
