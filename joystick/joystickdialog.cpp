#include "joystickdialog.h"

#include <QComboBox>
#include <QColor>
#include <QScrollArea>
#include <QToolButton>
#include <QDialogButtonBox>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSettings>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStringList>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QDebug>

namespace {
// Stable colors shared by the graph, its legend, and the live markers.
// Use a high-contrast variant for the active Qt palette.
QColor axisColor(int index, const QPalette &palette)
{
    static const char *const light[] = {
        "#c62828", "#1565c0", "#00843d", "#a94b00",
        "#7b1fa2", "#007b83", "#ad316d", "#666000",
        "#3e4c9b", "#795548", "#00695c", "#4b6778"
    };
    static const char *const dark[] = {
        "#ff7373", "#69aaff", "#65d98a", "#ffac57",
        "#cf91ff", "#49d6dc", "#f08bbd", "#e5d75d",
        "#a6afff", "#d8ad95", "#5de0b5", "#a8c6d5"
    };
    const bool darkBackground = palette.base().color().lightness() < 128;
    if (index < int(sizeof(light) / sizeof(light[0])))
        return QColor(darkBackground ? dark[index] : light[index]);
    return QColor::fromHsv((index * 137) % 360, darkBackground ? 160 : 220,
                           darkBackground ? 250 : 155);
}

bool sameCurve(joystick::AxisResponse a, joystick::AxisResponse b)
{
    a = joystick::sanitized(a);
    b = joystick::sanitized(b);
    if (a.maxRate == 0 && b.maxRate == 0) return true;
    return a.center == b.center && a.deadzone == b.deadzone
        && a.centerRate == b.centerRate && a.maxRate == b.maxRate
        && (a.expo == b.expo || a.centerRate == a.maxRate);
}
}

class AxisCurveWidget : public QWidget
{
public:
    explicit AxisCurveWidget(QWidget *parent = nullptr) : QWidget(parent)
    {
        setObjectName("axisCurves");
        setMinimumSize(440, 220);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    }
    void setResponses(const QVector<joystick::AxisResponse> &responses,
                      const QVector<int> &raw, int selected)
    {
        responses_ = responses;
        raw_ = raw;
        selected_ = selected;
        update();
    }
protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.fillRect(rect(), palette().base());
        const QRectF area = QRectF(rect()).adjusted(52, 16, -18, -36);
        const auto px = [&](double x) {
            return area.left() + (x - joystick::rawMin) * area.width()
                / (joystick::rawMax - joystick::rawMin);
        };
        const auto py = [&](double y) { return area.center().y() - y * area.height() / 2; };
        const QColor ink = palette().text().color();
        QColor grid = ink;
        grid.setAlpha(45);

        // Only shade the edited axis; all axes remain visible as colored curves.
        if (selected_ >= 0 && selected_ < responses_.size()) {
            const auto c = joystick::sanitized(responses_[selected_]);
            const int lo = std::max(joystick::rawMin, c.center - c.deadzone);
            const int hi = std::min(joystick::rawMax, c.center + c.deadzone);
            QColor shaded = axisColor(selected_, palette());
            shaded.setAlpha(35);
            p.fillRect(QRectF(QPointF(px(lo), area.top()), QPointF(px(hi), area.bottom())), shaded);
            p.setPen(QPen(axisColor(selected_, palette()), 1, Qt::DashLine));
            p.drawLine(QPointF(px(c.center), area.top()), QPointF(px(c.center), area.bottom()));
        }
        p.setPen(grid);
        for (double y : {-1.0, -0.5, 0.0, 0.5, 1.0})
            p.drawLine(QPointF(area.left(), py(y)), QPointF(area.right(), py(y)));
        p.drawRect(area);
        p.setPen(ink);
        p.drawText(QRectF(0, py(1)-9, 48, 18), Qt::AlignRight|Qt::AlignVCenter, "+100%");
        p.drawText(QRectF(0, py(0)-9, 48, 18), Qt::AlignRight|Qt::AlignVCenter, "0%");
        p.drawText(QRectF(0, py(-1)-9, 48, 18), Qt::AlignRight|Qt::AlignVCenter, "-100%");
        p.drawText(QRectF(area.left(), area.bottom()+3, 100, 18), Qt::AlignLeft, "-32768");
        p.drawText(QRectF(area.right()-100, area.bottom()+3, 100, 18), Qt::AlignRight, "+32767");
        p.drawText(QRectF(area.left(), area.bottom()+18, area.width(), 16), Qt::AlignCenter, tr("Raw SDL input"));

        p.save();
        p.setClipRect(area.adjusted(-4, -4, 4, 4));
        for (int axis = 0; axis < responses_.size(); ++axis) {
            const auto c = joystick::sanitized(responses_[axis]);
            const int lo = std::max(joystick::rawMin, c.center - c.deadzone);
            const int hi = std::min(joystick::rawMax, c.center + c.deadzone);
            QVector<int> samples{joystick::rawMin, lo, c.center, hi, joystick::rawMax};
            for (int i = 0; i <= 256; ++i)
                samples.append(joystick::rawMin + (joystick::rawMax - joystick::rawMin)*i/256);
            std::sort(samples.begin(), samples.end());
            QPainterPath path;
            bool first = true;
            for (int raw : samples) {
                const QPointF point(px(raw), py(joystick::response(raw, c)));
                if (first) path.moveTo(point); else path.lineTo(point);
                first = false;
            }

            // Identical curves are drawn as interleaved colored segments, not
            // on top of each other as opaque solid lines.
            int groupSize = 0, groupIndex = 0;
            for (int j = 0; j < responses_.size(); ++j) {
                if (!sameCurve(c, responses_[j])) continue;
                if (j < axis) ++groupIndex;
                ++groupSize;
            }
            const qreal width = groupSize > 1 ? 2.5 : (axis == selected_ ? 3.0 : 2.0);
            QPen pen(axisColor(axis, palette()), width);
            pen.setCapStyle(Qt::FlatCap);
            if (groupSize > 1) {
                const qreal segment = 9.0 / width;
                pen.setDashPattern({segment, segment * (groupSize - 1)});
                pen.setDashOffset(-segment * groupIndex);
            }
            p.setPen(pen);
            p.drawPath(path);
        }

        // Draw current stick positions for all axes after the curves. Nested
        // outlines keep markers distinguishable when positions coincide.
        for (int axis = raw_.size() - 1; axis >= 0; --axis) {
            if (axis >= responses_.size()) continue;
            const double y = joystick::response(raw_[axis], responses_[axis]);
            const QPointF point(px(raw_[axis]), py(y));
            int coincident = 0;
            for (int j = 0; j < axis; ++j) {
                const QPointF other(px(raw_[j]), py(joystick::response(raw_[j], responses_[j])));
                if (qAbs(other.x() - point.x()) < 0.5 && qAbs(other.y() - point.y()) < 0.5)
                    ++coincident;
            }
            const qreal radius = 4.0 + 2.0 * coincident;
            p.setPen(QPen(axisColor(axis, palette()), axis == selected_ ? 2.5 : 1.8));
            p.setBrush(Qt::NoBrush);
            p.drawEllipse(point, radius, radius);
        }
        p.restore();
    }
private:
    QVector<joystick::AxisResponse> responses_;
    QVector<int> raw_;
    int selected_ = -1;
};

namespace {
QSpinBox *spin(QWidget *parent, int minimum, int maximum, const QString &name = {})
{
    auto *s = new QSpinBox(parent);
    s->setRange(minimum, maximum);
    s->setObjectName(name);
    s->setKeyboardTracking(false);
    return s;
}
QTableWidgetItem *readOnly(const QString &text)
{
    auto *item = new QTableWidgetItem(text);
    item->setFlags(item->flags() & ~Qt::ItemIsEditable);
    return item;
}
}

JoystickDialog::JoystickDialog(const std::shared_ptr<JoyState> state, QWidget *parent)
    : QDialog(parent), joyState(state)
{
    setWindowTitle(tr("Joystick calibration and rates"));
    resize(950, 680);
    setMinimumSize(760, 540);
    joyAdapter = new VJoystickAdapter(this);
    buildUi();
    connect(joyAdapter, &VJoystickAdapter::devicesChanged, this, &JoystickDialog::refreshDeviceList);
    connect(joyAdapter, &VJoystickAdapter::disconnected, this, &JoystickDialog::disconnectFromJoystick);
    previewTimer = new QTimer(this);
    previewTimer->setInterval(50);
    connect(previewTimer, &QTimer::timeout, this, &JoystickDialog::updatePreview);
    previewTimer->start();
    scanJoystickDevice();
    setDialog();
}

void JoystickDialog::buildUi()
{
    auto *root = new QVBoxLayout(this);
    auto *deviceRow = new QHBoxLayout;
    deviceCombo = new QComboBox(this);
    deviceCombo->setObjectName("joystickComboBox");
    connectButton = new QPushButton(tr("Connect"), this);
    connectButton->setObjectName("connectPushButton");
    disconnectButton = new QPushButton(tr("Disconnect"), this);
    disconnectButton->setObjectName("disconnectPushButton");
    rescanButton = new QPushButton(tr("Rescan"), this);
    rescanButton->setObjectName("rescanPushButton");
    deviceRow->addWidget(new QLabel(tr("Joystick:"), this));
    deviceRow->addWidget(deviceCombo, 1);
    deviceRow->addWidget(connectButton);
    deviceRow->addWidget(disconnectButton);
    deviceRow->addWidget(rescanButton);
    root->addLayout(deviceRow);
    deviceInfo = new QLabel(this);
    root->addWidget(deviceInfo);

    auto *axisGroup = new QGroupBox(tr("Axis calibration (SDL counts)"), this);
    auto *axisLayout = new QVBoxLayout(axisGroup);
    auto *hint = new QLabel(tr("Center is the raw neutral position. Dead zone is symmetric around it. "
        "The output is normalized separately on both sides; a center at an endpoint gives a one-sided axis."), axisGroup);
    hint->setWordWrap(true);
    axisLayout->addWidget(hint);
    axesTable = new QTableWidget(0, 6, axisGroup);
    axesTable->setObjectName("axisTable");
    axesTable->setHorizontalHeaderLabels({tr("Axis"), tr("Raw"), tr("Center"), tr("Dead zone"),
        tr("Raw − center"), tr("Output")});
    axesTable->verticalHeader()->hide();
    axesTable->setSelectionBehavior(QAbstractItemView::SelectRows);
    axesTable->setSelectionMode(QAbstractItemView::SingleSelection);
    axesTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    axesTable->horizontalHeader()->setStretchLastSection(true);
    axisLayout->addWidget(axesTable);
    root->addWidget(axisGroup, 2);

    auto *ratesGroup = new QGroupBox(tr("Rates — per-axis Actual-style response"), this);
    auto *ratesLayout = new QHBoxLayout(ratesGroup);
    auto *fields = new QGridLayout;
    rateAxis = new QComboBox(ratesGroup);
    rateAxis->setObjectName("rateAxis");
    centerRate = spin(ratesGroup, 0, 100, "centerRate");
    maxRate = spin(ratesGroup, 0, 100, "maxRate");
    expo = spin(ratesGroup, 0, 100, "expo");
    for (auto *s : {centerRate, maxRate, expo}) s->setSuffix("%");
    fields->addWidget(new QLabel(tr("Axis"), ratesGroup), 0, 0);
    fields->addWidget(rateAxis, 0, 1);
    fields->addWidget(new QLabel(tr("Center sensitivity"), ratesGroup), 1, 0);
    fields->addWidget(centerRate, 1, 1);
    fields->addWidget(new QLabel(tr("Max rate"), ratesGroup), 2, 0);
    fields->addWidget(maxRate, 2, 1);
    fields->addWidget(new QLabel(tr("Expo"), ratesGroup), 3, 0);
    fields->addWidget(expo, 3, 1);
    auto *description = new QLabel(tr("100 / 100 / 0 = linear. Max rate limits full-stick output. "
        "Expo shapes the curve when center sensitivity is below max rate."), ratesGroup);
    description->setWordWrap(true);
    fields->addWidget(description, 4, 0, 1, 2);
    auto *legendScroll = new QScrollArea(ratesGroup);
    legendScroll->setWidgetResizable(true);
    legendScroll->setFrameShape(QFrame::NoFrame);
    legendScroll->setMinimumHeight(84);
    legendScroll->setMaximumHeight(130);
    legendScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    ratesLegend = new QLabel(legendScroll);
    ratesLegend->setObjectName("ratesLegend");
    ratesLegend->setTextFormat(Qt::RichText);
    ratesLegend->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    legendScroll->setWidget(ratesLegend);
    fields->addWidget(legendScroll, 5, 0, 1, 2);
    fields->setRowStretch(6, 1);
    ratesLayout->addLayout(fields, 1);
    curve = new AxisCurveWidget(ratesGroup);
    ratesLayout->addWidget(curve, 2);
    root->addWidget(ratesGroup, 2);

    buttonsInfo = new QLabel(this);
    buttonsInfo->setWordWrap(true);
    root->addWidget(buttonsInfo);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Apply and close"));
    root->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, this, &JoystickDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &JoystickDialog::reject);
    connect(connectButton, &QPushButton::clicked, this, &JoystickDialog::connectToJoystick);
    connect(disconnectButton, &QPushButton::clicked, this, &JoystickDialog::disconnectFromJoystick);
    connect(rescanButton, &QPushButton::clicked, this, &JoystickDialog::scanJoystickDevice);
    connect(rateAxis, QOverload<int>::of(&QComboBox::currentIndexChanged), this, &JoystickDialog::selectRateAxis);
    connect(axesTable, &QTableWidget::currentCellChanged, this, [this](int row, int, int, int) {
        if (row >= 0 && row < rateAxis->count()) rateAxis->setCurrentIndex(row);
    });
    for (auto *s : {centerRate, maxRate, expo})
        connect(s, QOverload<int>::of(&QSpinBox::valueChanged), this, &JoystickDialog::storeRates);
}

void JoystickDialog::showEvent(QShowEvent *event)
{
    QDialog::showEvent(event);
    scanJoystickDevice();
    int selected;
    {
        std::lock_guard<std::mutex> lock(*joyState->mutex);
        selected = joyState->joyId;
    }
    if (selected >= 0 && !joyAdapter->isConnected()) loadJoy(selected);
    setDialog();
}

void JoystickDialog::scanJoystickDevice()
{
    VJoystickAdapter::refreshDevices();
    refreshDeviceList();
}

void JoystickDialog::refreshDeviceList()
{
    const int selected = joyAdapter->isConnected() ? joyAdapter->getJoystickId()
        : (deviceCombo->currentIndex() >= 0 ? deviceCombo->currentData().toInt() : -1);
    const QSignalBlocker blocker(deviceCombo);
    deviceCombo->clear();
    for (const auto &device : VJoystickAdapter::availableDevices())
        deviceCombo->addItem(device.name, int(device.id));
    const int index = deviceCombo->findData(selected);
    if (index >= 0) deviceCombo->setCurrentIndex(index);
    connectButton->setEnabled(!joyAdapter->isConnected() && deviceCombo->count() > 0);
}

void JoystickDialog::loadProfile()
{
    draft.clear();
    const int count = joyAdapter->getJoystickNumAxes();
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, "AmurCore", "JoystickProfiles");
    settings.beginGroup(profileKey);
    for (int i = 0; i < count; ++i) {
        auto c = joystick::defaultResponse(i);
        settings.beginGroup(QString::number(i));
        c.center = settings.value("center", c.center).toInt();
        c.deadzone = settings.value("deadzone", c.deadzone).toInt();
        c.centerRate = settings.value("centerRate", c.centerRate).toInt();
        c.maxRate = settings.value("maxRate", c.maxRate).toInt();
        c.expo = settings.value("expo", c.expo).toInt();
        settings.endGroup();
        draft.append(joystick::sanitized(c));
    }
    // The active in-memory configuration wins if disk saving failed.
    std::lock_guard<std::mutex> lock(*joyState->mutex);
    if (joyState->joyId == joyAdapter->getJoystickId() && joyState->axisResponses.size() == count)
        draft = joyState->axisResponses;
}

void JoystickDialog::saveProfile()
{
    if (profileKey.isEmpty()) return;
    QSettings settings(QSettings::IniFormat, QSettings::UserScope, "AmurCore", "JoystickProfiles");
    settings.beginGroup(profileKey);
    for (int i = 0; i < draft.size(); ++i) {
        const auto c = joystick::sanitized(draft[i]);
        settings.beginGroup(QString::number(i));
        settings.setValue("center", c.center);
        settings.setValue("deadzone", c.deadzone);
        settings.setValue("centerRate", c.centerRate);
        settings.setValue("maxRate", c.maxRate);
        settings.setValue("expo", c.expo);
        settings.endGroup();
    }
    settings.sync();
    if (settings.status() != QSettings::NoError) qWarning() << "Cannot save joystick profile";
}

bool JoystickDialog::loadJoy(int id)
{
    if (!joyAdapter->open(id)) return false;
    profileKey = joyAdapter->profileKey();
    loadProfile();
    buildAxisRows();
    setDialog();
    return true;
}

void JoystickDialog::buildAxisRows()
{
    const QSignalBlocker b1(axesTable), b2(rateAxis);
    axesTable->setRowCount(0);
    rateAxis->clear();
    axesTable->setRowCount(draft.size());
    for (int i = 0; i < draft.size(); ++i) {
        const auto c = draft[i];
        const QString index = QString::number(i);
        axesTable->setItem(i, 0, readOnly(tr("Axis %1").arg(i)));
        axesTable->setItem(i, 1, readOnly("0"));
        auto *centerCell = new QWidget(axesTable);
        auto *centerLayout = new QHBoxLayout(centerCell);
        centerLayout->setContentsMargins(2, 0, 2, 0);
        centerLayout->setSpacing(4);
        auto *capture = new QToolButton(centerCell);
        capture->setObjectName("axisCapture" + index);
        capture->setText(tr("Use current"));
        capture->setToolTip(tr("Capture the current raw position as the center"));
        capture->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
        auto *center = spin(centerCell, joystick::rawMin, joystick::rawMax, "axisCenter" + index);
        center->setValue(c.center);
        centerLayout->addWidget(capture);
        centerLayout->addWidget(center, 1);
        axesTable->setCellWidget(i, 2, centerCell);

        auto *deadzoneCell = new QWidget(axesTable);
        auto *deadzoneLayout = new QHBoxLayout(deadzoneCell);
        deadzoneLayout->setContentsMargins(2, 0, 2, 0);
        deadzoneLayout->setSpacing(4);
        auto *sign = new QLabel(QString::fromUtf8("±"), deadzoneCell);
        sign->setObjectName("axisDeadzoneSign" + index);
        auto *deadzone = spin(deadzoneCell, 0, 65535, "axisDeadzone" + index);
        deadzone->setValue(c.deadzone);
        deadzoneLayout->addWidget(sign);
        deadzoneLayout->addWidget(deadzone, 1);
        axesTable->setCellWidget(i, 3, deadzoneCell);
        axesTable->setItem(i, 4, readOnly("0"));
        axesTable->setItem(i, 5, readOnly("0"));
        connect(center, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, i](int value) {
            if (i < draft.size()) { draft[i].center = value; updatePreview(); }
        });
        connect(deadzone, QOverload<int>::of(&QSpinBox::valueChanged), this, [this, i](int value) {
            if (i < draft.size()) { draft[i].deadzone = value; updatePreview(); }
        });
        connect(capture, &QToolButton::clicked, this, [this, i, center] {
            if (joyAdapter->isConnected()) center->setValue(joyAdapter->axis(i));
        });
        rateAxis->addItem(tr("Axis %1").arg(i));
    }
    if (!draft.isEmpty()) {
        axesTable->setCurrentCell(0, 0);
        rateAxis->setCurrentIndex(0);
    }
    selectRateAxis(rateAxis->currentIndex());
}

void JoystickDialog::updateRatesLegend()
{
    QString html = "<table cellspacing='4' cellpadding='0'>";
    for (int i = 0; i < draft.size(); ++i) {
        if (i % 2 == 0) html += "<tr>";
        const QString name = tr("Axis %1").arg(i).toHtmlEscaped();
        const QString color = axisColor(i, curve->palette()).name();
        html += QString("<td nowrap><span style='color:%1'>━━</span>&nbsp;%2</td>")
            .arg(color, i == rateAxis->currentIndex() ? "<b>" + name + "</b>" : name);
        if (i % 2 == 1 || i == draft.size() - 1) html += "</tr>";
    }
    html += "</table>";
    ratesLegend->setText(draft.isEmpty() ? tr("No axes connected") : html);
}

void JoystickDialog::selectRateAxis(int index)
{
    const bool valid = index >= 0 && index < draft.size();
    const QSignalBlocker b1(centerRate), b2(maxRate), b3(expo);
    for (auto *s : {centerRate, maxRate, expo}) s->setEnabled(valid);
    if (valid) {
        const auto c = draft[index];
        centerRate->setMaximum(c.maxRate);
        centerRate->setValue(c.centerRate);
        maxRate->setValue(c.maxRate);
        expo->setValue(c.expo);
    }
    updateRatesLegend();
    updatePreview();
}

void JoystickDialog::storeRates()
{
    const int i = rateAxis->currentIndex();
    if (i < 0 || i >= draft.size()) return;
    const QSignalBlocker blocker(centerRate);
    centerRate->setMaximum(maxRate->value());
    draft[i].centerRate = centerRate->value();
    draft[i].maxRate = maxRate->value();
    draft[i].expo = expo->value();
    updatePreview();
}

void JoystickDialog::setDialog()
{
    const bool connected = joyAdapter->isConnected();
    connectButton->setEnabled(!connected && deviceCombo->count() > 0);
    disconnectButton->setEnabled(connected);
    deviceCombo->setEnabled(!connected);
    axesTable->setEnabled(connected);
    rateAxis->setEnabled(connected && !draft.isEmpty());
    if (connected) {
        deviceInfo->setText(tr("%1 — %2 axes, %3 buttons, %4 hats · instance %5")
            .arg(joyAdapter->getJoystickName()).arg(joyAdapter->getJoystickNumAxes())
            .arg(joyAdapter->getJoystickNumButtons()).arg(joyAdapter->getJoystickNumHats())
            .arg(joyAdapter->getJoystickId()));
        deviceCombo->setCurrentIndex(deviceCombo->findData(joyAdapter->getJoystickId()));
    } else {
        deviceInfo->setText(tr("Not connected"));
        buttonsInfo->clear();
    }
    selectRateAxis(rateAxis->currentIndex());
}

void JoystickDialog::updatePreview()
{
    if (!joyAdapter->isConnected()) {
        curve->setResponses({}, {}, -1);
        return;
    }
    QVector<int> rawAxes;
    rawAxes.reserve(draft.size());
    for (int i = 0; i < draft.size(); ++i) {
        const int raw = joyAdapter->axis(i);
        rawAxes.append(raw);
        axesTable->item(i, 1)->setText(QString::number(raw));
        axesTable->item(i, 4)->setText(QString::number(raw - draft[i].center));
        axesTable->item(i, 5)->setText(QString::number(joystick::output(raw, draft[i])));
    }
    curve->setResponses(draft, rawAxes, rateAxis->currentIndex());
    QStringList pressed, hats;
    for (int i = 0; i < joyAdapter->getJoystickNumButtons(); ++i)
        if (joyAdapter->button(i)) pressed << QString::number(i);
    for (int i = 0; i < joyAdapter->getJoystickNumHats(); ++i)
        hats << QString::number(joyAdapter->hat(i));
    buttonsInfo->setText(tr("Pressed buttons: %1    |    Hats: %2")
        .arg(pressed.isEmpty() ? tr("none") : pressed.join(", "))
        .arg(hats.isEmpty() ? tr("none") : hats.join(", ")));
}

void JoystickDialog::connectToJoystick()
{
    if (deviceCombo->currentIndex() >= 0) loadJoy(deviceCombo->currentData().toInt());
}

void JoystickDialog::disconnectFromJoystick()
{
    joyAdapter->close();
    draft.clear();
    profileKey.clear();
    buildAxisRows();
    refreshDeviceList();
    setDialog();
}

void JoystickDialog::accept()
{
    const bool connected = joyAdapter->isConnected();
    if (connected) {
        // Commit a typed value even if the operator accepted via keyboard.
        for (int i = 0; i < draft.size(); ++i) {
            axesTable->cellWidget(i, 2)->findChild<QSpinBox *>()->interpretText();
            axesTable->cellWidget(i, 3)->findChild<QSpinBox *>()->interpretText();
        }
        centerRate->interpretText();
        maxRate->interpretText();
        expo->interpretText();
        storeRates();
        saveProfile();
    }
    {
        std::lock_guard<std::mutex> lock(*joyState->mutex);
        joyState->joyId = connected ? joyAdapter->getJoystickId() : -1;
        joyState->axisResponses = connected ? draft : QVector<joystick::AxisResponse>{};
        ++joyState->generation;
        joyState->connected = false;
        joyState->sample_time = {};
    }
    disconnectFromJoystick();
    QDialog::accept();
}

void JoystickDialog::reject()
{
    disconnectFromJoystick();
    QDialog::reject();
}
