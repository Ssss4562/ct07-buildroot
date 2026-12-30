#include <jni.h>
#include <stdio.h>
#include <android/bitmap.h>
#include <unistd.h>
#include <errno.h>
extern "C" int __system_property_area_init();
extern "C" int __system_property_set_filename(const char *);
extern "C" int __system_property_add(const char *, unsigned, const char *, unsigned);
static bool props() {
    __system_property_set_filename("/data/properties");
    if (__system_property_area_init())
        return false;
#define PROP(k, v)                                                                                 \
    if (__system_property_add(k, sizeof(k) - 1, v, sizeof(v) - 1))                                 \
    return false
    PROP("ro.product.cpu.abilist", "armeabi-v7a,armeabi");
    PROP("ro.product.cpu.abilist32", "armeabi-v7a,armeabi");
    PROP("ro.build.version.sdk", "23");
    PROP("ro.build.version.release", "6.0");
    PROP("ro.build.version.codename", "REL");
    PROP("ro.build.version.all_codenames", "REL");
    PROP("ro.build.type", "user");
    PROP("ro.product.model", "CT07");
    PROP("ro.sf.lcd_density", "120");
    return true;
}
namespace android {
struct AndroidRuntime {
    static int startReg(JNIEnv *);
};
} // namespace android
extern "C" JNIEXPORT jboolean JNICALL Java_ct07_Entry_init(JNIEnv *env, jclass) {
    return props() && android::AndroidRuntime::startReg(env) == 0;
}
extern "C" JNIEXPORT jboolean JNICALL Java_ct07_Entry_frame(JNIEnv *env, jclass, jobject bitmap) {
    AndroidBitmapInfo info;
    void *pixels;
    if (AndroidBitmap_getInfo(env, bitmap, &info) ||
        info.format != ANDROID_BITMAP_FORMAT_RGBA_8888 || info.width != 240 || info.height != 320 ||
        AndroidBitmap_lockPixels(env, bitmap, &pixels))
        return false;
    static unsigned char rgb[240 * 320 * 3];
    unsigned char *p = rgb;
    for (unsigned y = 0; y < info.height; y++) {
        const unsigned char *s = (unsigned char *)pixels + y * info.stride;
        for (unsigned x = 0; x < info.width; x++, s += 4) {
            *p++ = s[0];
            *p++ = s[1];
            *p++ = s[2];
        }
    }
    AndroidBitmap_unlockPixels(env, bitmap);
    for (size_t done = 0; done < sizeof rgb;) {
        ssize_t n = write(3, rgb + done, sizeof rgb - done);
        if (n < 0 && errno == EINTR)
            continue;
        if (n <= 0)
            return false;
        done += n;
    }
    return true;
}
