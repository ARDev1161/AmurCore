#include "calibratorworker.h"

CalibratorWorker::CalibratorWorker(std::shared_ptr<CamSettingsHolder> holder)
    : camHolder(std::move(holder))
{
}

CalibratorWorker::~CalibratorWorker() = default;

void CalibratorWorker::process()
{
    if (camHolder != nullptr){
        if(!camHolder->getImagePoints().empty())
            calibrateCamera(camHolder->getObjectPoints(),   // the 3D points
                            camHolder->getImagePoints(),    // the image points
                            camHolder->getImageSize(),      // image size
                            cameraMatrix,                 // output camera matrix
                            distCoeffs,                   // output distortion matrix
                            rvecs, tvecs,                   // Ts, Rs
                            camHolder->getFlag());          // set options

        camHolder->setCameraMatrix(cameraMatrix);
        camHolder->setDistCoeffs(distCoeffs);
        camHolder->setRvecs(rvecs);
        camHolder->setTvecs(tvecs);

        if (!camHolder->getCameraMatrix().empty())
            camHolder->setReady(true);
    }
    // Ends the thread and deletes this worker and the thread (deleteLater).
    emit finished();
}

void CalibratorWorker::stop()
{

}
