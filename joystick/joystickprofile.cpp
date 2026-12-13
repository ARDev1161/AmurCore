#include "joystickprofile.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QUuid>
#include <QRegularExpression>
#include <algorithm>
#include <tuple>

namespace joystick {
namespace {
bool fail(QString *error, const QString &message)
{
    if (error) *error = message;
    return false;
}
bool integer(const QJsonValue &value, int low, int high, int &out)
{
    if (!value.isDouble()) return false;
    const double n = value.toDouble();
    if (!std::isfinite(n) || n < low || n > high || std::floor(n) != n) return false;
    out = int(n);
    return true;
}
bool validId(const QString &id)
{
    static const QRegularExpression re("^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$");
    return re.match(id).hasMatch() && !QUuid(id).isNull();
}
QJsonObject deviceJson(const DeviceIdentity &d)
{
    return {{"name", d.name}, {"guid", d.guid}, {"vendor_id", d.vendorId},
        {"product_id", d.productId}, {"serial", d.serial}, {"axis_count", d.axes},
        {"button_count", d.buttons}, {"hat_count", d.hats}};
}
bool readObject(const QString &path, QJsonObject &out, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) return fail(error, file.errorString());
    if (file.size() > 1024 * 1024) return fail(error, "Profile file is too large");
    QJsonParseError parse;
    const auto doc = QJsonDocument::fromJson(file.readAll(), &parse);
    if (parse.error != QJsonParseError::NoError || !doc.isObject())
        return fail(error, "Invalid JSON: " + parse.errorString());
    out = doc.object();
    return true;
}
bool writeObject(const QString &path, const QJsonObject &object, QString *error)
{
    if (!QDir().mkpath(QFileInfo(path).absolutePath())) return fail(error, "Cannot create profile directory");
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) return fail(error, file.errorString());
    const QByteArray data = QJsonDocument(object).toJson(QJsonDocument::Indented);
    if (file.write(data) != data.size() || !file.commit()) return fail(error, file.errorString());
    return true;
}
}

bool DeviceIdentity::valid() const
{
    static const QRegularExpression re("^[0-9a-fA-F]{32}$");
    return !name.trimmed().isEmpty() && re.match(guid).hasMatch() &&
        vendorId >= 0 && vendorId <= 65535 && productId >= 0 && productId <= 65535 &&
        axes >= 0 && axes <= 256 && buttons >= 0 && buttons <= 1024 && hats >= 0 && hats <= 256;
}

QString DeviceIdentity::key() const
{
    if (!valid()) return {};
    auto object = deviceJson(*this);
    // Names can differ between OS/SDL releases; retain name as a fallback
    // for devices without a vendor/product identifier.
    if (vendorId || productId) object.remove("name");
    object["guid"] = guid.toLower();
    return QString::fromLatin1(QCryptographicHash::hash(
        QJsonDocument(object).toJson(QJsonDocument::Compact), QCryptographicHash::Sha256).toHex());
}

QString DeviceIdentity::legacyKey() const { return guid.toLower() + "_" + QString::number(axes); }
bool DeviceIdentity::sameDevice(const DeviceIdentity &other) const
{
    return valid() && other.valid() && key() == other.key();
}
bool DeviceIdentity::sameLayout(const DeviceIdentity &other) const
{
    return valid() && other.valid() && axes == other.axes && buttons == other.buttons && hats == other.hats;
}

bool sameResponses(const QVector<AxisResponse> &a, const QVector<AxisResponse> &b)
{
    if (a.size() != b.size()) return false;
    for (int i = 0; i < a.size(); ++i) {
        const auto x = sanitized(a[i]), y = sanitized(b[i]);
        if (x.center != y.center || x.deadzone != y.deadzone || x.centerRate != y.centerRate ||
            x.maxRate != y.maxRate || x.expo != y.expo) return false;
    }
    return true;
}
QVector<AxisResponse> defaultResponses(int count)
{
    QVector<AxisResponse> result;
    for (int i = 0; i < count; ++i) result.append(defaultResponse(i));
    return result;
}

ProfileStore::ProfileStore(const QString &root) : root_(root.isEmpty()
    ? QDir(QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)).filePath("AmurCore/joystick")
    : root) {}

QString ProfileStore::profilePath(const QString &id) const
{
    return validId(id) ? QDir(root_).filePath("profiles/" + id + ".json") : QString{};
}

QJsonObject ProfileStore::encode(const Profile &profile)
{
    QJsonArray axes;
    for (int i = 0; i < profile.axes.size(); ++i) {
        const auto c = sanitized(profile.axes[i]);
        axes.append(QJsonObject{{"index", i}, {"center", c.center}, {"deadzone", c.deadzone},
            {"center_rate", c.centerRate}, {"max_rate", c.maxRate}, {"expo", c.expo}});
    }
    QJsonObject json{{"schema_version", 1}, {"id", profile.id}, {"name", profile.name},
        {"device", deviceJson(profile.device)}, {"rate_model", "actual"}, {"axes", axes}};
    const auto &d = profile.deadman;
    if (d.mode != DeadmanBinding::Mode::Disabled) {
        // Additive optional key: profiles without it keep loading as Disabled.
        QJsonObject deadman{{"mode", deadmanModeKey(d.mode)}};
        if (d.mode == DeadmanBinding::Mode::Button || d.mode == DeadmanBinding::Mode::AxisRange)
            deadman.insert("index", d.index);
        if (d.mode == DeadmanBinding::Mode::AxisRange) {
            deadman.insert("min", d.min);
            deadman.insert("max", d.max);
        }
        json.insert("deadman", deadman);
    }
    if (profile.motion.custom) {
        // Additive optional key: profiles without it keep the automatic mapping.
        QJsonArray dofs;
        for (int i = 0; i < MotionDofCount; ++i) {
            const auto &b = profile.motion.axes[i];
            dofs.append(QJsonObject{{"dof", motionDofKey(i)}, {"enabled", b.enabled},
                {"source", b.source}, {"inverted", b.inverted}});
        }
        json.insert("motion", QJsonObject{{"axes", dofs}});
    }
    return json;
}

bool ProfileStore::decode(const QJsonObject &json, Profile &profile, QString *error)
{
    if (json.value("schema_version") != QJsonValue(1) || json.value("rate_model").toString() != "actual")
        return fail(error, "Unsupported profile schema or rate model");
    Profile p;
    p.id = json.value("id").toString();
    p.name = json.value("name").toString().trimmed();
    if (!validId(p.id) || p.name.isEmpty() || p.name.size() > 128)
        return fail(error, "Invalid profile ID or name");
    const auto d = json.value("device").toObject();
    p.device.name = d.value("name").toString();
    p.device.guid = d.value("guid").toString().toLower();
    p.device.serial = d.value("serial").toString();
    if (!integer(d.value("vendor_id"), 0, 65535, p.device.vendorId) ||
        !integer(d.value("product_id"), 0, 65535, p.device.productId) ||
        !integer(d.value("axis_count"), 0, 256, p.device.axes) ||
        !integer(d.value("button_count"), 0, 1024, p.device.buttons) ||
        !integer(d.value("hat_count"), 0, 256, p.device.hats) || !p.device.valid())
        return fail(error, "Invalid device identity");
    const auto a = json.value("axes").toArray();
    if (!json.value("axes").isArray() || a.size() != p.device.axes)
        return fail(error, "Axis count does not match profile");
    p.axes.resize(a.size());
    QVector<bool> seen(a.size(), false);
    for (const auto &value : a) {
        const auto entry = value.toObject();
        int index;
        AxisResponse c;
        if (!integer(entry.value("index"), 0, a.size() - 1, index) || seen[index] ||
            !integer(entry.value("center"), rawMin, rawMax, c.center) ||
            !integer(entry.value("deadzone"), 0, 65535, c.deadzone) ||
            !integer(entry.value("max_rate"), 0, 100, c.maxRate) ||
            !integer(entry.value("center_rate"), 0, c.maxRate, c.centerRate) ||
            !integer(entry.value("expo"), 0, 100, c.expo))
            return fail(error, "Invalid, missing or duplicate axis settings");
        p.axes[index] = c;
        seen[index] = true;
    }
    if (json.contains("deadman")) {
        const auto d = json.value("deadman").toObject();
        DeadmanBinding b;
        if (!json.value("deadman").isObject() || !deadmanModeFromKey(d.value("mode").toString(), b.mode))
            return fail(error, "Invalid deadman mode");
        const bool indexed = b.mode == DeadmanBinding::Mode::Button ||
                             b.mode == DeadmanBinding::Mode::AxisRange;
        if (indexed && !integer(d.value("index"), 0, 1024, b.index))
            return fail(error, "Invalid deadman input index");
        if (b.mode == DeadmanBinding::Mode::AxisRange &&
            (!integer(d.value("min"), rawMin, rawMax, b.min) ||
             !integer(d.value("max"), rawMin, rawMax, b.max)))
            return fail(error, "Invalid deadman axis range");
        if (!deadmanValid(b, p.device.axes, p.device.buttons))
            return fail(error, "Deadman binding does not match the device layout");
        p.deadman = b;
    }
    if (json.contains("motion")) {
        const auto dofs = json.value("motion").toObject().value("axes").toArray();
        if (!json.value("motion").isObject() || dofs.size() != MotionDofCount)
            return fail(error, "Invalid motion mapping");
        MotionMapping m;
        m.custom = true;
        QVector<bool> seen(MotionDofCount, false);
        for (const auto &value : dofs) {
            const auto entry = value.toObject();
            const int dof = motionDofFromKey(entry.value("dof").toString());
            MotionAxisBinding b;
            if (dof < 0 || seen[dof] || !entry.value("enabled").isBool() ||
                !entry.value("inverted").isBool() || !integer(entry.value("source"), -1, 1024, b.source))
                return fail(error, "Invalid, missing or duplicate motion axis");
            b.enabled = entry.value("enabled").toBool();
            b.inverted = entry.value("inverted").toBool();
            m.axes[dof] = b;
            seen[dof] = true;
        }
        if (!motionValid(m, p.device.axes))
            return fail(error, "Motion mapping does not match the device layout");
        p.motion = m;
    }
    profile = p;
    return true;
}

QVector<Profile> ProfileStore::profiles() const
{
    QVector<Profile> list;
    const QDir dir(QDir(root_).filePath("profiles"));
    for (const auto &file : dir.entryList({"*.json"}, QDir::Files, QDir::Name)) {
        const auto p = profile(file.left(file.size() - 5));
        if (!p.id.isEmpty()) list.append(p);
    }
    std::sort(list.begin(), list.end(), [](const Profile &a, const Profile &b) {
        const int n = QString::compare(a.name, b.name, Qt::CaseInsensitive);
        return n == 0 ? a.id < b.id : n < 0;
    });
    return list;
}

ProfilePreview ProfileStore::previewProfiles() const
{
    ProfilePreview result;
    const auto path = QDir(root_).filePath("profiles");
    const auto root = QFileInfo(path);
    if (!root.exists()) return result;
    if (!root.isDir() || !root.isReadable()) {
        result.available = false;
        return result;
    }
    // Avoid listing/decoding the entire directory on a single preview.
    // Profile::decode validation and its existing one-file size limit stay shared.
    QDirIterator it(path, {QStringLiteral("*.json")},
                    QDir::Files | QDir::NoSymLinks, QDirIterator::NoIteratorFlags);
    for (int examined = 0; it.hasNext(); ++examined) {
        if (examined == PreviewFileLimit) {
            result.more = true;
            break;
        }
        it.next();
        const QString file = it.fileName();
        const auto p = profile(file.left(file.size() - 5));
        if (!p.id.isEmpty()) {
            const auto line = [](const QString &str) { return str.simplified().left(100); };
            result.rows.append({line(p.name), line(p.device.name),
                                p.device.axes, p.device.buttons, p.device.hats});
        }
    }
    std::sort(result.rows.begin(), result.rows.end(), [](const auto &a, const auto &b) {
        const int name = QString::compare(a.name, b.name, Qt::CaseInsensitive);
        if (name != 0) return name < 0;
        return std::tie(a.name, a.deviceName, a.axes, a.buttons, a.hats) <
               std::tie(b.name, b.deviceName, b.axes, b.buttons, b.hats);
    });
    return result;
}

Profile ProfileStore::profile(const QString &id) const
{
    Profile p;
    QJsonObject json;
    const auto path = profilePath(id);
    if (path.isEmpty() || !readObject(path, json, nullptr) || !decode(json, p) || p.id != id) return {};
    return p;
}
bool ProfileStore::readBindings(QJsonObject &bindings, QString *error) const
{
    const auto path = QDir(root_).filePath("device-bindings.json");
    if (!QFileInfo::exists(path)) { bindings = {}; return true; }
    return readObject(path, bindings, error);
}
bool ProfileStore::writeBindings(const QJsonObject &bindings, QString *error) const
{
    return writeObject(QDir(root_).filePath("device-bindings.json"), bindings, error);
}
Profile ProfileStore::defaultProfile(const DeviceIdentity &device) const
{
    QJsonObject bindings;
    if (!device.valid() || !readBindings(bindings, nullptr)) return {};
    const auto p = profile(bindings.value(device.key()).toString());
    return p.device.sameLayout(device) ? p : Profile{};
}
bool ProfileStore::setDefault(const DeviceIdentity &device, const QString &id, QString *error) const
{
    if (!device.valid()) return fail(error, "Invalid device identity");
    const auto p = profile(id);
    if (!id.isEmpty() && !p.device.sameLayout(device)) return fail(error, "Profile layout is incompatible");
    QJsonObject bindings;
    if (!readBindings(bindings, error)) return false;
    if (id.isEmpty()) bindings.remove(device.key()); else bindings[device.key()] = id;
    return writeBindings(bindings, error);
}
bool ProfileStore::save(Profile &p, QString *error) const
{
    Profile candidate = p;
    if (candidate.id.isEmpty()) candidate.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    candidate.name = candidate.name.trimmed();
    if (!decode(encode(candidate), candidate, error)) return false;
    if (!writeObject(profilePath(candidate.id), encode(candidate), error)) return false;
    p = candidate;
    return true;
}
bool ProfileStore::remove(const QString &id, QString *error) const
{
    const auto path = profilePath(id);
    if (path.isEmpty() || !QFileInfo::exists(path)) return fail(error, "Profile not found");
    QJsonObject bindings;
    if (!readBindings(bindings, error)) return false;
    for (const auto &key : bindings.keys())
        if (bindings.value(key).toString() == id) bindings.remove(key);
    if (!writeBindings(bindings, error)) return false;
    QFile file(path);
    return file.remove() || fail(error, file.errorString());
}
bool ProfileStore::importFile(const QString &path, Profile &p, QString *error) const
{
    QJsonObject json;
    Profile candidate;
    if (!readObject(path, json, error) || !decode(json, candidate, error)) return false;
    // Never overwrite a local profile or transfer a default binding implicitly.
    candidate.id.clear();
    if (!save(candidate, error)) return false;
    p = candidate;
    return true;
}
bool ProfileStore::exportFile(const Profile &p, const QString &path, QString *error) const
{
    Profile checked;
    if (!decode(encode(p), checked, error)) return false;
    return writeObject(path, encode(checked), error);
}
bool ProfileStore::migrateLegacy(const DeviceIdentity &device, QString *error) const
{
    if (!device.valid()) return true;
    QSettings old(QSettings::IniFormat, QSettings::UserScope, "AmurCore", "JoystickProfiles");
    const QString marker = "migrated/" + device.legacyKey();
    if (old.value(marker, false).toBool()) return true;
    old.beginGroup(device.legacyKey());
    if (old.childGroups().isEmpty()) { old.endGroup(); return true; }
    if (!defaultProfile(device).id.isEmpty()) {
        old.endGroup();
        old.setValue(marker, true);
        old.sync();
        return old.status() == QSettings::NoError || fail(error, "Cannot mark legacy profile as migrated");
    }
    Profile p;
    p.name = "Migrated calibration";
    p.device = device;
    p.axes = defaultResponses(device.axes);
    for (int i = 0; i < p.axes.size(); ++i) {
        old.beginGroup(QString::number(i));
        auto &c = p.axes[i];
        c.center = old.value("center", c.center).toInt();
        c.deadzone = old.value("deadzone", c.deadzone).toInt();
        c.centerRate = old.value("centerRate", c.centerRate).toInt();
        c.maxRate = old.value("maxRate", c.maxRate).toInt();
        c.expo = old.value("expo", c.expo).toInt();
        c = sanitized(c);
        old.endGroup();
    }
    old.endGroup();
    if (!save(p, error) || !setDefault(device, p.id, error)) return false;
    old.setValue(marker, true);
    old.sync();
    return old.status() == QSettings::NoError || fail(error, "Cannot mark legacy profile as migrated");
}
} // namespace joystick
