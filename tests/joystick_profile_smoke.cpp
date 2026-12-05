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
    return 0;
}
