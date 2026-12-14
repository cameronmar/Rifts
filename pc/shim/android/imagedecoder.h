#pragma once
// PC stand-in for Android's image decoder, on stb_image (pc_platform.cpp). Like Android's, it hands
// back RGBA with the alpha PREMULTIPLIED (Android's default; the engine never asks otherwise).
#include <cstddef>
#include <cstdint>
#include "asset_manager.h"
#include "bitmap.h"
enum { ANDROID_IMAGE_DECODER_SUCCESS = 0, ANDROID_IMAGE_DECODER_INCOMPLETE = -1, ANDROID_IMAGE_DECODER_ERROR = -2,
       ANDROID_IMAGE_DECODER_BAD_PARAMETER = -4 };
struct AImageDecoderHeaderInfo { int32_t width = 0, height = 0; };
struct AImageDecoder { AImageDecoderHeaderInfo info; unsigned char* pixels = nullptr; };
int AImageDecoder_createFromBuffer(const void* buffer, size_t length, AImageDecoder** out);
inline int AImageDecoder_createFromAAsset(AAsset* asset, AImageDecoder** out) {
    return AImageDecoder_createFromBuffer(AAsset_getBuffer(asset), (size_t) AAsset_getLength(asset), out);
}
inline int AImageDecoder_setAndroidBitmapFormat(AImageDecoder*, int32_t format) {
    return format == ANDROID_BITMAP_FORMAT_RGBA_8888 ? ANDROID_IMAGE_DECODER_SUCCESS : ANDROID_IMAGE_DECODER_BAD_PARAMETER;
}
inline const AImageDecoderHeaderInfo* AImageDecoder_getHeaderInfo(const AImageDecoder* d) { return &d->info; }
inline int32_t AImageDecoderHeaderInfo_getWidth(const AImageDecoderHeaderInfo* h) { return h->width; }
inline int32_t AImageDecoderHeaderInfo_getHeight(const AImageDecoderHeaderInfo* h) { return h->height; }
inline size_t AImageDecoder_getMinimumStride(AImageDecoder* d) { return (size_t) d->info.width * 4; }
int AImageDecoder_decodeImage(AImageDecoder* d, void* pixels, size_t stride, size_t size);
void AImageDecoder_delete(AImageDecoder* d);
