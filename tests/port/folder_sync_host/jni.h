/* The few JNI calls port/android/native/folder_sync_android.c makes, for tests/port/folder_sync_android_test.c, where the
 * methods called are the test's own (not Android's jni.h). */
#ifndef TEST_JNI_H
#define TEST_JNI_H
typedef void* jobject;
typedef void* jclass;
typedef void* jstring;
typedef void* jmethodID;
struct TestJni;
typedef const struct TestJni* JNIEnv;
struct TestJni {
    jclass (*GetObjectClass)(JNIEnv*, jobject);
    void (*DeleteLocalRef)(JNIEnv*, jobject);
    const char* (*GetStringUTFChars)(JNIEnv*, jstring, void*);
    void (*ReleaseStringUTFChars)(JNIEnv*, jstring, const char*);
    jmethodID (*GetStaticMethodID)(JNIEnv*, jclass, const char* name, const char* sig);
    unsigned char (*ExceptionCheck)(JNIEnv*);
    void (*ExceptionClear)(JNIEnv*);
    jstring (*NewStringUTF)(JNIEnv*, const char*);
    jobject (*CallStaticObjectMethod)(JNIEnv*, jclass, jmethodID, ...);
    int (*CallStaticIntMethod)(JNIEnv*, jclass, jmethodID, ...);
    long long (*CallStaticLongMethod)(JNIEnv*, jclass, jmethodID, ...);
};
#endif
