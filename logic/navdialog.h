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
    Ui::NavDialog *ui;
    QWidget *navContainer; ///< Главный контейнер всего интерфейса
    std::shared_ptr<MapWidget> mapWidget;
    QTimer *timer; ///< Таймер для периодической проверки обновлений

    std::string pendingRename_;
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

    // Предыдущие данные карты для проверки изменений
    std::vector<int8_t> previousData;
    int previousWidth;
    int previousHeight;
    double previousResolution{0.0};
    double previousOriginX{0.0};
    double previousOriginY{0.0};
    std::string previousZoneSnapshot;
    std::string previousPathSnapshot;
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
    NavTaskState navTaskState {NavTaskState::Idle};
};

#endif // NAVDIALOG_H
