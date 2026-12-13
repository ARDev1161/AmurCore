#include "joystick/joystickprofile.h"
#include <QCoreApplication>
#include <QTemporaryDir>
#include <QSettings>
#include <QJsonArray>
#include <QFile>
#include <QDir>
#include <QDebug>

using namespace joystick;
static void require(bool ok, const char *message)
{
    if (!ok) qFatal("%s", message);
}

int main(int argc, char **argv)
{
    QCoreApplication app(argc, argv);
    QTemporaryDir home;
    require(home.isValid(), "Cannot isolate profiles");
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, home.path());
    ProfileStore local(QDir(home.path()).filePath("local"));
    ProfileStore remote(QDir(home.path()).filePath("remote"));
    const DeviceIdentity radio{"ExpressLRS Joystick", "0500000002e50000abbb000001100000",
        0xe502, 0xbbab, "serial-a", 7, 16, 1};
    auto other = radio;
    other.serial = "serial-b";
    auto xbox = radio;
    xbox.guid = "030000005e0400008e02000014010000";
    xbox.vendorId = 0x045e;
    xbox.productId = 0x028e;
    xbox.name = "Xbox";
    xbox.axes = 6;
    require(radio.valid() && radio.sameLayout(other) && !radio.sameDevice(other), "Identity ignores serial");
    require(!radio.sameDevice(xbox) && !radio.sameLayout(xbox), "Different device not distinguished");
    require(local.defaultProfile(radio).id.isEmpty(), "New device has a profile");

    Profile indoor;
    indoor.name = "BeerBot Indoor";
    indoor.device = radio;
    indoor.axes = defaultResponses(radio.axes);
    indoor.axes[0] = {1000, 90, 30, 80, 60};
    indoor.axes[6] = {-32668, 120, 70, 90, 15};
    QString error;
    require(local.save(indoor, &error), qPrintable(error));
    require(local.setDefault(radio, indoor.id, &error), qPrintable(error));
    require(local.defaultProfile(radio).id == indoor.id, "Default not loaded");
    // QML preview only: names/layout are read from validated saved profiles.
    {
        const auto saved = local.previewProfiles();
        require(saved.available && !saved.more && saved.rows.size() == 1, "Valid saved profile not previewed");
        require(saved.rows[0].name == indoor.name && saved.rows[0].deviceName == radio.name &&
                    saved.rows[0].axes == radio.axes && saved.rows[0].buttons == radio.buttons &&
                    saved.rows[0].hats == radio.hats, "Preview metadata does not match");
        const QString otherRoot = QDir(home.path()).filePath("absent");
        const auto empty = ProfileStore(otherRoot).previewProfiles();
        require(empty.available && empty.rows.isEmpty() && !QFileInfo::exists(otherRoot), "Read created profile storage");

        QTemporaryDir previewRoot;
        require(previewRoot.isValid(), "Cannot isolate preview fixture");
        ProfileStore preview(previewRoot.path());
        auto good = indoor;
        good.id.clear();
        good.device.name = "<i>Radio</i>\n" + QString(200, QLatin1Char('R'));
        require(preview.save(good, &error), qPrintable(error));
        const QDir dir(QDir(preview.root()).filePath("profiles"));
        const ProfileStore source(QDir(home.path()).filePath("symlink-source"));
        auto outside = indoor;
        outside.id.clear();
        require(source.save(outside, &error), qPrintable(error));
        const auto basename = outside.id + ".json";
        const QString link = dir.filePath(basename);
        require(QFile::link(QDir(source.root()).filePath("profiles/" + basename), link),
                    "Cannot create preview symlink fixture");
        QFile bad(dir.filePath("02000000-0000-0000-0000-000000000000.json"));
        require(bad.open(QIODevice::WriteOnly) && bad.write("broken") == 6, "Cannot create broken profile fixture");
        bad.close();
        QFile tooBig(dir.filePath("03000000-0000-0000-0000-000000000000.json"));
        require(tooBig.open(QIODevice::WriteOnly) && tooBig.resize(2 * 1024 * 1024), "Cannot create oversized profile");
        tooBig.close();
        const auto validOnly = preview.previewProfiles();
        require(validOnly.available && !validOnly.more && validOnly.rows.size() == 1, "Invalid file entered preview");
        require(validOnly.rows[0].deviceName.size() <= 100 &&
                    !validOnly.rows[0].deviceName.contains(QLatin1Char('\n')), "Profile display is not bounded/single-line");
        for (int i = 0; i < ProfileStore::PreviewFileLimit + 1; ++i) {
            auto duplicate = good; duplicate.id.clear();
            require(preview.save(duplicate, &error), qPrintable(error));
        }
        const auto bounded = preview.previewProfiles();
        require(bounded.available && bounded.more && bounded.rows.size() <= ProfileStore::PreviewFileLimit,
                    "Preview didn't enforce its file budget");
        require(!QFileInfo::exists(QDir(preview.root()).filePath("bindings.json")), "Read wrote bindings");
    }

    require(local.defaultProfile(other).id.isEmpty(), "Profile leaked to another serial");
    require(local.defaultProfile(xbox).id.isEmpty(), "Profile leaked to another layout");
    require(!local.setDefault(xbox, indoor.id, &error), "Incompatible layout was accepted");
    Profile precision = indoor;
    precision.id.clear();
    precision.name = "BeerBot Precision";
    precision.axes[0].maxRate = 50;
    require(local.save(precision, &error), qPrintable(error));
    require(precision.id != indoor.id && local.profiles().size() == 2, "Save as overwrote profile");
    require(local.defaultProfile(radio).id == indoor.id, "Save as changed explicit default");

    const QString file = QDir(home.path()).filePath("portable.joystick.json");
    require(local.exportFile(indoor, file, &error), qPrintable(error));
    Profile imported;
    require(remote.importFile(file, imported, &error), qPrintable(error));
    require(imported.id != indoor.id && imported.name == indoor.name &&
            imported.device.sameDevice(radio) && sameResponses(imported.axes, indoor.axes),
            "Portable round trip lost settings");
    require(remote.defaultProfile(radio).id.isEmpty(), "Import silently bound a device");
    require(remote.setDefault(radio, imported.id, &error), qPrintable(error));
    require(remote.defaultProfile(other).id.isEmpty(), "Import leaked to another device");
    require(remote.setDefault(other, imported.id, &error), qPrintable(error));
    require(remote.defaultProfile(other).id == imported.id, "Explicit foreign binding did not work");
    Profile duplicate;
    require(remote.importFile(file, duplicate, &error), qPrintable(error));
    require(duplicate.id != imported.id && remote.profiles().size() == 2,
            "Duplicate import overwrote local profile");

    auto json = ProfileStore::encode(indoor);
    Profile decoded;
    require(ProfileStore::decode(json, decoded, &error), qPrintable(error));
    json["schema_version"] = 2;
    require(!ProfileStore::decode(json, decoded, &error), "Unknown schema accepted");
    json = ProfileStore::encode(indoor);
    auto axes = json["axes"].toArray();
    auto axis = axes[0].toObject();
    axis["deadzone"] = -1;
    axes[0] = axis;
    json["axes"] = axes;
    require(!ProfileStore::decode(json, decoded, &error), "Negative deadzone accepted");
    json = ProfileStore::encode(indoor);
    axes = json["axes"].toArray();
    axis = axes[1].toObject();
    axis["index"] = 0;
    axes[1] = axis;
    json["axes"] = axes;
    require(!ProfileStore::decode(json, decoded, &error), "Duplicate axis accepted");
    json = ProfileStore::encode(indoor);
    json["id"] = "../escape";
    require(!ProfileStore::decode(json, decoded, &error), "Invalid path ID accepted");

    require(remote.remove(imported.id, &error), qPrintable(error));
    require(remote.defaultProfile(radio).id.isEmpty() && remote.defaultProfile(other).id.isEmpty(),
            "Delete retained a binding");
    require(remote.profile(duplicate.id).id == duplicate.id, "Delete removed unrelated profile");

    QSettings legacy(QSettings::IniFormat, QSettings::UserScope, "AmurCore", "JoystickProfiles");
    legacy.setValue(radio.legacyKey() + "/0/center", -10000);
    legacy.setValue(radio.legacyKey() + "/0/deadzone", 90);
    legacy.setValue(radio.legacyKey() + "/0/maxRate", 80);
    legacy.setValue(radio.legacyKey() + "/0/centerRate", 30);
    legacy.setValue(radio.legacyKey() + "/0/expo", 60);
    legacy.sync();
    ProfileStore migrated(QDir(home.path()).filePath("migrated"));
    require(migrated.migrateLegacy(radio, &error), qPrintable(error));
    const auto saved = migrated.defaultProfile(radio);
    require(!saved.id.isEmpty() && saved.axes.size() == 7 &&
            saved.axes[0].center == -10000 && saved.axes[0].deadzone == 90 &&
            saved.axes[0].centerRate == 30 && saved.axes[0].maxRate == 80 && saved.axes[0].expo == 60,
            "Legacy settings lost");
    require(migrated.migrateLegacy(radio, &error) && migrated.profiles().size() == 1,
            "Migration duplicated profile");
    require(migrated.migrateLegacy(other, &error) && migrated.defaultProfile(other).id.isEmpty(),
            "Legacy profile leaked across serials");
    require(migrated.remove(saved.id, &error), qPrintable(error));
    require(migrated.migrateLegacy(radio, &error) && migrated.profiles().isEmpty(),
            "Deleted legacy profile resurrected");

    // Deadman binding: optional key, persisted with the profile, validated against the layout.
    {
        using Mode = DeadmanBinding::Mode;
        ProfileStore store(QDir(home.path()).filePath("deadman"));
        Profile p;
        p.name = "Switch enable";
        p.device = radio; // 7 axes, 16 buttons
        p.axes = defaultResponses(radio.axes);
        require(p.deadman.mode == Mode::Disabled, "Deadman not disabled by default");
        require(!ProfileStore::encode(p).contains("deadman"), "Disabled deadman written to JSON");
        p.deadman = {Mode::AxisRange, 6, 20000, 32767};
        require(store.save(p, &error), qPrintable(error));
        const auto loaded = store.profile(p.id);
        require(loaded.deadman == p.deadman, "Deadman axis range not persisted");

        auto json = ProfileStore::encode(p);
        Profile out;
        json["deadman"] = QJsonObject{{"mode", "button"}, {"index", 16}};
        require(!ProfileStore::decode(json, out, &error), "Out-of-range deadman button accepted");
        json["deadman"] = QJsonObject{{"mode", "axis_range"}, {"index", 2}, {"min", 100}, {"max", -100}};
        require(!ProfileStore::decode(json, out, &error), "Inverted deadman range accepted");
        json["deadman"] = QJsonObject{{"mode", "teleport"}};
        require(!ProfileStore::decode(json, out, &error), "Unknown deadman mode accepted");
        json["deadman"] = QJsonObject{{"mode", "drive_stick"}};
        require(ProfileStore::decode(json, out, &error) && out.deadman.mode == Mode::DriveStick,
                qPrintable(error));
        json.remove("deadman");
        require(ProfileStore::decode(json, out, &error) && out.deadman.mode == Mode::Disabled,
                "Profile without deadman key not loaded as Disabled");

        const QVector<bool> buttons(16, false);
        QVector<int> raw(7, 0);
        const DeadmanBinding sw{Mode::AxisRange, 6, 20000, 32767};
        require(!deadmanHeld(sw, buttons, raw, false), "Switch off counted as held");
        raw[6] = 32767;
        require(deadmanHeld(sw, buttons, raw, false), "Switch on not held");
        require(!deadmanHeld(DeadmanBinding{}, buttons, raw, true), "Disabled binding held");
        require(deadmanHeld({Mode::DriveStick, -1, 0, 0}, buttons, raw, true) &&
                !deadmanHeld({Mode::DriveStick, -1, 0, 0}, buttons, raw, false), "Drive stick mode wrong");
        require(!deadmanHeld({Mode::Button, 40, 0, 0}, buttons, raw, true), "Missing button held");
    }

    // Motion mapping: optional key, six unique DoF, sources validated against the layout.
    {
        ProfileStore store(QDir(home.path()).filePath("motion"));
        Profile p;
        p.name = "Custom axes";
        p.device = radio; // 7 axes
        p.axes = defaultResponses(radio.axes);
        require(!p.motion.custom && !ProfileStore::encode(p).contains("motion"),
                "Automatic mapping written to JSON");
        p.motion = defaultCustomMapping();
        p.motion.axes[AngularZ] = {true, 3, false};
        p.motion.axes[LinearZ] = {true, 2, true};
        require(store.save(p, &error), qPrintable(error));
        require(store.profile(p.id).motion == p.motion, "Motion mapping not persisted");

        auto json = ProfileStore::encode(p);
        Profile out;
        auto bad = json;
        auto motion = bad["motion"].toObject();
        auto dofs = motion["axes"].toArray();
        auto dof = dofs[0].toObject();
        dof["source"] = 7;
        dofs[0] = dof;
        motion["axes"] = dofs;
        bad["motion"] = motion;
        require(!ProfileStore::decode(bad, out, &error), "Out-of-range motion source accepted");
        dof["source"] = -1;
        dofs[0] = dof;
        motion["axes"] = dofs;
        bad["motion"] = motion;
        require(!ProfileStore::decode(bad, out, &error), "Enabled DoF without source accepted");
        dof = dofs[1].toObject();
        dof["dof"] = "linear.x";
        dofs[1] = dof;
        motion["axes"] = dofs;
        bad["motion"] = motion;
        require(!ProfileStore::decode(bad, out, &error), "Duplicate DoF accepted");
        json.remove("motion");
        require(ProfileStore::decode(json, out, &error) && !out.motion.custom,
                "Profile without motion key not automatic");

        QVector<int> processed(7, 0);
        require(!motionDeflected(p.motion, processed), "Centered sticks deflected");
        processed[1] = -32767; // stick forward
        require(motionValue(p.motion.axes[LinearX], processed) == 32767, "Inverted linear.x wrong");
        processed[3] = 1000;
        require(motionValue(p.motion.axes[AngularZ], processed) == 1000, "Non-inverted angular.z wrong");
        p.motion.axes[AngularZ].enabled = false;
        require(motionValue(p.motion.axes[AngularZ], processed) == 0, "Disabled DoF produced output");
        processed[1] = 0;
        processed[5] = 5000; // unmapped axis
        processed[2] = 0;
        require(!motionDeflected(p.motion, processed), "Unmapped axis counted as deflection");
    }
    return 0;
}
