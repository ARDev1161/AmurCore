#ifndef CALIBRATOR_H
#define CALIBRATOR_H

#include <QObject>
#include <QThread>
#include <memory>
#include "calibratorworker.h"

class Calibrator : public QObject
{
    Q_OBJECT

    std::shared_ptr<CamSettingsHolder> camHolder;

public:
    explicit Calibrator(std::shared_ptr<CamSettingsHolder> holder, QObject *parent = nullptr);
    ~Calibrator();

    void addThread();
    void stopThreads();

signals:
    void stopAll(); //остановка всех потоков

};

#endif // CALIBRATOR_H
