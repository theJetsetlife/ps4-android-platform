#include <android/binder_ibinder_jni.h>

#ifndef __aarch64__
#error This probe must execute as ARM64.
#endif

JNIEXPORT jint JNICALL Java_org_ps4_binderprobe_Probe_ping(JNIEnv* env, jclass type,
                                                          jobject token) {
    (void)type;
    if (!token) return -10001;
    AIBinder* binder = AIBinder_fromJavaBinder(env, token);
    if (!binder) return -10002;
    int status = AIBinder_isRemote(binder) ? AIBinder_ping(binder) : -10003;
    AIBinder_decStrong(binder);
    return status;
}
