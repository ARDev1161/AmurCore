#include "camsettingsholder.h"

CamSettingsHolder::CamSettingsHolder()
{
    ready = false;
}

// remove distortion in the image (after calibration)
Mat CamSettingsHolder::remap(const Mat &image)
{
    std::lock_guard<std::mutex> lock(mu_);
    Mat undistorted;
    if (ready){
        if (mustInitUndistort) { // called once per calibration
            initUndistortRectifyMap(
                            cameraMatrix,  // computed camera matrix
                            distCoeffs, // computed distortion matrix
                            Mat(), // optional rectification (none)
                            Mat(), // camera matrix to generate undistorted
                            imageSize,  // size of undistorted
                            CV_32FC1,      // type of output map
                            map1, map2);   // the x and y mapping functions
            mustInitUndistort = false;
        }

    // apply mapping functions
    cv::remap(image, undistorted, map1, map2, INTER_LINEAR); // interpolation type
    }

    return undistorted;
}

vector<vector<Point3f> > CamSettingsHolder::getObjectPoints() const
{
    std::lock_guard<std::mutex> lock(mu_);
    return objectPoints;
}

void CamSettingsHolder::setObjectPoints(const vector<vector<Point3f> > &value)
{
    std::lock_guard<std::mutex> lock(mu_);
    objectPoints = value;
}

vector<vector<Point2f> > CamSettingsHolder::getImagePoints() const
{
    std::lock_guard<std::mutex> lock(mu_);
    return imagePoints;
}

void CamSettingsHolder::setImagePoints(const vector<vector<Point2f> > &value)
{
    std::lock_guard<std::mutex> lock(mu_);
    imagePoints = value;
}

vector<Mat> CamSettingsHolder::getRvecs() const
{
    std::lock_guard<std::mutex> lock(mu_);
    return rvecs;
}

void CamSettingsHolder::setRvecs(const vector<Mat> &value)
{
    std::lock_guard<std::mutex> lock(mu_);
    rvecs = value;
}

vector<Mat> CamSettingsHolder::getTvecs() const
{
    std::lock_guard<std::mutex> lock(mu_);
    return tvecs;
}

void CamSettingsHolder::setTvecs(const vector<Mat> &value)
{
    std::lock_guard<std::mutex> lock(mu_);
    tvecs = value;
}

int CamSettingsHolder::getFlag() const
{
    std::lock_guard<std::mutex> lock(mu_);
    return flag;
}

void CamSettingsHolder::setFlag(int value)
{
    std::lock_guard<std::mutex> lock(mu_);
    flag = value;
}

Size CamSettingsHolder::getImageSize() const
{
    std::lock_guard<std::mutex> lock(mu_);
    return imageSize;
}

void CamSettingsHolder::setImageSize(const Size &value)
{
    std::lock_guard<std::mutex> lock(mu_);
    mustInitUndistort = true;
    imageSize = value;
}

Mat CamSettingsHolder::getCameraMatrix() const
{
    std::lock_guard<std::mutex> lock(mu_);
    return cameraMatrix;
}

void CamSettingsHolder::setCameraMatrix(const Mat &value)
{
    std::lock_guard<std::mutex> lock(mu_);
    mustInitUndistort = true;
    cameraMatrix = value;
}

Mat CamSettingsHolder::getDistCoeffs() const
{
    std::lock_guard<std::mutex> lock(mu_);
    return distCoeffs;
}

void CamSettingsHolder::setDistCoeffs(const Mat &value)
{
    std::lock_guard<std::mutex> lock(mu_);
    mustInitUndistort = true;
    distCoeffs = value;
}

bool CamSettingsHolder::getReady() const
{
    std::lock_guard<std::mutex> lock(mu_);
    return ready;
}

void CamSettingsHolder::setReady(bool value)
{
    std::lock_guard<std::mutex> lock(mu_);
    if (value && !ready) mustInitUndistort = true;
    ready = value;
}
