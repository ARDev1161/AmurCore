#ifndef JOYSTICKDIALOG_H
#define JOYSTICKDIALOG_H

#include <QDialog>
#include <QVector>
#include "getstatebyjoy.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QTabWidget;
class QTimer;
class QShowEvent;
class AxisCurveWidget;

class JoystickDialog : public QDialog
{
    Q_OBJECT

public:
    explicit JoystickDialog(const std::shared_ptr<JoyState> state, QWidget *parent = nullptr);
    ~JoystickDialog() override = default;

public slots:
    void accept() override;
    void reject() override;

protected:
    void showEvent(QShowEvent *event) override;

private slots:
    void connectToJoystick();
    void disconnectFromJoystick();
    void scanJoystickDevice();
    void refreshDeviceList();
    void updatePreview();
    void selectRateAxis(int index);
    void storeRates();

private:
    void buildUi();
    QWidget *buildRobotControlTab();
    void loadDeadmanEditors();
    void storeDeadman();
    void updateDeadmanPreview();
    void loadMotionEditors();
    void storeMotion();
    void updateMotionPreview();
    void setDialog();
    bool loadJoy(int id);
    void buildAxisRows();
    void updateRatesLegend();
    void loadProfile();
    void refreshProfileList();
    void updateProfileStatus();
    void commitEditors();
    bool hasUnsavedChanges() const;
    bool confirmDiscard();
    void selectProfile(int index);
    void saveProfile(bool asNew);
    void deleteProfile();
    void importProfile();
    void exportProfile();
    void setDefaultProfile();
    void showProfileError(const QString &error);

    std::shared_ptr<JoyState> joyState;
    VJoystickAdapter *joyAdapter = nullptr;
    QVector<joystick::AxisResponse> draft;
    joystick::ProfileStore profileStore;
    joystick::DeviceIdentity deviceIdentity;
    QVector<joystick::Profile> catalog;
    QString selectedProfileId;
    QString defaultProfileId;
    QVector<joystick::AxisResponse> savedResponses;
    joystick::DeadmanBinding draftDeadman;
    joystick::DeadmanBinding savedDeadman;
    joystick::MotionMapping draftMotion;
    joystick::MotionMapping savedMotion;

    QComboBox *deviceCombo = nullptr;
    QPushButton *connectButton = nullptr;
    QPushButton *disconnectButton = nullptr;
    QPushButton *rescanButton = nullptr;
    QLabel *deviceInfo = nullptr;
    QComboBox *profileCombo = nullptr;
    QPushButton *saveButton = nullptr;
    QPushButton *saveAsButton = nullptr;
    QPushButton *deleteButton = nullptr;
    QPushButton *exportButton = nullptr;
    QPushButton *defaultButton = nullptr;
    QLabel *buttonsInfo = nullptr;
    QTableWidget *axesTable = nullptr;
    QComboBox *rateAxis = nullptr;
    QSpinBox *centerRate = nullptr;
    QSpinBox *maxRate = nullptr;
    QSpinBox *expo = nullptr;
    AxisCurveWidget *curve = nullptr;
    QLabel *ratesLegend = nullptr;
    QTabWidget *tabs = nullptr;
    QComboBox *deadmanMode = nullptr;
    QLabel *deadmanIndexLabel = nullptr;
    QSpinBox *deadmanIndex = nullptr;
    QSpinBox *deadmanMin = nullptr;
    QSpinBox *deadmanMax = nullptr;
    QPushButton *deadmanCapture = nullptr;
    QLabel *deadmanRangeLabel = nullptr;
    QWidget *deadmanRangeBox = nullptr;
    QLabel *deadmanHint = nullptr;
    QLabel *deadmanStatus = nullptr;
    QCheckBox *motionCustom = nullptr;
    QPushButton *motionReset = nullptr;
    QTableWidget *motionTable = nullptr;
    QLabel *motionHint = nullptr;
    QTimer *previewTimer = nullptr;
};

#endif
