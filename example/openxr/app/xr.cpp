// One thread owns the EGL context and the OpenXR session, and is the only one that calls either. Node.js runs on another thread and never sees them:
// it is asked for a scene, writes matrices into memory that both know, and says when they are there.
#include "../../embed.h"
#include <EGL/egl.h>
#include <EGL/eglext.h>
#include <GLES3/gl3.h>
#include <GLES2/gl2ext.h>
#include <android/log.h>
#include <jni.h>
#include <node_api.h>
#include <sys/resource.h>
#include <time.h>
#include <unistd.h>
#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES
#define XR_USE_TIMESPEC
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <mutex>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace {
#define LOG(...) __android_log_print(ANDROID_LOG_INFO, "openxr-example", __VA_ARGS__)

JavaVM *vm = nullptr;
jobject activity = nullptr;

double seconds(clockid_t clock) {
    timespec t{};
    clock_gettime(clock, &t);
    return static_cast<double>(t.tv_sec) + static_cast<double>(t.tv_nsec) * 1e-9;
}
double now() { return seconds(CLOCK_MONOTONIC); }

// ---- The memory that both threads know. JavaScript makes it (scene.mjs has the same numbers); every hand-over goes through `lock`.

constexpr int SLOTS = 3, VIEWS = 2, HANDS = 2, JOINTS = XR_HAND_JOINT_COUNT_EXT;
// What a question holds, in 32-bit floats: the moment it is for and how long a frame lasts (s), extra work to do (ms), each view (place, turn, field), each hand (there, place, turn, trigger, stick), each hand's joints (there, place and size)
constexpr int VIEW = 11, HAND = 11, HAND_JOINTS = 1 + JOINTS * 4, QUESTION = 3 + VIEWS * VIEW + HANDS * HAND + HANDS * HAND_JOINTS;
constexpr int BOX = 16;  // Three rows of a matrix and a color
enum Mode { LOCKSTEP = 0, AHEAD = 1, AHEAD_EARLY = 2 };
enum Column { STEP, MODE, LOAD, FRAME, DISPLAY_TIME, PERIOD, WOKE, LOCATED, SUBMITTED, JS_MS, WAITED_MS, CPU_MS, GPU_MS, FRESH, MOVED_DEG, WRONG_DEG, WRONG_MM, COLUMNS };

struct Shared {
    float *questions = nullptr, *boxes = nullptr;
    double *spent = nullptr, *rows = nullptr;
    const int32_t *plan = nullptr;
    int capacity = 0, lines = 0, steps = 0;
    std::mutex lock;
    std::condition_variable asks, gives;
    uint32_t asked = 0, given = 0, taken = 0;
    int counts[SLOTS] = {0, 0, 0};
    bool ends = false;
    std::string fault, about;
} &shared = *new Shared;

uint32_t ask() {
    const std::lock_guard<std::mutex> l(shared.lock);
    shared.asked++;
    shared.asks.notify_one();
    return shared.asked;
}
bool answered(double until) {
    std::unique_lock<std::mutex> l(shared.lock);
    const auto ready = [] { return shared.given == shared.asked; };
    if (!ready()) shared.gives.wait_for(l, std::chrono::duration<double>(std::max(0.0, until - now())), ready);
    return ready();
}

// ---- Small mathematics

using Matrix = std::array<float, 16>;
Matrix times(const Matrix &a, const Matrix &b) {
    Matrix out{};
    for (int c = 0; c < 4; c++)
        for (int r = 0; r < 4; r++)
            for (int k = 0; k < 4; k++) out[c * 4 + r] += a[k * 4 + r] * b[c * 4 + k];
    return out;
}
// OpenGL's projection and the inverse of the eye's pose
Matrix view_projection(const XrView &v) {
    const float l = std::tan(v.fov.angleLeft), r = std::tan(v.fov.angleRight), d = std::tan(v.fov.angleDown), u = std::tan(v.fov.angleUp), near = 0.05F, far = 50.0F;
    const Matrix projection{2 / (r - l), 0, 0, 0, 0, 2 / (u - d), 0, 0, (r + l) / (r - l), (u + d) / (u - d), -(far + near) / (far - near), -1, 0, 0, -2 * far * near / (far - near), 0};
    const auto [x, y, z, w] = v.pose.orientation;
    const auto &p = v.pose.position;
    const float axes[3][3] = {{1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w)}, {2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w)}, {2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)}};
    Matrix back{};
    for (int i = 0; i < 3; i++) {
        for (int k = 0; k < 3; k++) back[k * 4 + i] = axes[i][k];
        back[12 + i] = -(axes[i][0] * p.x + axes[i][1] * p.y + axes[i][2] * p.z);
    }
    back[15] = 1;
    return times(projection, back);
}
double degrees_between(const XrQuaternionf &a, const XrQuaternionf &b) {
    // By the difference, not by the arc cosine: that has no digits left for small angles
    const double s = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0 ? -1 : 1;
    const double x = a.x - s * b.x, y = a.y - s * b.y, z = a.z - s * b.z, w = a.w - s * b.w;
    return 4 * std::asin(std::min(1.0, std::sqrt(x * x + y * y + z * z + w * w) / 2)) * 180 / M_PI;
}
double millimetres_between(const XrVector3f &a, const XrVector3f &b) { return 1000 * std::hypot(a.x - b.x, a.y - b.y, a.z - b.z); }

// ---- The session

using Views = std::array<XrView, VIEWS>;
Views no_views() { return {XrView{XR_TYPE_VIEW}, XrView{XR_TYPE_VIEW}}; }

struct Session {
    XrInstance instance = XR_NULL_HANDLE;
    XrSystemId system = XR_NULL_SYSTEM_ID;
    XrSession session = XR_NULL_HANDLE;
    XrSpace local = XR_NULL_HANDLE;
    std::set<std::string> names;
    XrEnvironmentBlendMode blend = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    bool running = false, over = false, leaving = false;
    PFN_xrConvertTimeToTimespecTimeKHR to_timespec = nullptr;

    EGLDisplay display = EGL_NO_DISPLAY;
    EGLConfig config = nullptr;
    EGLContext context = EGL_NO_CONTEXT;

    // One image with a layer for each eye, or, where the device has none such, an image for each eye
    struct Chain {
        XrSwapchain handle = XR_NULL_HANDLE;
        std::vector<XrSwapchainImageOpenGLESKHR> images;
        uint32_t now_on = 0;
    };
    std::vector<Chain> chains;
    int width = 0, height = 0, samples = 1;
    bool multiview = false, timer = false;
    GLuint depth = 0, program = 0, cube = 0, uniform = 0;
    // One for each picture that may be on its way, so that the driver never has to wait for or copy one that is still read
    std::array<GLuint, SLOTS> arrays{}, buffers{};
    std::array<std::vector<GLuint>, VIEWS> targets;  // By pass (with multiview there is one) and by image
    std::deque<std::pair<GLuint, double *>> clocks;
    std::vector<GLuint> spare_clocks;

    XrActionSet actions = XR_NULL_HANDLE;
    XrAction grip = XR_NULL_HANDLE, trigger = XR_NULL_HANDLE, stick = XR_NULL_HANDLE;
    XrPath sides[HANDS] = {XR_NULL_PATH, XR_NULL_PATH};
    XrSpace grips[HANDS] = {XR_NULL_HANDLE, XR_NULL_HANDLE};
    XrHandTrackerEXT trackers[HANDS] = {XR_NULL_HANDLE, XR_NULL_HANDLE};
    PFN_xrLocateHandJointsEXT locate_joints = nullptr;
    XrPassthroughLayerFB passthrough = XR_NULL_HANDLE;

    void check(XrResult r, const char *what) const {
        if (XR_SUCCEEDED(r)) return;
        char text[XR_MAX_RESULT_STRING_SIZE] = "";
        if (instance != XR_NULL_HANDLE) xrResultToString(instance, r, text);
        throw std::runtime_error(std::string(what) + ": " + (text[0] != 0 ? text : std::to_string(r)));
    }
    template <typename F>
    F function(const char *name) const {
        F f = nullptr;
        check(xrGetInstanceProcAddr(instance, name, reinterpret_cast<PFN_xrVoidFunction *>(&f)), name);
        return f;
    }
    bool has(const char *name) const { return names.count(name) != 0; }
    double clock(XrTime t) const {
        timespec at{};
        if (to_timespec == nullptr || XR_FAILED(to_timespec(instance, t, &at))) return NAN;
        return static_cast<double>(at.tv_sec) + static_cast<double>(at.tv_nsec) * 1e-9;
    }
    XrPath path(const char *text) const {
        XrPath p = XR_NULL_PATH;
        check(xrStringToPath(instance, text, &p), text);
        return p;
    }

    void open_instance() {
        const auto initialize = [&] {
            PFN_xrInitializeLoaderKHR f = nullptr;
            check(xrGetInstanceProcAddr(XR_NULL_HANDLE, "xrInitializeLoaderKHR", reinterpret_cast<PFN_xrVoidFunction *>(&f)), "xrInitializeLoaderKHR");
            return f;
        }();
        XrLoaderInitInfoAndroidKHR loader{XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR, nullptr, vm, activity};
        check(initialize(reinterpret_cast<XrLoaderInitInfoBaseHeaderKHR *>(&loader)), "xrInitializeLoaderKHR");
        uint32_t n = 0;
        check(xrEnumerateInstanceExtensionProperties(nullptr, 0, &n, nullptr), "No OpenXR runtime");
        std::vector<XrExtensionProperties> offered(n, {XR_TYPE_EXTENSION_PROPERTIES});
        check(xrEnumerateInstanceExtensionProperties(nullptr, n, &n, offered.data()), "Extensions");
        // The first two it cannot do without. Everything else is used only where the runtime names it.
        const char *const wanted[] = {XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME, XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME, XR_KHR_CONVERT_TIMESPEC_TIME_EXTENSION_NAME,
                                      XR_KHR_ANDROID_THREAD_SETTINGS_EXTENSION_NAME, XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME, XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME,
                                      XR_FB_SWAPCHAIN_UPDATE_STATE_EXTENSION_NAME, XR_FB_FOVEATION_EXTENSION_NAME, XR_FB_FOVEATION_CONFIGURATION_EXTENSION_NAME,
                                      XR_FB_PASSTHROUGH_EXTENSION_NAME, XR_EXT_HAND_TRACKING_EXTENSION_NAME, XR_META_TOUCH_CONTROLLER_PLUS_EXTENSION_NAME};
        std::vector<const char *> on;
        for (const char *name : wanted) {
            const bool there = std::any_of(offered.begin(), offered.end(), [&](const auto &e) { return std::strcmp(e.extensionName, name) == 0; });
            if (there) on.push_back(name);
            if (there) names.insert(name);
        }
        XrInstanceCreateInfoAndroidKHR android{XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR, nullptr, vm, activity};
        XrInstanceCreateInfo info{XR_TYPE_INSTANCE_CREATE_INFO, &android, 0, {"OpenXR example", 1, "", 0, XR_API_VERSION_1_0}, 0, nullptr, static_cast<uint32_t>(on.size()), on.data()};
        check(xrCreateInstance(&info, &instance), "xrCreateInstance");
        XrInstanceProperties about{XR_TYPE_INSTANCE_PROPERTIES};
        check(xrGetInstanceProperties(instance, &about), "xrGetInstanceProperties");
        shared.about = std::string(about.runtimeName) + " " + std::to_string(XR_VERSION_MAJOR(about.runtimeVersion)) + "." + std::to_string(XR_VERSION_MINOR(about.runtimeVersion)) + "." + std::to_string(XR_VERSION_PATCH(about.runtimeVersion));
        const XrSystemGetInfo head{XR_TYPE_SYSTEM_GET_INFO, nullptr, XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY};
        check(xrGetSystem(instance, &head, &system), "xrGetSystem");
        if (has(XR_KHR_CONVERT_TIMESPEC_TIME_EXTENSION_NAME)) to_timespec = function<PFN_xrConvertTimeToTimespecTimeKHR>("xrConvertTimeToTimespecTimeKHR");
    }

    void open_context() {
        display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
        eglInitialize(display, nullptr, nullptr);
        const EGLint wanted[] = {EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT, EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 0, EGL_NONE};
        const EGLint version[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE}, small[] = {EGL_WIDTH, 1, EGL_HEIGHT, 1, EGL_NONE};
        EGLint n = 0;
        if (!eglChooseConfig(display, wanted, &config, 1, &n) || n < 1) throw std::runtime_error("No configuration for OpenGL ES 3");
        context = eglCreateContext(display, config, EGL_NO_CONTEXT, version);
        // No window: the runtime has it. A surface of one pixel is there only because not every driver takes none.
        const EGLSurface aside = eglCreatePbufferSurface(display, config, small);
        if (!eglMakeCurrent(display, aside, aside, context)) throw std::runtime_error("No context of OpenGL ES 3");
    }

    void open_session() {
        // The runtime must be asked for this before a session, whatever the answer is
        XrGraphicsRequirementsOpenGLESKHR needs{XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR};
        check(function<PFN_xrGetOpenGLESGraphicsRequirementsKHR>("xrGetOpenGLESGraphicsRequirementsKHR")(instance, system, &needs), "Graphics requirements");
        XrGraphicsBindingOpenGLESAndroidKHR graphics{XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR, nullptr, display, config, context};
        const XrSessionCreateInfo info{XR_TYPE_SESSION_CREATE_INFO, &graphics, 0, system};
        check(xrCreateSession(instance, &info, &session), "xrCreateSession");
        XrReferenceSpaceCreateInfo space{XR_TYPE_REFERENCE_SPACE_CREATE_INFO, nullptr, XR_REFERENCE_SPACE_TYPE_LOCAL, {{0, 0, 0, 1}, {0, 0, 0}}};
        check(xrCreateReferenceSpace(session, &space, &local), "Local space");
        // See-through where the runtime has it, by one of its two ways
        uint32_t n = 0;
        check(xrEnumerateEnvironmentBlendModes(instance, system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &n, nullptr), "Blend modes");
        std::vector<XrEnvironmentBlendMode> modes(n);
        check(xrEnumerateEnvironmentBlendModes(instance, system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, n, &n, modes.data()), "Blend modes");
        if (std::count(modes.begin(), modes.end(), XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND) != 0) blend = XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND;
        else if (has(XR_FB_PASSTHROUGH_EXTENSION_NAME)) open_passthrough();
    }
    void open_passthrough() {
        XrPassthroughFB feature = XR_NULL_HANDLE;
        const XrPassthroughCreateInfoFB info{XR_TYPE_PASSTHROUGH_CREATE_INFO_FB, nullptr, XR_PASSTHROUGH_IS_RUNNING_AT_CREATION_BIT_FB};
        if (XR_FAILED(function<PFN_xrCreatePassthroughFB>("xrCreatePassthroughFB")(session, &info, &feature))) return;
        const XrPassthroughLayerCreateInfoFB layer{XR_TYPE_PASSTHROUGH_LAYER_CREATE_INFO_FB, nullptr, feature, XR_PASSTHROUGH_IS_RUNNING_AT_CREATION_BIT_FB, XR_PASSTHROUGH_LAYER_PURPOSE_RECONSTRUCTION_FB};
        if (XR_FAILED(function<PFN_xrCreatePassthroughLayerFB>("xrCreatePassthroughLayerFB")(session, &layer, &passthrough))) passthrough = XR_NULL_HANDLE;
    }

    void open_input() {
        XrActionSetCreateInfo set{XR_TYPE_ACTION_SET_CREATE_INFO, nullptr, "play", "Play", 0};
        check(xrCreateActionSet(instance, &set, &actions), "xrCreateActionSet");
        sides[0] = path("/user/hand/left");
        sides[1] = path("/user/hand/right");
        const auto make = [&](XrAction &a, const char *name, XrActionType type) {
            XrActionCreateInfo info{XR_TYPE_ACTION_CREATE_INFO, nullptr, "", type, HANDS, sides, ""};
            std::strcpy(info.actionName, name);
            std::strcpy(info.localizedActionName, name);
            check(xrCreateAction(actions, &info, &a), name);
        };
        make(grip, "grip", XR_ACTION_TYPE_POSE_INPUT);
        make(trigger, "trigger", XR_ACTION_TYPE_FLOAT_INPUT);
        make(stick, "stick", XR_ACTION_TYPE_VECTOR2F_INPUT);
        struct Profile {
            const char *name, *trigger, *stick;
        };
        const Profile profiles[] = {{"/interaction_profiles/khr/simple_controller", "/input/select/click", nullptr},
                                    {"/interaction_profiles/oculus/touch_controller", "/input/trigger/value", "/input/thumbstick"},
                                    {"/interaction_profiles/microsoft/motion_controller", "/input/trigger/value", "/input/thumbstick"},
                                    {has(XR_META_TOUCH_CONTROLLER_PLUS_EXTENSION_NAME) ? "/interaction_profiles/meta/touch_controller_plus" : nullptr, "/input/trigger/value", "/input/thumbstick"}};
        for (const Profile &p : profiles) {
            if (p.name == nullptr) continue;
            std::vector<XrActionSuggestedBinding> all;
            for (const char *side : {"/user/hand/left", "/user/hand/right"}) {
                const std::string at = side;
                all.push_back({grip, path((at + "/input/grip/pose").c_str())});
                all.push_back({trigger, path((at + p.trigger).c_str())});
                if (p.stick != nullptr) all.push_back({stick, path((at + p.stick).c_str())});
            }
            const XrInteractionProfileSuggestedBinding info{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING, nullptr, path(p.name), static_cast<uint32_t>(all.size()), all.data()};
            check(xrSuggestInteractionProfileBindings(instance, &info), p.name);
        }
        const XrSessionActionSetsAttachInfo attach{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO, nullptr, 1, &actions};
        check(xrAttachSessionActionSets(session, &attach), "xrAttachSessionActionSets");
        for (int i = 0; i < HANDS; i++) {
            const XrActionSpaceCreateInfo info{XR_TYPE_ACTION_SPACE_CREATE_INFO, nullptr, grip, sides[i], {{0, 0, 0, 1}, {0, 0, 0}}};
            check(xrCreateActionSpace(session, &info, &grips[i]), "xrCreateActionSpace");
        }
        if (!has(XR_EXT_HAND_TRACKING_EXTENSION_NAME)) return;
        XrSystemHandTrackingPropertiesEXT hands{XR_TYPE_SYSTEM_HAND_TRACKING_PROPERTIES_EXT};
        XrSystemProperties about{XR_TYPE_SYSTEM_PROPERTIES, &hands};
        if (XR_FAILED(xrGetSystemProperties(instance, system, &about)) || !hands.supportsHandTracking) return;
        const auto create = function<PFN_xrCreateHandTrackerEXT>("xrCreateHandTrackerEXT");
        for (int i = 0; i < HANDS; i++) {
            const XrHandTrackerCreateInfoEXT info{XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT, nullptr, i == 0 ? XR_HAND_LEFT_EXT : XR_HAND_RIGHT_EXT, XR_HAND_JOINT_SET_DEFAULT_EXT};
            if (XR_FAILED(create(session, &info, &trackers[i]))) trackers[i] = XR_NULL_HANDLE;
        }
        locate_joints = function<PFN_xrLocateHandJointsEXT>("xrLocateHandJointsEXT");
    }

    // The runtime's own means, each only if it has it
    void tune(float hertz) {
        if (has(XR_FB_DISPLAY_REFRESH_RATE_EXTENSION_NAME)) {
            uint32_t n = 0;
            const auto list = function<PFN_xrEnumerateDisplayRefreshRatesFB>("xrEnumerateDisplayRefreshRatesFB");
            list(session, 0, &n, nullptr);
            std::vector<float> rates(n);
            list(session, n, &n, rates.data());
            float best = 0;
            for (float r : rates) if (r <= hertz + 0.5F) best = std::max(best, r);
            if (best > 0) function<PFN_xrRequestDisplayRefreshRateFB>("xrRequestDisplayRefreshRateFB")(session, best);
        }
        if (has(XR_EXT_PERFORMANCE_SETTINGS_EXTENSION_NAME)) {
            const auto level = function<PFN_xrPerfSettingsSetPerformanceLevelEXT>("xrPerfSettingsSetPerformanceLevelEXT");
            for (const auto domain : {XR_PERF_SETTINGS_DOMAIN_CPU_EXT, XR_PERF_SETTINGS_DOMAIN_GPU_EXT}) level(session, domain, XR_PERF_SETTINGS_LEVEL_SUSTAINED_HIGH_EXT);
        }
        if (has(XR_KHR_ANDROID_THREAD_SETTINGS_EXTENSION_NAME)) {
            const auto is = function<PFN_xrSetAndroidApplicationThreadKHR>("xrSetAndroidApplicationThreadKHR");
            is(session, XR_ANDROID_THREAD_TYPE_RENDERER_MAIN_KHR, static_cast<uint32_t>(gettid()));
            is(session, XR_ANDROID_THREAD_TYPE_APPLICATION_MAIN_KHR, static_cast<uint32_t>(node_thread));
        }
    }
    static inline int node_thread = 0;

    bool can_foveate() const { return has(XR_FB_SWAPCHAIN_UPDATE_STATE_EXTENSION_NAME) && has(XR_FB_FOVEATION_EXTENSION_NAME) && has(XR_FB_FOVEATION_CONFIGURATION_EXTENSION_NAME); }
    void open_images() {
        std::array<XrViewConfigurationView, VIEWS> views{XrViewConfigurationView{XR_TYPE_VIEW_CONFIGURATION_VIEW}, XrViewConfigurationView{XR_TYPE_VIEW_CONFIGURATION_VIEW}};
        uint32_t n = 0;
        check(xrEnumerateViewConfigurationViews(instance, system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, VIEWS, &n, views.data()), "Views");
        width = static_cast<int>(views[0].recommendedImageRectWidth);
        height = static_cast<int>(views[0].recommendedImageRectHeight);
        check(xrEnumerateSwapchainFormats(session, 0, &n, nullptr), "Formats");
        std::vector<int64_t> formats(n);
        check(xrEnumerateSwapchainFormats(session, n, &n, formats.data()), "Formats");
        const int64_t format = std::count(formats.begin(), formats.end(), GL_SRGB8_ALPHA8) != 0 ? GL_SRGB8_ALPHA8 : GL_RGBA8;
        XrSwapchainCreateInfoFoveationFB bins{XR_TYPE_SWAPCHAIN_CREATE_INFO_FOVEATION_FB, nullptr, XR_SWAPCHAIN_CREATE_FOVEATION_SCALED_BIN_BIT_FB};
        XrSwapchainCreateInfo info{XR_TYPE_SWAPCHAIN_CREATE_INFO, can_foveate() ? &bins : nullptr, 0, XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_SAMPLED_BIT, format, 1, static_cast<uint32_t>(width), static_cast<uint32_t>(height), 1, VIEWS, 1};
        XrSwapchain made = XR_NULL_HANDLE;
        if (XR_SUCCEEDED(xrCreateSwapchain(session, &info, &made))) {
            chains.push_back({made, {}, 0});
        } else {
            LOG("no image with two layers on this device: one for each eye");
            info.arraySize = 1;
            for (int eye = 0; eye < VIEWS; eye++) {
                check(xrCreateSwapchain(session, &info, &made), "xrCreateSwapchain");
                chains.push_back({made, {}, 0});
            }
        }
        for (Chain &c : chains) {
            if (can_foveate()) foveate(c.handle);
            check(xrEnumerateSwapchainImages(c.handle, 0, &n, nullptr), "Images");
            c.images.assign(n, {XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR});
            check(xrEnumerateSwapchainImages(c.handle, n, &n, reinterpret_cast<XrSwapchainImageBaseHeader *>(c.images.data())), "Images");
        }
    }
    void foveate(XrSwapchain chain) const {
        XrFoveationLevelProfileCreateInfoFB level{XR_TYPE_FOVEATION_LEVEL_PROFILE_CREATE_INFO_FB, nullptr, XR_FOVEATION_LEVEL_MEDIUM_FB, 0, XR_FOVEATION_DYNAMIC_LEVEL_ENABLED_FB};
        const XrFoveationProfileCreateInfoFB profile{XR_TYPE_FOVEATION_PROFILE_CREATE_INFO_FB, &level};
        XrSwapchainStateFoveationFB state{XR_TYPE_SWAPCHAIN_STATE_FOVEATION_FB};
        if (XR_SUCCEEDED(function<PFN_xrCreateFoveationProfileFB>("xrCreateFoveationProfileFB")(session, &profile, &state.profile)))
            function<PFN_xrUpdateSwapchainFB>("xrUpdateSwapchainFB")(chain, reinterpret_cast<XrSwapchainStateBaseHeaderFB *>(&state));
    }

    // ---- Drawing

    static GLuint shader(GLenum kind, const std::string &text) {
        const GLuint id = glCreateShader(kind);
        const char *at = text.c_str();
        glShaderSource(id, 1, &at, nullptr);
        glCompileShader(id);
        GLint fine = 0;
        glGetShaderiv(id, GL_COMPILE_STATUS, &fine);
        if (fine != 0) return id;
        char why[1024] = "";
        glGetShaderInfoLog(id, sizeof why, nullptr, why);
        throw std::runtime_error(why);
    }
    int passes() const { return multiview ? 1 : VIEWS; }
    void open_drawing() {
        const char *can = reinterpret_cast<const char *>(glGetString(GL_EXTENSIONS));
        const auto names_it = [&](const char *name) { return can != nullptr && (std::string(can) + " ").find(std::string(name) + " ") != std::string::npos; };
        multiview = chains.size() == 1 && names_it("GL_OVR_multiview2");
        timer = names_it("GL_EXT_disjoint_timer_query");
        const auto both = reinterpret_cast<PFNGLFRAMEBUFFERTEXTUREMULTIVIEWOVRPROC>(eglGetProcAddress("glFramebufferTextureMultiviewOVR"));
        const auto in_tile = reinterpret_cast<PFNGLFRAMEBUFFERTEXTUREMULTISAMPLEMULTIVIEWOVRPROC>(eglGetProcAddress("glFramebufferTextureMultisampleMultiviewOVR"));
        if (multiview && names_it("GL_OVR_multiview_multisampled_render_to_texture") && in_tile != nullptr) samples = 4;

        glGenTextures(1, &depth);
        glBindTexture(GL_TEXTURE_2D_ARRAY, depth);
        glTexStorage3D(GL_TEXTURE_2D_ARRAY, 1, GL_DEPTH_COMPONENT24, width, height, VIEWS);
        // With multiview one target reaches both layers. Without it, one for each eye and everything drawn twice.
        for (int eye = 0; eye < passes(); eye++) {
            for (const auto &image : chains[eye % chains.size()].images) {
                GLuint &target = targets[eye].emplace_back();
                glGenFramebuffers(1, &target);
                glBindFramebuffer(GL_DRAW_FRAMEBUFFER, target);
                const auto attach = [&](GLenum where, GLuint texture) {
                    if (samples > 1) in_tile(GL_DRAW_FRAMEBUFFER, where, texture, 0, samples, 0, VIEWS);
                    else if (multiview) both(GL_DRAW_FRAMEBUFFER, where, texture, 0, 0, VIEWS);
                    else glFramebufferTextureLayer(GL_DRAW_FRAMEBUFFER, where, texture, 0, eye);
                };
                if (chains.size() == 1) attach(GL_COLOR_ATTACHMENT0, image.image);
                else glFramebufferTexture2D(GL_DRAW_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, image.image, 0);
                attach(GL_DEPTH_ATTACHMENT, depth);
                if (const GLenum how = glCheckFramebufferStatus(GL_DRAW_FRAMEBUFFER); how != GL_FRAMEBUFFER_COMPLETE) throw std::runtime_error("The target is not complete: " + std::to_string(how));
            }
        }

        const std::string head = multiview ? "#version 300 es\n#extension GL_OVR_multiview2 : require\nlayout(num_views = 2) in;\n#define EYE gl_ViewID_OVR\n" : "#version 300 es\nuniform int eye;\n#define EYE eye\n";
        program = glCreateProgram();
        glAttachShader(program, shader(GL_VERTEX_SHADER, head + R"(
layout(std140) uniform Eyes { mat4 view_projection[2]; };
layout(location = 0) in vec3 corner;
layout(location = 1) in vec3 normal;
layout(location = 2) in vec4 row0;
layout(location = 3) in vec4 row1;
layout(location = 4) in vec4 row2;
layout(location = 5) in vec4 color;
out vec3 shade;
void main() {
    vec4 at = vec4(corner, 1.0);
    gl_Position = view_projection[EYE] * vec4(dot(row0, at), dot(row1, at), dot(row2, at), 1.0);
    vec3 n = normalize(vec3(dot(row0.xyz, normal), dot(row1.xyz, normal), dot(row2.xyz, normal)));
    shade = color.rgb * (0.35 + 0.65 * max(0.0, dot(n, vec3(0.36, 0.8, 0.48))));
})"));
        glAttachShader(program, shader(GL_FRAGMENT_SHADER, "#version 300 es\nprecision mediump float;\nin vec3 shade;\nout vec4 seen;\nvoid main() { seen = vec4(shade, 1.0); }"));
        glLinkProgram(program);
        GLint fine = 0;
        glGetProgramiv(program, GL_LINK_STATUS, &fine);
        if (fine == 0) throw std::runtime_error("The program does not link");
        glUniformBlockBinding(program, glGetUniformBlockIndex(program, "Eyes"), 0);
        glGenBuffers(1, &uniform);
        glBindBufferBase(GL_UNIFORM_BUFFER, 0, uniform);
        glBufferData(GL_UNIFORM_BUFFER, sizeof(Matrix) * VIEWS, nullptr, GL_DYNAMIC_DRAW);

        // A box of one metre, standing on nothing: six sides, two triangles each
        std::vector<float> corners;
        for (int axis = 0; axis < 3; axis++)
            for (const float side : {-0.5F, 0.5F})
                for (const auto &[a, b] : {std::pair{-0.5F, -0.5F}, {0.5F, -0.5F}, {0.5F, 0.5F}, {-0.5F, -0.5F}, {0.5F, 0.5F}, {-0.5F, 0.5F}}) {
                    float p[3] = {0, 0, 0}, q[3] = {0, 0, 0};
                    p[axis] = side;
                    p[(axis + 1) % 3] = side > 0 ? a : b;
                    p[(axis + 2) % 3] = side > 0 ? b : a;
                    q[axis] = side * 2;
                    corners.insert(corners.end(), {p[0], p[1], p[2], q[0], q[1], q[2]});
                }
        glGenBuffers(1, &cube);
        glGenVertexArrays(SLOTS, arrays.data());
        glGenBuffers(SLOTS, buffers.data());
        for (int s = 0; s < SLOTS; s++) {
            glBindVertexArray(arrays[s]);
            glBindBuffer(GL_ARRAY_BUFFER, cube);
            if (s == 0) glBufferData(GL_ARRAY_BUFFER, static_cast<GLsizeiptr>(corners.size() * 4), corners.data(), GL_STATIC_DRAW);
            for (int i = 0; i < 2; i++) glVertexAttribPointer(i, 3, GL_FLOAT, GL_FALSE, 24, reinterpret_cast<void *>(static_cast<intptr_t>(i * 12)));
            glBindBuffer(GL_ARRAY_BUFFER, buffers[s]);
            glBufferData(GL_ARRAY_BUFFER, shared.capacity * BOX * 4, nullptr, GL_DYNAMIC_DRAW);
            for (int i = 0; i < 4; i++) glVertexAttribPointer(2 + i, 4, GL_FLOAT, GL_FALSE, BOX * 4, reinterpret_cast<void *>(static_cast<intptr_t>(i * 16)));
            for (int i = 0; i < 6; i++) glEnableVertexAttribArray(i);
            for (int i = 2; i < 6; i++) glVertexAttribDivisor(i, 1);
        }
        LOG("drawing %dx%d for each eye, multiview %d, samples %d, %s", width, height, multiview, samples, reinterpret_cast<const char *>(glGetString(GL_RENDERER)));
    }

    // The boxes of an answer go up before the eyes are asked for: that part does not depend on them
    void upload(int slot) const {
        glBindBuffer(GL_ARRAY_BUFFER, buffers[slot]);
        glBufferSubData(GL_ARRAY_BUFFER, 0, shared.counts[slot] * BOX * 4, shared.boxes + slot * shared.capacity * BOX);
    }
    void draw(int slot, const Views &views, double *gpu) {
        if (timer) {
            if (spare_clocks.empty()) glGenQueries(1, &spare_clocks.emplace_back());
            glBeginQuery(GL_TIME_ELAPSED_EXT, spare_clocks.back());
        }
        const Matrix eyes[VIEWS] = {view_projection(views[0]), view_projection(views[1])};
        glBindBuffer(GL_UNIFORM_BUFFER, uniform);
        glBufferSubData(GL_UNIFORM_BUFFER, 0, sizeof eyes, eyes);
        glUseProgram(program);
        glBindVertexArray(arrays[slot]);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_CULL_FACE);
        glViewport(0, 0, width, height);
        const bool through = blend == XR_ENVIRONMENT_BLEND_MODE_ALPHA_BLEND || passthrough != XR_NULL_HANDLE;
        for (int eye = 0; eye < passes(); eye++) {
            glBindFramebuffer(GL_DRAW_FRAMEBUFFER, targets[eye][chains[eye % chains.size()].now_on]);
            if (!multiview) glUniform1i(glGetUniformLocation(program, "eye"), eye);
            // Nothing at all where the room is to be seen
            if (through) glClearColor(0, 0, 0, 0);
            else glClearColor(0.02F, 0.03F, 0.05F, 1);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
            glDrawArraysInstanced(GL_TRIANGLES, 0, 36, shared.counts[slot]);
            // The depth never leaves the tile memory
            const GLenum gone = GL_DEPTH_ATTACHMENT;
            glInvalidateFramebuffer(GL_DRAW_FRAMEBUFFER, 1, &gone);
        }
        if (timer) {
            glEndQuery(GL_TIME_ELAPSED_EXT);
            clocks.emplace_back(spare_clocks.back(), gpu);
            spare_clocks.pop_back();
        }
        glFlush();
    }
    void read_clocks() {
        while (!clocks.empty()) {
            const auto [clock, into] = clocks.front();
            GLuint done = 0, ns = 0;
            glGetQueryObjectuiv(clock, GL_QUERY_RESULT_AVAILABLE, &done);
            if (done == 0) return;
            glGetQueryObjectuiv(clock, GL_QUERY_RESULT, &ns);
            *into = ns * 1e-6;
            spare_clocks.push_back(clock);
            clocks.pop_front();
        }
    }

    // ---- One question to JavaScript: when it will be seen, from where, and what the hands do

    Views locate(XrTime at) const {
        Views views = no_views();
        XrViewState state{XR_TYPE_VIEW_STATE};
        uint32_t n = 0;
        const XrViewLocateInfo info{XR_TYPE_VIEW_LOCATE_INFO, nullptr, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, at, local};
        check(xrLocateViews(session, &info, &state, VIEWS, &n, views.data()), "xrLocateViews");
        for (XrView &v : views) if ((state.viewStateFlags & XR_VIEW_STATE_ORIENTATION_VALID_BIT) == 0) v.pose = {{0, 0, 0, 1}, {0, 0, 0}};
        return views;
    }
    void write(int slot, XrTime at, XrDuration period, int load, const Views &views) {
        float *to = shared.questions + slot * QUESTION;
        const auto put = [&](std::initializer_list<float> all) { to = std::copy(all.begin(), all.end(), to); };
        const auto pose = [&](const XrPosef &p) { put({p.position.x, p.position.y, p.position.z, p.orientation.x, p.orientation.y, p.orientation.z, p.orientation.w}); };
        if (began == 0) began = at;
        put({static_cast<float>(static_cast<double>(at - began) * 1e-9), static_cast<float>(static_cast<double>(period) * 1e-9), static_cast<float>(load)});
        for (const XrView &v : views) {
            pose(v.pose);
            put({v.fov.angleLeft, v.fov.angleRight, v.fov.angleUp, v.fov.angleDown});
        }
        const XrActiveActionSet active{actions, XR_NULL_PATH};
        const XrActionsSyncInfo sync{XR_TYPE_ACTIONS_SYNC_INFO, nullptr, 1, &active};
        const bool heard = xrSyncActions(session, &sync) == XR_SUCCESS;  // Not without the focus
        for (int i = 0; i < HANDS; i++) {
            XrSpaceLocation where{XR_TYPE_SPACE_LOCATION, nullptr, 0, {{0, 0, 0, 1}, {0, 0, 0}}};
            XrActionStateFloat pulled{XR_TYPE_ACTION_STATE_FLOAT};
            XrActionStateVector2f pushed{XR_TYPE_ACTION_STATE_VECTOR2F};
            if (heard) {
                XrActionStateGetInfo get{XR_TYPE_ACTION_STATE_GET_INFO, nullptr, trigger, sides[i]};
                xrGetActionStateFloat(session, &get, &pulled);
                get.action = stick;
                xrGetActionStateVector2f(session, &get, &pushed);
                xrLocateSpace(grips[i], local, at, &where);
            }
            put({(where.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT) != 0 ? 1.0F : 0.0F});
            pose(where.pose);
            put({pulled.currentState, pushed.currentState.x, pushed.currentState.y});
        }
        for (const XrHandTrackerEXT tracker : trackers) {
            XrHandJointLocationEXT joints[JOINTS];
            XrHandJointLocationsEXT all{XR_TYPE_HAND_JOINT_LOCATIONS_EXT, nullptr, XR_FALSE, JOINTS, joints};
            const XrHandJointsLocateInfoEXT info{XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT, nullptr, local, at};
            const bool there = tracker != XR_NULL_HANDLE && XR_SUCCEEDED(locate_joints(tracker, &info, &all)) && all.isActive;
            put({there ? 1.0F : 0.0F});
            for (const auto &j : joints) {
                if (there) put({j.pose.position.x, j.pose.position.y, j.pose.position.z, j.radius});
                else put({0, 0, 0, 0});
            }
        }
    }
    XrTime began = 0;

    // ---- Frames

    void hear() {
        for (;;) {
            XrEventDataBuffer event{XR_TYPE_EVENT_DATA_BUFFER};
            if (xrPollEvent(instance, &event) != XR_SUCCESS) return;
            if (event.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) over = true;
            if (event.type != XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) continue;
            const XrSessionState state = reinterpret_cast<XrEventDataSessionStateChanged *>(&event)->state;
            LOG("session state %d", state);
            if (state == XR_SESSION_STATE_READY) {
                const XrSessionBeginInfo info{XR_TYPE_SESSION_BEGIN_INFO, nullptr, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO};
                check(xrBeginSession(session, &info), "xrBeginSession");
                running = true;
            } else if (state == XR_SESSION_STATE_STOPPING) {
                running = false;
                check(xrEndSession(session), "xrEndSession");
            } else if (state == XR_SESSION_STATE_EXITING || state == XR_SESSION_STATE_LOSS_PENDING) {
                over = true;
            }
        }
    }

    void submit(XrTime at, const Views *views) const {
        std::array<XrCompositionLayerProjectionView, VIEWS> eyes{};
        XrCompositionLayerProjection scene{XR_TYPE_COMPOSITION_LAYER_PROJECTION, nullptr, XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT, local, VIEWS, eyes.data()};
        const XrCompositionLayerPassthroughFB room{XR_TYPE_COMPOSITION_LAYER_PASSTHROUGH_FB, nullptr, XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT, XR_NULL_HANDLE, passthrough};
        std::vector<const XrCompositionLayerBaseHeader *> layers;
        if (views != nullptr) {
            for (uint32_t i = 0; i < VIEWS; i++) eyes[i] = {XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW, nullptr, (*views)[i].pose, (*views)[i].fov, {chains[i % chains.size()].handle, {{0, 0}, {width, height}}, chains.size() == 1 ? i : 0}};
            if (passthrough != XR_NULL_HANDLE) layers.push_back(reinterpret_cast<const XrCompositionLayerBaseHeader *>(&room));
            layers.push_back(reinterpret_cast<const XrCompositionLayerBaseHeader *>(&scene));
        }
        const XrFrameEndInfo info{XR_TYPE_FRAME_END_INFO, nullptr, at, blend, static_cast<uint32_t>(layers.size()), layers.data()};
        check(xrEndFrame(session, &info), "xrEndFrame");
    }

    // Once a frame's moment is past, the runtime knows where the head really was: how wrong was the pose it was drawn for?
    struct Drawn {
        XrTime at;
        Views used;
        double *row;
    };
    std::deque<Drawn> drawn;
    void look_back() {
        while (!drawn.empty() && clock(drawn.front().at) < now() - 0.004) {
            const Drawn &d = drawn.front();
            const Views was = locate(d.at);
            d.row[WRONG_DEG] = degrees_between(d.used[0].pose.orientation, was[0].pose.orientation);
            d.row[WRONG_MM] = millimetres_between(d.used[0].pose.position, was[0].pose.position);
            drawn.pop_front();
        }
    }

    // The views and the time each answer was asked with, by its place
    Views given_views[SLOTS] = {no_views(), no_views(), no_views()};
    double given_located[SLOTS] = {0, 0, 0};
    void question(XrTime at, XrDuration period, int load) {
        const int slot = static_cast<int>((shared.asked + 1) % SLOTS);
        given_views[slot] = locate(at);
        given_located[slot] = now();
        write(slot, at, period, load, given_views[slot]);
        ask();
    }

    // The first frame of a step has no question from the one before. A runtime may want nothing drawn for a while: that frame comes only then.
    int asked_for = -1;
    void frame(int step, Mode mode, int load) {
        XrFrameState state{XR_TYPE_FRAME_STATE};
        check(xrWaitFrame(session, nullptr, &state), "xrWaitFrame");
        const double woke = now(), cpu = seconds(CLOCK_THREAD_CPUTIME_ID);
        check(xrBeginFrame(session, nullptr), "xrBeginFrame");
        if (!state.shouldRender) return submit(state.predictedDisplayTime, nullptr);
        const double period = static_cast<double>(state.predictedDisplayPeriod) * 1e-9;
        const uint32_t before = shared.taken;
        const bool first = asked_for != step;
        asked_for = step;
        double waited = 0;
        if (mode == LOCKSTEP || first) {
            // The answer still on its way belongs to the step before
            answered(now() + 1);
            question(state.predictedDisplayTime, state.predictedDisplayPeriod, load);
            const double from = now();
            if (!answered(now() + 1)) throw std::runtime_error("JavaScript does not answer");
            waited = now() - from;
            shared.taken = shared.asked;
            if (mode != LOCKSTEP) question(state.predictedDisplayTime + state.predictedDisplayPeriod, state.predictedDisplayPeriod, load);
        } else {
            // Its answer was asked for a frame ago. Late: wait half a frame, then draw the last one again, for the head has moved even if the scene has not.
            const double from = now();
            const bool there = answered(woke + period / 2);
            waited = now() - from;
            if (there) {
                shared.taken = shared.asked;
                question(state.predictedDisplayTime + state.predictedDisplayPeriod, state.predictedDisplayPeriod, load);
            }
        }
        const int slot = static_cast<int>(shared.taken % SLOTS);
        const bool fresh = shared.taken != before;
        if (fresh) upload(slot);

        const XrSwapchainImageWaitInfo patience{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO, nullptr, XR_INFINITE_DURATION};
        for (Chain &c : chains) {
            check(xrAcquireSwapchainImage(c.handle, nullptr, &c.now_on), "xrAcquireSwapchainImage");
            check(xrWaitSwapchainImage(c.handle, &patience), "xrWaitSwapchainImage");
        }

        // The last thing before the drawing: where the head will be by the newest knowledge
        Views used = given_views[slot];
        double located = given_located[slot];
        if (mode == AHEAD) {
            used = locate(state.predictedDisplayTime);
            located = now();
        }
        const bool keeps = shared.lines < rows;
        double nowhere[COLUMNS], *row = keeps ? shared.rows + static_cast<ptrdiff_t>(shared.lines) * COLUMNS : nowhere;
        std::fill(row, row + COLUMNS, NAN);
        // A time that is read later must not be written into a line that is no longer there
        draw(slot, used, keeps ? row + GPU_MS : &lost);
        for (const Chain &c : chains) check(xrReleaseSwapchainImage(c.handle, nullptr), "xrReleaseSwapchainImage");
        const double submitted = now();
        submit(state.predictedDisplayTime, &used);

        row[STEP] = step;
        row[MODE] = mode;
        row[LOAD] = load;
        row[FRAME] = frames++;
        row[DISPLAY_TIME] = clock(state.predictedDisplayTime);
        row[PERIOD] = period;
        row[WOKE] = woke;
        row[LOCATED] = located;
        row[SUBMITTED] = submitted;
        row[JS_MS] = shared.spent[slot];
        row[WAITED_MS] = waited * 1000;
        row[FRESH] = fresh ? 1 : 0;
        row[MOVED_DEG] = degrees_between(used[0].pose.orientation, given_views[slot][0].pose.orientation);
        row[CPU_MS] = (seconds(CLOCK_THREAD_CPUTIME_ID) - cpu) * 1000;
        if (keeps) {
            shared.lines++;
            if (to_timespec != nullptr) drawn.push_back({state.predictedDisplayTime, used, row});
        }
        read_clocks();
        look_back();
    }
    int frames = 0, rows = 0;
    double lost = 0;

    // The plan: mode, milliseconds of extra work in JavaScript, seconds; one after the other in one session
    void play(float hertz) {
        open_instance();
        open_context();
        open_session();
        open_input();
        open_images();
        open_drawing();
        tune(hertz);
        shared.about += std::string(" | ") + reinterpret_cast<const char *>(glGetString(GL_RENDERER)) + " | " + std::to_string(width) + "x" + std::to_string(height) + " x2 | multiview " + std::to_string(multiview) + ", samples " + std::to_string(samples) + " | blend " + std::to_string(blend) + (passthrough != XR_NULL_HANDLE ? " with passthrough" : "") + " | extensions";
        for (const auto &n : names) shared.about += " " + n;
        LOG("%s", shared.about.c_str());
        int step = 0;
        double until = 0;
        while (!over) {
            hear();
            if (!running) {
                std::this_thread::sleep_for(std::chrono::milliseconds(10));
                continue;
            }
            const bool first = until == 0;
            const int32_t *now_on = shared.plan + std::min(step, shared.steps - 1) * 3;
            if (first) until = now() + now_on[2];
            if (step < shared.steps) frame(step, static_cast<Mode>(now_on[0]), now_on[1]);
            else submit_nothing();
            if (step < shared.steps && now() >= until) {
                step++;
                until = 0;
                if (step == shared.steps) check(xrRequestExitSession(session), "xrRequestExitSession");
            }
        }
        glFinish();
        read_clocks();
        xrDestroySession(session);
        xrDestroyInstance(instance);
        eglMakeCurrent(display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
        eglReleaseThread();
    }
    // A session that is asked to end still wants its frames until it says so
    void submit_nothing() const {
        XrFrameState state{XR_TYPE_FRAME_STATE};
        check(xrWaitFrame(session, nullptr, &state), "xrWaitFrame");
        check(xrBeginFrame(session, nullptr), "xrBeginFrame");
        submit(state.predictedDisplayTime, nullptr);
    }
};

void session_thread(float hertz, int rows) {
    pthread_setname_np(pthread_self(), "xr");
    setpriority(PRIO_PROCESS, 0, -10);
    JNIEnv *env = nullptr;
    vm->AttachCurrentThread(&env, nullptr);
    std::string fault;
    try {
        auto &session = *new Session;  // It lives as long as the process: a one-shot example
        session.rows = rows;
        session.play(hertz);
    } catch (const std::exception &e) {
        fault = e.what();
        LOG("%s", e.what());
    }
    {
        const std::lock_guard<std::mutex> l(shared.lock);
        shared.fault = fault;
        shared.ends = true;
        shared.asks.notify_one();
    }
    // It waits for the end of the process. When it ended by itself, with Monado, it crashed in the clean-up of another library's thread-local data (docs/openxr.md).
    for (;;) pause();
}

// ---- What JavaScript calls

template <typename T>
T *memory(napi_env env, napi_value array, size_t *length = nullptr) {
    napi_typedarray_type type{};
    size_t n = 0, offset = 0;
    void *at = nullptr;
    napi_value buffer = nullptr;
    napi_get_typedarray_info(env, array, &type, &n, &at, &buffer, &offset);
    if (length != nullptr) *length = n;
    // Held for good: the other thread reads and writes it
    napi_ref forever = nullptr;
    napi_create_reference(env, array, 1, &forever);
    return static_cast<T *>(at);
}
// open(questions, boxes, spent, rows, plan, hertz)
napi_value open(napi_env env, napi_callback_info info) {
    size_t n = 6, boxes = 0, rows = 0, plan = 0;
    napi_value a[6];
    napi_get_cb_info(env, info, &n, a, nullptr, nullptr);
    shared.questions = memory<float>(env, a[0]);
    shared.boxes = memory<float>(env, a[1], &boxes);
    shared.spent = memory<double>(env, a[2]);
    shared.rows = memory<double>(env, a[3], &rows);
    shared.plan = memory<int32_t>(env, a[4], &plan);
    double hertz = 72;
    napi_get_value_double(env, a[5], &hertz);
    shared.capacity = static_cast<int>(boxes / BOX / SLOTS);
    shared.steps = static_cast<int>(plan / 3);
    Session::node_thread = gettid();
    setpriority(PRIO_PROCESS, 0, -8);
    std::thread(session_thread, static_cast<float>(hertz), static_cast<int>(rows / COLUMNS)).detach();
    return nullptr;
}
// next(): waits for a question and gives its number, or 0 when the session is over
napi_value next(napi_env env, napi_callback_info) {
    static uint32_t seen = 0;
    std::unique_lock<std::mutex> l(shared.lock);
    shared.asks.wait(l, [] { return shared.ends || shared.asked != seen; });
    if (!shared.fault.empty()) {
        napi_throw_error(env, nullptr, shared.fault.c_str());
        return nullptr;
    }
    seen = shared.asked;
    napi_value out = nullptr;
    napi_create_uint32(env, shared.ends ? 0 : seen, &out);
    return out;
}
// give(number, boxes)
napi_value give(napi_env env, napi_callback_info info) {
    size_t n = 2;
    napi_value a[2];
    uint32_t number = 0, count = 0;
    napi_get_cb_info(env, info, &n, a, nullptr, nullptr);
    napi_get_value_uint32(env, a[0], &number);
    napi_get_value_uint32(env, a[1], &count);
    const std::lock_guard<std::mutex> l(shared.lock);
    shared.counts[number % SLOTS] = static_cast<int>(std::min<uint32_t>(count, static_cast<uint32_t>(shared.capacity)));
    shared.given = number;
    shared.gives.notify_one();
    return nullptr;
}
// about(): [which runtime and how it is used, lines written]
napi_value about(napi_env env, napi_callback_info) {
    napi_value out = nullptr, text = nullptr, lines = nullptr;
    napi_create_array_with_length(env, 2, &out);
    napi_create_string_utf8(env, shared.about.c_str(), NAPI_AUTO_LENGTH, &text);
    napi_create_int32(env, shared.lines, &lines);
    napi_set_element(env, out, 0, text);
    napi_set_element(env, out, 1, lines);
    return out;
}
}  // namespace

NAPI_MODULE_INIT() {
    const napi_property_descriptor all[] = {
        {"open", nullptr, open, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"next", nullptr, next, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"give", nullptr, give, nullptr, nullptr, nullptr, napi_default, nullptr},
        {"about", nullptr, about, nullptr, nullptr, nullptr, napi_default, nullptr},
    };
    napi_define_properties(env, exports, std::size(all), all);
    return exports;
}

extern "C" JNIEXPORT jint JNICALL Java_org_example_xr_Xr_run(JNIEnv *env, jclass, jobject given, jstring home, jstring library, jstring plan) {
    const auto utf8 = [env](jstring s) {
        const char *at = env->GetStringUTFChars(s, nullptr);
        std::string out(at);
        env->ReleaseStringUTFChars(s, at);
        return out;
    };
    env->GetJavaVM(&vm);
    activity = env->NewGlobalRef(given);
    const std::string root = utf8(home);
    setenv("HOME", root.c_str(), 1);
    setenv("XR_PLAN", utf8(plan).c_str(), 1);
    if (chdir(root.c_str()) != 0) return 1;
    return runExample(root, utf8(library) + "/libxr.so", root + "/frames.csv");
}
