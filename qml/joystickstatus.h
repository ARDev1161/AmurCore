#pragma once

#include "network/teleop_intent.h"

#include <QCoreApplication>
#include <QString>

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

inline QString text(bool selected, bool connected, TeleopIntent::Clock::time_point sample,
                    TeleopIntent::Clock::time_point now, const QString &device,
                    const QString &profile, bool namedProfile)
{
    const auto tr = [](const char *source) { return QCoreApplication::translate("JoystickStatus", source); };
    if (!selected) return tr("Joystick: no device selected");
    const bool fresh = connected && sample != TeleopIntent::Clock::time_point{} &&
                       sample <= now && now - sample < TeleopIntent::max_age;
    const auto dev = boundedLabel(device);
    const auto applied = boundedLabel(profile);
    return tr("%1 · %2 · %3").arg(dev.isEmpty() ? tr("Joystick") : dev,
        fresh ? tr("input detected") : tr("input unavailable"),
        !namedProfile ? tr("no named profile") :
        applied.isEmpty() ? tr("applied profile name unavailable") : applied);
}
}
