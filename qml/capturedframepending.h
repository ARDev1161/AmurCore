#pragma once

#include <utility>

namespace QmlCameraPreview {

// Per capture stream, under the lock that guards the latest decoded frame.
// Several captures between two UI ticks collapse to one latest-frame update.
class CapturedFramePending {
public:
    void captured() { pending_ = true; }
    bool take() { return std::exchange(pending_, false); }

private:
    bool pending_ = false;
};

} // namespace QmlCameraPreview
