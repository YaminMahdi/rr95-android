/* What oknative needs from Android: HTTPS and Wi-Fi broadcasts, through GameActivity. */
#include "okplay_android.h"

#include <SDL3/SDL.h>
#include <jni.h>
#include <stdlib.h>
#include <string.h>

void shim_log(const char *format, ...);

/* GameActivity and the named method, in a local frame that leave() closes. */
static JNIEnv *enter(const char *name, const char *signature, jobject *activity, jmethodID *method)
{
    JNIEnv *env = (JNIEnv *)SDL_GetAndroidJNIEnv();
    if (!env || (*env)->PushLocalFrame(env, 8)) return NULL;
    *activity = (jobject)SDL_GetAndroidActivity();
    *method = *activity ? (*env)->GetMethodID(env, (*env)->GetObjectClass(env, *activity), name, signature) : NULL;
    if (*method) return env;
    (*env)->ExceptionClear(env);
    (*env)->PopLocalFrame(env, NULL);
    return NULL;
}

static void leave(JNIEnv *env)
{
    if ((*env)->ExceptionCheck(env)) (*env)->ExceptionClear(env);
    (*env)->PopLocalFrame(env, NULL);
}

static char *http_post(const char *url, const char *body, size_t *length)
{
    jobject activity;
    jmethodID method;
    JNIEnv *env = enter("okplayPost", "(Ljava/lang/String;[B)[B", &activity, &method);
    char *out = NULL;
    if (!env) return NULL;
    jsize size = (jsize)strlen(body);
    jstring address = (*env)->NewStringUTF(env, url);
    jbyteArray data = address ? (*env)->NewByteArray(env, size) : NULL;
    if (data) {
        (*env)->SetByteArrayRegion(env, data, 0, size, (const jbyte *)body);
        jbyteArray reply = (jbyteArray)(*env)->CallObjectMethod(env, activity, method, address, data);
        if (reply && !(*env)->ExceptionCheck(env)) {
            size = (*env)->GetArrayLength(env, reply);
            out = malloc((size_t)size + 1);
            if (out) {
                (*env)->GetByteArrayRegion(env, reply, 0, size, (jbyte *)out);
                out[size] = 0;
                *length = (size_t)size;
            }
        }
    }
    leave(env);
    return out;
}

static void lan_search(bool on)
{
    jobject activity;
    jmethodID method;
    JNIEnv *env = enter("okplayLanSearch", "(Z)V", &activity, &method);
    if (!env) return;
    (*env)->CallVoidMethod(env, activity, method, (jboolean)on);
    leave(env);
}

static void log_line(const char *line) { shim_log("okplay: %s", line); }

const OknHooks rr95_okplay_android_hooks = {http_post, log_line, lan_search};
