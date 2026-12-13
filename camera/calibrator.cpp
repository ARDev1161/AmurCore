#include "calibrator.h"

Calibrator::Calibrator(std::shared_ptr<CamSettingsHolder> holder, QObject *parent)
    : QObject(parent), camHolder(std::move(holder))
{
}

Calibrator::~Calibrator()
{
    // A running worker keeps its own reference to the holder and deletes
    // itself and its thread when calibrateCamera returns.
    stopThreads();
}

void Calibrator::addThread()
{
    CalibratorWorker* calibWorker = new CalibratorWorker(camHolder);
    QThread* calibThread = new QThread;
    calibWorker->moveToThread(calibThread);

    connect(calibThread, SIGNAL(started()), calibWorker, SLOT(process()));
    connect(calibWorker, SIGNAL(finished()), calibThread, SLOT(quit()));
    connect(this, SIGNAL(stopAll()), calibWorker, SLOT(stop()));
    connect(calibWorker, SIGNAL(finished()), calibWorker, SLOT(deleteLater()));
    connect(calibThread, SIGNAL(finished()), calibThread, SLOT(deleteLater()));

    calibThread->start();
}

void Calibrator::stopThreads()
{
    emit  stopAll();
}
