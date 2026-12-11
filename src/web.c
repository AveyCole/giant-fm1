// Giant FM-1: the old PC's web browser: JNI calls into WebPanel (java/com/aveycole/giantfm1/WebPanel.java)
#include "web.h"
#include <jni.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <android/log.h>
#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "GiantFM1", __VA_ARGS__)

enum { WEB_W = 1024, WEB_H = 768 };
static JavaVM *vm;
static jobject act, panel;
static jmethodID mUpdate, mTouch, mScroll, mType, mBack, mHome, mReload, mTakeKeys, mLoading;
static GLuint tex;
static bool failed;

void web_bind(void *javaVM, void *activity) { vm = (JavaVM *)javaVM; act = (jobject)activity; }

static JNIEnv *env(void) {
	JNIEnv *e = NULL;
	if (!vm) return NULL;
	if ((*vm)->GetEnv(vm, (void **)&e, JNI_VERSION_1_6) != JNI_OK) (*vm)->AttachCurrentThread(vm, &e, NULL);
	return e;
}
static bool caught(JNIEnv *e, const char *what) {
	if (!(*e)->ExceptionCheck(e)) return false;
	(*e)->ExceptionDescribe(e); (*e)->ExceptionClear(e);
	LOG("web: %s failed", what);
	return true;
}

static void start(void) {
	JNIEnv *e = env();
	if (!e || !act) { failed = true; return; }
	glGenTextures(1, &tex);
	glBindTexture(GL_TEXTURE_EXTERNAL_OES, tex);
	glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
	glTexParameteri(GL_TEXTURE_EXTERNAL_OES, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
	glBindTexture(GL_TEXTURE_EXTERNAL_OES, 0);
	// the app's own classes come from the activity's class loader (this thread's FindClass sees only the system's)
	jclass actCls = (*e)->GetObjectClass(e, act);
	jobject loader = (*e)->CallObjectMethod(e, act, (*e)->GetMethodID(e, actCls, "getClassLoader", "()Ljava/lang/ClassLoader;"));
	jclass loaderCls = (*e)->FindClass(e, "java/lang/ClassLoader");
	jstring name = (*e)->NewStringUTF(e, "com.aveycole.giantfm1.WebPanel");
	jclass cls = (jclass)(*e)->CallObjectMethod(e, loader, (*e)->GetMethodID(e, loaderCls, "loadClass", "(Ljava/lang/String;)Ljava/lang/Class;"), name);
	if (caught(e, "loading WebPanel") || !cls) { failed = true; return; }
	jmethodID create = (*e)->GetStaticMethodID(e, cls, "create", "(Landroid/app/Activity;III)Lcom/aveycole/giantfm1/WebPanel;");
	jobject p = (*e)->CallStaticObjectMethod(e, cls, create, act, (jint)tex, (jint)WEB_W, (jint)WEB_H);
	if (caught(e, "WebPanel.create") || !p) { failed = true; return; }
	panel = (*e)->NewGlobalRef(e, p);
	mUpdate = (*e)->GetMethodID(e, cls, "update", "()V");
	mTouch = (*e)->GetMethodID(e, cls, "touch", "(IFF)V");
	mScroll = (*e)->GetMethodID(e, cls, "scroll", "(I)V");
	mType = (*e)->GetMethodID(e, cls, "type", "(Ljava/lang/String;I)V");
	mBack = (*e)->GetMethodID(e, cls, "back", "()V");
	mHome = (*e)->GetMethodID(e, cls, "home", "()V");
	mReload = (*e)->GetMethodID(e, cls, "reload", "()V");
	mTakeKeys = (*e)->GetMethodID(e, cls, "takeWantKeys", "()Z");
	mLoading = (*e)->GetMethodID(e, cls, "loading", "()Z");
	caught(e, "finding WebPanel's methods");
	(*e)->DeleteLocalRef(e, p); (*e)->DeleteLocalRef(e, cls); (*e)->DeleteLocalRef(e, name);
	(*e)->DeleteLocalRef(e, loader); (*e)->DeleteLocalRef(e, loaderCls); (*e)->DeleteLocalRef(e, actCls);
	LOG("web: started");
}

void web_frame(void) {
	if (failed) return;
	if (!panel) { start(); return; }
	JNIEnv *e = env();
	(*e)->CallVoidMethod(e, panel, mUpdate);
	caught(e, "update");
}
unsigned web_tex(void) { return panel ? tex : 0; }
int web_w(void) { return WEB_W; }
int web_h(void) { return WEB_H; }

void web_touch(int action, float u, float v) {
	if (!panel) return;
	JNIEnv *e = env();
	(*e)->CallVoidMethod(e, panel, mTouch, (jint)action, (jfloat)u, (jfloat)v);
	caught(e, "touch");
}
void web_scroll(int dy) {
	if (!panel) return;
	JNIEnv *e = env();
	(*e)->CallVoidMethod(e, panel, mScroll, (jint)dy);
	caught(e, "scroll");
}
void web_type(const char *text, int key) {
	if (!panel) return;
	JNIEnv *e = env();
	jstring s = (*e)->NewStringUTF(e, text ? text : "");
	(*e)->CallVoidMethod(e, panel, mType, s, (jint)key);
	(*e)->DeleteLocalRef(e, s);
	caught(e, "type");
}
static void call0(jmethodID m) {
	if (!panel) return;
	JNIEnv *e = env();
	(*e)->CallVoidMethod(e, panel, m);
	caught(e, "a call");
}
void web_back(void) { call0(mBack); }
void web_home(void) { call0(mHome); }
void web_reload(void) { call0(mReload); }
bool web_take_keys(void) {
	if (!panel) return false;
	JNIEnv *e = env();
	jboolean k = (*e)->CallBooleanMethod(e, panel, mTakeKeys);
	caught(e, "takeWantKeys");
	return k;
}
bool web_loading(void) {
	if (!panel) return false;
	JNIEnv *e = env();
	jboolean k = (*e)->CallBooleanMethod(e, panel, mLoading);
	caught(e, "loading");
	return k;
}
