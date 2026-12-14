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

    // Parallel lines stay parallel (the town view, Caesar III style): halfW/halfH are the
    // metres from the middle of the screen to its edges. Column-major like the perspective one.
    void setOrthographic(float halfW, float halfH, float near, float far) {
        for (float& v : projectionMatrix_) v = 0.0f;
        projectionMatrix_[0] = 1.0f / halfW;
        projectionMatrix_[5] = 1.0f / halfH;
        projectionMatrix_[10] = -2.0f / (far - near);
        projectionMatrix_[14] = -(far + near) / (far - near);
        projectionMatrix_[15] = 1.0f;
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
