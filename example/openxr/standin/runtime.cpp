// A stand-in for an OpenXR runtime, to measure an app on a phone that has none. It is not conformant: it has the functions that this example and Khronos' hello_xr call,
// checks next to nothing, and shows the two eyes side by side without distortion or reprojection. Its frame loop is real: the display's beat wakes the app, a picture is taken
// at the next beat once the GPU has finished it, and what was shown when goes into a file. The head follows a script and is predicted as from an inertial sensor.
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <android/choreographer.h>
#include <android/log.h>
#include <android/looper.h>
#include <android/native_window_jni.h>
#include <jni.h>
#include <sys/resource.h>
#include <time.h>
#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES
#define XR_USE_TIMESPEC
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <openxr/openxr_loader_negotiation.h>
#include <openxr/openxr_reflection.h>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

namespace {
#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "openxr-standin", __VA_ARGS__)
constexpr int WIDTH = 1680, HEIGHT = 1760, PICTURES = 4;
constexpr double DEGREE = M_PI / 180;

int64_t now() {
    timespec t{};
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec * 1'000'000'000LL + t.tv_nsec;
}

// ---- Poses

XrQuaternionf times(const XrQuaternionf &a, const XrQuaternionf &b) {
    return {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x, a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
}
XrVector3f turned(const XrQuaternionf &q, const XrVector3f &v) {
    const XrQuaternionf p = times(times(q, {v.x, v.y, v.z, 0}), {-q.x, -q.y, -q.z, q.w});
    return {p.x, p.y, p.z};
}
XrPosef times(const XrPosef &a, const XrPosef &b) {
    const XrVector3f v = turned(a.orientation, b.position);
    return {times(a.orientation, b.orientation), {a.position.x + v.x, a.position.y + v.y, a.position.z + v.z}};
}
XrPosef inverse(const XrPosef &p) {
    const XrQuaternionf q{-p.orientation.x, -p.orientation.y, -p.orientation.z, p.orientation.w};
    const XrVector3f v = turned(q, p.position);
    return {q, {-v.x, -v.y, -v.z}};
}
constexpr XrPosef NOWHERE{{0, 0, 0, 1}, {0, 0, 0}};

// The head looks down at a table and from one end of it to the other: 15 degrees each way once a second (at most 94 degrees a second), 6 cm to the side every two
struct Head {
    double yaw, side;
};
Head head_at(double t) { return {15 * DEGREE * std::sin(2 * M_PI * t), 0.06 * std::sin(M_PI * t)}; }
XrPosef head(int64_t at) {
    static const int64_t start = now();
    const auto s = [](int64_t t) { return static_cast<double>(t - start) * 1e-9; };
    const int64_t known = now() - 2'000'000;  // The newest reading of the sensors
    Head h = head_at(s(at));
    if (at > known) {
        // Not there yet: go on as it moves now
        const Head a = head_at(s(known)), b = head_at(s(known) - 0.001);
        const double more = static_cast<double>(at - known) * 1e-6;
        h = {a.yaw + (a.yaw - b.yaw) * more, a.side + (a.side - b.side) * more};
    }
    const float p = static_cast<float>(std::sin(-13 * DEGREE)), q = static_cast<float>(std::cos(-13 * DEGREE)), y = static_cast<float>(std::sin(h.yaw / 2)), w = static_cast<float>(std::cos(h.yaw / 2));
    return {times(XrQuaternionf{0, y, 0, w}, XrQuaternionf{p, 0, 0, q}), {static_cast<float>(h.side), 0, 0}};
}
XrPosef hand(int side, int64_t at) {
    const float t = static_cast<float>(std::fmod(static_cast<double>(at) * 1e-9, 1000));
    return {{0, 0, 0, 1}, {side == 0 ? -0.35F : 0.35F, -0.3F + 0.04F * std::sin(t * 2), -0.7F}};
}

// ---- What there is

struct Space {
    enum { VIEW, LOCAL, HAND } kind;
    int side;
    XrPosef offset;
};
struct Chain {
    GLuint images[PICTURES];
    GLenum target;
    uint32_t next = 0;
    std::deque<uint32_t> held;
};
struct Eye {
    GLuint image = 0;
    GLenum target = 0;
    int layer = 0;
};
struct Picture {
    Eye eyes[2];
    GLsync done = nullptr;
    int64_t meant = 0;
    bool through = false;
};
struct {
    JavaVM *vm = nullptr;
    jobject activity = nullptr;
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLContext app = EGL_NO_CONTEXT;
    std::mutex lock;
    std::condition_variable change;
    std::deque<XrSessionState> events;
    std::unordered_map<std::string, XrPath> paths;
    std::vector<std::string> path_names{""};
    std::unordered_map<XrAction, XrActionType> actions;
    // The frame loop
    int64_t beat = 0, period = 16'666'667, waited = 0, promised = 0, lag = 33'333'333;
    std::deque<Picture> waiting;
    Picture shown;
    std::atomic<bool> ends{false};
    std::thread compositor;
    int beats = 0, fresh = 0, replaced = 0;
    FILE *file = nullptr;
} &all = *new std::remove_reference_t<decltype(all)>;

void say(XrSessionState s) { all.events.push_back(s); }

// ---- The compositor

jobject open_view(JNIEnv *env) {
    const jclass view_class = env->FindClass("android/view/SurfaceView"), rules_class = env->FindClass("android/view/WindowManager$LayoutParams");
    const jobject view = env->NewObject(view_class, env->GetMethodID(view_class, "<init>", "(Landroid/content/Context;)V"), all.activity);
    // Over the whole screen, never with the focus: a window of the app's own activity
    constexpr int APPLICATION = 2, FLAGS = 0x400 | 0x200 | 0x100 | 0x80 | 0x8, OPAQUE = -1, ALWAYS = 3;
    const jobject rules = env->NewObject(rules_class, env->GetMethodID(rules_class, "<init>", "(IIIII)V"), -1, -1, APPLICATION, FLAGS, OPAQUE);
    if (const jfieldID cutout = env->GetFieldID(rules_class, "layoutInDisplayCutoutMode", "I"); cutout != nullptr) env->SetIntField(rules, cutout, ALWAYS);
    const jobject manager = env->CallObjectMethod(all.activity, env->GetMethodID(env->GetObjectClass(all.activity), "getWindowManager", "()Landroid/view/WindowManager;"));
    env->CallVoidMethod(manager, env->GetMethodID(env->GetObjectClass(manager), "addView", "(Landroid/view/View;Landroid/view/ViewGroup$LayoutParams;)V"), view, rules);
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
        return nullptr;
    }
    return env->NewGlobalRef(view);
}
ANativeWindow *open_window(JNIEnv *env) {
    // A view belongs to a thread with a looper of Java's: this one does nothing else
    static std::atomic<jobject> view{nullptr};
    std::thread([] {
        JNIEnv *own = nullptr;
        all.vm->AttachCurrentThread(&own, nullptr);
        const jclass looper = own->FindClass("android/os/Looper");
        own->CallStaticVoidMethod(looper, own->GetStaticMethodID(looper, "prepare", "()V"));
        view = open_view(own);
        own->CallStaticVoidMethod(looper, own->GetStaticMethodID(looper, "loop", "()V"));
    }).detach();
    for (int i = 0; i < 1000; i++) {
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        if (view.load() == nullptr) continue;
        const jobject holder = env->CallObjectMethod(view, env->GetMethodID(env->GetObjectClass(view), "getHolder", "()Landroid/view/SurfaceHolder;"));
        const jobject surface = env->CallObjectMethod(holder, env->GetMethodID(env->GetObjectClass(holder), "getSurface", "()Landroid/view/Surface;"));
        if (env->CallBooleanMethod(surface, env->GetMethodID(env->GetObjectClass(surface), "isValid", "()Z"))) return ANativeWindow_fromSurface(env, surface);
    }
    return nullptr;
}

struct Compositor {
    EGLSurface surface = EGL_NO_SURFACE;
    GLuint flat = 0, layered = 0;
    int width = 0, height = 0;
    PFNEGLGETNEXTFRAMEIDANDROIDPROC next_id = nullptr;
    PFNEGLGETFRAMETIMESTAMPSANDROIDPROC times_of = nullptr;
    struct Line {
        EGLuint64KHR id;
        int64_t beat, meant;
        int fresh;
    };
    std::deque<Line> lines;

    static GLuint program(bool array) {
        const auto shader = [](GLenum kind, const std::string &text) {
            const GLuint id = glCreateShader(kind);
            const char *at = text.c_str();
            glShaderSource(id, 1, &at, nullptr);
            glCompileShader(id);
            return id;
        };
        const GLuint id = glCreateProgram();
        glAttachShader(id, shader(GL_VERTEX_SHADER, "#version 300 es\nout vec2 at;\nvoid main() { at = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0; gl_Position = vec4(at * 2.0 - 1.0, 0.0, 1.0); }"));
        glAttachShader(id, shader(GL_FRAGMENT_SHADER, std::string("#version 300 es\nprecision highp float;\nprecision highp sampler2DArray;\nin vec2 at;\nout vec4 seen;\nuniform int layer;\nuniform bool through;\n") +
                                                          (array ? "uniform sampler2DArray eye;\nvec4 read() { return texture(eye, vec3(at, layer)); }\n" : "uniform sampler2D eye;\nvec4 read() { return texture(eye, at); }\n") +
                                                          // Where the app leaves the room to be seen there are gray squares: this phone has no camera in use
                                                          "void main() {\n vec4 c = read();\n float room = 0.10 + 0.05 * mod(floor(at.x * 12.0) + floor(at.y * 12.0), 2.0);\n vec3 sum = c.rgb + (through ? (1.0 - c.a) * room : 0.0);\n seen = vec4(pow(sum, vec3(1.0 / 2.2)), 1.0);\n}"));
        glLinkProgram(id);
        return id;
    }
    bool open(ANativeWindow *window) {
        const EGLint wanted[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_NONE};
        const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_CONTEXT_PRIORITY_LEVEL_IMG, EGL_CONTEXT_PRIORITY_HIGH_IMG, EGL_NONE};
        EGLConfig config = nullptr;
        EGLint n = 0;
        eglChooseConfig(all.display, wanted, &config, 1, &n);
        surface = eglCreateWindowSurface(all.display, config, window, nullptr);
        const EGLContext context = eglCreateContext(all.display, config, all.app, version);
        if (!eglMakeCurrent(all.display, surface, surface, context)) return false;
        eglSurfaceAttrib(all.display, surface, EGL_TIMESTAMPS_ANDROID, EGL_TRUE);
        next_id = reinterpret_cast<PFNEGLGETNEXTFRAMEIDANDROIDPROC>(eglGetProcAddress("eglGetNextFrameIdANDROID"));
        times_of = reinterpret_cast<PFNEGLGETFRAMETIMESTAMPSANDROIDPROC>(eglGetProcAddress("eglGetFrameTimestampsANDROID"));
        eglQuerySurface(all.display, surface, EGL_WIDTH, &width);
        eglQuerySurface(all.display, surface, EGL_HEIGHT, &height);
        flat = program(false);
        layered = program(true);
        LOG("the window is %dx%d, %s", width, height, reinterpret_cast<const char *>(glGetString(GL_RENDERER)));
        return true;
    }
    // When was it really seen? The app is promised that for the next ones.
    void read_times() {
        const EGLint what = EGL_DISPLAY_PRESENT_TIME_ANDROID;
        while (!lines.empty() && times_of != nullptr) {
            const Line l = lines.front();
            EGLnsecsANDROID seen = 0;
            if (!times_of(all.display, surface, l.id, 1, &what, &seen)) seen = -1;
            if (seen == EGL_TIMESTAMP_PENDING_ANDROID && lines.size() < 8) return;
            if (seen > 0) all.lag += (seen - l.beat - all.lag) / 16;
            if (all.file != nullptr) std::fprintf(all.file, "%.6f,%.6f,%d,%.6f\n", l.beat * 1e-9, l.meant * 1e-9, l.fresh, seen > 0 ? seen * 1e-9 : NAN);
            lines.pop_front();
        }
    }
    void beat(int64_t at) {
        Picture now_on;
        bool fresh = false;
        {
            const std::lock_guard<std::mutex> l(all.lock);
            if (all.beat != 0 && std::llabs(at - all.beat - all.period) < all.period / 5) all.period += (at - all.beat - all.period) / 32;
            all.beat = at;
            all.beats++;
            // The newest that the GPU has finished. One before it that was never seen is lost.
            while (!all.waiting.empty() && glClientWaitSync(all.waiting.front().done, 0, 0) != GL_TIMEOUT_EXPIRED) {
                if (fresh) all.replaced++;
                glDeleteSync(all.waiting.front().done);
                all.shown = all.waiting.front();
                all.waiting.pop_front();
                fresh = true;
            }
            if (fresh) all.fresh++;
            now_on = all.shown;
            read_times();
            all.change.notify_all();
        }
        if (now_on.eyes[0].image == 0) return;
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, width, height);
        glClearColor(0, 0, 0, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        const int half = width / 2, w = std::min(half, height * WIDTH / HEIGHT), h = std::min(height, half * HEIGHT / WIDTH);
        for (int i = 0; i < 2; i++) {
            const Eye &e = now_on.eyes[i];
            const GLuint with = e.target == GL_TEXTURE_2D ? flat : layered;
            glUseProgram(with);
            glUniform1i(glGetUniformLocation(with, "layer"), e.layer);
            glUniform1i(glGetUniformLocation(with, "through"), now_on.through ? 1 : 0);
            glBindTexture(e.target, e.image);
            glTexParameteri(e.target, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glViewport(i * half + (half - w) / 2, (height - h) / 2, w, h);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        EGLuint64KHR id = 0;
        if (next_id != nullptr) next_id(all.display, surface, &id);
        eglSwapBuffers(all.display, surface);
        lines.push_back({id, at, now_on.meant, fresh ? 1 : 0});
    }
};

void compose() {
    pthread_setname_np(pthread_self(), "xr-standin");
    setpriority(PRIO_PROCESS, 0, -12);
    JNIEnv *env = nullptr;
    all.vm->AttachCurrentThread(&env, nullptr);
    static Compositor compositor;
    ANativeWindow *window = open_window(env);
    if (window == nullptr || !compositor.open(window)) {
        LOG("no window");
        const std::lock_guard<std::mutex> l(all.lock);
        say(XR_SESSION_STATE_LOSS_PENDING);
        return;
    }
    {
        const std::lock_guard<std::mutex> l(all.lock);
        say(XR_SESSION_STATE_READY);
    }
    if (const char *home = std::getenv("HOME"); home != nullptr) all.file = std::fopen((std::string(home) + "/shown.csv").c_str(), "w");
    if (all.file != nullptr) std::fputs("beat,meant,fresh,seen\n", all.file);
    ALooper_prepare(0);
    static AChoreographer *beats = AChoreographer_getInstance();
    static const AChoreographer_frameCallback64 on_beat = [](int64_t at, void *) {
        AChoreographer_postFrameCallback64(beats, on_beat, nullptr);
        compositor.beat(at);
    };
    AChoreographer_postFrameCallback64(beats, on_beat, nullptr);
    while (!all.ends) ALooper_pollOnce(100, nullptr, nullptr, nullptr);
    if (all.file != nullptr) std::fclose(all.file);
    LOG("beats %d, new pictures %d, never seen %d, from the beat to the eye %.1f ms", all.beats, all.fresh, all.replaced, all.lag * 1e-6);
    all.vm->DetachCurrentThread();
}

// ---- OpenXR's functions

#define FN(name, ...) XRAPI_ATTR XrResult XRAPI_CALL name(__VA_ARGS__)
template <typename H, typename T>
H handle(T *p) { return reinterpret_cast<H>(p); }
template <typename T>
XrResult list(const std::vector<T> &from, uint32_t room, uint32_t *n, T *to) {
    *n = static_cast<uint32_t>(from.size());
    if (room == 0) return XR_SUCCESS;
    if (room < from.size()) return XR_ERROR_SIZE_INSUFFICIENT;
    std::copy(from.begin(), from.end(), to);
    return XR_SUCCESS;
}
XrResult text(const std::string &from, uint32_t room, uint32_t *n, char *to) {
    *n = static_cast<uint32_t>(from.size() + 1);
    if (room == 0) return XR_SUCCESS;
    if (room < from.size() + 1) return XR_ERROR_SIZE_INSUFFICIENT;
    std::strcpy(to, from.c_str());
    return XR_SUCCESS;
}

FN(EnumerateInstanceExtensionProperties, const char *, uint32_t room, uint32_t *n, XrExtensionProperties *to) {
    const std::pair<const char *, uint32_t> has[] = {{XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME, 3}, {XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME, 8}, {XR_KHR_CONVERT_TIMESPEC_TIME_EXTENSION_NAME, 1}};
    *n = 3;
    if (room == 0) return XR_SUCCESS;
    for (int i = 0; i < 3; i++) {
        std::strcpy(to[i].extensionName, has[i].first);
        to[i].extensionVersion = has[i].second;
    }
    return XR_SUCCESS;
}
FN(CreateInstance, const XrInstanceCreateInfo *info, XrInstance *out) {
    for (auto next = static_cast<const XrBaseInStructure *>(info->next); next != nullptr; next = next->next) {
        if (next->type != XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR) continue;
        const auto *android = reinterpret_cast<const XrInstanceCreateInfoAndroidKHR *>(next);
        all.vm = static_cast<JavaVM *>(android->applicationVM);
        JNIEnv *env = nullptr;
        all.vm->AttachCurrentThread(&env, nullptr);
        all.activity = env->NewGlobalRef(static_cast<jobject>(android->applicationActivity));
    }
    if (all.activity == nullptr) return XR_ERROR_INITIALIZATION_FAILED;
    *out = handle<XrInstance>(&all);
    return XR_SUCCESS;
}
FN(DestroyInstance, XrInstance) { return XR_SUCCESS; }
FN(GetInstanceProperties, XrInstance, XrInstanceProperties *to) {
    to->runtimeVersion = XR_MAKE_VERSION(0, 1, 0);
    std::strcpy(to->runtimeName, "Stand-in, not a headset");
    return XR_SUCCESS;
}
FN(PollEvent, XrInstance, XrEventDataBuffer *to) {
    const std::lock_guard<std::mutex> l(all.lock);
    if (all.events.empty()) return XR_EVENT_UNAVAILABLE;
    *reinterpret_cast<XrEventDataSessionStateChanged *>(to) = {XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED, nullptr, handle<XrSession>(&all), all.events.front(), now()};
    all.events.pop_front();
    return XR_SUCCESS;
}
#define NAME(name, value) case value: said = #name; break;
FN(ResultToString, XrInstance, XrResult r, char *to) {
    const char *said = "XR_UNKNOWN";
    switch (r) { XR_LIST_ENUM_XrResult(NAME) default: break; }
    std::snprintf(to, XR_MAX_RESULT_STRING_SIZE, "%s", said);
    return XR_SUCCESS;
}
FN(StructureTypeToString, XrInstance, XrStructureType, char *to) {
    std::strcpy(to, "XR_UNKNOWN_STRUCTURE_TYPE");
    return XR_SUCCESS;
}
FN(GetSystem, XrInstance, const XrSystemGetInfo *info, XrSystemId *to) {
    *to = 1;
    return info->formFactor == XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY ? XR_SUCCESS : XR_ERROR_FORM_FACTOR_UNSUPPORTED;
}
FN(GetSystemProperties, XrInstance, XrSystemId system, XrSystemProperties *to) {
    to->systemId = system;
    to->vendorId = 0;
    std::strcpy(to->systemName, "Stand-in, not a headset");
    to->graphicsProperties = {4096, 4096, 16};
    to->trackingProperties = {XR_TRUE, XR_TRUE};
    return XR_SUCCESS;
}
FN(EnumerateEnvironmentBlendModes, XrInstance, XrSystemId, XrViewConfigurationType, uint32_t room, uint32_t *n, XrEnvironmentBlendMode *to) {
    return list<XrEnvironmentBlendMode>({XR_ENVIRONMENT_BLEND_MODE_OPAQUE, XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND}, room, n, to);
}
FN(EnumerateViewConfigurations, XrInstance, XrSystemId, uint32_t room, uint32_t *n, XrViewConfigurationType *to) { return list<XrViewConfigurationType>({XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO}, room, n, to); }
FN(GetViewConfigurationProperties, XrInstance, XrSystemId, XrViewConfigurationType type, XrViewConfigurationProperties *to) {
    to->viewConfigurationType = type;
    to->fovMutable = XR_FALSE;
    return XR_SUCCESS;
}
FN(EnumerateViewConfigurationViews, XrInstance, XrSystemId, XrViewConfigurationType, uint32_t room, uint32_t *n, XrViewConfigurationView *to) {
    const XrViewConfigurationView one{XR_TYPE_VIEW_CONFIGURATION_VIEW, nullptr, WIDTH, WIDTH, HEIGHT, HEIGHT, 1, 4};
    return list<XrViewConfigurationView>({one, one}, room, n, to);
}
FN(GetOpenGLESGraphicsRequirementsKHR, XrInstance, XrSystemId, XrGraphicsRequirementsOpenGLESKHR *to) {
    to->minApiVersionSupported = XR_MAKE_VERSION(3, 0, 0);
    to->maxApiVersionSupported = XR_MAKE_VERSION(3, 2, 0);
    return XR_SUCCESS;
}
FN(CreateSession, XrInstance, const XrSessionCreateInfo *info, XrSession *out) {
    const auto *graphics = static_cast<const XrGraphicsBindingOpenGLESAndroidKHR *>(info->next);
    if (graphics == nullptr || graphics->type != XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR) return XR_ERROR_GRAPHICS_DEVICE_INVALID;
    all.display = graphics->display;
    all.app = graphics->context;
    say(XR_SESSION_STATE_IDLE);
    all.compositor = std::thread(compose);
    *out = handle<XrSession>(&all);
    return XR_SUCCESS;
}
FN(DestroySession, XrSession) {
    all.ends = true;
    if (all.compositor.joinable()) all.compositor.join();
    return XR_SUCCESS;
}
FN(BeginSession, XrSession, const XrSessionBeginInfo *) {
    const std::lock_guard<std::mutex> l(all.lock);
    for (const auto s : {XR_SESSION_STATE_SYNCHRONIZED, XR_SESSION_STATE_VISIBLE, XR_SESSION_STATE_FOCUSED}) say(s);
    return XR_SUCCESS;
}
FN(EndSession, XrSession) {
    const std::lock_guard<std::mutex> l(all.lock);
    for (const auto s : {XR_SESSION_STATE_IDLE, XR_SESSION_STATE_EXITING}) say(s);
    return XR_SUCCESS;
}
FN(RequestExitSession, XrSession) {
    const std::lock_guard<std::mutex> l(all.lock);
    for (const auto s : {XR_SESSION_STATE_VISIBLE, XR_SESSION_STATE_SYNCHRONIZED, XR_SESSION_STATE_STOPPING}) say(s);
    return XR_SUCCESS;
}

FN(EnumerateReferenceSpaces, XrSession, uint32_t room, uint32_t *n, XrReferenceSpaceType *to) { return list<XrReferenceSpaceType>({XR_REFERENCE_SPACE_TYPE_VIEW, XR_REFERENCE_SPACE_TYPE_LOCAL, XR_REFERENCE_SPACE_TYPE_STAGE}, room, n, to); }
FN(CreateReferenceSpace, XrSession, const XrReferenceSpaceCreateInfo *info, XrSpace *out) {
    XrPosef offset = info->poseInReferenceSpace;
    if (info->referenceSpaceType == XR_REFERENCE_SPACE_TYPE_STAGE) offset.position.y -= 1.6F;
    *out = handle<XrSpace>(new Space{info->referenceSpaceType == XR_REFERENCE_SPACE_TYPE_VIEW ? Space::VIEW : Space::LOCAL, 0, offset});
    return XR_SUCCESS;
}
FN(CreateActionSpace, XrSession, const XrActionSpaceCreateInfo *info, XrSpace *out) {
    const bool right = info->subactionPath != XR_NULL_PATH && all.path_names[info->subactionPath].find("right") != std::string::npos;
    *out = handle<XrSpace>(new Space{Space::HAND, right ? 1 : 0, info->poseInActionSpace});
    return XR_SUCCESS;
}
XrPosef in_room(XrSpace space, int64_t at) {
    const Space &s = *reinterpret_cast<Space *>(space);
    return times(s.kind == Space::VIEW ? head(at) : s.kind == Space::HAND ? hand(s.side, at) : NOWHERE, s.offset);
}
FN(LocateSpace, XrSpace space, XrSpace base, XrTime at, XrSpaceLocation *to) {
    to->locationFlags = 15;
    to->pose = times(inverse(in_room(base, at)), in_room(space, at));
    return XR_SUCCESS;
}
FN(DestroySpace, XrSpace space) {
    delete reinterpret_cast<Space *>(space);
    return XR_SUCCESS;
}
FN(LocateViews, XrSession, const XrViewLocateInfo *info, XrViewState *state, uint32_t room, uint32_t *n, XrView *to) {
    *n = 2;
    state->viewStateFlags = 15;
    if (room == 0) return XR_SUCCESS;
    const XrPosef middle = times(inverse(in_room(info->space, info->displayTime)), head(info->displayTime));
    for (int i = 0; i < 2; i++) {
        const float side = i == 0 ? -1.0F : 1.0F, out = static_cast<float>(50 * DEGREE), in = static_cast<float>(42 * DEGREE), high = static_cast<float>(46 * DEGREE);
        to[i].pose = times(middle, {{0, 0, 0, 1}, {side * 0.0315F, 0, 0}});
        to[i].fov = {i == 0 ? -out : -in, i == 0 ? in : out, high, -high};
    }
    return XR_SUCCESS;
}

FN(EnumerateSwapchainFormats, XrSession, uint32_t room, uint32_t *n, int64_t *to) { return list<int64_t>({GL_SRGB8_ALPHA8, GL_RGBA8}, room, n, to); }
FN(CreateSwapchain, XrSession, const XrSwapchainCreateInfo *info, XrSwapchain *out) {
    auto *c = new Chain;
    c->target = info->arraySize > 1 ? GL_TEXTURE_2D_ARRAY : GL_TEXTURE_2D;
    glGenTextures(PICTURES, c->images);
    for (const GLuint image : c->images) {
        glBindTexture(c->target, image);
        if (info->arraySize > 1) glTexStorage3D(c->target, 1, static_cast<GLenum>(info->format), static_cast<GLsizei>(info->width), static_cast<GLsizei>(info->height), static_cast<GLsizei>(info->arraySize));
        else glTexStorage2D(c->target, 1, static_cast<GLenum>(info->format), static_cast<GLsizei>(info->width), static_cast<GLsizei>(info->height));
    }
    glBindTexture(c->target, 0);
    *out = handle<XrSwapchain>(c);
    return XR_SUCCESS;
}
FN(DestroySwapchain, XrSwapchain) { return XR_SUCCESS; }
FN(EnumerateSwapchainImages, XrSwapchain chain, uint32_t room, uint32_t *n, XrSwapchainImageBaseHeader *to) {
    *n = PICTURES;
    for (uint32_t i = 0; i < room; i++) reinterpret_cast<XrSwapchainImageOpenGLESKHR *>(to)[i].image = reinterpret_cast<Chain *>(chain)->images[i];
    return XR_SUCCESS;
}
FN(AcquireSwapchainImage, XrSwapchain chain, const XrSwapchainImageAcquireInfo *, uint32_t *to) {
    auto &c = *reinterpret_cast<Chain *>(chain);
    *to = c.next;
    c.held.push_back(c.next);
    c.next = (c.next + 1) % PICTURES;
    return XR_SUCCESS;
}
FN(WaitSwapchainImage, XrSwapchain chain, const XrSwapchainImageWaitInfo *) {
    const auto &c = *reinterpret_cast<Chain *>(chain);
    const GLuint image = c.images[c.held.front()];
    std::unique_lock<std::mutex> l(all.lock);
    all.change.wait_for(l, std::chrono::seconds(1), [&] {
        const auto in = [&](const Picture &p) { return p.eyes[0].image == image || p.eyes[1].image == image; };
        return !in(all.shown) && std::none_of(all.waiting.begin(), all.waiting.end(), in);
    });
    return XR_SUCCESS;
}
FN(ReleaseSwapchainImage, XrSwapchain chain, const XrSwapchainImageReleaseInfo *) {
    reinterpret_cast<Chain *>(chain)->held.pop_front();
    return XR_SUCCESS;
}

// The app begins at a beat; its picture is taken at the next one and is seen `lag` after that
FN(WaitFrame, XrSession, const XrFrameWaitInfo *, XrFrameState *to) {
    std::unique_lock<std::mutex> l(all.lock);
    all.change.wait_for(l, std::chrono::seconds(1), [] { return all.beat > all.waited; });
    all.waited = all.beat;
    all.promised = std::max(all.beat + all.period + all.lag, all.promised + all.period / 2);
    to->predictedDisplayTime = all.promised;
    to->predictedDisplayPeriod = all.period;
    to->shouldRender = XR_TRUE;
    return XR_SUCCESS;
}
FN(BeginFrame, XrSession, const XrFrameBeginInfo *) { return XR_SUCCESS; }
FN(EndFrame, XrSession, const XrFrameEndInfo *info) {
    for (uint32_t i = 0; i < info->layerCount; i++) {
        if (info->layers[i]->type != XR_TYPE_COMPOSITION_LAYER_PROJECTION) continue;
        const auto &layer = *reinterpret_cast<const XrCompositionLayerProjection *>(info->layers[i]);
        Picture p;
        for (uint32_t e = 0; e < 2; e++) {
            const auto &image = layer.views[e].subImage;
            const auto &c = *reinterpret_cast<Chain *>(image.swapchain);
            p.eyes[e] = {c.images[(c.next + PICTURES - 1) % PICTURES], c.target, static_cast<int>(image.imageArrayIndex)};
        }
        p.done = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        p.meant = info->displayTime;
        p.through = info->environmentBlendMode == XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND;
        glFlush();
        const std::lock_guard<std::mutex> l(all.lock);
        all.waiting.push_back(p);
    }
    return XR_SUCCESS;
}

FN(StringToPath, XrInstance, const char *s, XrPath *to) {
    const auto [at, added] = all.paths.try_emplace(s, all.path_names.size());
    if (added) all.path_names.emplace_back(s);
    *to = at->second;
    return XR_SUCCESS;
}
FN(PathToString, XrInstance, XrPath p, uint32_t room, uint32_t *n, char *to) { return text(all.path_names[p], room, n, to); }
FN(CreateActionSet, XrInstance, const XrActionSetCreateInfo *, XrActionSet *out) {
    *out = handle<XrActionSet>(&all);
    return XR_SUCCESS;
}
FN(DestroyActionSet, XrActionSet) { return XR_SUCCESS; }
FN(CreateAction, XrActionSet, const XrActionCreateInfo *info, XrAction *out) {
    *out = handle<XrAction>(new int(0));
    all.actions[*out] = info->actionType;
    return XR_SUCCESS;
}
FN(DestroyAction, XrAction) { return XR_SUCCESS; }
FN(SuggestInteractionProfileBindings, XrInstance, const XrInteractionProfileSuggestedBinding *) { return XR_SUCCESS; }
FN(AttachSessionActionSets, XrSession, const XrSessionActionSetsAttachInfo *) { return XR_SUCCESS; }
FN(GetCurrentInteractionProfile, XrSession, XrPath, XrInteractionProfileState *to) {
    to->interactionProfile = XR_NULL_PATH;
    return XR_SUCCESS;
}
FN(SyncActions, XrSession, const XrActionsSyncInfo *) { return XR_SUCCESS; }
FN(GetActionStateBoolean, XrSession, const XrActionStateGetInfo *, XrActionStateBoolean *to) {
    to->currentState = to->changedSinceLastSync = XR_FALSE;
    to->isActive = XR_TRUE;
    return XR_SUCCESS;
}
FN(GetActionStateFloat, XrSession, const XrActionStateGetInfo *, XrActionStateFloat *to) {
    to->currentState = 0.5F + 0.4F * static_cast<float>(std::sin(static_cast<double>(now() % 4'000'000'000LL) * 1e-9 * M_PI / 2));
    to->isActive = XR_TRUE;
    return XR_SUCCESS;
}
FN(GetActionStateVector2f, XrSession, const XrActionStateGetInfo *, XrActionStateVector2f *to) {
    to->currentState = {0, 0};
    to->isActive = XR_TRUE;
    return XR_SUCCESS;
}
FN(GetActionStatePose, XrSession, const XrActionStateGetInfo *, XrActionStatePose *to) {
    to->isActive = XR_TRUE;
    return XR_SUCCESS;
}
FN(EnumerateBoundSourcesForAction, XrSession, const XrBoundSourcesForActionEnumerateInfo *, uint32_t, uint32_t *n, XrPath *) {
    *n = 0;
    return XR_SUCCESS;
}
FN(GetInputSourceLocalizedName, XrSession, const XrInputSourceLocalizedNameGetInfo *, uint32_t room, uint32_t *n, char *to) { return text("", room, n, to); }
FN(ApplyHapticFeedback, XrSession, const XrHapticActionInfo *, const XrHapticBaseHeader *) { return XR_SUCCESS; }
FN(StopHapticFeedback, XrSession, const XrHapticActionInfo *) { return XR_SUCCESS; }
FN(ConvertTimespecTimeToTimeKHR, XrInstance, const timespec *t, XrTime *to) {
    *to = t->tv_sec * 1'000'000'000LL + t->tv_nsec;
    return XR_SUCCESS;
}
FN(ConvertTimeToTimespecTimeKHR, XrInstance, XrTime t, timespec *to) {
    *to = {static_cast<time_t>(t / 1'000'000'000), static_cast<long>(t % 1'000'000'000)};
    return XR_SUCCESS;
}
FN(InitializeLoaderKHR, const XrLoaderInitInfoBaseHeaderKHR *) { return XR_SUCCESS; }

FN(GetInstanceProcAddr, XrInstance, const char *name, PFN_xrVoidFunction *out) {
#define HAS(f) {"xr" #f, reinterpret_cast<PFN_xrVoidFunction>(f)}
    static const std::unordered_map<std::string, PFN_xrVoidFunction> functions{
        HAS(GetInstanceProcAddr), HAS(EnumerateInstanceExtensionProperties), HAS(CreateInstance), HAS(DestroyInstance), HAS(GetInstanceProperties), HAS(PollEvent), HAS(ResultToString), HAS(StructureTypeToString), HAS(GetSystem),
        HAS(GetSystemProperties), HAS(EnumerateEnvironmentBlendModes), HAS(EnumerateViewConfigurations), HAS(GetViewConfigurationProperties), HAS(EnumerateViewConfigurationViews), HAS(GetOpenGLESGraphicsRequirementsKHR),
        HAS(CreateSession), HAS(DestroySession), HAS(BeginSession), HAS(EndSession), HAS(RequestExitSession), HAS(EnumerateReferenceSpaces), HAS(CreateReferenceSpace), HAS(CreateActionSpace), HAS(LocateSpace), HAS(DestroySpace),
        HAS(LocateViews), HAS(EnumerateSwapchainFormats), HAS(CreateSwapchain), HAS(DestroySwapchain), HAS(EnumerateSwapchainImages), HAS(AcquireSwapchainImage), HAS(WaitSwapchainImage), HAS(ReleaseSwapchainImage), HAS(WaitFrame),
        HAS(BeginFrame), HAS(EndFrame), HAS(StringToPath), HAS(PathToString), HAS(CreateActionSet), HAS(DestroyActionSet), HAS(CreateAction), HAS(DestroyAction), HAS(SuggestInteractionProfileBindings), HAS(AttachSessionActionSets),
        HAS(GetCurrentInteractionProfile), HAS(SyncActions), HAS(GetActionStateBoolean), HAS(GetActionStateFloat), HAS(GetActionStateVector2f), HAS(GetActionStatePose), HAS(EnumerateBoundSourcesForAction),
        HAS(GetInputSourceLocalizedName), HAS(ApplyHapticFeedback), HAS(StopHapticFeedback), HAS(ConvertTimespecTimeToTimeKHR), HAS(ConvertTimeToTimespecTimeKHR), HAS(InitializeLoaderKHR)};
    const auto found = functions.find(name);
    *out = found == functions.end() ? nullptr : found->second;
    return *out == nullptr ? XR_ERROR_FUNCTION_UNSUPPORTED : XR_SUCCESS;
}
}  // namespace

extern "C" __attribute__((visibility("default"))) XRAPI_ATTR XrResult XRAPI_CALL xrNegotiateLoaderRuntimeInterface(const XrNegotiateLoaderInfo *, XrNegotiateRuntimeRequest *to) {
    to->runtimeInterfaceVersion = XR_CURRENT_LOADER_RUNTIME_VERSION;
    to->runtimeApiVersion = XR_MAKE_VERSION(1, 0, 0);
    to->getInstanceProcAddr = GetInstanceProcAddr;
    return XR_SUCCESS;
}
