#ifndef CALIBRATORWORKER_H
#define CALIBRATORWORKER_H

#include <QObject>
#include <memory>
#include "camsettingsholder.h"

class CalibratorWorker : public QObject
{
    Q_OBJECT

    std::shared_ptr<CamSettingsHolder> camHolder; // shared: may outlive the UI

    Mat distCoeffs;
    Mat cameraMatrix;

    vector<Mat> rvecs;
    vector<Mat> tvecs;

public:
    explicit CalibratorWorker(std::shared_ptr<CamSettingsHolder> holder);
    ~CalibratorWorker();

public slots:
    void process();
    void stop();

signals:
    void finished();
};

#endif // CALIBRATORWORKER_H
