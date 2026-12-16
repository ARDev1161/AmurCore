#pragma once

#include <QColor>
#include <QCoreApplication>
#include <QDialog>
#include <QIcon>
#include <QDialogButtonBox>
#include <QPainter>
#include <QPalette>
#include <QPlainTextEdit>
#include <QPixmap>
#include <QStringList>
#include <QToolButton>
#include <QVBoxLayout>
#include <cmath>

#include "batterystatus.h"

enum class BatteryReading { Disconnected, Unavailable, NoBattery, Stale, Live };

inline BatteryReading batteryReadingState(bool connected, bool stale, bool received, bool present)
{
    if (!connected) return BatteryReading::Disconnected;
    if (stale) return BatteryReading::Stale;
    if (!received) return BatteryReading::Unavailable;
    return present ? BatteryReading::Live : BatteryReading::NoBattery;
}

class BatteryIndicator : public QToolButton
{
    Q_DECLARE_TR_FUNCTIONS(BatteryIndicator)

public:
    explicit BatteryIndicator(QWidget *parent = nullptr) : QToolButton(parent)
    {
        setObjectName(QStringLiteral("batteryIndicator"));
        setAutoRaise(true);
        setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        setIconSize(QSize(26, 14));
        setAccessibleName(tr("Battery details"));
        connect(this, &QToolButton::clicked, this, [this]() { openDetails(); });
        setReading(BatteryReading::Disconnected);
    }

    double chargeFraction() const { return lastFraction_; }
    bool charging() const { return lastCharging_; }
    QString summaryText() const { return summary_; }

    void setReading(BatteryReading state, const Power::BatteryState &sample = {})
    {
        double fraction = -1.0;
        auto compact = QStringLiteral("—");
        bool charging = false;
        auto description = tr("No robot connected");
        switch (state) {
        case BatteryReading::Disconnected: break;
        case BatteryReading::Unavailable: description = tr("No battery telemetry"); break;
        case BatteryReading::NoBattery: description = tr("No battery detected"); break;
        case BatteryReading::Stale:
            compact = tr("Stale");
            description = tr("Battery telemetry is stale");
            break;
        case BatteryReading::Live:
            fraction = batteryChargeFraction(sample);
            if (qRound(fraction * 100) == 0 && fraction > 0.0) {
                compact = QStringLiteral("<1%");
            } else if (fraction >= 0.0) {
                compact = QStringLiteral("%1%").arg(qRound(fraction * 100));
            }
            charging = sample.power_supply_status() == Power::BatteryState::CHARGING;
            description = details(sample, fraction >= 0.0 ? compact : tr("unknown"));
            break;
        }
        const QColor ink = palette().color(QPalette::ButtonText);
        if (text() != compact) setText(compact);
        if (lastFraction_ != fraction || lastCharging_ != charging || lastInk_ != ink) {
            setIcon(iconFor(fraction, charging, ink));
            lastFraction_ = fraction;
            lastCharging_ = charging;
            lastInk_ = ink;
        }
        setToolTip(tr("Battery: %1. Open battery details.").arg(
            state == BatteryReading::Live
                ? (fraction < 0 ? tr("unknown charge") : compact) + (charging ? tr(" (charging)") : QString{})
                : description));
        if (summary_ != description) {
            summary_ = description;
            if (detailsText_) detailsText_->setPlainText(summary_);
        }
    }

private:
    static QIcon iconFor(double fraction, bool charging, const QColor &ink)
    {
        QPixmap pixmap(52, 28);
        pixmap.setDevicePixelRatio(2.0);
        pixmap.fill(Qt::transparent);
        QPainter p(&pixmap);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(ink, 1.25));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(1, 2, 21, 10), 1.5, 1.5);
        p.fillRect(QRectF(22.8, 5, 2, 4), ink);
        if (fraction > 0.0) {
            const QColor fill = fraction <= 0.15 ? QColor(214, 79, 70) : ink;
            p.fillRect(QRectF(3, 4, 17 * fraction, 6), fill);
        } else if (fraction < 0.0) {
            p.drawLine(QPointF(8, 7), QPointF(15, 7));
        }
        if (charging) {
            p.setPen(QPen(QColor(222, 151, 0), 1.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
            const QPointF bolt[] = {{12, 2}, {9, 7}, {14, 7}, {11, 12}};
            p.drawPolyline(bolt, 4);
        }
        return QIcon(pixmap);
    }

    static QString statusName(Power::BatteryState::PowerSupplyStatus value)
    {
        switch (value) {
        case Power::BatteryState::CHARGING: return tr("Charging");
        case Power::BatteryState::DISCHARGING: return tr("Discharging");
        case Power::BatteryState::NOT_CHARGING: return tr("Not charging");
        case Power::BatteryState::FULL: return tr("Full");
        default: return tr("Unknown");
        }
    }

    static QString healthName(Power::BatteryState::PowerSupplyHealth value)
    {
        switch (value) {
        case Power::BatteryState::HEALTH_GOOD: return tr("Good");
        case Power::BatteryState::OVERHEAT: return tr("Overheat");
        case Power::BatteryState::DEAD: return tr("Dead");
        case Power::BatteryState::OVERVOLTAGE: return tr("Overvoltage");
        case Power::BatteryState::UNSPEC_FAILURE: return tr("Unspecified failure");
        case Power::BatteryState::COLD: return tr("Cold");
        case Power::BatteryState::WATCHDOG_TIMER_EXPIRE: return tr("Watchdog timer expired");
        case Power::BatteryState::SAFETY_TIMER_EXPIRE: return tr("Safety timer expired");
        default: return tr("Unknown");
        }
    }

    static QString technologyName(Power::BatteryState::PowerSupplyTechnology value)
    {
        switch (value) {
        case Power::BatteryState::NIMH: return QStringLiteral("NiMH");
        case Power::BatteryState::LION: return QStringLiteral("Li-ion");
        case Power::BatteryState::LIPO: return QStringLiteral("LiPo");
        case Power::BatteryState::LIFE: return QStringLiteral("LiFe");
        case Power::BatteryState::NICD: return QStringLiteral("NiCd");
        case Power::BatteryState::LIMN: return QStringLiteral("LiMn");
        default: return tr("Unknown");
        }
    }

    static QString details(const Power::BatteryState &b, const QString &level)
    {
        QStringList lines;
        const auto add = [&lines](const QString &name, const QString &value) {
            lines.append(QStringLiteral("%1: %2").arg(name, value));
        };
        const auto numeric = [&](const QString &name, double value, int digits,
                                 const QString &unit, bool supported = true) {
            add(name, supported && std::isfinite(value)
                ? QStringLiteral("%1 %2").arg(value, 0, 'f', digits).arg(unit) : tr("unknown"));
        };
        add(tr("Charge level"), level);
        lines.append(tr("Freshness refers to received telemetry, not BMS measurement time."));
        add(tr("Status"), statusName(b.power_supply_status()));
        add(tr("Health"), healthName(b.power_supply_health()));
        add(tr("Chemistry"), technologyName(b.power_supply_technology()));
        numeric(tr("Voltage"), b.voltage(), 2, QStringLiteral("V"), b.voltage() > 0);
        numeric(tr("Current"), b.current(), 2, QStringLiteral("A"));
        numeric(tr("Temperature"), b.temperature(), 1, QStringLiteral("°C"));
        numeric(tr("Remaining charge"), b.charge(), 2, QStringLiteral("Ah"), b.charge() >= 0);
        numeric(tr("Capacity"), b.capacity(), 2, QStringLiteral("Ah"), b.capacity() > 0);
        numeric(tr("Design capacity"), b.design_capacity(), 2, QStringLiteral("Ah"), b.design_capacity() > 0);
        if (!b.location().empty()) add(tr("Location"), QString::fromStdString(b.location()));
        if (!b.serial_number().empty()) add(tr("Serial number"), QString::fromStdString(b.serial_number()));
        const int cells = qMax(b.cell_voltage_size(), b.cell_temperature_size());
        for (int i = 0; i < cells; ++i) {
            if (i < b.cell_voltage_size())
                numeric(tr("Cell %1 voltage").arg(i + 1), b.cell_voltage(i), 3, QStringLiteral("V"), b.cell_voltage(i) > 0);
            if (i < b.cell_temperature_size())
                numeric(tr("Cell %1 temperature").arg(i + 1), b.cell_temperature(i), 1, QStringLiteral("°C"));
        }
        if (b.current() == 0 || b.temperature() == 0 || b.charge() == 0 || b.percentage() == 0) {
            lines.append(QString{});
            lines.append(tr("This protocol cannot distinguish an omitted scalar from zero. "
                            "Confirm any reported zero with the robot's battery monitor."));
        }
        return lines.join(QLatin1Char('\n'));
    }

    void openDetails()
    {
        if (!details_) {
            details_ = new QDialog(this);
            details_->setWindowTitle(tr("Battery details"));
            details_->resize(450, 385);
            auto *layout = new QVBoxLayout(details_);
            detailsText_ = new QPlainTextEdit(details_);
            detailsText_->setReadOnly(true);
            layout->addWidget(detailsText_);
            auto *buttons = new QDialogButtonBox(QDialogButtonBox::Close, details_);
            connect(buttons, &QDialogButtonBox::rejected, details_, &QDialog::close);
            layout->addWidget(buttons);
        }
        detailsText_->setPlainText(summary_);
        details_->show();
        details_->raise();
        details_->activateWindow();
    }

    QString summary_;
    double lastFraction_ = -2.0;
    bool lastCharging_ = false;
    QColor lastInk_;
    QDialog *details_ = nullptr;
    QPlainTextEdit *detailsText_ = nullptr;
};
