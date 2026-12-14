#pragma once
// PC: no Java. The opaque JNI types let shared headers (Renderer.h) declare their Android-only
// members unchanged; every body that calls into Kotlin is #ifdef __ANDROID__.
#include <cstdint>
struct _JNIEnv; typedef _JNIEnv JNIEnv;
struct _JavaVM; typedef _JavaVM JavaVM;
typedef void* jobject; typedef jobject jclass; typedef jobject jstring; typedef jobject jarray;
typedef jarray jobjectArray; typedef jarray jbooleanArray; typedef jarray jintArray; typedef jarray jfloatArray;
typedef uint8_t jboolean; typedef int32_t jint; typedef int64_t jlong; typedef float jfloat;
