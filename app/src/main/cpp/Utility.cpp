#include "Utility.h"
#include "AndroidOut.h"

#include <GLES3/gl3.h>

#define CHECK_ERROR(e) case e: aout << "GL Error: "#e << std::endl; break;

bool Utility::checkAndLogGlError(bool alwaysLog) {
    GLenum error = glGetError();
    if (error == GL_NO_ERROR) {
        if (alwaysLog) {
            aout << "No GL error" << std::endl;
        }
        return true;
    } else {
        switch (error) {
            CHECK_ERROR(GL_INVALID_ENUM);
            CHECK_ERROR(GL_INVALID_VALUE);
            CHECK_ERROR(GL_INVALID_OPERATION);
            CHECK_ERROR(GL_INVALID_FRAMEBUFFER_OPERATION);
            CHECK_ERROR(GL_OUT_OF_MEMORY);
            default:
                aout << "Unknown GL error: " << error << std::endl;
        }
        return false;
    }
}

float *
Utility::buildOrthographicMatrix(float *outMatrix, float halfHeight, float aspect, float near,
                                 float far) {
    float halfWidth = halfHeight * aspect;

    // column 1
    outMatrix[0] = 1.f / halfWidth;
    outMatrix[1] = 0.f;
    outMatrix[2] = 0.f;
    outMatrix[3] = 0.f;

    // column 2
    outMatrix[4] = 0.f;
    outMatrix[5] = 1.f / halfHeight;
    outMatrix[6] = 0.f;
    outMatrix[7] = 0.f;

    // column 3
    outMatrix[8] = 0.f;
    outMatrix[9] = 0.f;
    outMatrix[10] = -2.f / (far - near);
    outMatrix[11] = -(far + near) / (far - near);

    // column 4
    outMatrix[12] = 0.f;
    outMatrix[13] = 0.f;
    outMatrix[14] = 0.f;
    outMatrix[15] = 1.f;

    return outMatrix;
}

float *
Utility::buildPerspectiveMatrix(float *outMatrix, float fieldOfView, float aspect, float near,
                                 float far) {
    float f = 1.0f / tanf(fieldOfView / 2.0f);

    // column 1
    outMatrix[0] = f / aspect;
    outMatrix[1] = 0.0f;
    outMatrix[2] = 0.0f;
    outMatrix[3] = 0.0f;

    // column 2
    outMatrix[4] = 0.0f;
    outMatrix[5] = f;
    outMatrix[6] = 0.0f;
    outMatrix[7] = 0.0f;

    // column 3
    outMatrix[8] = 0.0f;
    outMatrix[9] = 0.0f;
    outMatrix[10] = (far + near) / (near - far);
    outMatrix[11] = -1.0f;

    // column 4
    outMatrix[12] = 0.0f;
    outMatrix[13] = 0.0f;
    outMatrix[14] = (2.0f * far * near) / (near - far);
    outMatrix[15] = 0.0f;

    return outMatrix;
}

float *
Utility::buildLookAtMatrix(float *outMatrix, const Vector3 &eye, const Vector3 &target,
                           const Vector3 &up) {
    Vector3 f = {target.x - eye.x, target.y - eye.y, target.z - eye.z};
    float fLen = sqrtf(f.x * f.x + f.y * f.y + f.z * f.z);
    f.x /= fLen; f.y /= fLen; f.z /= fLen;

    Vector3 s = {f.y * up.z - f.z * up.y, f.z * up.x - f.x * up.z, f.x * up.y - f.y * up.x};
    float sLen = sqrtf(s.x * s.x + s.y * s.y + s.z * s.z);
    s.x /= sLen; s.y /= sLen; s.z /= sLen;

    Vector3 u = {s.y * f.z - s.z * f.y, s.z * f.x - s.x * f.z, s.x * f.y - s.y * f.x};

    outMatrix[0] = s.x;
    outMatrix[1] = u.x;
    outMatrix[2] = -f.x;
    outMatrix[3] = 0.0f;

    outMatrix[4] = s.y;
    outMatrix[5] = u.y;
    outMatrix[6] = -f.y;
    outMatrix[7] = 0.0f;

    outMatrix[8] = s.z;
    outMatrix[9] = u.z;
    outMatrix[10] = -f.z;
    outMatrix[11] = 0.0f;

    outMatrix[12] = -(s.x * eye.x + s.y * eye.y + s.z * eye.z);
    outMatrix[13] = -(u.x * eye.x + u.y * eye.y + u.z * eye.z);
    outMatrix[14] = f.x * eye.x + f.y * eye.y + f.z * eye.z;
    outMatrix[15] = 1.0f;

    return outMatrix;
}

void Utility::multiplyMatrices(float *outMatrix, const float *a, const float *b) {
    for (int i = 0; i < 4; i++) {
        for (int j = 0; j < 4; j++) {
            float sum = 0.0f;
            for (int k = 0; k < 4; k++) {
                sum += a[i + k * 4] * b[k + j * 4];
            }
            outMatrix[i + j * 4] = sum;
        }
    }
}

float *Utility::buildModelMatrix(float *outMatrix, const Vector3 &position, const Vector3 &rotation,
                                const Vector3 &scale) {
    buildIdentityMatrix(outMatrix);

    // Translation
    outMatrix[12] = position.x;
    outMatrix[13] = position.y;
    outMatrix[14] = position.z;

    // Scale
    outMatrix[0] *= scale.x;
    outMatrix[5] *= scale.y;
    outMatrix[10] *= scale.z;

    // Rotation (Simplified: Y-axis only for now)
    float rad = rotation.y * (3.14159f / 180.0f);
    float c = cosf(rad);
    float s = sinf(rad);

    float rY[16];
    buildIdentityMatrix(rY);
    rY[0] = c; rY[2] = -s;
    rY[8] = s; rY[10] = c;

    float temp[16];
    multiplyMatrices(temp, outMatrix, rY);
    memcpy(outMatrix, temp, sizeof(float) * 16);

    return outMatrix;
}

float *Utility::buildIdentityMatrix(float *outMatrix) {
    // column 1
    outMatrix[0] = 1.f;
    outMatrix[1] = 0.f;
    outMatrix[2] = 0.f;
    outMatrix[3] = 0.f;

    // column 2
    outMatrix[4] = 0.f;
    outMatrix[5] = 1.f;
    outMatrix[6] = 0.f;
    outMatrix[7] = 0.f;

    // column 3
    outMatrix[8] = 0.f;
    outMatrix[9] = 0.f;
    outMatrix[10] = 1.f;
    outMatrix[11] = 0.f;

    // column 4
    outMatrix[12] = 0.f;
    outMatrix[13] = 0.f;
    outMatrix[14] = 0.f;
    outMatrix[15] = 1.f;

    return outMatrix;
}