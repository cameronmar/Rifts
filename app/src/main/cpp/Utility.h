#ifndef ANDROIDGLINVESTIGATIONS_UTILITY_H
#define ANDROIDGLINVESTIGATIONS_UTILITY_H

#include <cassert>
#include "Model.h"

class Utility {
public:
    static bool checkAndLogGlError(bool alwaysLog = false);

    static inline void assertGlError() { assert(checkAndLogGlError()); }

    /**
     * Generates an orthographic projection matrix given the half height, aspect ratio, near, and far
     * planes
     *
     * @param outMatrix the matrix to write into
     * @param halfHeight half of the height of the screen
     * @param aspect the width of the screen divided by the height
     * @param near the distance of the near plane
     * @param far the distance of the far plane
     * @return the generated matrix, this will be the same as @a outMatrix so you can chain calls
     *     together if needed
     */
    static float *buildOrthographicMatrix(
            float *outMatrix,
            float halfHeight,
            float aspect,
            float near,
            float far);

    static float *buildPerspectiveMatrix(
            float *outMatrix,
            float fieldOfView,
            float aspect,
            float near,
            float far);

    static float *buildLookAtMatrix(
            float *outMatrix,
            const Vector3 &eye,
            const Vector3 &target,
            const Vector3 &up);

    static void multiplyMatrices(float *outMatrix, const float *a, const float *b);

    static float *buildModelMatrix(float *outMatrix, const Vector3 &position, const Vector3 &rotation, const Vector3 &scale);

    static float *buildIdentityMatrix(float *outMatrix);
};

#endif //ANDROIDGLINVESTIGATIONS_UTILITY_H