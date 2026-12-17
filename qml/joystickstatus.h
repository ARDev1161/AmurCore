#pragma once

#include "network/teleop_intent.h"

#include <QCoreApplication>
#include <QString>
#include <QStringList>
#include <QVector>
#include <algorithm>

namespace JoystickStatus {
inline QString boundedLabel(const QString &raw)
{
    // Render as plain text and bound work independently of device/profile input.
    auto text = raw.left(48);
    if (!text.isEmpty() && text.at(text.size() - 1).isHighSurrogate()) text.chop(1);
    for (int i = 0; i < text.size(); ++i) {
        const auto ch = text.at(i);
        if (ch.isSpace() || ch.category() == QChar::Other_Control ||
            ch.category() == QChar::Other_Format)
            text[i] = QLatin1Char(' ');
    }
    return text.simplified();
}

inline bool fresh(bool selected, bool connected, TeleopIntent::Clock::time_point sample,
                  TeleopIntent::Clock::time_point now)
{
    return selected && connected && sample != TeleopIntent::Clock::time_point{} &&
           sample <= now && now - sample < TeleopIntent::max_age;
}

// Reports only the existing controller's local evaluation, never a lease.
inline QString deadmanText(bool selected, bool connected, std::uint64_t currentGeneration,
                          TeleopIntent::Clock::time_point currentSample,
                          const TeleopIntent &evaluated,
                          TeleopIntent::Clock::time_point now)
{
    const auto tr = [](const char *s) { return QCoreApplication::translate("JoystickStatus", s); };
    if (!fresh(selected, connected, currentSample, now) ||
        !fresh(selected, connected, evaluated.sample_time, now) ||
        evaluated.input_generation != currentGeneration ||
        evaluated.sample_time > currentSample)
        return tr("Deadman (local): no current reading");
    return evaluated.deadman_released ? tr("Deadman (local): released")
                                      : tr("Deadman (local): engaged");
}

inline constexpr int AxisLimit = 16;
inline constexpr int ButtonLimit = 64;

inline QString inputDetails(bool selected, bool connected, TeleopIntent::Clock::time_point sample,
                            TeleopIntent::Clock::time_point now, const QVector<int> &raw,
                            const QVector<int> &processed, const QVector<bool> &buttons, bool truncated)
{
    const auto tr = [](const char *s) { return QCoreApplication::translate("JoystickStatus", s); };
    if (!fresh(selected, connected, sample, now)) return tr("No current joystick input.");
    QStringList rows{tr("Local readings only. Not permission to drive.")};
    const auto axes = std::min(AxisLimit, std::max(raw.size(), processed.size()));
    for (int i = 0; i < axes; ++i) {
        const auto cell = [i](const QVector<int> &v) {
            return i < v.size() ? QString::number(v.at(i)) : QStringLiteral("—");
        };
        rows << tr("Axis %1: raw %2, processed %3").arg(QString::number(i+1), cell(raw), cell(processed));
    }
    if (!axes) rows << tr("No axis readings.");
    QStringList pressed;
    for (int i = 0; i < std::min(ButtonLimit, buttons.size()); ++i)
        if (buttons.at(i)) pressed << QString::number(i+1);
    rows << (pressed.isEmpty() ? tr("No monitored buttons pressed.") :
                 tr("Pressed buttons: %1").arg(pressed.join(QStringLiteral(", "))));
    if (truncated || raw.size()>AxisLimit || processed.size()>AxisLimit || buttons.size()>ButtonLimit)
        rows << tr("Preview limited to 16 axes and 64 buttons.");
    return rows.join(QLatin1Char('\n'));
}

inline QString text(bool selected, bool connected, TeleopIntent::Clock::time_point sample,
                    TeleopIntent::Clock::time_point now, const QString &device,
                    const QString &profile, bool namedProfile)
{
    const auto tr = [](const char *source) { return QCoreApplication::translate("JoystickStatus", source); };
    if (!selected) return tr("Joystick: no device selected");
    const bool available = fresh(selected, connected, sample, now);
    const auto dev = boundedLabel(device);
    const auto applied = boundedLabel(profile);
    return tr("%1 · %2 · %3").arg(dev.isEmpty() ? tr("Joystick") : dev,
        available ? tr("input detected") : tr("input unavailable"),
        !namedProfile ? tr("no named profile") :
        applied.isEmpty() ? tr("applied profile name unavailable") : applied);
}
}
