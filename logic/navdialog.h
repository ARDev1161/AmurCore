#ifndef NAVDIALOG_H
#define NAVDIALOG_H

#include <string>

#include <QButtonGroup>
#include <QCheckBox>
#include <QDialog>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QRadioButton>
#include <QElapsedTimer>
#include <QShowEvent>
#include <QHideEvent>
#include <QTimer>
#include <QVBoxLayout>
#include <QVector>
#include <cstdint>
#include "mapwidget.h"
#include "network/networkcontroller.h"
#include "network/protobuf/robot.pb.h"
#include <memory>
#include <optional>
#include <vector>

using namespace Robot;

namespace Ui {
    class NavDialog;
}

class NavCommandBuilder;
class NavGoalsHistory;

class NavDialog : public QDialog
{
    Q_OBJECT

    enum class NavTaskState
    {
        Idle,
        Ready,
        Busy
    };

public:
    explicit NavDialog(std::shared_ptr<Controls> controlsPtr,
                       std::shared_ptr<Sensors> sensorsPtr,
                       std::shared_ptr<map_service::GetMapResponse> mapPtr,
                       std::mutex &grpcMutex,
                       std::mutex &mapMutex,
                       QWidget *parent = nullptr);
    ~NavDialog();
    /** Copy the prefix of the existing local route draft on the GUI thread. */
    QVector<QPointF> waypointsForPreview(int limit) const;
    /** Opaque GUI-thread revision for editing the local draft, or empty when locked. */
    QString draftEditRevision() const;
    /** Local append is allowed when the existing draft is empty and idle. */
    QString draftAppendRevision() const;
    bool appendDraftWaypoint(const QPointF &point, const QString &revision);
    /** Snapshot the adjacent entry (possibly empty) and return a local, direction-bound revision. */
    QString draftHistoryTarget(bool redo, QVector<QPointF> &points) const;
    bool applyDraftHistory(bool redo, const QString &revision);
    /** Swap a one-based draft ordinal with its neighbour, never touching the active command. */
    bool reorderDraftWaypoint(int ordinal, int direction, const QString &revision);
    /** Remove a one-based local draft ordinal, never touching the active command. */
    bool removeDraftWaypoint(int ordinal, const QString &revision);
    /** Clear one visible local draft as one undoable edit without sending a command. */
    bool clearDraftWaypoints(const QString &revision);
    /** Edit one local map-frame point through the existing Widgets undo history. */
    bool editDraftWaypoint(int ordinal, const QPointF &point, const QString &revision);
    /** Display status for this workstation's navigation command; does not consume the reply. */
    QString navigationStatusForPreview() const;

signals:
    void mouseMoved(double x, double y);

private slots:
    /**
     * @brief Слот для обновления отображаемой карты.
     */
    void onMapUpdated();
    void clearGoals();
    void removeSelectedGoal();
    void sendGoals();
    void undoGoals();
    void redoGoals();

protected:
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    bool removeGoalAt(int row);
    Ui::NavDialog *ui;
    QWidget *navContainer; ///< Главный контейнер всего интерфейса
    std::shared_ptr<MapWidget> mapWidget;
    QTimer *timer; ///< Таймер для периодической проверки обновлений

    std::shared_ptr<Controls> controls;
    std::shared_ptr<Sensors> sensors;
    std::shared_ptr<map_service::GetMapResponse> mapPtr;
    std::mutex &grpcMutex_;
    std::mutex &mapMutex_;
    std::unique_ptr<NavCommandBuilder> navCmdBuilder;
    std::unique_ptr<NavGoalsHistory> navGoalsHistory;

    bool isFollowWaypoints {true};
    bool isPatrolMode {false};
    QGroupBox *waypointsGroupBox;
    QGroupBox *commandsGroupBox;
    QListWidget *goalListWidget;
    QCheckBox *patrolCheckBox {nullptr};
    QPushButton *sendGoalsButton {nullptr};
    QLabel *statusTaskLabel {nullptr};
    std::string pendingNavId;
    bool awaitingNavCancel {false};
    // The robot answers every command with its id. Without any answer within
    // kNavReplyTimeoutMs the command was not accepted (e.g. older agent
    // without TLS): report it instead of waiting forever.
    static constexpr qint64 kNavReplyTimeoutMs = 5000;
    QElapsedTimer navCommandSent;
    bool navReplySeen {false};
    QString lastNavOutcome;
    enum class NavReplyPhase { Missing, NoReply, SessionLost, InProgress, Succeeded, Failed, Canceled };
    struct NavReply {
        NavReplyPhase phase;
        std::optional<quint64> waypoint;
        QString detail{};
    };
    NavReply readNavReplyLocked() const;
    QString describeNavReply(const NavReply &reply) const;

    // Предыдущие данные карты для проверки изменений
    std::vector<int8_t> previousData;
    int previousWidth;
    int previousHeight;
    double previousResolution{0.0};
    double previousOriginX{0.0};
    double previousOriginY{0.0};
    std::string previousZoneSnapshot;
    QElapsedTimer lastUpdateTimer;

    /**
     * @brief Проверяет, изменились ли данные карты.
     * @return true, если карта изменилась; иначе false.
     */
    bool hasMapChanged() const;
    /**
     * @brief Проверяет, изменились ли данные положения робота.
     * @return true, если положение изменилось; иначе false.
     */
    std::optional<map_service::Pose> previousPose;
    bool hasPoseChanged();

    PoseQuaternion poseToQuaternion(const map_service::Pose &pose) const;

    void refreshGoalList();
    void recordGoalsSnapshot();
    void updateStateFromGoals();
    void updateStateFromStatus();
    void setTaskState(NavTaskState state);
    void startUpdates();
    void stopUpdates();

    std::shared_ptr<std::vector<QPointF>> navigationGoalsList;
    quint64 draftRevision_{0};
    NavTaskState navTaskState {NavTaskState::Idle};
};

#endif // NAVDIALOG_H
