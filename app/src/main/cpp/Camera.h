#ifndef RIFTS_CAMERA_H
#define RIFTS_CAMERA_H

#include "Utility.h"
#include "Model.h"

class Camera {
public:
    Camera() {
        eye_ = {0.0f, 10.0f, 12.0f};
        target_ = {0.0f, 0.0f, 0.0f};
        up_ = {0.0f, 1.0f, 0.0f};
    }

    void setPerspective(float fov, float aspect, float near, float far) {
        Utility::buildPerspectiveMatrix(projectionMatrix_, fov, aspect, near, far);
    }

    void updateViewMatrix() {
        Utility::buildLookAtMatrix(viewMatrix_, eye_, target_, up_);
    }

    const float* getProjectionMatrix() const { return projectionMatrix_; }
    const float* getViewMatrix() const { return viewMatrix_; }

    void setPosition(Vector3 eye) { eye_ = eye; }
    void setTarget(Vector3 target) { target_ = target; }
    Vector3 getTarget() const { return target_; }

private:
    Vector3 eye_;
    Vector3 target_;
    Vector3 up_;

    float projectionMatrix_[16];
    float viewMatrix_[16];
};

#endif //RIFTS_CAMERA_H
