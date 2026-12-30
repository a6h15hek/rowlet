#include <jni.h>
#include <android/bitmap.h>
#include <cstdint>
#include <cstring>
#include <mutex>
#include <vector>
#include "rowlet_face.h"

namespace {
struct FaceHolder {
    std::mutex mu;
    rowlet::PhoneFace face;
    std::vector<uint8_t> alpha;

    FaceHolder() : alpha(rowlet::FACE_WIDE * rowlet::FACE_HIGH, 0) {}
};
}  // namespace

extern "C" {

JNIEXPORT jlong JNICALL
Java_home_rowlet_app_ui_face_RowletFaceNative_nativeCreate(JNIEnv *, jclass) {
    return reinterpret_cast<jlong>(new FaceHolder());
}

JNIEXPORT void JNICALL
Java_home_rowlet_app_ui_face_RowletFaceNative_nativeDestroy(JNIEnv *, jclass, jlong handle) {
    auto *h = reinterpret_cast<FaceHolder *>(handle);
    delete h;
}

JNIEXPORT jint JNICALL
Java_home_rowlet_app_ui_face_RowletFaceNative_nativeWidth(JNIEnv *, jclass) {
    return rowlet::FACE_WIDE;
}

JNIEXPORT jint JNICALL
Java_home_rowlet_app_ui_face_RowletFaceNative_nativeHeight(JNIEnv *, jclass) {
    return rowlet::FACE_HIGH;
}

JNIEXPORT jboolean JNICALL
Java_home_rowlet_app_ui_face_RowletFaceNative_nativeTake(JNIEnv *env, jclass, jlong handle, jbyteArray data, jlong nowMs) {
    auto *h = reinterpret_cast<FaceHolder *>(handle);
    if (!h || !data) return JNI_FALSE;
    const jsize len = env->GetArrayLength(data);
    if (len <= 0) return JNI_FALSE;
    std::vector<uint8_t> buf(len);
    env->GetByteArrayRegion(data, 0, len, reinterpret_cast<jbyte *>(buf.data()));
    std::lock_guard<std::mutex> lock(h->mu);
    return h->face.take(buf.data(), len, static_cast<uint32_t>(nowMs)) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_home_rowlet_app_ui_face_RowletFaceNative_nativeMood(JNIEnv *env, jclass, jlong handle, jstring name, jlong nowMs) {
    auto *h = reinterpret_cast<FaceHolder *>(handle);
    if (!h || !name) return;
    const char *s = env->GetStringUTFChars(name, nullptr);
    if (!s) return;
    {
        std::lock_guard<std::mutex> lock(h->mu);
        h->face.mood(s, static_cast<uint32_t>(nowMs));
    }
    env->ReleaseStringUTFChars(name, s);
}

JNIEXPORT void JNICALL
Java_home_rowlet_app_ui_face_RowletFaceNative_nativeFeel(JNIEnv *env, jclass, jlong handle, jstring name, jlong nowMs, jint durationMs) {
    auto *h = reinterpret_cast<FaceHolder *>(handle);
    if (!h || !name) return;
    const char *s = env->GetStringUTFChars(name, nullptr);
    if (!s) return;
    {
        std::lock_guard<std::mutex> lock(h->mu);
        h->face.feel(s, static_cast<uint32_t>(nowMs), static_cast<uint32_t>(durationMs));
    }
    env->ReleaseStringUTFChars(name, s);
}

JNIEXPORT void JNICALL
Java_home_rowlet_app_ui_face_RowletFaceNative_nativeVoice(JNIEnv *, jclass, jlong handle, jfloat level) {
    auto *h = reinterpret_cast<FaceHolder *>(handle);
    if (!h) return;
    std::lock_guard<std::mutex> lock(h->mu);
    h->face.voice(level);
}

JNIEXPORT void JNICALL
Java_home_rowlet_app_ui_face_RowletFaceNative_nativeDraw(JNIEnv *env, jclass, jlong handle, jlong nowMs, jobject bitmap, jint rgbColor, jfloat opacity) {
    auto *h = reinterpret_cast<FaceHolder *>(handle);
    if (!h || !bitmap) return;

    AndroidBitmapInfo info;
    if (AndroidBitmap_getInfo(env, bitmap, &info) < 0) return;
    if (info.format != ANDROID_BITMAP_FORMAT_RGBA_8888) return;

    void *pixelsPtr = nullptr;
    if (AndroidBitmap_lockPixels(env, bitmap, &pixelsPtr) < 0 || !pixelsPtr) return;

    {
        std::lock_guard<std::mutex> lock(h->mu);
        h->face.draw(static_cast<uint32_t>(nowMs), h->alpha.data(), rowlet::FACE_WIDE);

        const uint32_t cr = (rgbColor >> 16) & 0xFFu;
        const uint32_t cg = (rgbColor >> 8) & 0xFFu;
        const uint32_t cb = rgbColor & 0xFFu;
        const int w = static_cast<int>(info.width < static_cast<uint32_t>(rowlet::FACE_WIDE) ? info.width : static_cast<uint32_t>(rowlet::FACE_WIDE));
        const int ht = static_cast<int>(info.height < static_cast<uint32_t>(rowlet::FACE_HIGH) ? info.height : static_cast<uint32_t>(rowlet::FACE_HIGH));
        const float op = opacity < 0.0f ? 0.0f : (opacity > 1.0f ? 1.0f : opacity);

        for (int y = 0; y < ht; y++) {
            const uint8_t *src = h->alpha.data() + y * rowlet::FACE_WIDE;
            auto *dst = reinterpret_cast<uint32_t *>(static_cast<uint8_t *>(pixelsPtr) + y * info.stride);
            for (int x = 0; x < w; x++) {
                const uint32_t a = static_cast<uint32_t>(src[x] * op);
                if (a == 0) {
                    dst[x] = 0;
                } else {
                    // Premultiplied RGBA_8888 for Android Bitmap
                    const uint32_t r = (cr * a) / 255u;
                    const uint32_t g = (cg * a) / 255u;
                    const uint32_t b = (cb * a) / 255u;
                    dst[x] = (a << 24) | (b << 16) | (g << 8) | r;
                }
            }
        }
    }

    AndroidBitmap_unlockPixels(env, bitmap);
}

}  // extern "C"
