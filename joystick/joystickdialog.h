#ifndef JOYSTICKDIALOG_H
#define JOYSTICKDIALOG_H

#include <QDialog>
#include <QVector>
#include "getstatebyjoy.h"

class QComboBox;
class QLabel;
class QPushButton;
class QSpinBox;
class QTableWidget;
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
    QTimer *previewTimer = nullptr;
};

#endif
