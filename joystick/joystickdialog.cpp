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
#include <QFileDialog>
#include <QInputDialog>
#include <QMessageBox>
#include <QStyle>
#include <QLineEdit>
#include <QFileInfo>
#include <QDir>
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
        // Paint inactive curves first, then the selected axis on top.
        QVector<int> curveOrder;
        for (int axis = 0; axis < responses_.size(); ++axis)
            if (axis != selected_) curveOrder.append(axis);
        if (selected_ >= 0 && selected_ < responses_.size()) curveOrder.append(selected_);
        for (int axis : curveOrder) {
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
            QColor color = axisColor(axis, palette());
            color.setAlpha(axis == selected_ || selected_ < 0 ? 255 : 128);
            QPen pen(color, width);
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
        QVector<int> markerOrder;
        for (int axis = raw_.size() - 1; axis >= 0; --axis)
            if (axis != selected_) markerOrder.append(axis);
        if (selected_ >= 0 && selected_ < raw_.size()) markerOrder.append(selected_);
        for (int axis : markerOrder) {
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
            QColor markerColor = axisColor(axis, palette());
            markerColor.setAlpha(axis == selected_ || selected_ < 0 ? 255 : 128);
            p.setPen(QPen(markerColor, axis == selected_ ? 2.5 : 1.8));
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
    s->setKeyboardTracking(true);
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
    resize(1000, 790);
    setMinimumSize(800, 620);
    joyAdapter = new VJoystickAdapter(this);
    buildUi();
    connect(joyAdapter, &VJoystickAdapter::devicesChanged, this, &JoystickDialog::refreshDeviceList);
    connect(joyAdapter, &VJoystickAdapter::disconnected, this, &JoystickDialog::disconnectFromJoystick);
    previewTimer = new QTimer(this);
    previewTimer->setInterval(50);
    connect(previewTimer, &QTimer::timeout, this, &JoystickDialog::updatePreview);
    previewTimer->start();
    scanJoystickDevice();
    refreshProfileList();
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

    auto *profileGroup = new QGroupBox(tr("Joystick profiles"), this);
    auto *profileLayout = new QVBoxLayout(profileGroup);
    auto *profileRow = new QHBoxLayout;
    profileCombo = new QComboBox(profileGroup);
    profileCombo->setObjectName("profileComboBox");
    profileCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    profileCombo->setMinimumContentsLength(18);
    profileRow->addWidget(new QLabel(tr("Profile:"), profileGroup));
    profileRow->addWidget(profileCombo, 1);
    saveButton = new QPushButton(style()->standardIcon(QStyle::SP_DialogSaveButton), tr("Save"), profileGroup);
    saveButton->setObjectName("saveProfileButton");
    saveAsButton = new QPushButton(tr("Save as…"), profileGroup);
    saveAsButton->setObjectName("saveAsProfileButton");
    deleteButton = new QPushButton(style()->standardIcon(QStyle::SP_TrashIcon), tr("Delete"), profileGroup);
    deleteButton->setObjectName("deleteProfileButton");
    profileRow->addWidget(saveButton);
    profileRow->addWidget(saveAsButton);
    profileRow->addWidget(deleteButton);
    profileLayout->addLayout(profileRow);
    auto *transferRow = new QHBoxLayout;
    auto *importButton = new QPushButton(tr("Import…"), profileGroup);
    importButton->setObjectName("importProfileButton");
    exportButton = new QPushButton(tr("Export…"), profileGroup);
    exportButton->setObjectName("exportProfileButton");
    defaultButton = new QPushButton(tr("Set as default"), profileGroup);
    defaultButton->setObjectName("defaultProfileButton");
    transferRow->addWidget(importButton);
    transferRow->addWidget(exportButton);
    transferRow->addWidget(defaultButton);
    transferRow->addStretch();
    profileLayout->addLayout(transferRow);
    root->addWidget(profileGroup);
    connect(profileCombo, QOverload<int>::of(&QComboBox::activated), this, &JoystickDialog::selectProfile);
    connect(saveButton, &QPushButton::clicked, this, [this] { saveProfile(false); });
    connect(saveAsButton, &QPushButton::clicked, this, [this] { saveProfile(true); });
    connect(deleteButton, &QPushButton::clicked, this, &JoystickDialog::deleteProfile);
    connect(importButton, &QPushButton::clicked, this, &JoystickDialog::importProfile);
    connect(exportButton, &QPushButton::clicked, this, &JoystickDialog::exportProfile);
    connect(defaultButton, &QPushButton::clicked, this, &JoystickDialog::setDefaultProfile);

    auto *axisGroup = new QGroupBox(tr("Axis calibration (SDL counts)"), this);
    auto *axisLayout = new QVBoxLayout(axisGroup);
    auto *hint = new QLabel(tr("Center is the raw neutral position. Dead zone is symmetric around it. "
        "After dead zone shows the centered counts with the dead zone removed. "
        "The graph uses raw SDL input, so the neutral interval moves with Center. "
        "The output is normalized separately on both sides."), axisGroup);
    hint->setWordWrap(true);
    axisLayout->addWidget(hint);
    axesTable = new QTableWidget(0, 7, axisGroup);
    axesTable->setObjectName("axisTable");
    axesTable->setHorizontalHeaderLabels({tr("Axis"), tr("Raw"), tr("Center"), tr("Dead zone"),
        tr("Raw − center"), tr("After dead zone"), tr("Output")});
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
    connect(disconnectButton, &QPushButton::clicked, this, [this] {
        if (confirmDiscard()) disconnectFromJoystick();
    });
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
    for (const auto &device : VJoystickAdapter::availableDevices()) {
        const auto identity = joyAdapter->isConnected() && device.id == joyAdapter->getJoystickId()
            ? deviceIdentity : device.identity;
        const auto preset = profileStore.defaultProfile(identity);
        QString label = device.name;
        if (!preset.id.isEmpty()) label += " — " + preset.name;
        deviceCombo->addItem(label, int(device.id));
    }
    const int index = deviceCombo->findData(selected);
    if (index >= 0) deviceCombo->setCurrentIndex(index);
    connectButton->setEnabled(!joyAdapter->isConnected() && deviceCombo->count() > 0);
    updateProfileStatus();
}

void JoystickDialog::loadProfile()
{
    selectedProfileId.clear();
    draft = joystick::defaultResponses(deviceIdentity.axes);
    savedResponses = draft;
    QString error;
    if (!profileStore.migrateLegacy(deviceIdentity, &error))
        qWarning() << "Cannot migrate joystick calibration:" << error;
    auto preset = profileStore.defaultProfile(deviceIdentity);
    if (!preset.id.isEmpty()) {
        selectedProfileId = preset.id;
        draft = savedResponses = preset.axes;
    }
    // Reopening the same active device preserves the applied (possibly
    // unsaved) configuration rather than silently changing its response.
    std::lock_guard<std::mutex> lock(*joyState->mutex);
    if (joyState->joyId == joyAdapter->getJoystickId() &&
        joyState->axisResponses.size() == deviceIdentity.axes) {
        selectedProfileId = joyState->profileId;
        const auto applied = profileStore.profile(selectedProfileId);
        if (!applied.device.sameLayout(deviceIdentity)) {
            selectedProfileId.clear();
            savedResponses = joystick::defaultResponses(deviceIdentity.axes);
        } else {
            savedResponses = applied.axes;
        }
        draft = joyState->axisResponses;
    }
}

bool JoystickDialog::loadJoy(int id)
{
    if (!joyAdapter->open(id)) return false;
    deviceIdentity = joyAdapter->deviceIdentity();
    if (!deviceIdentity.valid()) {
        joyAdapter->close();
        showProfileError(tr("Cannot determine the device identity or input layout."));
        return false;
    }
    loadProfile();
    buildAxisRows();
    refreshProfileList();
    refreshDeviceList();
    setDialog();
    return true;
}

bool JoystickDialog::hasUnsavedChanges() const
{
    return joyAdapter->isConnected() && !joystick::sameResponses(draft, savedResponses);
}

void JoystickDialog::commitEditors()
{
    if (!joyAdapter->isConnected()) return;
    for (int i = 0; i < draft.size(); ++i) {
        axesTable->cellWidget(i, 2)->findChild<QSpinBox *>()->interpretText();
        axesTable->cellWidget(i, 3)->findChild<QSpinBox *>()->interpretText();
    }
    centerRate->interpretText();
    maxRate->interpretText();
    expo->interpretText();
    storeRates();
}

bool JoystickDialog::confirmDiscard()
{
    commitEditors();
    return !hasUnsavedChanges() ||
        QMessageBox::question(this, tr("Unsaved joystick settings"),
            tr("Discard unsaved changes and load another profile?"),
            QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Cancel) == QMessageBox::Discard;
}

void JoystickDialog::refreshProfileList()
{
    catalog = profileStore.profiles();
    defaultProfileId = profileStore.defaultProfile(deviceIdentity).id;
    const bool connected = joyAdapter->isConnected();
    const QSignalBlocker blocker(profileCombo);
    profileCombo->clear();
    if (connected) profileCombo->addItem(tr("Factory defaults"), QString{});
    for (const auto &p : catalog) {
        QString label = p.name;
        if (!connected || !p.device.sameDevice(deviceIdentity))
            label += " — " + p.device.name;
        if (connected && p.id == defaultProfileId) label += tr(" (default)");
        if (connected && !p.device.sameLayout(deviceIdentity)) label += tr(" (different layout)");
        else if (connected && !p.device.sameDevice(deviceIdentity)) label += tr(" (other device)");
        profileCombo->addItem(label, p.id);
    }
    const int index = profileCombo->findData(selectedProfileId);
    if (index >= 0) profileCombo->setCurrentIndex(index);
    else if (connected) {
        selectedProfileId.clear();
        profileCombo->setCurrentIndex(0);
    } else if (profileCombo->count() > 0) {
        profileCombo->setCurrentIndex(0);
        selectedProfileId = profileCombo->currentData().toString();
    } else selectedProfileId.clear();
    updateProfileStatus();
}

void JoystickDialog::updateProfileStatus()
{
    if (!profileCombo) return;
    const bool connected = joyAdapter->isConnected();
    const bool dirty = hasUnsavedChanges();
    const auto it = std::find_if(catalog.cbegin(), catalog.cend(),
        [this](const joystick::Profile &p) { return p.id == selectedProfileId; });
    const bool named = it != catalog.cend();
    const bool compatible = connected && named && it->device.sameLayout(deviceIdentity);
    profileCombo->setEnabled(profileCombo->count() > 0);
    saveButton->setEnabled(connected);
    saveAsButton->setEnabled(connected);
    deleteButton->setEnabled(named);
    exportButton->setEnabled(named);
    const bool factory = connected && selectedProfileId.isEmpty();
    defaultButton->setText(factory ? tr("Clear default") : tr("Set as default"));
    defaultButton->setEnabled(!dirty && ((compatible && selectedProfileId != defaultProfileId) ||
        (factory && !defaultProfileId.isEmpty())));
    const int profileIndex = profileCombo->findData(selectedProfileId);
    if (profileIndex >= 0) {
        QString label = profileCombo->itemText(profileIndex);
        const bool starred = label.endsWith(" *");
        if (dirty && !starred) label += " *";
        if (!dirty && starred) label.chop(2);
        if (label != profileCombo->itemText(profileIndex)) profileCombo->setItemText(profileIndex, label);
    }
    if (connected) {
        const int index = deviceCombo->findData(joyAdapter->getJoystickId());
        if (index >= 0) {
            QString label = joyAdapter->getJoystickName();
            if (named) label += " — " + it->name;
            else if (dirty) label += tr(" — Unsaved calibration");
            if (dirty) label += " *";
            if (deviceCombo->itemText(index) != label) deviceCombo->setItemText(index, label);
        }
    }
}

void JoystickDialog::selectProfile(int index)
{
    if (index < 0) return;
    const QString requested = profileCombo->itemData(index).toString();
    if (!joyAdapter->isConnected()) {
        selectedProfileId = requested;
        updateProfileStatus();
        return;
    }
    if (requested == selectedProfileId) return;
    const int deviceId = joyAdapter->getJoystickId();
    const auto preset = profileStore.profile(requested);
    if (!requested.isEmpty() && !preset.device.sameLayout(deviceIdentity)) {
        showProfileError(tr("This profile has a different number of axes, buttons or hats. "
                            "It cannot be applied without a compatible layout."));
        refreshProfileList();
        return;
    }
    if (!confirmDiscard()) { refreshProfileList(); return; }
    if (!requested.isEmpty() && !preset.device.sameDevice(deviceIdentity)) {
        if (QMessageBox::warning(this, tr("Profile for another joystick"),
                tr("'%1' was created for '%2'. Axis order and calibration may differ. "
                   "Load it for preview and verify every axis before applying?")
                    .arg(preset.name, preset.device.name),
                QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) {
            refreshProfileList();
            return;
        }
    }
    if (!joyAdapter->isConnected() || joyAdapter->getJoystickId() != deviceId) return;
    selectedProfileId = requested;
    draft = requested.isEmpty() ? joystick::defaultResponses(deviceIdentity.axes) : preset.axes;
    savedResponses = draft;
    buildAxisRows();
    refreshProfileList();
    refreshDeviceList();
}

void JoystickDialog::showProfileError(const QString &error)
{
    QMessageBox::warning(this, tr("Joystick profile"), error);
}

void JoystickDialog::saveProfile(bool asNew)
{
    if (!joyAdapter->isConnected()) return;
    commitEditors();
    const int deviceId = joyAdapter->getJoystickId();
    auto preset = profileStore.profile(selectedProfileId);
    // Editing a foreign profile creates a device-specific copy instead
    // of silently overwriting the source controller's calibration.
    if (asNew || preset.id.isEmpty() || !preset.device.sameDevice(deviceIdentity)) {
        bool ok = false;
        const QString proposed = preset.id.isEmpty() ? deviceIdentity.name : preset.name + tr(" copy");
        const QString name = QInputDialog::getText(this, tr("Save joystick profile"),
            tr("Profile name:"), QLineEdit::Normal, proposed, &ok).trimmed();
        if (!ok || name.isEmpty()) return;
        if (!joyAdapter->isConnected() || joyAdapter->getJoystickId() != deviceId) return;
        preset = {};
        preset.name = name;
        preset.device = deviceIdentity;
    }
    preset.axes = draft;
    QString error;
    if (!profileStore.save(preset, &error)) { showProfileError(error); return; }
    selectedProfileId = preset.id;
    savedResponses = preset.axes;
    // First saved profile becomes this device's default. Later saves do not
    // change an explicit default choice.
    if (profileStore.defaultProfile(deviceIdentity).id.isEmpty() &&
        !profileStore.setDefault(deviceIdentity, preset.id, &error)) showProfileError(error);
    refreshProfileList();
    refreshDeviceList();
}

void JoystickDialog::deleteProfile()
{
    const auto preset = profileStore.profile(selectedProfileId);
    if (preset.id.isEmpty()) return;
    if (QMessageBox::question(this, tr("Delete profile"),
            tr("Delete '%1' and remove all its default bindings?").arg(preset.name),
            QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return;
    QString error;
    if (!profileStore.remove(preset.id, &error)) { showProfileError(error); return; }
    if (selectedProfileId == preset.id) {
        selectedProfileId.clear();
        if (joyAdapter->isConnected()) {
            savedResponses = joystick::defaultResponses(deviceIdentity.axes);
            // Keep current edited values as an unsaved draft.
        }
    }
    refreshProfileList();
    refreshDeviceList();
}

void JoystickDialog::importProfile()
{
    const QString path = QFileDialog::getOpenFileName(this, tr("Import joystick profile"), {},
        tr("Joystick profiles (*.joystick.json *.json);;All files (*)"));
    if (path.isEmpty()) return;
    joystick::Profile preset;
    QString error;
    if (!profileStore.importFile(path, preset, &error)) { showProfileError(error); return; }
    // Import is library-only; it must never alter the active draft or default.
    if (!joyAdapter->isConnected()) selectedProfileId = preset.id;
    refreshProfileList();
    refreshDeviceList();
}

void JoystickDialog::exportProfile()
{
    const auto preset = profileStore.profile(selectedProfileId);
    if (preset.id.isEmpty()) return;
    // Export the saved profile, not transient unsaved editor values.
    if (hasUnsavedChanges() && QMessageBox::question(this, tr("Export saved profile"),
        tr("The profile has unsaved changes. Export the last saved version?"),
        QMessageBox::Yes | QMessageBox::Cancel, QMessageBox::Cancel) != QMessageBox::Yes) return;
    QString name = preset.name;
    for (int i = 0; i < name.size(); ++i) {
        const QChar ch = name.at(i);
        if (ch == '/' || ch == '\\' || ch == ':' || ch == '*' || ch == '?' || ch == '"' ||
            ch == '<' || ch == '>' || ch == '|') name[i] = '_';
    }
    QString path = QFileDialog::getSaveFileName(this, tr("Export joystick profile"),
        QDir::home().filePath(name + ".joystick.json"), tr("Joystick profiles (*.joystick.json)"));
    if (path.isEmpty()) return;
    if (!path.endsWith(".json", Qt::CaseInsensitive)) path += ".joystick.json";
    QString error;
    if (!profileStore.exportFile(preset, path, &error)) showProfileError(error);
}

void JoystickDialog::setDefaultProfile()
{
    if (!joyAdapter->isConnected()) return;
    commitEditors();
    if (hasUnsavedChanges()) return;
    QString error;
    if (!profileStore.setDefault(deviceIdentity, selectedProfileId, &error)) {
        showProfileError(error);
        return;
    }
    refreshProfileList();
    refreshDeviceList();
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
        axesTable->setItem(i, 6, readOnly("0"));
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
        const auto input = joystick::centeredInput(raw, draft[i]);
        const auto c = joystick::sanitized(draft[i]);
        axesTable->item(i, 4)->setText(QString::number(input.delta));
        auto *deadzoneOutput = axesTable->item(i, 5);
        deadzoneOutput->setText(QString::number(input.afterDeadzone));
        deadzoneOutput->setToolTip(tr("Raw neutral interval: %1 … %2 (center %3, ±%4)")
            .arg(std::max(joystick::rawMin, c.center - c.deadzone))
            .arg(std::min(joystick::rawMax, c.center + c.deadzone))
            .arg(c.center).arg(c.deadzone));
        axesTable->item(i, 6)->setText(QString::number(joystick::output(raw, c)));
    }
    curve->setResponses(draft, rawAxes, rateAxis->currentIndex());
    updateProfileStatus();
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
    savedResponses.clear();
    deviceIdentity = {};
    buildAxisRows();
    refreshProfileList();
    refreshDeviceList();
    setDialog();
}

void JoystickDialog::accept()
{
    const bool connected = joyAdapter->isConnected();
    if (connected) commitEditors();
    {
        std::lock_guard<std::mutex> lock(*joyState->mutex);
        joyState->joyId = connected ? joyAdapter->getJoystickId() : -1;
        joyState->profileId = connected ? selectedProfileId : QString{};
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
