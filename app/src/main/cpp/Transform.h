#ifndef RIFTS_TRANSFORM_H
#define RIFTS_TRANSFORM_H

#include "Model.h" // For Vector3 definition

class Transform {
public:
    Vector3 position = {0.0f, 0.0f, 0.0f};
    Vector3 rotation = {0.0f, 0.0f, 0.0f};
    Vector3 scale = {1.0f, 1.0f, 1.0f};

    Transform() {}
    Transform(Vector3 pos) : position(pos) {}
};

#endif //RIFTS_TRANSFORM_H
