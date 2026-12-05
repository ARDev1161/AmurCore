#include "joystickdialog.h"
#include "ui_joystickdialog.h"
#include <QShowEvent>
#include <QSignalBlocker>

JoystickDialog::JoystickDialog(const std::shared_ptr<JoyState> state, QWidget *parent) :
    QDialog(parent),
    ui(new Ui::JoystickDialog),
    joyState(state)
{
    ui->setupUi(this);

    initFields();
    connMenu();
    scanJoystickDevice();
    setDialog();

    setFixedSize(590, 365);
}

JoystickDialog::~JoystickDialog()
{
    delete joyAdapter;
    delete ui;
}

void JoystickDialog::initFields()
{
    joyAdapter = new VJoystickAdapter(this);
    buttonVector = QVector<bool>(MAX_JOYSTICK_BUTTONS);
    buttonVector.fill(false);

    ui->joystickStateBox->setDisabled(true);
    ui->joystickInformationBox->setDisabled(true);
    ui->disconnectPushButton->setDisabled(true);
}

void JoystickDialog::connMenu()
{
    connect(ui->connectPushButton, &QPushButton::clicked, this, &JoystickDialog::connectToJoystick);
    connect(ui->disconnectPushButton, &QPushButton::clicked, this, &JoystickDialog::disconnectFromJoystick);
    connect(ui->rescanPushButton, &QPushButton::clicked, this, &JoystickDialog::scanJoystickDevice);
    connect(joyAdapter, &VJoystickAdapter::devicesChanged, this, &JoystickDialog::refreshDeviceList);
    connect(joyAdapter, &VJoystickAdapter::disconnected, this, &JoystickDialog::disconnectFromJoystick);
    connect(joyAdapter, &VJoystickAdapter::sigButtonChanged, this, &JoystickDialog::buttonSetup);
    connect(joyAdapter, &VJoystickAdapter::sigAxisChanged, this, &JoystickDialog::axisSetup);
    connect(joyAdapter, &VJoystickAdapter::sigHatChanged, this, &JoystickDialog::hatSetup);
    connect(joyAdapter, &VJoystickAdapter::sigBallChanged, this, &JoystickDialog::ballSetup);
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
    auto *combo = ui->joystickComboBox;
    const int selected = joyAdapter->isConnected() ? joyAdapter->getJoystickId()
        : (combo->currentIndex() >= 0 ? combo->currentData().toInt() : -1);
    const QSignalBlocker blocker(combo);
    combo->clear();
    for (const auto &device : VJoystickAdapter::availableDevices())
        combo->addItem(device.name, int(device.id));
    const int index = combo->findData(selected);
    if (index >= 0) combo->setCurrentIndex(index);
    ui->connectPushButton->setEnabled(!joyAdapter->isConnected() && combo->count() > 0);
}

void JoystickDialog::setDialog()
{
    const bool connected = joyAdapter->isConnected();
    ui->joystickStateBox->setEnabled(connected);
    ui->joystickInformationBox->setEnabled(connected);
    ui->connectPushButton->setEnabled(!connected && ui->joystickComboBox->count() > 0);
    ui->disconnectPushButton->setEnabled(connected);
    ui->joystickComboBox->setEnabled(!connected);
    ui->rescanPushButton->setEnabled(true);

    if (!connected) {
        buttonVector.fill(false);
        setDefaultText();
        return;
    }

    ui->joystickNameLabel->setText(joyAdapter->getJoystickName());
    ui->joystickIdLabel->setText(QString::number(joyAdapter->getJoystickId()));
    ui->joystickAxisLabel->setText(QString::number(joyAdapter->getJoystickNumAxes()));
    ui->joystickHatsLabel->setText(QString::number(joyAdapter->getJoystickNumHats()));
    ui->joystickBallsLabel->setText(QString::number(joyAdapter->getJoystickNumBalls()));
    ui->joystickButtonsLabel->setText(QString::number(joyAdapter->getJoystickNumButtons()));
    ui->joystickComboBox->setCurrentIndex(ui->joystickComboBox->findData(joyAdapter->getJoystickId()));
    for (int i = 0; i < 6; ++i) axisSetup(i, joyAdapter->axis(i));
    for (int i = 0; i < buttonVector.size(); ++i) buttonSetup(i, joyAdapter->button(i));
}

void JoystickDialog::setDefaultText()
{
    ui->joystickNameLabel->setText("Not connected");
    ui->joystickIdLabel->setText(tr("-1"));
    ui->joystickAxisLabel->setText(tr("-1"));
    ui->joystickHatsLabel->setText(tr("-1"));
    ui->joystickBallsLabel->setText(tr("-1"));
    ui->joystickButtonsLabel->setText(tr("-1"));

    ui->joystickXaxisLabel->setText(tr("0"));
    ui->joystickYaxisLabel->setText(tr("0"));
    ui->joystickXrotationLabel->setText(tr("0"));
    ui->joystickYrotationLabel->setText(tr("0"));
    ui->joystickZLTaxisLabel->setText(tr("0"));
    ui->joystickZRTaxisLabel->setText(tr("0"));
    ui->joystickButtonsTestLabel->setText(tr(""));
    ui->joystickPOV0Label->setText(tr("0"));
}

int JoystickDialog::loadJoy(int joyId)
{
    return joyAdapter->open(joyId) ? 0 : -1;
}

int JoystickDialog::connectToJoystick()
{
    if (ui->joystickComboBox->currentIndex() < 0) return -1;
    const int code = loadJoy(ui->joystickComboBox->currentData().toInt());
    setDialog();
    return code;
}

void JoystickDialog::disconnectFromJoystick()
{
    joyAdapter->close();
    setDialog();
    refreshDeviceList();
}

void JoystickDialog::on_JoystickDialog_accepted()
{
    {
        std::lock_guard<std::mutex> lock(*joyState->mutex);
        joyState->joyId = joyAdapter->isConnected() ? joyAdapter->getJoystickId() : -1;
        ++joyState->generation;
        joyState->connected = false;
        joyState->sample_time = {};
    }
    disconnectFromJoystick();
}

void JoystickDialog::on_JoystickDialog_rejected()
{
    disconnectFromJoystick();
}

void JoystickDialog::axisSetup(int id, int state)
{
    switch(id)
    {
    case 0:
        ui->joystickXaxisLabel->setText(tr("%1").arg(state));
        break;
    case 1:
        ui->joystickYaxisLabel->setText(tr("%1").arg(-1*state));
        break;
    case 2:
        ui->joystickZLTaxisLabel->setText(tr("%1").arg(state));
        break;
    case 3:
        ui->joystickXrotationLabel->setText(tr("%1").arg(state));
        break;
    case 4:
        ui->joystickYrotationLabel->setText(tr("%1").arg(-1*state));
        break;
    case 5:
        ui->joystickZRTaxisLabel->setText(tr("%1").arg(state));
        break;
    }
}

void JoystickDialog::hatSetup(int id, int state)
{
    Q_UNUSED(id)

    ui->joystickPOV0Label->setText(tr("%1").arg(state));
}

void JoystickDialog::buttonSetup(int id, bool state)
{
    if (id < 0 || id >= buttonVector.size()) return;
    buttonVector[id] = state;

    QString buttonTest = "";
    for(int i = 0; i < MAX_JOYSTICK_BUTTONS; ++i)
    {
        if(buttonVector[i] == true)
        {
            if(i < 10)
                buttonTest += tr("0%1  ").arg(i);
            else
                buttonTest += tr("%1").arg(i);
        }
    }
    ui->joystickButtonsTestLabel->setText(buttonTest);
}

void JoystickDialog::ballSetup(int id, int stateX, int stateY)
{
    Q_UNUSED(id)
    Q_UNUSED(stateX)
    Q_UNUSED(stateY)
}
