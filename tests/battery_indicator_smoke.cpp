#include "logic/batteryindicator.h"

#include <QApplication>
#include <QDialog>
#include <QPlainTextEdit>
#include <limits>

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QWidget window;
    BatteryIndicator widget(&window);
    window.show();
    const auto summary = [&]() {
        const auto *text = widget.findChild<QPlainTextEdit *>();
        return text ? text->toPlainText() : QString{};
    };

    Power::BatteryState battery;
    battery.set_present(true);
    battery.set_percentage(0.42f);
    battery.set_voltage(23.5f);
    battery.set_temperature(27.f);
    battery.set_current(-1.5f);
    battery.set_power_supply_status(Power::BatteryState::DISCHARGING);
    battery.set_power_supply_health(Power::BatteryState::HEALTH_GOOD);
    battery.set_power_supply_technology(Power::BatteryState::LION);
    battery.add_cell_voltage(3.9f);
    battery.add_cell_voltage(std::numeric_limits<float>::quiet_NaN());
    battery.set_serial_number("<b>pack-001</b>");
    widget.setReading(BatteryReading::Live, battery);
    if (widget.text() != "42%" || widget.icon().isNull()) return 1;
    widget.click();
    const auto *dialog = widget.findChild<QDialog *>();
    if (!dialog || !dialog->isVisible() || !summary().contains("23.50 V") ||
        !summary().contains("-1.50 A") || !summary().contains("27.0") ||
        !summary().contains("Discharging") || !summary().contains("Good") ||
        !summary().contains("Li-ion") || !summary().contains("3.900 V") ||
        !summary().contains("<b>pack-001</b>")) return 2;
    widget.setReading(BatteryReading::Stale, battery);
    if (widget.text() != "Stale" || summary().contains("pack-001") ||
        summary().contains("23.50")) return 3;
    widget.setReading(BatteryReading::NoBattery);
    if (widget.text() != "—" || !summary().contains("No battery detected")) return 4;
    widget.setReading(BatteryReading::Disconnected);
    if (widget.text() != "—" || !summary().contains("No robot connected")) return 5;
    widget.setReading(BatteryReading::Unavailable);
    if (widget.text() != "—" || !summary().contains("No battery telemetry")) return 6;
    battery.Clear();
    battery.set_present(true);
    battery.set_percentage(0.f);
    widget.setReading(BatteryReading::Live, battery);
    if (widget.text() != "0%" || summary().contains("pack-001")) return 7;
    battery.set_percentage(std::numeric_limits<float>::quiet_NaN());
    widget.setReading(BatteryReading::Live, battery);
    if (widget.text() != "—" || !summary().contains("Charge level: unknown")) return 8;
    battery.set_percentage(1.1f);
    widget.setReading(BatteryReading::Live, battery);
    if (widget.text() != "—") return 10;
    battery.set_percentage(-0.1f);
    widget.setReading(BatteryReading::Live, battery);
    if (widget.text() != "—") return 11;
    battery.set_percentage(0.75f);
    widget.setReading(BatteryReading::Live, battery);
    if (widget.text() != "75%" || !summary().contains("Freshness refers to received telemetry")) return 12;
    if (batteryReadingState(true, true, true, true) != BatteryReading::Stale ||
        batteryReadingState(true, false, false, true) != BatteryReading::Unavailable ||
        batteryReadingState(true, false, true, false) != BatteryReading::NoBattery ||
        batteryReadingState(false, false, true, true) != BatteryReading::Disconnected)
        return 9;
    return 0;
}
