#include "navdialog.h"
#include "ui_navdialog.h"
#include "navigation_adapter.h"
#include <vector>
#include <mutex>
#include <cmath>
#include <algorithm>
#include <QUuid>
#include <QToolButton>

namespace {

template <typename Points>
QVector<QPointF> zoneGeometry(const Points &points)
{
    QVector<QPointF> geometry;
    geometry.reserve(points.size());
    for (const auto &point : points) {
        if (!std::isfinite(point.x()) || !std::isfinite(point.y()))
            return {}; // Do not bridge corrupt geometry with an invented segment.
        geometry.push_back(QPointF(point.x(), point.y()));
    }
    return geometry;
}

} // namespace

class NavCommandBuilder
{
public:
    explicit NavCommandBuilder(std::shared_ptr<Controls> controls) : controls_(std::move(controls)) {}

    void buildFollowWaypoints(const std::vector<QPointF> &goals) const
    {
        auto* navCmd = resetNavCommand();
        if(!navCmd)
            return;

        Navigation::FollowWaypoints* followWaypointsCmd = navCmd->mutable_follow_waypoints();
        auto* waypoints = followWaypointsCmd->mutable_waypoints();
        waypoints->Clear();
        waypoints->Reserve(static_cast<int>(goals.size()));

        for (const QPointF &point : goals) {
            NavigationAdapter::fromPoint(point, followWaypointsCmd->add_waypoints());
        }

        navCmd->set_request_feedback(true);
    }

    void buildGoThroughPoses(const std::vector<QPointF> &goals) const
    {
        auto* navCmd = resetNavCommand();
        if(!navCmd)
            return;

        Navigation::GoThroughPoses* goThroughPosesCmd = navCmd->mutable_go_through_poses();
        auto* poses = goThroughPosesCmd->mutable_poses();
        poses->Clear();
        poses->Reserve(static_cast<int>(goals.size()));

        for (const QPointF &point : goals) {
            NavigationAdapter::fromPoint(point, goThroughPosesCmd->add_poses());
        }

        navCmd->set_request_feedback(true);
    }

    void buildCancelTask() const
    {
        auto* navCmd = resetNavCommand();
        if(!navCmd)
            return;

        navCmd->mutable_cancel_task();
        navCmd->set_request_feedback(true);
    }

private:
    Navigation::NavCommandRequest* resetNavCommand() const
    {
        if(!controls_)
            return nullptr;

        auto* navCmd = controls_->mutable_navcontrol();
        navCmd->Clear();
        navCmd->set_command_id(QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString());
        return navCmd;
    }

    std::shared_ptr<Controls> controls_;
};

class NavGoalsHistory
{
public:
    explicit NavGoalsHistory(std::shared_ptr<std::vector<QPointF>> goals)
        : goals_(std::move(goals))
    {
        if(goals_)
            history_.push_back(*goals_);
    }

    void record()
    {
        if(!goals_)
            return;

        if(currentIndex_ + 1 < history_.size())
            history_.erase(history_.begin() + static_cast<long>(currentIndex_ + 1), history_.end());

        history_.push_back(*goals_);
        currentIndex_ = history_.size() - 1;
    }

    bool canUndo() const { return currentIndex_ > 0; }
    bool canRedo() const { return currentIndex_ + 1 < history_.size(); }

    const std::vector<QPointF> *target(bool redo) const
    {
        if (redo) return canRedo() ? &history_[currentIndex_+1] : nullptr;
        return canUndo() ? &history_[currentIndex_-1] : nullptr;
    }

    bool undo()
    {
        if(!canUndo())
            return false;
        --currentIndex_;
        restore();
        return true;
    }

    bool redo()
    {
        if(!canRedo())
            return false;
        ++currentIndex_;
        restore();
        return true;
    }

private:
    void restore()
    {
        if(goals_ && currentIndex_ < history_.size())
            *goals_ = history_[currentIndex_];
    }

    std::shared_ptr<std::vector<QPointF>> goals_;
    std::vector<std::vector<QPointF>> history_;
    std::size_t currentIndex_ {0};
};

NavDialog::NavDialog(std::shared_ptr<Controls> controlsPtr,
                     std::shared_ptr<Sensors> sensorsPtr,
                     std::shared_ptr<map_service::GetMapResponse> mapPtr,
                     std::mutex &grpcMutex,
                     std::mutex &mapMutex,
                     QWidget *parent) :
    QDialog(parent),
    ui(new Ui::NavDialog),
    controls(controlsPtr),
    sensors(sensorsPtr),
    mapPtr(mapPtr),
    grpcMutex_(grpcMutex),
    mapMutex_(mapMutex),
    navCmdBuilder(std::make_unique<NavCommandBuilder>(controlsPtr)),
    timer(new QTimer(this)),
    previousWidth(0),
    previousHeight(0)
{
    ui->setupUi(this);

    // 1) Корневой лейаут для всего диалога
    QVBoxLayout *dialogLayout = new QVBoxLayout(this);
    setLayout(dialogLayout);

    // Создаём список целей и историю изменений
    navigationGoalsList = std::make_shared<std::vector<QPointF>>();
    navGoalsHistory = std::make_unique<NavGoalsHistory>(navigationGoalsList);

    // 2) Создаём контейнер, который можно скрывать/задизейблить.
    navContainer = new QWidget(this);
    navContainer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    navContainer->setEnabled(false);

    // 3) Добавляем navContainer в диалоговый лейаут
    // Он занимает всё доступное пространство.
    dialogLayout->addWidget(navContainer, /*stretch=*/1);

    // Создаём горизонтальный макет для карты и списка целей
    QHBoxLayout *hLayout = new QHBoxLayout(navContainer);

    QVBoxLayout *mapLayout = new QVBoxLayout;
    mapWidget = std::make_shared<MapWidget>(navigationGoalsList, this);
    mapLayout->addWidget(mapWidget.get());

    QHBoxLayout *hLayoutMapControl = new QHBoxLayout;
    QLabel *labelCoords = new QLabel("X=..., Y=...");
    hLayoutMapControl->addWidget(labelCoords);

    QCheckBox *drawGridCheckBox = new QCheckBox("Draw grid");
    drawGridCheckBox->setChecked(true);
    hLayoutMapControl->addWidget(drawGridCheckBox);

    QCheckBox *drawAxisCheckBox = new QCheckBox("Draw axis");
    drawAxisCheckBox->setChecked(true);
    hLayoutMapControl->addWidget(drawAxisCheckBox);

    QPushButton *buttonCenter = new QPushButton("Go to robot");
    hLayoutMapControl->addWidget(buttonCenter);

    mapLayout->addLayout(hLayoutMapControl);

    auto *zonesGroup = new QGroupBox(navContainer);
    zonesGroup->setObjectName(QStringLiteral("zoneLayerGroup"));
    auto *zonesLayout = new QVBoxLayout(zonesGroup);
    auto *zonesExpand = new QToolButton(zonesGroup);
    zonesExpand->setObjectName(QStringLiteral("zoneLayerExpand"));
    zonesExpand->setText(tr("Zones"));
    zonesExpand->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    zonesExpand->setCheckable(true);
    zonesExpand->setChecked(true);
    zonesExpand->setArrowType(Qt::DownArrow);
    zonesLayout->addWidget(zonesExpand, 0, Qt::AlignLeft);

    auto *zoneOptions = new QWidget(zonesGroup);
    auto *optionsLayout = new QVBoxLayout(zoneOptions);
    optionsLayout->setContentsMargins(0, 0, 0, 0);
    const auto addZoneOption = [&](const QString &text, const QString &name, auto setter) {
        auto *option = new QCheckBox(text, zoneOptions);
        option->setObjectName(name);
        option->setChecked(true);
        optionsLayout->addWidget(option);
        connect(option, &QCheckBox::toggled, mapWidget.get(), setter);
    };
    addZoneOption(tr("Outlines and fill"), QStringLiteral("zoneOutlines"), &MapWidget::setShowZoneOutlines);
    addZoneOption(tr("Names"), QStringLiteral("zoneNames"), &MapWidget::setShowZoneNames);
    addZoneOption(tr("Passages"), QStringLiteral("zonePassages"), &MapWidget::setShowZonePassages);
    zonesLayout->addWidget(zoneOptions);
    connect(zonesExpand, &QToolButton::toggled, zoneOptions, &QWidget::setVisible);
    connect(zonesExpand, &QToolButton::toggled, zonesExpand, [zonesExpand](bool expanded) {
        zonesExpand->setArrowType(expanded ? Qt::DownArrow : Qt::RightArrow);
    });
    // Keep the sidebar width unchanged when collapsing the options. Resizing
    // the map viewport would reset its existing zoom and pan.
    zonesGroup->setMinimumWidth(zonesGroup->sizeHint().width());

    connect(buttonCenter, &QPushButton::clicked,
                mapWidget.get(), &MapWidget::centerOnRobot);

    connect(drawAxisCheckBox, &QCheckBox::toggled,
            mapWidget.get(), &MapWidget::setShowAxis);

    connect(drawGridCheckBox, &QCheckBox::toggled,
            mapWidget.get(), &MapWidget::setShowGrid);

    connect(mapWidget.get(), &MapWidget::goalAdded,
            this, [this](const QPointF &, int){
                recordGoalsSnapshot();
                refreshGoalList();
                updateStateFromGoals();
            });

    connect(mapWidget.get(), &MapWidget::mouseMoved,
                this, [labelCoords](double x, double y){
                    // Показываем, что это координаты ROS
                    QString text = QString("X=%1, Y=%2")
                            .arg(x, 0, 'f', 3)
                            .arg(y, 0, 'f', 3);
                    labelCoords->setText(text);
                });
    hLayout->addLayout(mapLayout, 3);  // карта занимает 3/4 пространства

    goalListWidget = new QListWidget(this);

    waypointsGroupBox = new QGroupBox(tr("Waypoints list"), this);
    // Создаем вертикальный layout для group box
    QVBoxLayout *groupLayout = new QVBoxLayout;
    groupLayout->addWidget(goalListWidget);
    waypointsGroupBox->setLayout(groupLayout);

    auto *removeWaypoint = new QPushButton(tr("Remove selected"), this);
    removeWaypoint->setEnabled(false);
    groupLayout->addWidget(removeWaypoint);
    connect(removeWaypoint, &QPushButton::clicked, this, &NavDialog::removeSelectedGoal);
    connect(goalListWidget, &QListWidget::currentRowChanged, removeWaypoint,
            [removeWaypoint](int row) { removeWaypoint->setEnabled(row >= 0); });

    QPushButton *clearWaypoints = new QPushButton("Clear waypoints", this);
    groupLayout->addWidget(clearWaypoints);
    connect(clearWaypoints, &QPushButton::clicked, this, &NavDialog::clearGoals);

    QHBoxLayout *historyLayout = new QHBoxLayout;
    QPushButton *undoGoalsButton = new QPushButton("Undo", this);
    QPushButton *redoGoalsButton = new QPushButton("Redo", this);
    historyLayout->addWidget(undoGoalsButton);
    historyLayout->addWidget(redoGoalsButton);
    groupLayout->addLayout(historyLayout);
    connect(undoGoalsButton, &QPushButton::clicked, this, &NavDialog::undoGoals);
    connect(redoGoalsButton, &QPushButton::clicked, this, &NavDialog::redoGoals);


    commandsGroupBox = new QGroupBox(tr("Commands"), this);
    QVBoxLayout *commandsLayout = new QVBoxLayout;

    // Добавляем 2 radiobutton для переключения isFollowWaypoints
    QRadioButton *radioFollowWaypoints = new QRadioButton(tr("Follow Waypoints"), this);
    QRadioButton *radioGoThroughPoses = new QRadioButton(tr("Go Through Poses"), this);
    // Объединяем в группу, чтобы они были взаимоисключающими
    QButtonGroup *followWaypointsGroup = new QButtonGroup(this);
    followWaypointsGroup->addButton(radioFollowWaypoints);
    followWaypointsGroup->addButton(radioGoThroughPoses);
    // Устанавливаем значение по умолчанию (при необходимости)
    radioFollowWaypoints->setChecked(true);

    // Добавляем кнопки в layout
    commandsLayout->addWidget(radioFollowWaypoints);
    commandsLayout->addWidget(radioGoThroughPoses);

    // Подключаем переключение флага isFollowWaypoints
    connect(radioFollowWaypoints, &QRadioButton::toggled,
            this, [this](bool checked) {
                if (checked) {
                    isFollowWaypoints = true;
                }
            });
    connect(radioGoThroughPoses, &QRadioButton::toggled,
            this, [this](bool checked) {
                if (checked) {
                    isFollowWaypoints = false;
                }
            });

    // Patrol mode
    patrolCheckBox = new QCheckBox("Patrol");  ///< Сlosed route of waypoints
    commandsLayout->addWidget(patrolCheckBox);
    connect(patrolCheckBox, &QCheckBox::toggled, this, [this](bool checked) {
        isPatrolMode = checked;
        ++draftRevision_;
    });

    sendGoalsButton = new QPushButton("Send goals", this);
    commandsLayout->addWidget(sendGoalsButton);
    connect(sendGoalsButton, &QPushButton::clicked, this, &NavDialog::sendGoals);

    statusTaskLabel = new QLabel("", this);
    commandsLayout->addWidget(statusTaskLabel);
    connect(timer, &QTimer::timeout, this, &NavDialog::updateStateFromStatus);

    commandsGroupBox->setLayout(commandsLayout);

    // Создаем вертикальный макет для правой части, в котором разместим оба group box
    QVBoxLayout *rightLayout = new QVBoxLayout;
    rightLayout->addWidget(zonesGroup);
    rightLayout->addWidget(waypointsGroupBox);
    rightLayout->addWidget(commandsGroupBox);

    // Чтобы добавить vertical layout в горизонтальный, создаем контейнерный виджет
    QWidget *rightWidget = new QWidget(this);
    rightWidget->setLayout(rightLayout);

    hLayout->addWidget(rightWidget, 1);  // список целей занимает 1/4

    // Инициализируем предыдущие данные как пустые
    previousData.clear();
    previousWidth = 0;
    previousHeight = 0;

    // Подключаем сигнал таймера к слоту обновления карты
    connect(timer, &QTimer::timeout, this, &NavDialog::onMapUpdated);

    // Запускаем таймер для проверки обновлений буферов
    startUpdates();
    lastUpdateTimer.start();

    refreshGoalList();
    updateStateFromGoals();
}

NavDialog::~NavDialog()
{
    delete ui;
}

void NavDialog::showEvent(QShowEvent *event)
{
    ++draftRevision_;
    QDialog::showEvent(event);
    startUpdates();
}

void NavDialog::hideEvent(QHideEvent *event)
{
    ++draftRevision_;
    QDialog::hideEvent(event);
    stopUpdates();
}

bool NavDialog::hasMapChanged() const
{
    if (!mapPtr)
        return false;

    // Проверяем изменения в размерах карты
    const auto &grid = mapPtr->map();
    if (grid.width() != previousWidth || grid.height() != previousHeight ||
        grid.resolution() != previousResolution ||
        grid.origin().position_x() != previousOriginX ||
        grid.origin().position_y() != previousOriginY) {
        return true;
    }

    // Проверяем изменения в данных карты
    const auto& currentData = mapPtr->map().data();
    if (currentData.size() != previousData.size()) {
        return true;
    }

    // Сравниваем данные карты
    return !std::equal(currentData.begin(), currentData.end(), previousData.begin());
}

bool NavDialog::hasPoseChanged()
{
    if (!mapPtr->has_robotpose()) {
        const bool hadPose = previousPose.has_value();
        previousPose.reset();
        return hadPose;
    }
    const auto &pose = mapPtr->robotpose();
    const bool changed = !previousPose ||
        previousPose->position_x() != pose.position_x() ||
        previousPose->position_y() != pose.position_y() ||
        poseToQuaternion(*previousPose) != poseToQuaternion(pose);
    if (changed) previousPose = pose;
    return changed;
}

PoseQuaternion NavDialog::poseToQuaternion(const map_service::Pose &pose) const
{
    return {pose.orientation_x(),
            pose.orientation_y(),
            pose.orientation_z(),
            pose.orientation_w()};
}

void NavDialog::removeSelectedGoal()
{
    removeGoalAt(goalListWidget->currentRow());
}

bool NavDialog::removeGoalAt(int row)
{
    if (row < 0 || !navigationGoalsList || static_cast<std::size_t>(row) >= navigationGoalsList->size())
        return false;
    navigationGoalsList->erase(navigationGoalsList->begin() + row);
    recordGoalsSnapshot();
    refreshGoalList();
    mapWidget->update();
    updateStateFromGoals();
    return true;
}

void NavDialog::clearGoals()
{
    navigationGoalsList->clear();
    recordGoalsSnapshot();
    refreshGoalList();
    mapWidget->update();
    updateStateFromGoals();
}

void NavDialog::sendGoals()
{
    std::scoped_lock lock(grpcMutex_);
    if (!sensors->has_robot_info() || !navCmdBuilder) {
        statusTaskLabel->setText(tr("Navigation unavailable: no active robot session"));
        return;
    }
    if (navTaskState == NavTaskState::Busy) {
        if (awaitingNavCancel) return;
        navCmdBuilder->buildCancelTask();
        awaitingNavCancel = true;
        statusTaskLabel->setText(tr("Waiting for cancellation result"));
    } else {
        if (navigationGoalsList->empty()) return;
        if (isFollowWaypoints) navCmdBuilder->buildFollowWaypoints(*navigationGoalsList);
        else navCmdBuilder->buildGoThroughPoses(*navigationGoalsList);
        statusTaskLabel->setText(tr("Waiting for navigation result"));
    }
    pendingNavId = controls->navcontrol().command_id();
    navReplySeen = false;
    navCommandSent.start();
    setTaskState(NavTaskState::Busy);
}

void NavDialog::undoGoals()
{
    if(navGoalsHistory && navGoalsHistory->undo()) {
        ++draftRevision_;
        refreshGoalList();
        mapWidget->update();
        updateStateFromGoals();
    }
}

void NavDialog::redoGoals()
{
    if(navGoalsHistory && navGoalsHistory->redo()) {
        ++draftRevision_;
        refreshGoalList();
        mapWidget->update();
        updateStateFromGoals();
    }
}

void NavDialog::recordGoalsSnapshot()
{
    ++draftRevision_;
    if(navGoalsHistory)
        navGoalsHistory->record();
}

QVector<QPointF> NavDialog::waypointsForPreview(int limit) const
{
    QVector<QPointF> snapshot;
    if (!navigationGoalsList || limit <= 0) return snapshot;
    const int count = int(std::min(navigationGoalsList->size(),std::size_t(limit)));
    snapshot.reserve(count);
    for (int i=0;i<count;++i)
        snapshot.push_back((*navigationGoalsList)[std::size_t(i)]);
    return snapshot;
}

QString NavDialog::draftEditRevision() const
{
    if (isVisible() || navTaskState != NavTaskState::Ready || !pendingNavId.empty() ||
        awaitingNavCancel || isPatrolMode || !navigationGoalsList || navigationGoalsList->empty())
        return {};
    if (!std::all_of(navigationGoalsList->begin(), navigationGoalsList->end(), [](const QPointF &point) {
        return std::isfinite(point.x()) && std::isfinite(point.y());
    })) return {};
    return QString::number(draftRevision_);
}

QString NavDialog::draftAppendRevision() const
{
    if (!navigationGoalsList || navigationGoalsList->size() >= 128) return {};
    if (!navigationGoalsList->empty()) return draftEditRevision();
    if (isVisible() || navTaskState != NavTaskState::Idle || !pendingNavId.empty() ||
        awaitingNavCancel || isPatrolMode) return {};
    return QString::number(draftRevision_);
}

bool NavDialog::appendDraftWaypoint(const QPointF &point, const QString &revision)
{
    if (revision.isEmpty() || revision != draftAppendRevision() ||
        !std::isfinite(point.x()) || !std::isfinite(point.y())) return false;
    navigationGoalsList->push_back(point);
    recordGoalsSnapshot();
    refreshGoalList();
    mapWidget->update();
    updateStateFromGoals();
    return true;
}

QString NavDialog::draftHistoryTarget(bool redo, QVector<QPointF> &points) const
{
    points.clear();
    if (isVisible() || !navigationGoalsList || navigationGoalsList->size()>128 || !navGoalsHistory ||
        navTaskState != (navigationGoalsList->empty() ? NavTaskState::Idle : NavTaskState::Ready) ||
        !pendingNavId.empty() || awaitingNavCancel || isPatrolMode)
        return {};
    const auto *target = navGoalsHistory->target(redo);
    if (!target || target->size()>128 || !std::all_of(target->begin(),target->end(),[](const QPointF &p) {
            return std::isfinite(p.x()) && std::isfinite(p.y());
        }))
        return {};
    points = QVector<QPointF>(target->begin(),target->end());
    return (redo ? QStringLiteral("r") : QStringLiteral("u")) + QString::number(draftRevision_);
}

bool NavDialog::applyDraftHistory(bool redo, const QString &revision)
{
    if (revision.isEmpty()) return false;
    QVector<QPointF> target;
    if (revision != draftHistoryTarget(redo,target)) return false;
    if (redo) redoGoals();
    else undoGoals();
    return true;
}

bool NavDialog::reorderDraftWaypoint(int ordinal, int direction, const QString &revision)
{
    if (revision.isEmpty() || revision != draftEditRevision() ||
        ordinal < 1 || (direction != -1 && direction != 1)) return false;
    const auto from = std::size_t(ordinal - 1);
    if (from >= navigationGoalsList->size() || (from == 0 && direction == -1)) return false;
    const auto to = direction == -1 ? from - 1 : from + 1;
    if (to >= navigationGoalsList->size()) return false;
    auto &goals = *navigationGoalsList;
    // Exact comparison keeps distinct (even very close) coordinates reorderable.
    if (goals[from].x() == goals[to].x() && goals[from].y() == goals[to].y()) return false;
    std::swap(goals[from], goals[to]);
    recordGoalsSnapshot();
    refreshGoalList();
    mapWidget->update();
    return true;
}

bool NavDialog::removeDraftWaypoint(int ordinal, const QString &revision)
{
    if (ordinal < 1 || revision.isEmpty() || revision != draftEditRevision()) return false;
    return removeGoalAt(ordinal - 1);
}

bool NavDialog::clearDraftWaypoints(const QString &revision)
{
    if (!navGoalsHistory || revision.isEmpty() || revision != draftEditRevision() ||
        navigationGoalsList->size() > 128) return false;
    clearGoals();
    return true;
}

bool NavDialog::editDraftWaypoint(int ordinal, const QPointF &point, const QString &revision)
{
    if (ordinal < 1 || revision.isEmpty() || revision != draftEditRevision() ||
        !std::isfinite(point.x()) || !std::isfinite(point.y())) return false;
    const auto index = std::size_t(ordinal - 1);
    if (index >= navigationGoalsList->size()) return false;
    auto &old = (*navigationGoalsList)[index];
    if (old.x() == point.x() && old.y() == point.y()) return false;
    old = point;
    recordGoalsSnapshot();
    refreshGoalList();
    mapWidget->update();
    return true;
}

void NavDialog::refreshGoalList()
{
    if(!goalListWidget)
        return;

    goalListWidget->clear();

    if(!navigationGoalsList)
        return;

    int index = 1;
    for (const QPointF &point : *navigationGoalsList) {
        goalListWidget->addItem(QString("%1: X=%2 Y=%3")
                                .arg(index++)
                                .arg(point.x(), 0, 'f', 3)
                                .arg(point.y(), 0, 'f', 3));
    }
}

void NavDialog::updateStateFromGoals()
{
    if(navTaskState == NavTaskState::Busy)
        return;

    if(!navigationGoalsList || navigationGoalsList->empty()) {
        setTaskState(NavTaskState::Idle);
    } else {
        setTaskState(NavTaskState::Ready);
    }
}

NavDialog::NavReply NavDialog::readNavReplyLocked() const
{
    if (!sensors->has_robot_info() || controls->navcontrol().command_id() != pendingNavId)
        return {NavReplyPhase::SessionLost, {}};

    const auto &reply = sensors->navcontrolstatus();
    if (reply.command_id() != pendingNavId) {
        if (!navReplySeen && navCommandSent.isValid() && navCommandSent.elapsed() >= kNavReplyTimeoutMs)
            return {NavReplyPhase::NoReply, {}};
        return {NavReplyPhase::Missing, {}};
    }
    switch (reply.status()) {
    case Navigation::IN_PROGRESS:
        if (!awaitingNavCancel && reply.has_response() && reply.response().has_follow_waypoints_feedback())
            return {NavReplyPhase::InProgress,
                    quint64(reply.response().follow_waypoints_feedback().current_waypoint()) + 1};
        return {NavReplyPhase::InProgress, {}};
    case Navigation::SUCCESS: return {NavReplyPhase::Succeeded, {}};
    case Navigation::CANCELED: return {NavReplyPhase::Canceled, {}};
    default: return {NavReplyPhase::Failed, {}, QString::fromStdString(reply.detail())};
    }
}

QString NavDialog::describeNavReply(const NavReply &reply) const
{
    switch (reply.phase) {
    case NavReplyPhase::Missing:
        return awaitingNavCancel ? tr("Waiting for cancellation result")
                                 : tr("Waiting for navigation result");
    case NavReplyPhase::NoReply:
        return tr("Navigation not accepted: the robot did not answer "
                  "(rc_agent without navigation support or not allowed without TLS)");
    case NavReplyPhase::SessionLost:
        return tr("Connection lost; navigation result unavailable");
    case NavReplyPhase::InProgress:
        if (awaitingNavCancel) return tr("Waiting for cancellation result");
        if (reply.waypoint) return tr("Navigating to waypoint %1").arg(*reply.waypoint);
        return tr("Robot reports navigation in progress");
    case NavReplyPhase::Succeeded:
        return awaitingNavCancel ? tr("Navigation completed; cancellation not confirmed")
                                 : tr("Navigation completed");
    case NavReplyPhase::Canceled:
        return tr("Navigation canceled");
    case NavReplyPhase::Failed:
        if (!reply.detail.isEmpty()) return tr("Navigation failed: %1").arg(reply.detail);
        return awaitingNavCancel ? tr("Cancellation result: failure") : tr("Navigation failed");
    }
    return {};
}

QString NavDialog::navigationStatusForPreview() const
{
    // No timer, command acknowledgement or patrol side effects from Qt Quick.
    if (pendingNavId.empty()) {
        if (!lastNavOutcome.isEmpty()) return tr("Last command: %1").arg(lastNavOutcome);
        return tr("No navigation command from this workstation");
    }
    const auto reply = [this]() {
        std::scoped_lock lock(grpcMutex_);
        return readNavReplyLocked();
    }();
    return describeNavReply(reply);
}

void NavDialog::updateStateFromStatus()
{
    if (pendingNavId.empty()) return;

    NavReply reply;
    {
        std::scoped_lock lock(grpcMutex_);
        reply = readNavReplyLocked();
        if (reply.phase == NavReplyPhase::Missing) return;
        if (reply.phase == NavReplyPhase::InProgress) navReplySeen = true;
        if (reply.phase != NavReplyPhase::InProgress && reply.phase != NavReplyPhase::SessionLost)
            controls->clear_navcontrol();
    }

    if (reply.phase == NavReplyPhase::InProgress) {
        if (reply.waypoint) statusTaskLabel->setText(describeNavReply(reply));
        return;
    }

    const bool patrolAgain = reply.phase == NavReplyPhase::Succeeded &&
                             isPatrolMode && !awaitingNavCancel;
    lastNavOutcome = describeNavReply(reply);
    pendingNavId.clear();
    awaitingNavCancel = false;
    setTaskState(navigationGoalsList->empty() ? NavTaskState::Idle : NavTaskState::Ready);
    statusTaskLabel->setText(lastNavOutcome);
    if (patrolAgain) sendGoals();
}

void NavDialog::setTaskState(NavTaskState state)
{
    if (navTaskState != state) ++draftRevision_;
    navTaskState = state;
    if(sendGoalsButton) {
        switch (state) {
        case NavTaskState::Busy:
            sendGoalsButton->setText(tr("Stop"));
            sendGoalsButton->setEnabled(true);
            break;
        case NavTaskState::Ready:
            sendGoalsButton->setText(tr("Send goals"));
            sendGoalsButton->setEnabled(true);
            break;
        case NavTaskState::Idle:
        default:
            sendGoalsButton->setText(tr("Send goals"));
            sendGoalsButton->setEnabled(false);
            break;
        }
    }
}

void NavDialog::onMapUpdated()
{
    if (!isVisible()) {
        return;
    }
    if (lastUpdateTimer.isValid() && lastUpdateTimer.elapsed() < 100) {
        return;
    }
    lastUpdateTimer.restart();

    std::vector<int8_t> dataCopy;
    int width = 0;
    int height = 0;
    double resolution = 0.0;
    double originX = 0.0;
    double originY = 0.0;
    double robotX = 0.0;
    double robotY = 0.0;
    PoseQuaternion robotQuat {};
    bool mapChanged = false;
    bool poseChanged = false;
    bool hasPose = false;
    bool zonesChanged = false;
    std::vector<MapWidget::ZoneOverlay> zonesCopy;

    {
        std::scoped_lock lock(mapMutex_);

        if (!mapPtr) {
            navContainer->setEnabled(false);
            return;
        }
        navContainer->setEnabled(!mapPtr->map().data().empty());

        mapChanged = hasMapChanged();
        poseChanged = hasPoseChanged();
        auto zoneSnapshot = mapPtr->zone_map().SerializeAsString();
        zonesChanged = zoneSnapshot != previousZoneSnapshot;
        if (!mapChanged && !poseChanged && !zonesChanged) {
            return;
        }

        if (mapChanged) {
            dataCopy.assign(mapPtr->map().data().begin(), mapPtr->map().data().end());
            width = mapPtr->map().width();
            height = mapPtr->map().height();

            resolution = mapPtr->map().resolution();

            originX = mapPtr->map().origin().position_x();
            originY = mapPtr->map().origin().position_y();

            // Обновляем предыдущие данные
            previousData = dataCopy;
            previousWidth = width;
            previousHeight = height;
            previousResolution = resolution;
            previousOriginX = originX;
            previousOriginY = originY;
        }

        hasPose = mapPtr->has_robotpose();
        if (poseChanged && hasPose) {
            robotX = mapPtr->robotpose().position_x();
            robotY = mapPtr->robotpose().position_y();
            robotQuat = poseToQuaternion(mapPtr->robotpose());
        }

        if (zonesChanged) {
            const auto &zone_map = mapPtr->zone_map();
            zonesCopy.clear();
            zonesCopy.reserve(static_cast<std::size_t>(zone_map.zones_size()));
            for (const auto &zone : zone_map.zones()) {
                MapWidget::ZoneOverlay overlay;
                overlay.id = zone.id();
                overlay.typeId = zone.type_id();
                overlay.name = QString::fromStdString(zone.name()).simplified();
                const auto displayChannel = [](std::uint32_t channel) {
                    return static_cast<int>(std::min(channel, std::uint32_t{255}));
                };
                overlay.color = QColor(displayChannel(zone.color().r()),
                                       displayChannel(zone.color().g()),
                                       displayChannel(zone.color().b()));
                overlay.contour = zoneGeometry(zone.chain_code());
                if (zone.has_centroid() && std::isfinite(zone.centroid().x()) &&
                    std::isfinite(zone.centroid().y())) {
                    overlay.centroid = QPointF(zone.centroid().x(), zone.centroid().y());
                }
                overlay.passages.reserve(zone.passages_size());
                for (const auto &passage : zone.passages()) {
                    auto geometry = zoneGeometry(passage.chain_code());
                    if (!geometry.isEmpty()) {
                        overlay.passages.push_back({passage.to_id(), std::move(geometry)});
                    }
                }
                zonesCopy.push_back(std::move(overlay));
            }
            previousZoneSnapshot = std::move(zoneSnapshot);
        }
    }

    if (mapChanged) {
        // Обновляем данные в MapWidget
        mapWidget->setMapData(dataCopy, width, height, resolution, originX, originY);
    }

    if (poseChanged) {
        // Обновляем позицию робота в MapWidget
        if (hasPose) mapWidget->setRobotPose(robotX, robotY, robotQuat);
        else mapWidget->clearRobotPose();
    }

    if (zonesChanged) {
        mapWidget->setZones(zonesCopy);
    }

    mapWidget->update();
}

void NavDialog::startUpdates()
{
    if(timer && !timer->isActive())
        timer->start(42);
}

void NavDialog::stopUpdates()
{
    if(timer && timer->isActive())
        timer->stop();
}
