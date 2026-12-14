// Giant FM-1: the app. A NativeActivity that runs an OpenXR session with OpenGL ES, plays audio with AAudio, and
// hands the controllers to the world (world.c).
#include <android_native_app_glue.h>
#include <android/log.h>
#include <aaudio/AAudio.h>
#include <pthread.h>
#include <sys/resource.h>
#include "audio_queue.h"
#include <dlfcn.h>
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <jni.h>
#include <stdatomic.h>
#include <time.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include "gfx.h"
#include "web.h"
#include "hub.h"
#include "world.h"

#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "GiantFM1", __VA_ARGS__)
#define CHK(x) do { XrResult r_ = (x); if (XR_FAILED(r_)) { LOG("%s failed: %d (line %d)", #x, r_, __LINE__); return false; } } while (0)

// ---------------------------------------------------------------- EGL
static bool perfExt;   // XR_EXT_performance_settings is there
static bool handExt;   // XR_EXT_hand_tracking is there: put the controllers down and your own hands play
static XrHandTrackerEXT handTracker[2];
static PFN_xrLocateHandJointsEXT locateJoints;
static EGLDisplay eglDpy; static EGLConfig eglCfg; static EGLContext eglCtx; static EGLSurface eglSurf;
static bool egl_init(void) {
	eglDpy = eglGetDisplay(EGL_DEFAULT_DISPLAY);
	eglInitialize(eglDpy, NULL, NULL);
	const EGLint attr[] = { EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 0,
	                        EGL_STENCIL_SIZE, 0, EGL_SAMPLES, 0, EGL_RENDERABLE_TYPE, 0x40 /* EGL_OPENGL_ES3_BIT_KHR */,
	                        EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_NONE };
	EGLint n = 0;
	if (!eglChooseConfig(eglDpy, attr, &eglCfg, 1, &n) || n < 1) { LOG("eglChooseConfig"); return false; }
	const EGLint ctxAttr[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
	eglCtx = eglCreateContext(eglDpy, eglCfg, EGL_NO_CONTEXT, ctxAttr);
	if (eglCtx == EGL_NO_CONTEXT) { LOG("eglCreateContext"); return false; }
	const EGLint pb[] = { EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE };
	eglSurf = eglCreatePbufferSurface(eglDpy, eglCfg, pb);
	if (!eglMakeCurrent(eglDpy, eglSurf, eglSurf, eglCtx)) { LOG("eglMakeCurrent"); return false; }
	return true;
}

// ---------------------------------------------------------------- audio
static AAudioStream *stream;
static atomic_int audioFault, audioBlocks, audioPeak;
static float startGain;
static AudioQueue mixQueue;
static pthread_t mixThread;
static void *mix_loop(void *arg){
    (void)arg;
    setpriority(PRIO_PROCESS,0,-10);
    const struct timespec tick={0,500000};
    while(!atomic_load(&mixQueue.stop)){
        if(!queue_fill(&mixQueue,world_audio))nanosleep(&tick,NULL);
    }
    return NULL;
}
static void mix_close(void){
    atomic_store(&mixQueue.stop,true);
    pthread_join(mixThread,NULL);
}
static aaudio_data_callback_result_t on_audio(AAudioStream *s, void *ud, void *data, int32_t frames) {
	(void)s; (void)ud;
	int16_t *pcm=data;
	queue_read(&mixQueue,pcm,frames);
	int peak=0;
	for(int i=0;i<frames;i++){
		if(startGain<1.f)startGain=fminf(1.f,startGain+1.f/640.f);
		for(int c=0;c<2;c++){
			int j=2*i+c;
			pcm[j]=(int16_t)(pcm[j]*startGain);
			int v=abs((int)pcm[j]); if(v>peak)peak=v;
		}
	}
	if(peak>atomic_load(&audioPeak))atomic_store(&audioPeak,peak);
	atomic_fetch_add(&audioBlocks,1);
	return AAUDIO_CALLBACK_RESULT_CONTINUE;
}
// Only the app thread opens or closes a stream, including recovery after a route change.
static void on_audio_error(AAudioStream *s,void *ud,aaudio_result_t err){
	(void)s; (void)ud; atomic_store(&audioFault,err);
}
static void audio_close(void){
	if(stream){ AAudioStream_requestStop(stream); AAudioStream_close(stream); mix_close(); stream=NULL; }
}
static void audio_open(void) {
	AAudioStreamBuilder *b;
	if (AAudio_createStreamBuilder(&b) != AAUDIO_OK) return;
	void (*setPackage)(AAudioStreamBuilder *,const char *)=dlsym(RTLD_DEFAULT,"AAudioStreamBuilder_setPackageName");
	if(setPackage)setPackage(b,"com.aveycole.giantfm1");
	AAudioStreamBuilder_setSampleRate(b, 32000);
	AAudioStreamBuilder_setChannelCount(b, 2);
	AAudioStreamBuilder_setFormat(b, AAUDIO_FORMAT_PCM_I16);
	AAudioStreamBuilder_setPerformanceMode(b, AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
	AAudioStreamBuilder_setSharingMode(b, AAUDIO_SHARING_MODE_SHARED);
	AAudioStreamBuilder_setUsage(b, AAUDIO_USAGE_GAME);
	AAudioStreamBuilder_setContentType(b, AAUDIO_CONTENT_TYPE_MUSIC);
	AAudioStreamBuilder_setFramesPerDataCallback(b, AUDIO_BATCH);
	AAudioStreamBuilder_setDataCallback(b, on_audio, NULL);
	AAudioStreamBuilder_setErrorCallback(b, on_audio_error, NULL);
	AAudioStream *s = NULL;
	aaudio_result_t r = AAudioStreamBuilder_openStream(b, &s);
	AAudioStreamBuilder_delete(b);
	if (r != AAUDIO_OK) { LOG("audio: %s", AAudio_convertResultToText(r)); return; }
	AAudioStream_setBufferSizeInFrames(s, AAudioStream_getFramesPerBurst(s) * 2);
	startGain=0;
	atomic_store(&audioBlocks,0);atomic_store(&audioPeak,0);
	queue_init(&mixQueue,AAudioStream_getFramesPerBurst(s));
    if(pthread_create(&mixThread,NULL,mix_loop,NULL)!=0){ AAudioStream_close(s);return; }
    if (AAudioStream_requestStart(s) != AAUDIO_OK) { AAudioStream_close(s);mix_close();return; }
	stream = s;
	LOG("audio: %d Hz", AAudioStream_getSampleRate(s));
}

static void audio_service(bool active){
	static double check,retry;
	static int last,lastXruns;
	struct timespec ts;clock_gettime(CLOCK_MONOTONIC,&ts);
	double now=ts.tv_sec+ts.tv_nsec*1e-9;
	int fault=atomic_exchange(&audioFault,0);
	if(!active||fault){
		if(fault) LOG("audio route: %s",AAudio_convertResultToText(fault));
		audio_close();retry=0;
		if(!active)return;
	}
	if(!stream && now>=retry){audio_open();retry=now+1;check=now+2;last=lastXruns=0;}
	if(stream && now>=check){
		int blocks=atomic_load(&audioBlocks);
		int peak=atomic_exchange(&audioPeak,0);
		unsigned gaps=atomic_exchange(&mixQueue.gaps,0);
        int xruns=AAudioStream_getXRunCount(stream);
        int burst=AAudioStream_getFramesPerBurst(stream),size=AAudioStream_getBufferSizeInFrames(stream);
        if(xruns>lastXruns && size<4*burst)AAudioStream_setBufferSizeInFrames(stream,size+burst);
        lastXruns=xruns;
        if(peak || gaps || blocks==last) LOG("audio: %d callbacks, peak %d, xruns %d, mixer gaps %u",blocks-last,peak,AAudioStream_getXRunCount(stream),gaps);
		if(blocks==last)audio_close();
		last=blocks;check=now+2;
	}
}

// ---------------------------------------------------------------- OpenXR
static XrInstance inst; static XrSystemId sys; static XrSession sess;
static XrSpace stage, headSpace;
static XrSessionState state = XR_SESSION_STATE_UNKNOWN;
static bool running, focused, quit;
typedef struct {
	XrSwapchain sc; int w, h; uint32_t n;
	XrSwapchainImageOpenGLESKHR img[8];
	GLuint fbo[8], depth;
} Eye;
static Eye eyes[2];
static XrViewConfigurationView vcv[2];
static XrActionSet aset;
static XrAction aGrip, aAim, aTrig, aSqueeze, aStick, aLower, aUpper, aHeight, aMenu, aHaptic;
static XrPath hand[2];
static XrSpace gripSpace[2], aimSpace[2];

static XrPath path(const char *s) { XrPath p = XR_NULL_PATH; xrStringToPath(inst, s, &p); return p; }
static bool make_action(XrAction *a, XrActionType t, const char *name, const char *loc) {
	XrActionCreateInfo ci = { XR_TYPE_ACTION_CREATE_INFO };
	ci.actionType = t; strcpy(ci.actionName, name); strcpy(ci.localizedActionName, loc);
	ci.countSubactionPaths = 2; ci.subactionPaths = hand;
	CHK(xrCreateAction(aset, &ci, a));
	return true;
}
static bool input_init(void) {
	XrActionSetCreateInfo asi = { XR_TYPE_ACTION_SET_CREATE_INFO };
	strcpy(asi.actionSetName, "play"); strcpy(asi.localizedActionSetName, "Play");
	CHK(xrCreateActionSet(inst, &asi, &aset));
	hand[0] = path("/user/hand/left"); hand[1] = path("/user/hand/right");
	if (!make_action(&aGrip, XR_ACTION_TYPE_POSE_INPUT, "grip", "Grip") ||
	    !make_action(&aAim, XR_ACTION_TYPE_POSE_INPUT, "aim", "Aim") ||
	    !make_action(&aTrig, XR_ACTION_TYPE_FLOAT_INPUT, "trigger", "Trigger") ||
	    !make_action(&aSqueeze, XR_ACTION_TYPE_FLOAT_INPUT, "squeeze", "Squeeze") ||
	    !make_action(&aStick, XR_ACTION_TYPE_VECTOR2F_INPUT, "stick", "Thumbstick") ||
	    !make_action(&aLower, XR_ACTION_TYPE_BOOLEAN_INPUT, "lower", "A or X") ||
	    !make_action(&aMenu, XR_ACTION_TYPE_BOOLEAN_INPUT, "size_menu", "Instrument size") ||
        !make_action(&aHeight, XR_ACTION_TYPE_BOOLEAN_INPUT, "height", "Toggle standing height") ||
        !make_action(&aUpper, XR_ACTION_TYPE_BOOLEAN_INPUT, "upper", "B or Y") ||
	    !make_action(&aHaptic, XR_ACTION_TYPE_VIBRATION_OUTPUT, "haptic", "Haptic")) return false;
	XrActionSuggestedBinding b[] = {
		{ aGrip, path("/user/hand/left/input/grip/pose") }, { aGrip, path("/user/hand/right/input/grip/pose") },
		{ aAim, path("/user/hand/left/input/aim/pose") }, { aAim, path("/user/hand/right/input/aim/pose") },
		{ aTrig, path("/user/hand/left/input/trigger/value") }, { aTrig, path("/user/hand/right/input/trigger/value") },
		{ aSqueeze, path("/user/hand/left/input/squeeze/value") }, { aSqueeze, path("/user/hand/right/input/squeeze/value") },
		{ aStick, path("/user/hand/left/input/thumbstick") }, { aStick, path("/user/hand/right/input/thumbstick") },
		{ aLower, path("/user/hand/left/input/x/click") }, { aLower, path("/user/hand/right/input/a/click") },
		{ aMenu, path("/user/hand/left/input/menu/click") },
        { aHeight, path("/user/hand/left/input/thumbstick/click") },
        { aHeight, path("/user/hand/right/input/thumbstick/click") },
        { aUpper, path("/user/hand/left/input/y/click") }, { aUpper, path("/user/hand/right/input/b/click") },
		{ aHaptic, path("/user/hand/left/output/haptic") }, { aHaptic, path("/user/hand/right/output/haptic") },
	};
	XrInteractionProfileSuggestedBinding sb = { XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING };
	sb.interactionProfile = path("/interaction_profiles/oculus/touch_controller");
	sb.suggestedBindings = b; sb.countSuggestedBindings = sizeof b / sizeof b[0];
	CHK(xrSuggestInteractionProfileBindings(inst, &sb));
	for (int h = 0; h < 2; h++) {
		XrActionSpaceCreateInfo si = { XR_TYPE_ACTION_SPACE_CREATE_INFO };
		si.poseInActionSpace.orientation.w = 1; si.subactionPath = hand[h];
		si.action = aGrip; CHK(xrCreateActionSpace(sess, &si, &gripSpace[h]));
		si.action = aAim; CHK(xrCreateActionSpace(sess, &si, &aimSpace[h]));
	}
	XrSessionActionSetsAttachInfo at = { XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO };
	at.countActionSets = 1; at.actionSets = &aset;
	CHK(xrAttachSessionActionSets(sess, &at));
	if (handExt) {   // the hands themselves
		PFN_xrCreateHandTrackerEXT create = NULL;
		xrGetInstanceProcAddr(inst, "xrCreateHandTrackerEXT", (PFN_xrVoidFunction *)&create);
		xrGetInstanceProcAddr(inst, "xrLocateHandJointsEXT", (PFN_xrVoidFunction *)&locateJoints);
		for (int h = 0; h < 2 && create && locateJoints; h++) {
			XrHandTrackerCreateInfoEXT ci = { XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT };
			ci.hand = h == 0 ? XR_HAND_LEFT_EXT : XR_HAND_RIGHT_EXT; ci.handJointSet = XR_HAND_JOINT_SET_DEFAULT_EXT;
			if (XR_FAILED(create(sess, &ci, &handTracker[h]))) handTracker[h] = XR_NULL_HANDLE;
		}
		LOG("hand tracking: %s", handTracker[0] && handTracker[1] ? "on" : "not available");
	}
	return true;
}

static bool xr_init(struct android_app *app) {
	PFN_xrInitializeLoaderKHR initLoader = NULL;
	xrGetInstanceProcAddr(XR_NULL_HANDLE, "xrInitializeLoaderKHR", (PFN_xrVoidFunction *)&initLoader);
	if (initLoader) {
		XrLoaderInitInfoAndroidKHR li = { XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR };
		li.applicationVM = app->activity->vm; li.applicationContext = app->activity->clazz;
		initLoader((const XrLoaderInitInfoBaseHeaderKHR *)&li);
	}
	const char *ext[4] = { XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME, XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME };
	uint32_t next = 2;
	{   // the CPU's level asked for, where the runtime has it: the FM-1 emulator (hub firmwares) wants all it can get
		uint32_t n = 0;
		xrEnumerateInstanceExtensionProperties(NULL, 0, &n, NULL);
		XrExtensionProperties *props = calloc(n ? n : 1, sizeof *props);
		for (uint32_t i = 0; i < n; i++) props[i].type = XR_TYPE_EXTENSION_PROPERTIES;
		if (n && XR_SUCCEEDED(xrEnumerateInstanceExtensionProperties(NULL, n, &n, props)))
			for (uint32_t i = 0; i < n; i++) {
				if (!strcmp(props[i].extensionName, XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME)) { ext[next++] = XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME; perfExt = true; }
				if (!strcmp(props[i].extensionName, XR_EXT_HAND_TRACKING_EXTENSION_NAME)) { ext[next++] = XR_EXT_HAND_TRACKING_EXTENSION_NAME; handExt = true; }
			}
		free(props);
	}
	XrInstanceCreateInfoAndroidKHR ai = { XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR };
	ai.applicationVM = app->activity->vm; ai.applicationActivity = app->activity->clazz;
	XrInstanceCreateInfo ci = { XR_TYPE_INSTANCE_CREATE_INFO };
	ci.next = &ai;
	strcpy(ci.applicationInfo.applicationName, "Giant FM-1");
	ci.applicationInfo.applicationVersion = 1;
	strcpy(ci.applicationInfo.engineName, "none");
	ci.applicationInfo.apiVersion = XR_API_VERSION_1_0;
	ci.enabledExtensionCount = next; ci.enabledExtensionNames = ext;
	CHK(xrCreateInstance(&ci, &inst));
	XrSystemGetInfo sg = { XR_TYPE_SYSTEM_GET_INFO };
	sg.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
	CHK(xrGetSystem(inst, &sg, &sys));

	PFN_xrGetOpenGLESGraphicsRequirementsKHR req = NULL;
	CHK(xrGetInstanceProcAddr(inst, "xrGetOpenGLESGraphicsRequirementsKHR", (PFN_xrVoidFunction *)&req));
	XrGraphicsRequirementsOpenGLESKHR gr = { XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR };
	CHK(req(inst, sys, &gr));
	if (!egl_init()) return false;

	XrGraphicsBindingOpenGLESAndroidKHR gb = { XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR };
	gb.display = eglDpy; gb.config = eglCfg; gb.context = eglCtx;
	XrSessionCreateInfo sci = { XR_TYPE_SESSION_CREATE_INFO };
	sci.next = &gb; sci.systemId = sys;
	CHK(xrCreateSession(inst, &sci, &sess));

	XrReferenceSpaceCreateInfo rs = { XR_TYPE_REFERENCE_SPACE_CREATE_INFO };
	rs.poseInReferenceSpace.orientation.w = 1;
	rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_STAGE;
	if (XR_FAILED(xrCreateReferenceSpace(sess, &rs, &stage))) {
		rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
		rs.poseInReferenceSpace.position.y = -1.6f;   // (no floor: guess one)
		CHK(xrCreateReferenceSpace(sess, &rs, &stage));
		rs.poseInReferenceSpace.position.y = 0;
	}
	rs.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
	CHK(xrCreateReferenceSpace(sess, &rs, &headSpace));

	// the swapchains: one per eye, sRGB if there is one
	uint32_t nv = 0;
	vcv[0].type = vcv[1].type = XR_TYPE_VIEW_CONFIGURATION_VIEW;
	CHK(xrEnumerateViewConfigurationViews(inst, sys, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 2, &nv, vcv));
	static int64_t fmts[256]; uint32_t nf = 0;
	CHK(xrEnumerateSwapchainFormats(sess, 0, &nf, NULL));   // (ask the count first: the Quest has more than 64)
	if (nf > 256) nf = 256;
	CHK(xrEnumerateSwapchainFormats(sess, nf, &nf, fmts));
	int64_t fmt = fmts[0];
	for (uint32_t i = 0; i < nf; i++) if (fmts[i] == GL_SRGB8_ALPHA8) fmt = GL_SRGB8_ALPHA8;
	for (int e = 0; e < 2; e++) {
		Eye *E = &eyes[e];
		E->w = (int)vcv[e].recommendedImageRectWidth; E->h = (int)vcv[e].recommendedImageRectHeight;
		XrSwapchainCreateInfo sc = { XR_TYPE_SWAPCHAIN_CREATE_INFO };
		sc.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
		sc.format = fmt; sc.sampleCount = 1; sc.width = (uint32_t)E->w; sc.height = (uint32_t)E->h;
		sc.faceCount = 1; sc.arraySize = 1; sc.mipCount = 1;
		CHK(xrCreateSwapchain(sess, &sc, &E->sc));
		for (int i = 0; i < 8; i++) E->img[i].type = XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR;
		CHK(xrEnumerateSwapchainImages(E->sc, 0, &E->n, NULL));
		if (E->n > 8) E->n = 8;
		CHK(xrEnumerateSwapchainImages(E->sc, E->n, &E->n, (XrSwapchainImageBaseHeader *)E->img));
		glGenRenderbuffers(1, &E->depth);
		glBindRenderbuffer(GL_RENDERBUFFER, E->depth);
		glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, E->w, E->h);
		for (uint32_t i = 0; i < E->n; i++) {
			glGenFramebuffers(1, &E->fbo[i]);
			glBindFramebuffer(GL_FRAMEBUFFER, E->fbo[i]);
			glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, E->img[i].image, 0);
			glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, E->depth);
		}
	}
	glBindFramebuffer(GL_FRAMEBUFFER, 0);
	LOG("eyes %dx%d, format 0x%llx", eyes[0].w, eyes[0].h, (long long)fmt);
	return input_init();
}

static void poll_xr_events(void) {
	XrEventDataBuffer ev = { XR_TYPE_EVENT_DATA_BUFFER };
	while (xrPollEvent(inst, &ev) == XR_SUCCESS) {
		if (ev.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
			const XrEventDataSessionStateChanged *s = (const XrEventDataSessionStateChanged *)&ev;
			state = s->state;
			LOG("session state %d", state);
			if (state == XR_SESSION_STATE_READY) {
				XrSessionBeginInfo bi = { XR_TYPE_SESSION_BEGIN_INFO };
				bi.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
				if (XR_SUCCEEDED(xrBeginSession(sess, &bi))) {
					running = true;
					PFN_xrPerfSettingsSetPerformanceLevelEXT setLevel = NULL;
					if (perfExt && XR_SUCCEEDED(xrGetInstanceProcAddr(inst, "xrPerfSettingsSetPerformanceLevelEXT", (PFN_xrVoidFunction *)&setLevel)) && setLevel) {
						XrResult r = setLevel(sess, XR_PERF_SETTINGS_DOMAIN_CPU_EXT, XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT);
						LOG("cpu level: sustained high (%d)", (int)r);
					}
				}
			} else if (state == XR_SESSION_STATE_STOPPING) {
				xrEndSession(sess); running = false;
				world_pause();
			} else if (state == XR_SESSION_STATE_EXITING || state == XR_SESSION_STATE_LOSS_PENDING) {
				quit = true;
			}
			focused = state == XR_SESSION_STATE_FOCUSED;
		} else if (ev.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) {
			quit = true;
		}
		ev.type = XR_TYPE_EVENT_DATA_BUFFER;
	}
}

static V3 xv(XrVector3f v) { return v3(v.x, v.y, v.z); }
static Q4 xq(XrQuaternionf q) { return q4(q.x, q.y, q.z, q.w); }

// a tracked hand as a controller: the palm for the grip; for the aim, a ray from the shoulder through the hand (a
// hand with a mallet: the way the fist points); pinch (thumb and index) for the trigger, a fist for the grip
static float ramp(float x, float a, float b) { float u = (x - a) / (b - a); return u < 0 ? 0 : u > 1 ? 1 : u; }
static bool read_tracked(int h, XrTime t, V3 headP, Q4 headQ, HandIn *o) {
	if (!handTracker[h] || !locateJoints) return false;
	XrHandJointLocationEXT jl[XR_HAND_JOINT_COUNT_EXT];
	XrHandJointLocationsEXT locs = { XR_TYPE_HAND_JOINT_LOCATIONS_EXT };
	locs.jointCount = XR_HAND_JOINT_COUNT_EXT; locs.jointLocations = jl;
	XrHandJointsLocateInfoEXT li = { XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT };
	li.baseSpace = stage; li.time = t;
	if (XR_FAILED(locateJoints(handTracker[h], &li, &locs)) || !locs.isActive) return false;
	const XrSpaceLocationFlags need = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
	if ((jl[XR_HAND_JOINT_PALM_EXT].locationFlags & need) != need) return false;
	o->tracked = true; o->valid = true;
	for (int j = 0; j < XR_HAND_JOINT_COUNT_EXT && j < 26; j++) o->joint[j] = xv(jl[j].pose.position);
	V3 palm = o->joint[XR_HAND_JOINT_PALM_EXT];
	Q4 pq = xq(jl[XR_HAND_JOINT_PALM_EXT].pose.orientation);   // (-z toward the fingers, +y out of the back of the hand)
	o->gripPos = palm; o->gripRot = pq;
	V3 thumb = o->joint[XR_HAND_JOINT_THUMB_TIP_EXT], index = o->joint[XR_HAND_JOINT_INDEX_TIP_EXT];
	o->trigger = 1 - ramp(vlen(vsub(thumb, index)), 0.015f, 0.040f);
	float curl = 0;   // middle, ring and little fingertips to the palm
	const int tips[3] = { XR_HAND_JOINT_MIDDLE_TIP_EXT, XR_HAND_JOINT_RING_TIP_EXT, XR_HAND_JOINT_LITTLE_TIP_EXT };
	for (int k = 0; k < 3; k++) curl += 1 - ramp(vlen(vsub(o->joint[tips[k]], palm)), 0.045f, 0.085f);
	o->squeeze = curl / 3;
	if (!world_hand_empty(h)) {   // holding a mallet: it goes out of the fist the way the fingers point, tipped down a little
		o->aimRot = qmul(pq, qaxis(v3(1, 0, 0), -0.35f));
		o->aimPos = vadd(palm, qrot(pq, v3(0, 0, 0.02f)));
	} else {   // pointing: from the shoulder (about) through the knuckles
		float yaw = atan2f(-qrot(headQ, v3(0, 0, -1)).x, -qrot(headQ, v3(0, 0, -1)).z);
		Q4 yq = qaxis(v3(0, 1, 0), yaw);
		V3 shoulder = vadd(headP, qrot(yq, v3(h == 0 ? -0.17f : 0.17f, -0.20f, 0.05f)));
		V3 knuckle = o->joint[XR_HAND_JOINT_INDEX_PROXIMAL_EXT];
		V3 d = vnorm(vsub(knuckle, shoulder));
		o->aimPos = knuckle;
		o->aimRot = qmul(qaxis(v3(0, 1, 0), atan2f(-d.x, -d.z)), qaxis(v3(1, 0, 0), asinf(d.y < -1 ? -1 : d.y > 1 ? 1 : d.y)));
	}
	return true;
}

static void read_hands(XrTime t, HandIn out[2], V3 *headP, Q4 *headQ) {
	memset(out, 0, sizeof(HandIn) * 2);
	if (focused) {
		XrActiveActionSet as = { aset, XR_NULL_PATH };
		XrActionsSyncInfo si = { XR_TYPE_ACTIONS_SYNC_INFO };
		si.countActiveActionSets = 1; si.activeActionSets = &as;
		xrSyncActions(sess, &si);
	}
	XrSpaceLocation hl = { XR_TYPE_SPACE_LOCATION };
	if (XR_SUCCEEDED(xrLocateSpace(headSpace, stage, t, &hl))) { *headP = xv(hl.pose.position); *headQ = xq(hl.pose.orientation); }
	for (int h = 0; h < 2; h++) {
		XrSpaceLocation g = { XR_TYPE_SPACE_LOCATION }, a = { XR_TYPE_SPACE_LOCATION };
		xrLocateSpace(gripSpace[h], stage, t, &g);
		xrLocateSpace(aimSpace[h], stage, t, &a);
		const XrSpaceLocationFlags need = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
		out[h].valid = focused && (g.locationFlags & need) == need && (a.locationFlags & need) == need;
		out[h].gripPos = xv(g.pose.position); out[h].gripRot = xq(g.pose.orientation);
		out[h].aimPos = xv(a.pose.position); out[h].aimRot = xq(a.pose.orientation);
		XrActionStateGetInfo gi = { XR_TYPE_ACTION_STATE_GET_INFO };
		gi.subactionPath = hand[h];
		XrActionStateFloat f = { XR_TYPE_ACTION_STATE_FLOAT };
		gi.action = aTrig; xrGetActionStateFloat(sess, &gi, &f); out[h].trigger = f.currentState;
		gi.action = aSqueeze; xrGetActionStateFloat(sess, &gi, &f); out[h].squeeze = f.currentState;
		XrActionStateVector2f v = { XR_TYPE_ACTION_STATE_VECTOR2F };
		gi.action = aStick; xrGetActionStateVector2f(sess, &gi, &v); out[h].stickX = v.currentState.x; out[h].stickY = v.currentState.y;
		XrActionStateBoolean b = { XR_TYPE_ACTION_STATE_BOOLEAN };
		if(!h){gi.action=aMenu; xrGetActionStateBoolean(sess,&gi,&b); out[h].menu=b.isActive&&b.currentState;}
        gi.action = aLower; xrGetActionStateBoolean(sess, &gi, &b); out[h].btnLower = b.currentState;
		gi.action = aUpper; xrGetActionStateBoolean(sess, &gi, &b); out[h].btnUpper = b.currentState;
		// the hand itself, whenever the headset tracks it: it does only when the controllers are set down, and a controller
		// lying on the floor still reports a pose (so the hand goes first, not the controller)
		if (focused) { HandIn th; memset(&th, 0, sizeof th); if (read_tracked(h, t, *headP, *headQ, &th)) out[h] = th; }
		{ static int was[2] = { -1, -1 }; int now = out[h].tracked ? 1 : 0; if (now != was[h]) { LOG("hand %d: %s", h, now ? "tracked hand" : "controller"); was[h] = now; } }
	}
}

static void buzz(int h, Haptic hp) {
	if (hp.amp <= 0) return;
	XrHapticVibration v = { XR_TYPE_HAPTIC_VIBRATION };
	v.amplitude = hp.amp > 1 ? 1 : hp.amp; v.duration = (XrDuration)(hp.sec * 1e9); v.frequency = XR_FREQUENCY_UNSPECIFIED;
	XrHapticActionInfo hi = { XR_TYPE_HAPTIC_ACTION_INFO };
	hi.action = aHaptic; hi.subactionPath = hand[h];
	xrApplyHapticFeedback(sess, &hi, (const XrHapticBaseHeader *)&v);
}

static XrTime lastTime;
static void frame(void) {
	XrFrameState fs = { XR_TYPE_FRAME_STATE };
	XrFrameWaitInfo fw = { XR_TYPE_FRAME_WAIT_INFO };
	if (XR_FAILED(xrWaitFrame(sess, &fw, &fs))) return;
	XrFrameBeginInfo fb = { XR_TYPE_FRAME_BEGIN_INFO };
	if (XR_FAILED(xrBeginFrame(sess, &fb))) return;

	float dt = lastTime ? (float)((fs.predictedDisplayTime - lastTime) * 1e-9) : 1.0f / 72;
	if (dt <= 0) dt = 1.0f / 72;
	if (dt > 0.1f) dt = 0.1f;   // (a stall: as long as it may be, not a frame, or a mallet moving through it looks fast)
	lastTime = fs.predictedDisplayTime;

	HandIn hands[2]; V3 headP = v3(0, 1.6f, 0); Q4 headQ = qident();
	read_hands(fs.predictedDisplayTime, hands, &headP, &headQ);
    static bool heightDown;
    int stick=-1;
    for(int h=0;focused && h<2;h++){
        XrActionStateGetInfo info={XR_TYPE_ACTION_STATE_GET_INFO,NULL,aHeight,hand[h]};
        XrActionStateBoolean click={XR_TYPE_ACTION_STATE_BOOLEAN};
        if(XR_SUCCEEDED(xrGetActionStateBoolean(sess,&info,&click)) &&
           click.isActive && click.currentState) stick=h;
    }
    bool heightEdge=stick>=0&&!heightDown;
    heightDown=stick>=0;
    world_height(dt,headP.y,heightDown);
    if(heightEdge) LOG("height toggle stick=%d stageEye=%.3f",stick,headP.y);
	Haptic hap[2];
	world_update(dt, hands, headP, headQ, hap);
	if(heightEdge) hap[stick]=(Haptic){.50f,.065f};
    if (focused) for (int h = 0; h < 2; h++) buzz(h, hap[h]);

	XrCompositionLayerProjectionView pv[2];
	XrCompositionLayerProjection layer = { XR_TYPE_COMPOSITION_LAYER_PROJECTION };
	const XrCompositionLayerBaseHeader *layers[1] = { (const XrCompositionLayerBaseHeader *)&layer };
	XrFrameEndInfo fe = { XR_TYPE_FRAME_END_INFO };
	fe.displayTime = fs.predictedDisplayTime;
	fe.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;

	if (fs.shouldRender) {
		XrView views[2] = { { XR_TYPE_VIEW }, { XR_TYPE_VIEW } };
		XrViewState vs = { XR_TYPE_VIEW_STATE };
		XrViewLocateInfo li = { XR_TYPE_VIEW_LOCATE_INFO };
		li.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
		li.displayTime = fs.predictedDisplayTime; li.space = stage;
		uint32_t nv = 0;
		xrLocateViews(sess, &li, &vs, 2, &nv, views);
		V3 rigP; Q4 rigQ; world_rig(&rigP, &rigQ);
		for (int e = 0; e < 2; e++) {
			Eye *E = &eyes[e];
			uint32_t idx = 0;
			XrSwapchainImageAcquireInfo ai = { XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO };
			xrAcquireSwapchainImage(E->sc, &ai, &idx);
			XrSwapchainImageWaitInfo wi = { XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO };
			wi.timeout = XR_INFINITE_DURATION;
			xrWaitSwapchainImage(E->sc, &wi);
			glBindFramebuffer(GL_FRAMEBUFFER, E->fbo[idx]);
			glViewport(0, 0, E->w, E->h);
			glClearColor(0.018f, 0.014f, 0.04f, 1);
			glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
			V3 ep = vadd(rigP, qrot(rigQ, xv(views[e].pose.position)));
			Q4 eq = qmul(rigQ, xq(views[e].pose.orientation));
			M4 proj = mfrustum(views[e].fov.angleLeft, views[e].fov.angleRight, views[e].fov.angleDown, views[e].fov.angleUp, 0.05f, 100.0f);
			gfx_begin_eye(proj, mview(ep, eq), ep);
			world_render();
			const GLenum dis[1] = { GL_DEPTH_ATTACHMENT };
			glInvalidateFramebuffer(GL_FRAMEBUFFER, 1, dis);
			glBindFramebuffer(GL_FRAMEBUFFER, 0);
			XrSwapchainImageReleaseInfo ri = { XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO };
			xrReleaseSwapchainImage(E->sc, &ri);
			pv[e] = (XrCompositionLayerProjectionView){ XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW };
			pv[e].pose = views[e].pose; pv[e].fov = views[e].fov;
			pv[e].subImage.swapchain = E->sc;
			pv[e].subImage.imageRect.extent.width = E->w; pv[e].subImage.imageRect.extent.height = E->h;
		}
		layer.space = stage; layer.viewCount = 2; layer.views = pv;
		fe.layerCount = 1; fe.layers = layers;
	}
	xrEndFrame(sess, &fe);
}

// ---------------------------------------------------------------- the activity
static bool resumed;
static void on_cmd(struct android_app *app, int32_t cmd) {
	(void)app;
	switch (cmd) {
	case APP_CMD_RESUME: resumed = true; break;
	case APP_CMD_PAUSE: resumed = false; world_pause(); break;
	case APP_CMD_DESTROY: quit = true; break;
	}
}

void android_main(struct android_app *app) {
	app->onAppCmd = on_cmd;
	JNIEnv *env; (*app->activity->vm)->AttachCurrentThread(app->activity->vm, &env, NULL);
	const char *dir = app->activity->externalDataPath ? app->activity->externalDataPath : app->activity->internalDataPath;
	if (dir) mkdir(dir, 0777);
	if (!xr_init(app)) { LOG("OpenXR didn't start"); ANativeActivity_finish(app->activity); }
	else {
		if (!gfx_init()) LOG("gfx_init failed");
		web_bind(app->activity->vm, app->activity->clazz);
		hub_bind(app->activity->vm, app->activity->clazz);
		world_init(dir);
        world_load_size();
	}
	while (!app->destroyRequested) {
		int events; struct android_poll_source *src;
		int timeout = (running || !inst) ? 0 : 100;
		while (ALooper_pollOnce(timeout, NULL, &events, (void **)&src) >= 0) {
			if (src) src->process(app, src);
			if (app->destroyRequested) break;
			timeout = 0;
		}
		if (app->destroyRequested || !inst) continue;
		poll_xr_events();
		audio_service(running && focused && resumed && !quit);
		if (quit) { ANativeActivity_finish(app->activity); quit = false; }
		if (running) frame();
	}
	world_pause();
	audio_close();
	if (sess) xrDestroySession(sess);
	if (inst) xrDestroyInstance(inst);
	(*app->activity->vm)->DetachCurrentThread(app->activity->vm);
	// the whole process goes: the web browser's window would keep it alive, and the next launch, landing in it, would
	// find this one's state (OpenXR, the world, the browser) used up and close at once
	exit(0);
}
