#ifndef LOGIC_H
#define LOGIC_H

#include "opencv2/opencv.hpp"
#include "movements.h"
#include <memory>

using namespace Robot;

using namespace cv;
class Logic
{
    Mat srcStorage_;          // used until setSrcMat() points elsewhere
    Mat outStorage_;
    Mat *srcMat = &srcStorage_; // not owned
    Mat *outMat = &outStorage_; // not owned

    std::shared_ptr<JoyState> joyState;
    std::unique_ptr<ManualControl> move;

    std::shared_ptr<Controls> controls;
    std::shared_ptr<Sensors> sensors;
    std::mutex &grpcMutex_;
    TeleopIntent &intent_;
    int deadmanButton_;

    void initLogic();
public:
    Logic(std::shared_ptr<JoyState> joyState,
          std::shared_ptr<Controls> controls,
          std::shared_ptr<Sensors> sensors,
          std::mutex &grpcMutex, TeleopIntent &intent, int deadmanButton);

    void process();

    Mat getOutMat() const;
    void setOutMat(Mat &value);

    void setSrcMat(Mat *const value);
};

#endif // LOGIC_H
