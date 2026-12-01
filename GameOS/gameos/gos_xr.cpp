// OpenXR presentation for the Meta Quest build: see gos_xr.h.
//
// The game draws as before into the default framebuffer (SDL's window
// surface): the whole frame, interface included. In VR the camera also
// draws each eye into its own swapchain image (bindEye) during that frame.
// present() copies the window's frame into the quad's swapchain and submits
// the eyes as a projection layer with the quad on top, in a space made from
// LOCAL with its origin where the head was when the headset last went on,
// facing the way it faced, or when the system last recentred (alignToHead).
// LOCAL alone stays wherever the headset was last recentred, which can be any
// direction.
//
// Controllers (pollInput, every frame): the pointing hand's ray becomes the
// mouse where it meets the quad, the sticks and buttons become keys (see
// gos_xr.h for the mapping), through GameOS's virtual mouse and keyboard.

#include "gos_xr.h"

#include "gameos.hpp"
#include "utils/graphics.h"
#include "utils/gl_utils.h"
#include "utils/table_anchor.h"
#include "utils/tga_writer.h"
#include "utils/vr_controls.h"
#include "utils/vr_eye.h"
#include "utils/vr_hud.h"

#include <EGL/egl.h>
#include <SDL2/SDL.h>
#include <jni.h>
#include "gos_input.h"      // after SDL, which it uses

#define XR_USE_PLATFORM_ANDROID
#define XR_USE_GRAPHICS_API_OPENGL_ES
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace gos_xr {

namespace {

// the quad: the game frame on a big screen ahead without eyes; with them the
// interface alone (the window has no world then), see-through, where the
// player looks down at the battle, facing them
const float kScreenDistance = 1.5f;
const float kScreenWidth = 2.0f;
const float kHudDistance = 1.5f;
const float kHudDown = 0.52f;           // radians below the horizon (30 degrees)
const float kHudWidth = 2.0f;
// the tabletop's: 20 degrees above the horizon and narrower (placed by hand
// in a Quest 2 on 2026-11-16 at 17 degrees, twice, both times stopped by the
// old 17 degree limit, and 1.54 m wide)
const float kTableHudDown = -0.35f;
const float kTableHudWidth = 1.6f;
// how far above the horizon the quad may be moved (45 degrees)
const float kHudHighest = -0.79f;
// a controller's aim pose lying on a table is about this far above it (m)
const float kTableControllerHeight = 0.03f;

// the pointer stays this many of the game's screen pixels inside its edges,
// where the game would scroll the map (the sticks do that)
const float kPointerMargin = 12.0f;

// the pointer's beam: its width, and its length when it meets nothing; the
// dot's size where it meets the quad (metres)
const float kBeamWidth = 0.006f;
const float kBeamLength = 1.5f;
const float kDotSize = 0.025f;

// How long after a mission's last game step its command keys still go through:
// long enough for the 30 Hz step and a slow frame, at 72 frames a second.
const int kOrdersFrames = 20;

// the controllers' buttons that are not per hand
enum Button { BUTTON_A, BUTTON_B, BUTTON_X, BUTTON_Y, BUTTON_MENU, BUTTON_LEFT_STICK, BUTTON_RIGHT_STICK, BUTTON_COUNT };

// What the pointer is on: the interface on the quad (where its alpha shows
// something drawn), the world (through the quad's see-through parts, or
// beside it), or nothing (no controller pose).
enum PointerTarget { TARGET_NONE, TARGET_HUD, TARGET_WORLD };
// the window's alpha above which the quad shows interface
const float kInterfaceAlpha = 0.1f;
// how near (on the game's screen, 0 to 1) the alpha's reading must be to the
// world pick for it to count
const float kAlphaNear = 0.01f;

// The window frame's alpha at up to two points (the quad under the ray, and
// where the world pick lands on the game's screen), read back without
// waiting: each frame's request is read on a later frame, once the GPU has
// finished it.
struct AlphaProbe {
    static const int kSlots = 3;
    GLuint pbo[kSlots] = {};
    GLsync fence[kSlots] = {};
    bool wanted[kSlots][2] = {};
    float worldAt[kSlots][2] = {};     // where the world point was read
    int next = 0;
};

struct Image {
    XrSwapchain swapchain = XR_NULL_HANDLE;
    int32_t width = 0, height = 0;
    std::vector<XrSwapchainImageOpenGLESKHR> images;
    GLuint fbo = 0;
    GLuint depth = 0;           // eyes only
    bool acquired = false;
    uint32_t index = 0;         // the image acquire() attached
    int mips = 1;               // mip levels (the interface panel: vr_hud::mipLevels)
};

struct State {
    XrInstance instance = XR_NULL_HANDLE;
    XrSystemId system = XR_NULL_SYSTEM_ID;
    XrSession session = XR_NULL_HANDLE;
    XrSpace space = XR_NULL_HANDLE;
    Image quad;
    Image eyes[2];
    bool useEyes = false;
    // the eyes' multisampling (MC2_XR_MSAA, default 4; 1 = off), rendered
    // to texture and resolved by the tiler (GL_EXT_multisampled_render_to_texture)
    int samples = 1;
    PFNGLFRAMEBUFFERTEXTURE2DMULTISAMPLEEXTPROC framebufferTexture2DMultisample = nullptr;
    PFNGLRENDERBUFFERSTORAGEMULTISAMPLEEXTPROC renderbufferStorageMultisample = nullptr;
    bool running = false;
    bool exit = false;
    // MC2_XR_HUD_EVERY_FRAME=1 redraws the interface on every headset frame
    bool hudEveryFrame = false;
    bool hudRestAllowed = false;    // a mission's interface asked last frame (hudDue)
    bool hudIsDue = true;           // this frame's interface is to be drawn
    bool hudChanged = true;         // a game step since it last reached the headset
    int framesSinceHud = 0;
    bool quadHasImage = false;      // the quad's swapchain has a released image
    int quadLayoutWidth = 0;        // the layout that image was drawn at (0: none yet)
    int quadLayoutHeight = 0;
    // this frame
    bool frameBegun = false;
    XrFrameState frame = {};
    // the space everything is in (space) is LOCAL (localSpace) moved to the
    // head, once its pose is known and not before alignAfter (alignToHead)
    XrSpace localSpace = XR_NULL_HANDLE;
    bool alignPending = true;
    XrTime alignAfter = 0;
    bool focused = false;
    bool presenceKnown = false; // the runtime reports the headset going on
    bool userPresent = true;    // false only when the runtime says so
    bool alignWhenSettled = false;  // just put on: see alignToHead
    bool sessionFocused = false;
    bool sessionVisible = false;
    bool alignedWithoutFocus = false;
    vr_controls::HeadSettle settle;
    XrView views[2] = {};
    bool viewsValid = false;
    // debugging (MC2_XR_POSE, MC2_XR_SHOT)
    bool fixedPose = false;
    XrQuaternionf fixedOrientation = {};
    int shotFrame = -1;
    int eyeFrames = 0;
    // the quad: placed at hudYaw from hudOrigin (MC2_XR_HUD, button A)
    XrSpace viewSpace = XR_NULL_HANDLE;     // the head
    float hudOrigin[3] = {0.0f, 0.0f, 0.0f};
    float hudYaw = 0.0f;
    float hudDistance = kHudDistance;
    float hudDown = kHudDown;
    float hudWidth = kHudWidth;
    vr_controls::Pose hud = {};
    bool hudAdjusted = false;
    // controllers: 0 left hand, 1 right
    XrActionSet actionSet = XR_NULL_HANDLE;
    XrPath hands[2] = {XR_NULL_PATH, XR_NULL_PATH};
    XrAction aimAction = XR_NULL_HANDLE;
    XrAction selectAction = XR_NULL_HANDLE;
    XrAction contextAction = XR_NULL_HANDLE;
    XrAction stickAction = XR_NULL_HANDLE;
    XrAction buttonActions[BUTTON_COUNT] = {};
    XrSpace aimSpaces[2] = {XR_NULL_HANDLE, XR_NULL_HANDLE};
    int pointingHand = 1;
    bool selectDown[2] = {false, false};
    bool contextDown[2] = {false, false};
    bool pulling[2] = {false, false};   // trigger or grip on its way down
    vr_controls::ClickHold clickHold;
    bool buttonDown[BUTTON_COUNT] = {};
    // the right stick click's patterns (click: select visible, double click:
    // next force group, long press: new group) and its chord with X (previous
    // group); see the controls in planning/future-features/VR-TABLETOP.md
    vr_controls::PressPattern rightStickPress;
    vr_controls::Chord groupChord;
    vr_controls::Chord chatChord;     // Y + right stick click: chat (Return)
    vr_controls::TapQueue taps;     // the keys those press, held until the game reads them
    uint32_t stickActions = 0;
    // the left stick clicked in: force fire, or pushed, a called shot
    // (numpad 8, 2, 4, 6: head, legs, left and right arm)
    vr_controls::StickAim stickAim;
    vr_controls::StickScroll stickScroll;   // the right stick scrolling a list on the interface
    bool pointerHeld = false;       // a button went down with the pointer on a target
    uint32_t heldButtons = 0;       // the pointing hand's, as mouse button bits
    uint32_t ignoredButtons = 0;    // pressed with no target, not yet let go
    PointerTarget target = TARGET_NONE;
    PointerTarget pressTarget = TARGET_NONE;    // kept while a button is held
    float hudU = 0.5f, hudV = 0.5f; // the quad under the ray, when on it
    bool onQuad = false;
    // the game's world pick (gos_SetVRWorldPointer): where on its screen
    // (0 to 1) and how far along the ray (metres); stale after a frame
    // without an answer
    bool worldValid = false;
    float worldX = 0.0f, worldY = 0.0f, worldMetres = 0.0f;
    int worldAge = 0;
    int ordersAge = kOrdersFrames;  // headset frames since a mission took orders
    // the window's alpha at the quad point and at the world pick
    AlphaProbe probe;
    float hudAlpha = 1.0f;
    float worldAlpha = 0.0f;
    float worldAlphaX = -1.0f, worldAlphaY = -1.0f;  // where it was read
    // the held click's point in the world (LOCAL space), for the beam and dot
    float heldWorldPoint[3] = {0.0f, 0.0f, 0.0f};
    // the pointer drawn as a beam and a dot (layers over the quad), shown
    // while the game has the controllers
    Image beamImage;
    Image dotImage;
    Image aimDotImage;      // yellow: while the left stick aims a called shot
    bool pointerImagesReady = false;
    bool pointerVisible = false;
    float pointerX = 0.0f, pointerY = 0.0f;
    // tabletop (MC2_XR_TABLE=1, AR-TABLETOP.md): the battle on a table in the
    // room, the eyes and the pointer handed to the game in the table's frame,
    // the room shown round it by passthrough where the headset has it
    bool tabletop = false;
    table_anchor::Settings tableSettings = {table_anchor::kDefaultScale,
            table_anchor::kDefaultDistance, table_anchor::kDefaultDrop};
    table_anchor::Table table = {{0.0f, -table_anchor::kDefaultDrop, -table_anchor::kDefaultDistance}, 0.0f};
    bool tableZooming = false;              // the right stick is changing the scale
    bool passthroughAvailable = false;      // the runtime has XR_FB_passthrough
    XrPassthroughFB passthrough = XR_NULL_HANDLE;
    XrPassthroughLayerFB passthroughLayer = XR_NULL_HANDLE;
    // the eyes' alpha made 1 wherever the world drew, 0 elsewhere (fillAlpha)
    GLuint alphaProgram = 0;
    GLuint alphaVao = 0;
};
State g;

// an OpenXR input or output struct: zeroed, with its type set
template<typename T> T xrStruct(XrStructureType type)
{
    T s;
    memset(&s, 0, sizeof(s));
    s.type = type;
    return s;
}

bool ok(XrResult r, const char* what)
{
    if(XR_SUCCEEDED(r))
        return true;
    char text[XR_MAX_RESULT_STRING_SIZE] = "";
    if(g.instance != XR_NULL_HANDLE)
        xrResultToString(g.instance, r, text);
    printf("[XR] %s failed: %d %s\n", what, (int)r, text);
    return false;
}

bool initLoader(JavaVM* vm, jobject activity)
{
    PFN_xrInitializeLoaderKHR initializeLoader = nullptr;
    if(!ok(xrGetInstanceProcAddr(XR_NULL_HANDLE, "xrInitializeLoaderKHR",
                (PFN_xrVoidFunction*)&initializeLoader), "xrGetInstanceProcAddr(xrInitializeLoaderKHR)"))
        return false;
    XrLoaderInitInfoAndroidKHR info = xrStruct<XrLoaderInitInfoAndroidKHR>(XR_TYPE_LOADER_INIT_INFO_ANDROID_KHR);
    info.applicationVM = vm;
    info.applicationContext = activity;
    return ok(initializeLoader((const XrLoaderInitInfoBaseHeaderKHR*)&info), "xrInitializeLoaderKHR");
}

bool createInstance(JavaVM* vm, jobject activity)
{
    std::vector<const char*> extensions = {
        XR_KHR_ANDROID_CREATE_INSTANCE_EXTENSION_NAME,
        XR_KHR_OPENGL_ES_ENABLE_EXTENSION_NAME,
    };
    // optional: when the headset goes on a head (see alignToHead), and for
    // the tabletop, the room through the cameras
    bool presence = false;
    uint32_t available = 0;
    if(XR_SUCCEEDED(xrEnumerateInstanceExtensionProperties(nullptr, 0, &available, nullptr))) {
        std::vector<XrExtensionProperties> properties(available, xrStruct<XrExtensionProperties>(XR_TYPE_EXTENSION_PROPERTIES));
        if(XR_SUCCEEDED(xrEnumerateInstanceExtensionProperties(nullptr, available, &available, properties.data()))) {
            for(const XrExtensionProperties& property : properties) {
                if(strcmp(property.extensionName, XR_EXT_USER_PRESENCE_EXTENSION_NAME) == 0) {
                    extensions.push_back(XR_EXT_USER_PRESENCE_EXTENSION_NAME);
                    presence = true;
                }
                // for the tabletop, which the options can turn on later
                if(strcmp(property.extensionName, XR_FB_PASSTHROUGH_EXTENSION_NAME) == 0) {
                    extensions.push_back(XR_FB_PASSTHROUGH_EXTENSION_NAME);
                    g.passthroughAvailable = true;
                }
            }
        }
    }
    printf("[XR] user presence: %s\n", presence ? "available" : "not available");
    printf("[XR] passthrough: %s\n", g.passthroughAvailable ? "available" : "not available");
    XrInstanceCreateInfoAndroidKHR android = xrStruct<XrInstanceCreateInfoAndroidKHR>(XR_TYPE_INSTANCE_CREATE_INFO_ANDROID_KHR);
    android.applicationVM = vm;
    android.applicationActivity = activity;

    XrInstanceCreateInfo info = xrStruct<XrInstanceCreateInfo>(XR_TYPE_INSTANCE_CREATE_INFO);
    info.next = &android;
    strncpy(info.applicationInfo.applicationName, "MechCommander 2", XR_MAX_APPLICATION_NAME_SIZE - 1);
    info.applicationInfo.applicationVersion = 1;
    strncpy(info.applicationInfo.engineName, "MC2 GameOS", XR_MAX_ENGINE_NAME_SIZE - 1);
    info.applicationInfo.apiVersion = XR_API_VERSION_1_0;
    info.enabledExtensionCount = (uint32_t)extensions.size();
    info.enabledExtensionNames = extensions.data();
    if(!ok(xrCreateInstance(&info, &g.instance), "xrCreateInstance"))
        return false;

    XrInstanceProperties props = xrStruct<XrInstanceProperties>(XR_TYPE_INSTANCE_PROPERTIES);
    if(XR_SUCCEEDED(xrGetInstanceProperties(g.instance, &props)))
        printf("[XR] runtime: %s %u.%u.%u\n", props.runtimeName,
                XR_VERSION_MAJOR(props.runtimeVersion), XR_VERSION_MINOR(props.runtimeVersion),
                XR_VERSION_PATCH(props.runtimeVersion));
    return true;
}

bool createSession()
{
    XrSystemGetInfo systemInfo = xrStruct<XrSystemGetInfo>(XR_TYPE_SYSTEM_GET_INFO);
    systemInfo.formFactor = XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    if(!ok(xrGetSystem(g.instance, &systemInfo, &g.system), "xrGetSystem"))
        return false;

    // required before xrCreateSession
    PFN_xrGetOpenGLESGraphicsRequirementsKHR getRequirements = nullptr;
    if(!ok(xrGetInstanceProcAddr(g.instance, "xrGetOpenGLESGraphicsRequirementsKHR",
                (PFN_xrVoidFunction*)&getRequirements), "xrGetInstanceProcAddr(GLES requirements)"))
        return false;
    XrGraphicsRequirementsOpenGLESKHR requirements = xrStruct<XrGraphicsRequirementsOpenGLESKHR>(XR_TYPE_GRAPHICS_REQUIREMENTS_OPENGL_ES_KHR);
    if(!ok(getRequirements(g.instance, g.system, &requirements), "xrGetOpenGLESGraphicsRequirementsKHR"))
        return false;

    // SDL's context: the binding needs its display, config and context
    XrGraphicsBindingOpenGLESAndroidKHR binding = xrStruct<XrGraphicsBindingOpenGLESAndroidKHR>(XR_TYPE_GRAPHICS_BINDING_OPENGL_ES_ANDROID_KHR);
    binding.display = eglGetCurrentDisplay();
    binding.context = eglGetCurrentContext();
    EGLint configId = 0;
    eglQueryContext(binding.display, binding.context, EGL_CONFIG_ID, &configId);
    const EGLint attribs[] = {EGL_CONFIG_ID, configId, EGL_NONE};
    EGLint count = 0;
    if(!eglChooseConfig(binding.display, attribs, &binding.config, 1, &count) || count != 1) {
        printf("[XR] no EGL config for the current context\n");
        return false;
    }

    XrSessionCreateInfo info = xrStruct<XrSessionCreateInfo>(XR_TYPE_SESSION_CREATE_INFO);
    info.next = &binding;
    info.systemId = g.system;
    if(!ok(xrCreateSession(g.instance, &info, &g.session), "xrCreateSession"))
        return false;

    XrReferenceSpaceCreateInfo spaceInfo = xrStruct<XrReferenceSpaceCreateInfo>(XR_TYPE_REFERENCE_SPACE_CREATE_INFO);
    spaceInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    spaceInfo.poseInReferenceSpace.orientation.w = 1.0f;
    if(!ok(xrCreateReferenceSpace(g.session, &spaceInfo, &g.space), "xrCreateReferenceSpace"))
        return false;
    if(!ok(xrCreateReferenceSpace(g.session, &spaceInfo, &g.localSpace), "xrCreateReferenceSpace"))
        return false;
    spaceInfo.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_VIEW;
    return ok(xrCreateReferenceSpace(g.session, &spaceInfo, &g.viewSpace), "xrCreateReferenceSpace(VIEW)");
}

// The tabletop's room: the headset's cameras as a layer under the eyes, which
// are then see-through where the world did not draw (fillAlpha). Without it
// the table floats in the fog colour as before.
bool createPassthrough()
{
    PFN_xrCreatePassthroughFB createPassthrough = nullptr;
    PFN_xrCreatePassthroughLayerFB createLayer = nullptr;
    if(!ok(xrGetInstanceProcAddr(g.instance, "xrCreatePassthroughFB", (PFN_xrVoidFunction*)&createPassthrough),
            "xrGetInstanceProcAddr(xrCreatePassthroughFB)")
            || !ok(xrGetInstanceProcAddr(g.instance, "xrCreatePassthroughLayerFB", (PFN_xrVoidFunction*)&createLayer),
            "xrGetInstanceProcAddr(xrCreatePassthroughLayerFB)"))
        return false;
    XrPassthroughCreateInfoFB info = xrStruct<XrPassthroughCreateInfoFB>(XR_TYPE_PASSTHROUGH_CREATE_INFO_FB);
    info.flags = XR_PASSTHROUGH_IS_RUNNING_AT_CREATION_BIT_FB;
    if(!ok(createPassthrough(g.session, &info, &g.passthrough), "xrCreatePassthroughFB"))
        return false;
    XrPassthroughLayerCreateInfoFB layer = xrStruct<XrPassthroughLayerCreateInfoFB>(XR_TYPE_PASSTHROUGH_LAYER_CREATE_INFO_FB);
    layer.passthrough = g.passthrough;
    layer.flags = XR_PASSTHROUGH_IS_RUNNING_AT_CREATION_BIT_FB;
    layer.purpose = XR_PASSTHROUGH_LAYER_PURPOSE_RECONSTRUCTION_FB;
    return ok(createLayer(g.session, &layer, &g.passthroughLayer), "xrCreatePassthroughLayerFB");
}

void destroyPassthrough()
{
    PFN_xrDestroyPassthroughLayerFB destroyLayer = nullptr;
    PFN_xrDestroyPassthroughFB destroy = nullptr;
    if(g.passthroughLayer != XR_NULL_HANDLE
            && XR_SUCCEEDED(xrGetInstanceProcAddr(g.instance, "xrDestroyPassthroughLayerFB", (PFN_xrVoidFunction*)&destroyLayer)))
        destroyLayer(g.passthroughLayer);
    if(g.passthrough != XR_NULL_HANDLE
            && XR_SUCCEEDED(xrGetInstanceProcAddr(g.instance, "xrDestroyPassthroughFB", (PFN_xrVoidFunction*)&destroy)))
        destroy(g.passthrough);
    g.passthroughLayer = XR_NULL_HANDLE;
    g.passthrough = XR_NULL_HANDLE;
}

bool passthroughOn()
{
    return g.tabletop && g.passthroughLayer != XR_NULL_HANDLE;
}

GLuint compileShader(GLenum type, const char* source)
{
    const GLuint shader = glCreateShader(type);
    glShaderSource(shader, 1, &source, nullptr);
    glCompileShader(shader);
    GLint compiled = 0;
    glGetShaderiv(shader, GL_COMPILE_STATUS, &compiled);
    if(!compiled) {
        char log[512] = {};
        glGetShaderInfoLog(shader, sizeof(log) - 1, nullptr, log);
        printf("[XR] alpha shader: %s\n", log);
        glDeleteShader(shader);
        return 0;
    }
    return shader;
}

// A triangle over the whole image at the far plane, drawn where something is
// nearer (GL_GREATER against the depth the world left): alpha 1 there, so the
// compositor shows the world over the room and the room everywhere else.
bool createAlphaFill()
{
    // GLES 3 only, like the rest of this file: not a game shader
    const char* vertex =
        "#version 300 es\n"
        "void main() {\n"
        "    vec2 p = vec2(gl_VertexID == 1 ? 3.0 : -1.0, gl_VertexID == 2 ? 3.0 : -1.0);\n"
        "    gl_Position = vec4(p, 1.0, 1.0);\n"
        "}\n";
    const char* fragment =
        "#version 300 es\n"
        "precision mediump float;\n"
        "out vec4 colour;\n"
        "void main() { colour = vec4(0.0, 0.0, 0.0, 1.0); }\n";
    const GLuint vs = compileShader(GL_VERTEX_SHADER, vertex);
    const GLuint fs = compileShader(GL_FRAGMENT_SHADER, fragment);
    if(!vs || !fs)
        return false;
    g.alphaProgram = glCreateProgram();
    glAttachShader(g.alphaProgram, vs);
    glAttachShader(g.alphaProgram, fs);
    glLinkProgram(g.alphaProgram);
    glDeleteShader(vs);
    glDeleteShader(fs);
    GLint linked = 0;
    glGetProgramiv(g.alphaProgram, GL_LINK_STATUS, &linked);
    if(!linked) {
        printf("[XR] alpha shader did not link\n");
        glDeleteProgram(g.alphaProgram);
        g.alphaProgram = 0;
        return false;
    }
    glGenVertexArrays(1, &g.alphaVao);
    return true;
}

// The eye bound now: alpha 1 wherever the world drew. The renderer caches
// GL state, so whatever this changes is put back.
// the room round the table through passthrough, where the headset has it
bool startRoom()
{
    const bool room = g.passthroughAvailable && createPassthrough() && (g.alphaProgram || createAlphaFill());
    if(!room)
        destroyPassthrough();
    return room;
}

void fillAlpha()
{
    if(!g.alphaProgram)
        return;
    GLint program = 0, vao = 0, depthFunc = GL_LESS;
    GLboolean depthMask = GL_TRUE, colourMask[4] = {GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE};
    glGetIntegerv(GL_CURRENT_PROGRAM, &program);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
    glGetIntegerv(GL_DEPTH_FUNC, &depthFunc);
    glGetBooleanv(GL_DEPTH_WRITEMASK, &depthMask);
    glGetBooleanv(GL_COLOR_WRITEMASK, colourMask);
    const GLboolean depthTest = glIsEnabled(GL_DEPTH_TEST);
    const GLboolean blend = glIsEnabled(GL_BLEND);
    const GLboolean cull = glIsEnabled(GL_CULL_FACE);
    const GLboolean scissor = glIsEnabled(GL_SCISSOR_TEST);

    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_GREATER);
    glDepthMask(GL_FALSE);
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glUseProgram(g.alphaProgram);
    glBindVertexArray(g.alphaVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindVertexArray((GLuint)vao);
    glUseProgram((GLuint)program);
    glColorMask(colourMask[0], colourMask[1], colourMask[2], colourMask[3]);
    glDepthMask(depthMask);
    glDepthFunc((GLenum)depthFunc);
    if(!depthTest) glDisable(GL_DEPTH_TEST);
    if(blend) glEnable(GL_BLEND);
    if(cull) glEnable(GL_CULL_FACE);
    if(scissor) glEnable(GL_SCISSOR_TEST);
}

// the table ahead of a head at position, facing yaw (MC2_TABLE_PLACE)
void placeTable(const float position[3], float yaw)
{
    g.table = table_anchor::inFront(position, yaw, g.tableSettings.distance, g.tableSettings.drop);
    printf("[XR] table placed %.2f m ahead, %.2f m below the head, at 1:%.0f\n",
            g.tableSettings.distance, g.tableSettings.drop, g.tableSettings.scale);
}

// a pose in the space everything is in, handed to the game: on the tabletop,
// in the table's frame
void forGame(const float position[3], const float orientation[4], float outPosition[3], float outOrientation[4])
{
    if(g.tabletop) {
        table_anchor::toTable(g.table, position, orientation, outPosition, outOrientation);
        return;
    }
    memcpy(outPosition, position, 3 * sizeof(float));
    memcpy(outOrientation, orientation, 4 * sizeof(float));
}

XrPath toPath(const char* name)
{
    XrPath path = XR_NULL_PATH;
    ok(xrStringToPath(g.instance, name, &path), name);
    return path;
}

XrAction createAction(XrActionType type, const char* name, const char* localizedName, bool perHand)
{
    XrActionCreateInfo info = xrStruct<XrActionCreateInfo>(XR_TYPE_ACTION_CREATE_INFO);
    info.actionType = type;
    strncpy(info.actionName, name, XR_MAX_ACTION_NAME_SIZE - 1);
    strncpy(info.localizedActionName, localizedName, XR_MAX_LOCALIZED_ACTION_NAME_SIZE - 1);
    if(perHand) {
        info.countSubactionPaths = 2;
        info.subactionPaths = g.hands;
    }
    XrAction action = XR_NULL_HANDLE;
    ok(xrCreateAction(g.actionSet, &info, &action), name);
    return action;
}

// The Touch controllers' actions, bound for the Quest. False leaves the game
// without controllers (the session still runs).
bool createActions()
{
    g.hands[0] = toPath("/user/hand/left");
    g.hands[1] = toPath("/user/hand/right");

    XrActionSetCreateInfo setInfo = xrStruct<XrActionSetCreateInfo>(XR_TYPE_ACTION_SET_CREATE_INFO);
    strncpy(setInfo.actionSetName, "gameplay", XR_MAX_ACTION_SET_NAME_SIZE - 1);
    strncpy(setInfo.localizedActionSetName, "Gameplay", XR_MAX_LOCALIZED_ACTION_SET_NAME_SIZE - 1);
    if(!ok(xrCreateActionSet(g.instance, &setInfo, &g.actionSet), "xrCreateActionSet"))
        return false;

    g.aimAction = createAction(XR_ACTION_TYPE_POSE_INPUT, "point", "Point", true);
    g.selectAction = createAction(XR_ACTION_TYPE_FLOAT_INPUT, "select", "Select (left mouse)", true);
    g.contextAction = createAction(XR_ACTION_TYPE_FLOAT_INPUT, "context", "Context (right mouse)", true);
    g.stickAction = createAction(XR_ACTION_TYPE_VECTOR2F_INPUT, "camera", "Camera", true);
    g.buttonActions[BUTTON_A] = createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "place_hud", "Place the interface", false);
    g.buttonActions[BUTTON_B] = createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "waypoints", "Waypoints", false);
    g.buttonActions[BUTTON_X] = createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "run", "Run", false);
    g.buttonActions[BUTTON_Y] = createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "jump", "Jump", false);
    g.buttonActions[BUTTON_MENU] = createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "escape", "Escape", false);
    g.buttonActions[BUTTON_LEFT_STICK] = createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "force_fire", "Force fire", false);
    g.buttonActions[BUTTON_RIGHT_STICK] = createAction(XR_ACTION_TYPE_BOOLEAN_INPUT, "select_visible", "Select visible units", false);
    if(!g.aimAction || !g.selectAction || !g.contextAction || !g.stickAction)
        return false;
    for(XrAction action : g.buttonActions)
        if(!action)
            return false;

    const struct { XrAction action; const char* path; } bindings[] = {
        {g.aimAction, "/user/hand/left/input/aim/pose"},
        {g.aimAction, "/user/hand/right/input/aim/pose"},
        {g.selectAction, "/user/hand/left/input/trigger/value"},
        {g.selectAction, "/user/hand/right/input/trigger/value"},
        {g.contextAction, "/user/hand/left/input/squeeze/value"},
        {g.contextAction, "/user/hand/right/input/squeeze/value"},
        {g.stickAction, "/user/hand/left/input/thumbstick"},
        {g.stickAction, "/user/hand/right/input/thumbstick"},
        {g.buttonActions[BUTTON_A], "/user/hand/right/input/a/click"},
        {g.buttonActions[BUTTON_B], "/user/hand/right/input/b/click"},
        {g.buttonActions[BUTTON_X], "/user/hand/left/input/x/click"},
        {g.buttonActions[BUTTON_Y], "/user/hand/left/input/y/click"},
        {g.buttonActions[BUTTON_MENU], "/user/hand/left/input/menu/click"},
        {g.buttonActions[BUTTON_LEFT_STICK], "/user/hand/left/input/thumbstick/click"},
        {g.buttonActions[BUTTON_RIGHT_STICK], "/user/hand/right/input/thumbstick/click"},
    };
    std::vector<XrActionSuggestedBinding> suggested;
    for(const auto& b : bindings)
        suggested.push_back({b.action, toPath(b.path)});
    XrInteractionProfileSuggestedBinding profile = xrStruct<XrInteractionProfileSuggestedBinding>(XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING);
    profile.interactionProfile = toPath("/interaction_profiles/oculus/touch_controller");
    profile.countSuggestedBindings = (uint32_t)suggested.size();
    profile.suggestedBindings = suggested.data();
    if(!ok(xrSuggestInteractionProfileBindings(g.instance, &profile), "xrSuggestInteractionProfileBindings"))
        return false;

    XrSessionActionSetsAttachInfo attach = xrStruct<XrSessionActionSetsAttachInfo>(XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO);
    attach.countActionSets = 1;
    attach.actionSets = &g.actionSet;
    if(!ok(xrAttachSessionActionSets(g.session, &attach), "xrAttachSessionActionSets"))
        return false;

    for(int hand = 0; hand < 2; ++hand) {
        XrActionSpaceCreateInfo space = xrStruct<XrActionSpaceCreateInfo>(XR_TYPE_ACTION_SPACE_CREATE_INFO);
        space.action = g.aimAction;
        space.subactionPath = g.hands[hand];
        space.poseInActionSpace.orientation.w = 1.0f;
        if(!ok(xrCreateActionSpace(g.session, &space, &g.aimSpaces[hand]), "xrCreateActionSpace"))
            return false;
    }
    return true;
}

float floatInput(XrAction action, XrPath hand)
{
    XrActionStateGetInfo info = xrStruct<XrActionStateGetInfo>(XR_TYPE_ACTION_STATE_GET_INFO);
    info.action = action;
    info.subactionPath = hand;
    XrActionStateFloat state = xrStruct<XrActionStateFloat>(XR_TYPE_ACTION_STATE_FLOAT);
    if(XR_FAILED(xrGetActionStateFloat(g.session, &info, &state)) || !state.isActive)
        return 0.0f;
    return state.currentState;
}

bool boolInput(XrAction action)
{
    XrActionStateGetInfo info = xrStruct<XrActionStateGetInfo>(XR_TYPE_ACTION_STATE_GET_INFO);
    info.action = action;
    XrActionStateBoolean state = xrStruct<XrActionStateBoolean>(XR_TYPE_ACTION_STATE_BOOLEAN);
    if(XR_FAILED(xrGetActionStateBoolean(g.session, &info, &state)) || !state.isActive)
        return false;
    return state.currentState == XR_TRUE;
}

void stickInput(XrPath hand, float stick[2])
{
    stick[0] = stick[1] = 0.0f;
    XrActionStateGetInfo info = xrStruct<XrActionStateGetInfo>(XR_TYPE_ACTION_STATE_GET_INFO);
    info.action = g.stickAction;
    info.subactionPath = hand;
    XrActionStateVector2f state = xrStruct<XrActionStateVector2f>(XR_TYPE_ACTION_STATE_VECTOR2F);
    if(XR_FAILED(xrGetActionStateVector2f(g.session, &info, &state)) || !state.isActive)
        return;
    stick[0] = state.currentState.x;
    stick[1] = state.currentState.y;
}

// A space's pose in another at the frame's display time.
bool locateIn(XrSpace space, XrSpace base, vr_controls::Pose& pose, bool mustBeTracked = false)
{
    if(space == XR_NULL_HANDLE || g.frame.predictedDisplayTime == 0)
        return false;
    XrSpaceLocation location = xrStruct<XrSpaceLocation>(XR_TYPE_SPACE_LOCATION);
    if(XR_FAILED(xrLocateSpace(space, base, g.frame.predictedDisplayTime, &location)))
        return false;
    const XrSpaceLocationFlags valid = XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
    if((location.locationFlags & valid) != valid)
        return false;
    // valid may be a last known pose, which holds perfectly still
    const XrSpaceLocationFlags tracked = XR_SPACE_LOCATION_POSITION_TRACKED_BIT | XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
    if(mustBeTracked && (location.locationFlags & tracked) != tracked)
        return false;
    pose.position[0] = location.pose.position.x;
    pose.position[1] = location.pose.position.y;
    pose.position[2] = location.pose.position.z;
    pose.orientation[0] = location.pose.orientation.x;
    pose.orientation[1] = location.pose.orientation.y;
    pose.orientation[2] = location.pose.orientation.z;
    pose.orientation[3] = location.pose.orientation.w;
    return true;
}

bool locate(XrSpace space, vr_controls::Pose& pose)
{
    return locateIn(space, g.space, pose);
}

void placeHud()
{
    g.hud = vr_controls::hudPose(g.hudOrigin, g.hudYaw, g.hudDistance, g.hudDown);
}

// Makes where the head is now, upright, the origin of everything: the eyes
// (so straight ahead is the game's view, and the fly-in plays in front of the
// player) and the quad. Each time the headset is put on, and when the system
// recentres; where the runtime does not report the headset going on, on the
// first frame the head is tracked and at first focus. Not while the runtime
// says nobody is wearing it: started
// over adb, the session has focus on the desk, and a panel placed from there
// is below and far from the head that then picks the headset up. And after
// it is put on, not until the head holds still: the runtime says so as the
// headset nears the face, still pointing anywhere. That wait counts only while
// the session is visible with live tracking: while the headset wakes, its pose
// can be a stale one that looks perfectly still and then jumps. Visible, not
// focused: the system menu can hold the focus for as long as it likes, and the
// player sees the game behind it. So it aligns once more when focus comes, as
// the player may have turned to deal with the menu.
void alignToHead()
{
    if(!g.alignPending || !g.userPresent || g.frame.predictedDisplayTime < g.alignAfter)
        return;
    vr_controls::Pose head;
    if(!locateIn(g.viewSpace, g.localSpace, head, g.alignWhenSettled)) {
        g.settle = vr_controls::HeadSettle();
        return;     // not tracked yet: next frame
    }
    if(g.alignWhenSettled) {
        if(!g.sessionVisible) {
            g.settle = vr_controls::HeadSettle();
            return;
        }
        if(!vr_controls::headSettled(g.settle, head, (double)g.frame.predictedDisplayTime * 1e-9))
            return;
    }

    const vr_controls::Pose level = vr_controls::levelPose(head);
    XrReferenceSpaceCreateInfo info = xrStruct<XrReferenceSpaceCreateInfo>(XR_TYPE_REFERENCE_SPACE_CREATE_INFO);
    info.referenceSpaceType = XR_REFERENCE_SPACE_TYPE_LOCAL;
    info.poseInReferenceSpace.position = {level.position[0], level.position[1], level.position[2]};
    info.poseInReferenceSpace.orientation = {level.orientation[0], level.orientation[1], level.orientation[2], level.orientation[3]};
    XrSpace aligned = XR_NULL_HANDLE;
    if(!ok(xrCreateReferenceSpace(g.session, &info, &aligned), "xrCreateReferenceSpace(aligned)"))
        return;
    xrDestroySpace(g.space);
    g.space = aligned;
    g.alignPending = false;
    g.alignWhenSettled = false;
    g.alignedWithoutFocus = !g.sessionFocused;

    // in front of the head again, keeping the height and size the player set
    g.hudOrigin[0] = g.hudOrigin[1] = g.hudOrigin[2] = 0.0f;
    g.hudYaw = 0.0f;
    placeHud();
    // and the table ahead of it (the origin is the head now)
    if(g.tabletop) {
        const float origin[3] = {0.0f, 0.0f, 0.0f};
        placeTable(origin, 0.0f);
    }
    printf("[XR] straight ahead is where the head faces: %.0f degrees from LOCAL, %.2f m away\n",
            vr_controls::yawOf(head.orientation) * 180.0f / 3.14159265f,
            std::sqrt(head.position[0] * head.position[0] + head.position[1] * head.position[1] + head.position[2] * head.position[2]));
}

// The quad in front of where the head is and faces, at the set distance and
// angle below the horizon.
void recentreHud()
{
    vr_controls::Pose head;
    if(!locate(g.viewSpace, head))
        return;
    memcpy(g.hudOrigin, head.position, sizeof(g.hudOrigin));
    g.hudYaw = vr_controls::yawOf(head.orientation);
    placeHud();
    if(!g.tabletop)
        return;
    // the battle's centre where the right controller is (set it on the real
    // table), facing the way the head does; without it, ahead of the head
    vr_controls::Pose hand;
    if(g.actionSet != XR_NULL_HANDLE && locateIn(g.aimSpaces[1], g.space, hand, true)) {
        g.table.position[0] = hand.position[0];
        g.table.position[1] = hand.position[1] - kTableControllerHeight;
        g.table.position[2] = hand.position[2];
        g.table.yaw = g.hudYaw;
        printf("[XR] table placed at the right controller, %.2f m below the head, at 1:%.0f\n",
                head.position[1] - g.table.position[1], g.tableSettings.scale);
    } else {
        placeTable(head.position, g.hudYaw);
    }
}

// MC2_XR_HUD=distance,degrees,width: the quad's distance (metres), angle
// below the horizon (degrees) and width (metres); any can be left out
void readHudSettings()
{
    g.hudDistance = g.useEyes ? kHudDistance : kScreenDistance;
    g.hudDown = g.useEyes ? kHudDown : 0.0f;
    g.hudWidth = g.useEyes ? kHudWidth : kScreenWidth;
    // the tabletop: above the table, like a board behind it (unless
    // MC2_XR_HUD says otherwise, below). Below the
    // horizon it lay over the table while 1.5 m away, further than the
    // table it covered, and the eyes had to cross to read it.
    if(g.tabletop) {
        g.hudDown = kTableHudDown;
        g.hudWidth = kTableHudWidth;
    }
    const char* env = getenv("MC2_XR_HUD");
    float distance = 0.0f, degrees = 0.0f, width = 0.0f;
    const int count = env ? sscanf(env, "%f,%f,%f", &distance, &degrees, &width) : 0;
    if(count >= 1 && distance > 0.0f)
        g.hudDistance = distance;
    if(count >= 2)
        g.hudDown = degrees * 3.14159265f / 180.0f;
    if(count >= 3 && width > 0.0f)
        g.hudWidth = width;
    placeHud();
}

// Holding A: the left stick moves the quad instead of the camera (the
// right thumb is on A). Up/down: higher/lower; right/left: larger/smaller.
// Its distance stays as set (MC2_XR_HUD): nearer or further mostly changes
// how large it looks, which the size does too.
void adjustHud(const float left[2])
{
    const float dt = g.frame.predictedDisplayPeriod > 0 ? (float)g.frame.predictedDisplayPeriod * 1e-9f : 1.0f / 72.0f;
    const float deadZone = 0.2f;
    auto rate = [deadZone](float v) { return std::fabs(v) < deadZone ? 0.0f : v; };
    g.hudDown = std::min(1.2f, std::max(kHudHighest, g.hudDown - 0.5f * rate(left[1]) * dt));
    g.hudWidth = std::min(4.0f, std::max(0.5f, g.hudWidth + 0.5f * rate(left[0]) * dt));
    if(rate(left[0]) != 0.0f || rate(left[1]) != 0.0f) {
        g.hudAdjusted = true;
        placeHud();
    }
}

// tap: a key a button event presses (vr_controls::currentTap), or nullptr
// aim: vr_controls::stickAim's, AIM_NONE for none
void setKeys(uint32_t camera, const bool buttons[BUTTON_COUNT], const vr_controls::KeyTap* tap, int aim)
{
    using namespace vr_controls;
    // while a tap is down its Shift wins, so the camera keys pause: without
    // Shift a turn would pan, and with it a pan would turn
    if(tap)
        camera = 0;
    input::setVirtualKey(SDL_SCANCODE_UP, (camera & PAN_UP) != 0);
    input::setVirtualKey(SDL_SCANCODE_DOWN, (camera & PAN_DOWN) != 0);
    input::setVirtualKey(SDL_SCANCODE_LEFT, (camera & (PAN_LEFT | ROTATE_LEFT)) != 0);
    input::setVirtualKey(SDL_SCANCODE_RIGHT, (camera & (PAN_RIGHT | ROTATE_RIGHT)) != 0);
    // the game turns the camera on shift + left / right
    input::setVirtualKey(SDL_SCANCODE_LSHIFT, tap ? tap->shift : (camera & (ROTATE_LEFT | ROTATE_RIGHT)) != 0);
    input::setVirtualKey(SDL_SCANCODE_KP_PLUS, (camera & ZOOM_IN) != 0);
    input::setVirtualKey(SDL_SCANCODE_KP_MINUS, (camera & ZOOM_OUT) != 0);
    input::setVirtualKey(SDL_SCANCODE_LCTRL, buttons[BUTTON_B] || (tap && tap->ctrl));    // the game's waypoint key
    // these would type in a text box or skip a movie outside a mission
    const bool orders = g.ordersAge < kOrdersFrames;
    // X stays up while it is the modifier of a chord
    input::setVirtualKey(SDL_SCANCODE_SPACE, orders && buttons[BUTTON_X] && !g.groupChord.modifierUsed);
    input::setVirtualKey(SDL_SCANCODE_J, orders && buttons[BUTTON_Y] && !g.chatChord.modifierUsed);
    // the left stick clicked in: force fire, or pushed, a called shot
    input::setVirtualKey(SDL_SCANCODE_F, orders && buttons[BUTTON_LEFT_STICK] && aim == AIM_NONE);
    input::setVirtualKey(SDL_SCANCODE_KP_8, orders && aim == AIM_HEAD);
    input::setVirtualKey(SDL_SCANCODE_KP_2, orders && aim == AIM_LEGS);
    input::setVirtualKey(SDL_SCANCODE_KP_4, orders && aim == AIM_LEFT_ARM);
    input::setVirtualKey(SDL_SCANCODE_KP_6, orders && aim == AIM_RIGHT_ARM);
    // taps are queued only while a mission takes orders
    input::setVirtualKey(SDL_SCANCODE_E, tap && tap->key == SDL_SCANCODE_E);
    input::setVirtualKey(SDL_SCANCODE_GRAVE, tap && tap->key == SDL_SCANCODE_GRAVE);
    input::setVirtualKey(SDL_SCANCODE_RETURN, tap && tap->key == SDL_SCANCODE_RETURN);
    input::setVirtualKey(SDL_SCANCODE_ESCAPE, buttons[BUTTON_MENU]);
}

// The pointer has nothing to point at: the cursor stays where it last was
// (at first the screen's centre), with no buttons. Never back to SDL's own
// mouse, which on the Quest sits at 0, 0, where the game scrolls the map up
// and left every frame (the camera flew to the map's corner).
void parkPointer()
{
    if(g.pointerX <= 0.0f && g.pointerY <= 0.0f) {
        g.pointerX = 0.5f * (float)Environment.drawableWidth;
        g.pointerY = 0.5f * (float)Environment.drawableHeight;
    }
    input::setVirtualPointer(g.pointerX, g.pointerY, 0);
}

// Everything up: the session lost focus (system menu, Guardian) or ended.
void releaseInput()
{
    const bool none[BUTTON_COUNT] = {};
    setKeys(0, none, nullptr, vr_controls::AIM_NONE);
    g.stickAim = vr_controls::StickAim();
    g.rightStickPress = vr_controls::PressPattern();
    g.groupChord = vr_controls::Chord();
    g.chatChord = vr_controls::Chord();
    g.taps = vr_controls::TapQueue();
    parkPointer();
    g.stickActions = 0;
    g.pointerHeld = false;
    g.heldButtons = g.ignoredButtons = 0;
    g.pointerVisible = false;
    g.target = g.pressTarget = TARGET_NONE;
    for(int hand = 0; hand < 2; ++hand)
        g.selectDown[hand] = g.contextDown[hand] = g.pulling[hand] = false;
    g.clickHold = vr_controls::ClickHold();
    memset(g.buttonDown, 0, sizeof(g.buttonDown));
}

// staticImage: filled once (fillImage) and shown on every frame after
bool createImage(Image& image, int width, int height, bool withDepth, const char* name,
                 bool staticImage = false, int mipCount = 1)
{
    uint32_t count = 0;
    xrEnumerateSwapchainFormats(g.session, 0, &count, nullptr);
    std::vector<int64_t> formats(count);
    xrEnumerateSwapchainFormats(g.session, count, &count, formats.data());
    // the compositor reads an sRGB image as gamma-encoded, which is what the
    // game's colours are; writes to it are kept unconverted (init())
    int64_t format = 0;
    for(int64_t f : formats)
        if(f == GL_SRGB8_ALPHA8)
            format = f;
    if(!format) {
        printf("[XR] no GL_SRGB8_ALPHA8 swapchain format\n");
        return false;
    }

    XrSwapchainCreateInfo info = xrStruct<XrSwapchainCreateInfo>(XR_TYPE_SWAPCHAIN_CREATE_INFO);
    info.usageFlags = XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT | XR_SWAPCHAIN_USAGE_TRANSFER_DST_BIT;
    if(staticImage)
        info.createFlags = XR_SWAPCHAIN_CREATE_STATIC_IMAGE_BIT;
    if(mipCount > 1)        // glGenerateMipmap reads it
        info.usageFlags |= XR_SWAPCHAIN_USAGE_SAMPLED_BIT;
    info.format = format;
    info.sampleCount = 1;
    info.width = (uint32_t)width;
    info.height = (uint32_t)height;
    info.faceCount = 1;
    info.arraySize = 1;
    info.mipCount = (uint32_t)mipCount;
    if(!ok(xrCreateSwapchain(g.session, &info, &image.swapchain), "xrCreateSwapchain"))
        return false;
    image.width = width;
    image.height = height;
    image.mips = mipCount;

    xrEnumerateSwapchainImages(image.swapchain, 0, &count, nullptr);
    image.images.assign(count, xrStruct<XrSwapchainImageOpenGLESKHR>(XR_TYPE_SWAPCHAIN_IMAGE_OPENGL_ES_KHR));
    if(!ok(xrEnumerateSwapchainImages(image.swapchain, count, &count,
                (XrSwapchainImageBaseHeader*)image.images.data()), "xrEnumerateSwapchainImages"))
        return false;
    glGenFramebuffers(1, &image.fbo);
    if(withDepth) {
        glGenRenderbuffers(1, &image.depth);
        glBindRenderbuffer(GL_RENDERBUFFER, image.depth);
        if(g.samples > 1)
            g.renderbufferStorageMultisample(GL_RENDERBUFFER, g.samples, GL_DEPTH_COMPONENT24, width, height);
        else
            glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, width, height);
        glBindRenderbuffer(GL_RENDERBUFFER, 0);
    }
    printf("[XR] %s: %dx%d, %u images, %d mip levels\n", name, width, height, count, mipCount);
    return true;
}

// Uploads RGBA pixels into a static image's only texture.
bool fillImage(Image& image, const std::vector<uint8_t>& rgba)
{
    uint32_t index = 0;
    if(!ok(xrAcquireSwapchainImage(image.swapchain, nullptr, &index), "xrAcquireSwapchainImage"))
        return false;
    XrSwapchainImageWaitInfo wait = xrStruct<XrSwapchainImageWaitInfo>(XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO);
    wait.timeout = XR_INFINITE_DURATION;
    const bool waited = ok(xrWaitSwapchainImage(image.swapchain, &wait), "xrWaitSwapchainImage");
    if(waited) {
        glBindTexture(GL_TEXTURE_2D, image.images[index].image);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, image.width, image.height, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    XrSwapchainImageReleaseInfo release = xrStruct<XrSwapchainImageReleaseInfo>(XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO);
    return ok(xrReleaseSwapchainImage(image.swapchain, &release), "xrReleaseSwapchainImage") && waited;
}

// A dot of colour with a light centre, size pixels across.
std::vector<uint8_t> dotPixels(const uint8_t colour[3], int dotSize)
{
    std::vector<uint8_t> dot((size_t)dotSize * dotSize * 4);
    for(int y = 0; y < dotSize; ++y)
        for(int x = 0; x < dotSize; ++x) {
            const float dx = (x + 0.5f) / (0.5f * dotSize) - 1.0f, dy = (y + 0.5f) / (0.5f * dotSize) - 1.0f;
            const float r = std::sqrt(dx * dx + dy * dy);
            const float centre = std::max(0.0f, std::min(1.0f, (0.5f - r) / 0.15f));
            uint8_t* p = &dot[((size_t)y * dotSize + x) * 4];
            for(int c = 0; c < 3; ++c)
                p[c] = (uint8_t)(colour[c] + (255 - colour[c]) * centre);
            p[3] = (uint8_t)(255.0f * std::max(0.0f, std::min(1.0f, (1.0f - r) / 0.2f)));
        }
    return dot;
}

// The pointer: a beam, soft at its edges, and a dot with a light centre
// where the beam meets the quad; the dot is yellow while a called shot is
// aimed (the game's "Aim at" label is yellow too).
bool createPointerImages()
{
    const uint8_t colour[3] = {140, 210, 255};
    const uint8_t aimColour[3] = {255, 220, 0};
    const int beamWidth = 8, beamHeight = 4, dotSize = 32;
    if(!createImage(g.beamImage, beamWidth, beamHeight, false, "pointer beam", true)
            || !createImage(g.dotImage, dotSize, dotSize, false, "pointer dot", true)
            || !createImage(g.aimDotImage, dotSize, dotSize, false, "pointer dot, aiming", true))
        return false;

    std::vector<uint8_t> beam((size_t)beamWidth * beamHeight * 4);
    for(int y = 0; y < beamHeight; ++y)
        for(int x = 0; x < beamWidth; ++x) {
            const float across = 1.0f - std::fabs((x + 0.5f) - 0.5f * beamWidth) / (0.5f * beamWidth);
            uint8_t* p = &beam[((size_t)y * beamWidth + x) * 4];
            p[0] = colour[0]; p[1] = colour[1]; p[2] = colour[2];
            p[3] = (uint8_t)(200.0f * across);
        }
    return fillImage(g.beamImage, beam) && fillImage(g.dotImage, dotPixels(colour, dotSize))
            && fillImage(g.aimDotImage, dotPixels(aimColour, dotSize));
}

bool createEyes()
{
    uint32_t count = 0;
    xrEnumerateViewConfigurationViews(g.instance, g.system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO, 0, &count, nullptr);
    std::vector<XrViewConfigurationView> configs(count, xrStruct<XrViewConfigurationView>(XR_TYPE_VIEW_CONFIGURATION_VIEW));
    if(!ok(xrEnumerateViewConfigurationViews(g.instance, g.system, XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,
                count, &count, configs.data()), "xrEnumerateViewConfigurationViews") || count != 2)
        return false;
    for(int eye = 0; eye < 2; ++eye)
        if(!createImage(g.eyes[eye], (int)configs[eye].recommendedImageRectWidth,
                    (int)configs[eye].recommendedImageRectHeight, true, eye ? "right eye" : "left eye"))
            return false;
    return true;
}

void pollEvents()
{
    XrEventDataBuffer event = xrStruct<XrEventDataBuffer>(XR_TYPE_EVENT_DATA_BUFFER);
    while(xrPollEvent(g.instance, &event) == XR_SUCCESS) {
        if(event.type == XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED) {
            const XrEventDataSessionStateChanged& changed = *(XrEventDataSessionStateChanged*)&event;
            printf("[XR] session state %d\n", (int)changed.state);
            g.sessionFocused = changed.state == XR_SESSION_STATE_FOCUSED;
            g.sessionVisible = g.sessionFocused || changed.state == XR_SESSION_STATE_VISIBLE;
            if(g.sessionFocused && g.alignedWithoutFocus && g.userPresent) {
                g.alignedWithoutFocus = false;
                g.alignPending = true;
                g.alignWhenSettled = true;
                g.settle = vr_controls::HeadSettle();
            }
            if(changed.state == XR_SESSION_STATE_READY) {
                XrSessionBeginInfo begin = xrStruct<XrSessionBeginInfo>(XR_TYPE_SESSION_BEGIN_INFO);
                begin.primaryViewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                g.running = ok(xrBeginSession(g.session, &begin), "xrBeginSession");
            } else if(changed.state == XR_SESSION_STATE_FOCUSED && !g.focused) {
                g.focused = true;
                // where the runtime reports the headset going on, that says when
                if(!g.presenceKnown)
                    g.alignPending = true;
            } else if(changed.state == XR_SESSION_STATE_STOPPING) {
                xrEndSession(g.session);
                g.running = false;
            } else if(changed.state == XR_SESSION_STATE_EXITING || changed.state == XR_SESSION_STATE_LOSS_PENDING) {
                g.exit = true;
            }
        } else if(event.type == XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING) {
            // the system's recentre (hold the Oculus button) moves LOCAL
            const XrEventDataReferenceSpaceChangePending& change = *(XrEventDataReferenceSpaceChangePending*)&event;
            if(change.referenceSpaceType == XR_REFERENCE_SPACE_TYPE_LOCAL) {
                printf("[XR] the system is moving LOCAL (a recentre)\n");
                g.alignPending = true;
                g.alignAfter = change.changeTime;
                g.alignWhenSettled = false;     // the player asked, now
            }
        } else if(event.type == XR_TYPE_EVENT_DATA_USER_PRESENCE_CHANGED_EXT) {
            const XrEventDataUserPresenceChangedEXT& presence = *(XrEventDataUserPresenceChangedEXT*)&event;
            g.presenceKnown = true;
            g.userPresent = presence.isUserPresent == XR_TRUE;
            if(g.userPresent) {
                g.alignPending = true;
                g.alignWhenSettled = true;
                g.settle = vr_controls::HeadSettle();
            }
            printf("[XR] headset %s\n", g.userPresent ? "put on" : "taken off");
        } else if(event.type == XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING) {
            g.exit = true;
        }
        event = xrStruct<XrEventDataBuffer>(XR_TYPE_EVENT_DATA_BUFFER);
    }
}

// Acquires the image's next texture and attaches it to the image's FBO.
bool acquire(Image& image)
{
    uint32_t index = 0;
    if(!ok(xrAcquireSwapchainImage(image.swapchain, nullptr, &index), "xrAcquireSwapchainImage"))
        return false;
    XrSwapchainImageWaitInfo wait = xrStruct<XrSwapchainImageWaitInfo>(XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO);
    wait.timeout = XR_INFINITE_DURATION;
    if(!ok(xrWaitSwapchainImage(image.swapchain, &wait), "xrWaitSwapchainImage")) {
        XrSwapchainImageReleaseInfo release = xrStruct<XrSwapchainImageReleaseInfo>(XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO);
        xrReleaseSwapchainImage(image.swapchain, &release);
        return false;
    }
    image.acquired = true;
    image.index = index;
    glBindFramebuffer(GL_FRAMEBUFFER, image.fbo);
    if(image.depth && g.samples > 1)
        g.framebufferTexture2DMultisample(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                image.images[index].image, 0, g.samples);
    else
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, image.images[index].image, 0);
    if(image.depth)
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, image.depth);
    return true;
}

void release(Image& image)
{
    if(!image.acquired)
        return;
    XrSwapchainImageReleaseInfo info = xrStruct<XrSwapchainImageReleaseInfo>(XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO);
    ok(xrReleaseSwapchainImage(image.swapchain, &info), "xrReleaseSwapchainImage");
    image.acquired = false;
}

// Copies the default framebuffer into the quad's next image.
bool copyFrame(int width, int height)
{
    if(!acquire(g.quad))
        return false;
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    glBlitFramebuffer(0, 0, width, height, 0, 0, g.quad.width, g.quad.height, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    // the smaller levels, so the compositor can sample one near the panel's
    // size on the eyes instead of skipping texels of the full frame (sparkle)
    if(g.quad.mips > 1) {
        glBindTexture(GL_TEXTURE_2D, g.quad.images[g.quad.index].image);
        glGenerateMipmap(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, 0);
    }
    release(g.quad);
    g.quadHasImage = true;
    // the panel takes the size of the screen in its image, not of a screen
    // switched to since (the image rests between game steps)
    g.quadLayoutWidth = (int)Environment.screenWidth;
    g.quadLayoutHeight = (int)Environment.screenHeight;
    g.hudChanged = false;
    return true;
}

// MC2_XR_POSE=yaw,pitch (degrees): a fixed head rotation instead of the
// tracked one, for checking directions with the headset on a desk
void readDebugSettings()
{
    const char* pose = getenv("MC2_XR_POSE");
    float fixed[4];
    if(pose && vr_eye::parseHeadPose(pose, fixed)) {
        g.fixedOrientation.x = fixed[0];
        g.fixedOrientation.y = fixed[1];
        g.fixedOrientation.z = fixed[2];
        g.fixedOrientation.w = fixed[3];
        g.fixedPose = true;
        printf("[XR] fixed head pose: %s degrees yaw, pitch (MC2_XR_POSE)\n", pose);
    }
    // MC2_XR_SHOT=n: the left eye's image and the window frame as TGAs on
    // the n-th frame with eyes drawn
    const char* shot = getenv("MC2_XR_SHOT");
    if(shot)
        g.shotFrame = atoi(shot);
}

void saveImage(GLuint fbo, int width, int height, const char* path)
{
    std::vector<uint8_t> pixels((size_t)width * height * 4);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, fbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    printf("[XR] %s %s\n", writeTGA24(path, width, height, pixels.data()) ? "saved" : "could not save", path);
}

XrPosef quadPose()
{
    XrPosef pose;
    pose.position = {g.hud.position[0], g.hud.position[1], g.hud.position[2]};
    pose.orientation = {g.hud.orientation[0], g.hud.orientation[1], g.hud.orientation[2], g.hud.orientation[3]};
    return pose;
}

// the layout of the screen the quad shows: the one its image was copied at
int quadLayoutWidth()
{
    return g.quadLayoutWidth > 0 ? g.quadLayoutWidth : (int)Environment.screenWidth;
}

int quadLayoutHeight()
{
    return g.quadLayoutHeight > 0 ? g.quadLayoutHeight : (int)Environment.screenHeight;
}

// the quad's width: over the eyes, a layout pixel the same size on every
// screen (vr_eye::panelWidth); as a flat screen (no eyes), the width as set
float quadWidth()
{
    return g.useEyes ? vr_eye::panelWidth(g.hudWidth, quadLayoutWidth()) : g.hudWidth;
}

// the quad's height: the game's screen shape, stretched over the whole window
float quadHeight()
{
    return quadWidth() * (float)quadLayoutHeight() / (float)quadLayoutWidth();
}

void setLayer(XrCompositionLayerQuad& layer, const Image& image, const vr_controls::Pose& pose,
              float width, float height)
{
    layer = xrStruct<XrCompositionLayerQuad>(XR_TYPE_COMPOSITION_LAYER_QUAD);
    layer.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT
            | XR_COMPOSITION_LAYER_UNPREMULTIPLIED_ALPHA_BIT;
    layer.space = g.space;
    layer.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
    layer.subImage.swapchain = image.swapchain;
    layer.subImage.imageRect.extent = {image.width, image.height};
    layer.pose.position = {pose.position[0], pose.position[1], pose.position[2]};
    layer.pose.orientation = {pose.orientation[0], pose.orientation[1], pose.orientation[2], pose.orientation[3]};
    layer.size = {width, height};
}

// The pointer at this frame's display time: the beam from the pointing hand
// to the quad (the interface) or to the world pick (the ground or a unit),
// with a dot there; kBeamLength and no dot when it meets nothing. Returns
// how many of the two layers are filled.
int pointerLayers(XrCompositionLayerQuad& beam, XrCompositionLayerQuad& dot)
{
    if(!g.pointerVisible || !g.pointerImagesReady)
        return 0;
    vr_controls::Pose aim, head;
    if(!locate(g.aimSpaces[g.pointingHand], aim) || !locate(g.viewSpace, head))
        return 0;
    float end[3];
    bool hit = false;
    vr_controls::Pose at = g.hud;
    float dotSize = kDotSize;
    if(g.target == TARGET_HUD) {
        float u = 0.0f, v = 0.0f, distance = 0.0f;
        hit = g.clickHold.holding
                || vr_controls::rayHitsQuad(aim, g.hud, quadWidth(), quadHeight(), u, v, &distance);
        if(g.clickHold.holding)     // the beam ends where the click goes
            vr_controls::quadPoint(g.hud, quadWidth(), quadHeight(), g.clickHold.u, g.clickHold.v, end);
        else
            vr_controls::rayPoint(aim, hit ? distance : kBeamLength, end);
    } else {
        const bool held = g.target == TARGET_WORLD && g.clickHold.holding;
        hit = held || (g.target == TARGET_WORLD && g.worldValid);
        if(held)        // the beam ends where the click goes
            memcpy(end, g.heldWorldPoint, sizeof(end));
        else
            vr_controls::rayPoint(aim, hit ? g.worldMetres : kBeamLength, end);
        if(hit) {
            // turned to the eye about the vertical, as large to the eye as on the quad
            float length = 0.0f;
            const float below[3] = {end[0], end[1] - 0.01f, end[2]};
            const float above[3] = {end[0], end[1] + 0.01f, end[2]};
            at = vr_controls::beamPose(below, above, head.position, length);
            const float toEye[3] = {end[0] - head.position[0], end[1] - head.position[1], end[2] - head.position[2]};
            const float metres = std::sqrt(toEye[0] * toEye[0] + toEye[1] * toEye[1] + toEye[2] * toEye[2]);
            dotSize = kDotSize * metres / g.hudDistance;
        }
    }
    float length = 0.0f;
    setLayer(beam, g.beamImage, vr_controls::beamPose(aim.position, end, head.position, length), kBeamWidth, length);
    if(!hit)
        return 1;
    memcpy(at.position, end, sizeof(at.position));
    const bool aiming = g.stickAim.aim != vr_controls::AIM_NONE && g.ordersAge < kOrdersFrames;
    setLayer(dot, aiming ? g.aimDotImage : g.dotImage, at, dotSize, dotSize);
    return 2;
}

// a GL error after one of the probe's calls, logged the first few times
void probeError(const char* what)
{
    static int logged = 0;
    const GLenum error = glGetError();
    if(error != GL_NO_ERROR && logged < 8) {
        ++logged;
        printf("[XR] alpha probe: %s: GL error 0x%x\n", what, (unsigned)error);
    }
}

// Reads back what earlier frames asked for, oldest first, as far as the GPU
// has finished: the quad's alpha under the ray and at the world pick.
void collectAlpha()
{
    probeError("before");
    AlphaProbe& p = g.probe;
    for(int k = 0; k < AlphaProbe::kSlots; ++k) {
        const int slot = (p.next + k) % AlphaProbe::kSlots;
        if(!p.fence[slot])
            continue;
        const GLenum state = glClientWaitSync(p.fence[slot], 0, 0);
        if(state != GL_ALREADY_SIGNALED && state != GL_CONDITION_SATISFIED)
            return;     // the newer ones are not done either
        glDeleteSync(p.fence[slot]);
        p.fence[slot] = 0;
        glBindBuffer(GL_PIXEL_PACK_BUFFER, p.pbo[slot]);
        const uint8_t* pixels = (const uint8_t*)glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, 8, GL_MAP_READ_BIT);
        probeError("glMapBufferRange");
        if(pixels) {
            if(p.wanted[slot][0])
                g.hudAlpha = pixels[3] / 255.0f;
            if(p.wanted[slot][1]) {
                g.worldAlpha = pixels[7] / 255.0f;
                g.worldAlphaX = p.worldAt[slot][0];
                g.worldAlphaY = p.worldAt[slot][1];
            }
            glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
        }
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    }
}

// Asks for the window's alpha at the quad point under the ray and at the
// world pick, if there are such points (the window's frame is bound).
void requestAlpha(int width, int height)
{
    AlphaProbe& p = g.probe;
    if(!p.pbo[0]) {
        glGenBuffers(AlphaProbe::kSlots, p.pbo);
        for(GLuint pbo : p.pbo) {
            glBindBuffer(GL_PIXEL_PACK_BUFFER, pbo);
            glBufferData(GL_PIXEL_PACK_BUFFER, 8, nullptr, GL_STREAM_READ);
        }
        glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
        probeError("setup");
    }
    const int slot = p.next;
    if(p.fence[slot]) {         // never finished: drop it
        glDeleteSync(p.fence[slot]);
        p.fence[slot] = 0;
    }
    p.wanted[slot][0] = g.onQuad;
    p.wanted[slot][1] = g.worldValid;
    p.worldAt[slot][0] = g.worldX;
    p.worldAt[slot][1] = g.worldY;
    if(!p.wanted[slot][0] && !p.wanted[slot][1])
        return;
    const float points[2][2] = {{g.hudU, g.hudV}, {g.worldX, g.worldY}};
    glBindBuffer(GL_PIXEL_PACK_BUFFER, p.pbo[slot]);
    for(int i = 0; i < 2; ++i) {
        if(!p.wanted[slot][i])
            continue;
        // GL's rows count from the bottom
        const int x = std::min(width - 1, std::max(0, (int)(points[i][0] * width)));
        const int y = std::min(height - 1, std::max(0, (int)((1.0f - points[i][1]) * height)));
        glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, (void*)(intptr_t)(i * 4));
        probeError("glReadPixels");
    }
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    p.fence[slot] = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    probeError("glFenceSync");
    p.next = (slot + 1) % AlphaProbe::kSlots;
}

} // namespace

bool init()
{
    const char* env = getenv("MC2_XR");
    if(env && env[0] == '0') {
        printf("[XR] off (MC2_XR=0)\n");
        return false;
    }
    JNIEnv* jni = (JNIEnv*)SDL_AndroidGetJNIEnv();
    jobject activity = (jobject)SDL_AndroidGetActivity();
    JavaVM* vm = nullptr;
    if(!jni || !activity || jni->GetJavaVM(&vm) != JNI_OK) {
        printf("[XR] no Java VM or activity\n");
        return false;
    }
    // the loader and the runtime keep the activity: a global reference
    jobject activityRef = jni->NewGlobalRef(activity);
    jni->DeleteLocalRef(activity);

    readDebugSettings();
    const char* eyesEnv = getenv("MC2_XR_EYES");
    g.useEyes = !(eyesEnv && eyesEnv[0] == '0');
    // the tabletop needs the eyes
    const char* tableEnv = getenv("MC2_XR_TABLE");
    g.tabletop = g.useEyes && tableEnv && tableEnv[0] == '1';
    g.tableSettings = table_anchor::settingsFrom(getenv("MC2_TABLE_SCALE"), getenv("MC2_TABLE_PLACE"));
    const char* hudEnv = getenv("MC2_XR_HUD_EVERY_FRAME");
    g.hudEveryFrame = hudEnv && hudEnv[0] == '1';
    const char* msaaEnv = getenv("MC2_XR_MSAA");
    const int samples = msaaEnv ? atoi(msaaEnv) : 4;
    g.framebufferTexture2DMultisample = (PFNGLFRAMEBUFFERTEXTURE2DMULTISAMPLEEXTPROC)
            eglGetProcAddress("glFramebufferTexture2DMultisampleEXT");
    g.renderbufferStorageMultisample = (PFNGLRENDERBUFFERSTORAGEMULTISAMPLEEXTPROC)
            eglGetProcAddress("glRenderbufferStorageMultisampleEXT");
    if(samples > 1 && g.framebufferTexture2DMultisample && g.renderbufferStorageMultisample)
        g.samples = samples;
    printf("[XR] eyes: %dx MSAA\n", g.samples);

    int width = 0, height = 0;
    SDL_GL_GetDrawableSize(SDL_GL_GetCurrentWindow(), &width, &height);
    // MC2_XR_HUD_MIPS=0: the interface panel without mip levels, to compare
    const char* hudMips = getenv("MC2_XR_HUD_MIPS");
    const int quadMips = (hudMips && hudMips[0] == '0') ? 1 : vr_hud::mipLevels(width, height);
    if(initLoader(vm, activityRef) && createInstance(vm, activityRef) && createSession()
            && createImage(g.quad, width, height, false, "screen", false, quadMips) && (!g.useEyes || createEyes())) {
        readHudSettings();
        if(g.tabletop) {
            const bool room = startRoom();
            printf("[XR] tabletop at 1:%.0f, %s; A puts the battle at your right controller (set it on the table), the right stick zooms it\n", g.tableSettings.scale,
                    room ? "the room through passthrough" : "no passthrough: the table in the fog");
        }
        if(createActions()) {
            g.pointerImagesReady = createPointerImages();
            if(!g.pointerImagesReady)
                printf("[XR] no pointer beam\n");
            printf("[XR] controllers: trigger selects, grip is the right mouse button, "
                   "left stick pans, right stick turns and zooms (on the interface it scrolls lists), "
                   "A places the interface\n");
        } else {
            printf("[XR] no controllers\n");
            if(g.actionSet != XR_NULL_HANDLE)
                xrDestroyActionSet(g.actionSet);
            g.actionSet = XR_NULL_HANDLE;
        }
        // textures loaded from now on get mipmaps: distant units shimmer in
        // the headset without them
        setGenerateMipmaps(true);
#ifdef GL_FRAMEBUFFER_SRGB_EXT
        // the game's colours are already gamma-encoded: store them as they
        // are in the sRGB swapchain images
        glDisable(GL_FRAMEBUFFER_SRGB_EXT);
#endif
        printf("[XR] on: %s\n", g.useEyes ? "head-tracked eyes, the interface as a HUD below"
                : "the game frame on a screen ahead (MC2_XR_EYES=0)");
        return true;
    }
    shutdown();
    return false;
}

void beginFrame()
{
    g.frameBegun = false;
    g.viewsValid = false;
    if(g.session == XR_NULL_HANDLE)
        return;
    pollEvents();
    if(!g.running)
        return;

    XrFrameWaitInfo waitInfo = xrStruct<XrFrameWaitInfo>(XR_TYPE_FRAME_WAIT_INFO);
    g.frame = xrStruct<XrFrameState>(XR_TYPE_FRAME_STATE);
    // -bench: pacing, not work, though it is inside render_ms
    static const int benchWait = gos_BenchStageId("xr_wait");
    gos_BenchStageStart(benchWait);
    const XrResult waited = xrWaitFrame(g.session, &waitInfo, &g.frame);
    gos_BenchStageStop(benchWait);
    if(!ok(waited, "xrWaitFrame"))
        return;
    XrFrameBeginInfo beginInfo = xrStruct<XrFrameBeginInfo>(XR_TYPE_FRAME_BEGIN_INFO);
    if(!ok(xrBeginFrame(g.session, &beginInfo), "xrBeginFrame"))
        return;
    g.frameBegun = true;
    alignToHead();

    if(!g.useEyes || !g.frame.shouldRender)
        return;
    XrViewLocateInfo locate = xrStruct<XrViewLocateInfo>(XR_TYPE_VIEW_LOCATE_INFO);
    locate.viewConfigurationType = XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
    locate.displayTime = g.frame.predictedDisplayTime;
    locate.space = g.space;
    XrViewState state = xrStruct<XrViewState>(XR_TYPE_VIEW_STATE);
    uint32_t count = 0;
    g.views[0] = g.views[1] = xrStruct<XrView>(XR_TYPE_VIEW);
    if(!ok(xrLocateViews(g.session, &locate, &state, 2, &count, g.views), "xrLocateViews") || count != 2)
        return;
    const XrViewStateFlags tracked = XR_VIEW_STATE_ORIENTATION_VALID_BIT | XR_VIEW_STATE_POSITION_VALID_BIT;
    g.viewsValid = (state.viewStateFlags & tracked) == tracked;
    if(g.viewsValid && g.fixedPose) {
        // keep the eyes' spacing, centred on the start pose
        XrVector3f mid = {(g.views[0].pose.position.x + g.views[1].pose.position.x) * 0.5f,
                          (g.views[0].pose.position.y + g.views[1].pose.position.y) * 0.5f,
                          (g.views[0].pose.position.z + g.views[1].pose.position.z) * 0.5f};
        for(int eye = 0; eye < 2; ++eye) {
            g.views[eye].pose.orientation = g.fixedOrientation;
            g.views[eye].pose.position.x -= mid.x;
            g.views[eye].pose.position.y -= mid.y;
            g.views[eye].pose.position.z -= mid.z;
        }
    }
}

int eyeViews(gosVREyeView views[2])
{
    if(!g.viewsValid)
        return 0;
    for(int eye = 0; eye < 2; ++eye) {
        const XrPosef& pose = g.views[eye].pose;
        const float position[3] = {pose.position.x, pose.position.y, pose.position.z};
        const float orientation[4] = {pose.orientation.x, pose.orientation.y, pose.orientation.z, pose.orientation.w};
        forGame(position, orientation, views[eye].position, views[eye].orientation);
        views[eye].fov[0] = g.views[eye].fov.angleLeft;
        views[eye].fov[1] = g.views[eye].fov.angleRight;
        views[eye].fov[2] = g.views[eye].fov.angleUp;
        views[eye].fov[3] = g.views[eye].fov.angleDown;
    }
    return 2;
}

void eyeImageSize(int eye, int& width, int& height)
{
    width = g.eyes[eye].width;
    height = g.eyes[eye].height;
}

static float g_eyeClear[3] = { 0.0f, 0.0f, 0.0f };

bool bindEye(int eye)
{
    if(g.session == XR_NULL_HANDLE)
        return false;
    if(eye < 0 || eye > 1 || !g.viewsValid) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return false;
    }
    Image& image = g.eyes[eye];
    // -bench: can wait for the compositor to give the image back
    static const int benchAcquire = gos_BenchStageId("xr_acquire");
    gos_BenchStageStart(benchAcquire);
    const bool acquired = image.acquired || acquire(image);
    gos_BenchStageStop(benchAcquire);
    if(!acquired) {
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, image.fbo);
    glViewport(0, 0, image.width, image.height);
    glDepthMask(GL_TRUE);
    // through passthrough: see-through until the world draws (fillAlpha)
    if(passthroughOn())
        glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    else
        glClearColor(g_eyeClear[0], g_eyeClear[1], g_eyeClear[2], 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    // back to transparent black: the clear colour is global state, and the
    // window's clear (draw_screen) must leave the HUD's background see-through
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    return true;
}

void setEyeClearColor(float red, float green, float blue)
{
    g_eyeClear[0] = red;
    g_eyeClear[1] = green;
    g_eyeClear[2] = blue;
}

bool present(int width, int height)
{
    if(g.session == XR_NULL_HANDLE)
        return false;
    // Android can give the window a new surface of another size when the app
    // comes back (headset off and on). The game's frame follows it from the
    // next frame (Environment.drawableWidth/Height); this frame copies all of
    // the new surface to the HUD. The frame's size sets only how sharp the
    // interface is, not its layout (screenWidth/Height) or the panel's size.
    if(width != Environment.drawableWidth || height != Environment.drawableHeight) {
        printf("[XR] the window's frame is now %dx%d (was %dx%d)\n", width, height,
                Environment.drawableWidth, Environment.drawableHeight);
        Environment.drawableWidth = width;
        Environment.drawableHeight = height;
    }
    if(!g.frameBegun) {
        // not visible yet: no frame paces the loop
        SDL_Delay(10);
        return true;
    }
    g.frameBegun = false;

    const bool eyesDrawn = g.eyes[0].acquired && g.eyes[1].acquired;
    if(eyesDrawn && g.eyeFrames++ == g.shotFrame) {
        saveImage(g.eyes[0].fbo, g.eyes[0].width, g.eyes[0].height, "xr_left_eye.tga");
        saveImage(0, width, height, "xr_window.tga");
    }
    if(eyesDrawn && passthroughOn()) {
        for(Image& eye : g.eyes) {
            glBindFramebuffer(GL_FRAMEBUFFER, eye.fbo);
            glViewport(0, 0, eye.width, eye.height);
            fillAlpha();
        }
    }
    release(g.eyes[0]);
    release(g.eyes[1]);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    // the window's frame now holds this frame's interface: where it shows
    // something decides whether the pointer is on the interface (pollInput)
    if(g.actionSet != XR_NULL_HANDLE && g.useEyes) {
        collectAlpha();
        requestAlpha(width, height);    // a resting window still holds its interface
    }

    XrCompositionLayerProjectionView projViews[2];
    XrCompositionLayerProjection projection = xrStruct<XrCompositionLayerProjection>(XR_TYPE_COMPOSITION_LAYER_PROJECTION);
    XrCompositionLayerQuad quad = xrStruct<XrCompositionLayerQuad>(XR_TYPE_COMPOSITION_LAYER_QUAD);
    XrCompositionLayerQuad pointer[2];
    XrCompositionLayerPassthroughFB room = xrStruct<XrCompositionLayerPassthroughFB>(XR_TYPE_COMPOSITION_LAYER_PASSTHROUGH_FB);
    const XrCompositionLayerBaseHeader* layers[5];
    uint32_t layerCount = 0;

    // the tabletop's room, under everything
    if(passthroughOn()) {
        room.flags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT;
        room.space = XR_NULL_HANDLE;
        room.layerHandle = g.passthroughLayer;
        layers[layerCount++] = (XrCompositionLayerBaseHeader*)&room;
    }

    if(g.frame.shouldRender && eyesDrawn && g.viewsValid) {
        for(int eye = 0; eye < 2; ++eye) {
            projViews[eye] = xrStruct<XrCompositionLayerProjectionView>(XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW);
            projViews[eye].pose = g.views[eye].pose;
            projViews[eye].fov = g.views[eye].fov;
            projViews[eye].subImage.swapchain = g.eyes[eye].swapchain;
            projViews[eye].subImage.imageRect.extent = {g.eyes[eye].width, g.eyes[eye].height};
        }
        projection.space = g.space;
        if(passthroughOn())     // the world over the room, by its alpha
            projection.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT
                    | XR_COMPOSITION_LAYER_UNPREMULTIPLIED_ALPHA_BIT;
        projection.viewCount = 2;
        projection.views = projViews;
        layers[layerCount++] = (XrCompositionLayerBaseHeader*)&projection;
    }
    // a resting interface: the quad's last image is still what it shows
    if(g.frame.shouldRender && (g.hudIsDue ? copyFrame(width, height) : g.quadHasImage)) {
        quad.space = g.space;
        quad.eyeVisibility = XR_EYE_VISIBILITY_BOTH;
        quad.subImage.swapchain = g.quad.swapchain;
        quad.subImage.imageRect.extent = {g.quad.width, g.quad.height};
        quad.pose = quadPose();
        if(g.useEyes)       // the interface over the eyes: blended by its alpha
            quad.layerFlags = XR_COMPOSITION_LAYER_BLEND_TEXTURE_SOURCE_ALPHA_BIT
                    | XR_COMPOSITION_LAYER_UNPREMULTIPLIED_ALPHA_BIT;
        quad.size.width = quadWidth();
        quad.size.height = quadHeight();
        layers[layerCount++] = (XrCompositionLayerBaseHeader*)&quad;
    }
    // the pointer over everything: the hand is nearer than the quad
    const int pointerCount = g.frame.shouldRender ? pointerLayers(pointer[0], pointer[1]) : 0;
    for(int i = 0; i < pointerCount; ++i)
        layers[layerCount++] = (XrCompositionLayerBaseHeader*)&pointer[i];

    XrFrameEndInfo endInfo = xrStruct<XrFrameEndInfo>(XR_TYPE_FRAME_END_INFO);
    endInfo.displayTime = g.frame.predictedDisplayTime;
    endInfo.environmentBlendMode = XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
    endInfo.layerCount = layerCount;
    endInfo.layers = layers;
    static const int benchEnd = gos_BenchStageId("xr_end");
    gos_BenchStageStart(benchEnd);
    ok(xrEndFrame(g.session, &endInfo), "xrEndFrame");
    gos_BenchStageStop(benchEnd);
    return true;
}

void hudFrame(bool gameStepped)
{
    g.hudChanged = g.hudChanged || gameStepped;
    const bool rest = vr_hud::rests({g.hudRestAllowed, g.useEyes, g.hudEveryFrame, g.quadHasImage,
                                     g.hudChanged, gameStepped, g.framesSinceHud});
    g.hudRestAllowed = false;
    g.hudIsDue = !rest;
    if(g.hudIsDue)
        g.framesSinceHud = 0;
    else
        ++g.framesSinceHud;
}

bool hudDue()
{
    g.hudRestAllowed = true;
    return g.hudIsDue;
}

bool hudResting()
{
    return !g.hudIsDue;
}

bool exitRequested()
{
    return g.exit;
}

bool tabletop()
{
    return g.session != XR_NULL_HANDLE && g.tabletop;
}

bool tabletopAvailable()
{
    return g.session != XR_NULL_HANDLE && g.useEyes;
}

void setTabletop(bool on)
{
    if(!tabletopAvailable() || on == g.tabletop)
        return;
    g.tabletop = on;
    g.tableZooming = false;
    // the interface panel where the view puts it (above the table, or below
    // the horizon), in front of the head
    readHudSettings();
    vr_controls::Pose head;
    if(locate(g.viewSpace, head)) {
        memcpy(g.hudOrigin, head.position, sizeof(g.hudOrigin));
        g.hudYaw = vr_controls::yawOf(head.orientation);
        if(on)
            placeTable(head.position, g.hudYaw);
    }
    placeHud();
    bool room = false;
    if(on)
        room = startRoom();
    else
        destroyPassthrough();       // lets go of the cameras
    printf("[XR] tabletop %s%s\n", on ? "on" : "off",
            on ? (room ? ": the room through passthrough; A puts the battle at your right controller"
                       : ": no passthrough, the table in the fog") : "");
}

float tableScale()
{
    return g.tableSettings.scale;
}

bool active()
{
    return g.session != XR_NULL_HANDLE;
}

double logicStep()
{
    if(g.session == XR_NULL_HANDLE)
        return 0.0;
    static const int hz = getenv("MC2_XR_LOGIC_HZ") ? atoi(getenv("MC2_XR_LOGIC_HZ")) : 30;
    return hz > 0 ? 1.0 / hz : 0.0;
}

bool pointerActive()
{
    return g.actionSet != XR_NULL_HANDLE && g.pointerImagesReady;
}

void pollInput()
{
    if(g.actionSet == XR_NULL_HANDLE)
        return;
    if(!g.running) {
        releaseInput();
        return;
    }
    XrActiveActionSet active = {g.actionSet, XR_NULL_PATH};
    XrActionsSyncInfo sync = xrStruct<XrActionsSyncInfo>(XR_TYPE_ACTIONS_SYNC_INFO);
    sync.countActiveActionSets = 1;
    sync.activeActionSets = &active;
    // XR_SESSION_NOT_FOCUSED: the system menu or the Guardian has the
    // controllers; let go of everything until the game has them back
    if(xrSyncActions(g.session, &sync) != XR_SUCCESS) {
        releaseInput();
        return;
    }

    // the hand that last started to pull its trigger or grip points (from
    // the start of the pull, so the click hold below covers the whole pull)
    float pull[2];
    for(int hand = 0; hand < 2; ++hand) {
        const float select = floatInput(g.selectAction, g.hands[hand]);
        const float context = floatInput(g.contextAction, g.hands[hand]);
        g.selectDown[hand] = select > (g.selectDown[hand] ? 0.35f : 0.6f);
        g.contextDown[hand] = context > (g.contextDown[hand] ? 0.35f : 0.6f);
        pull[hand] = std::max(select, context);
        const bool pulling = pull[hand] > (g.pulling[hand] ? 0.1f : 0.15f);
        // not while the game sees a button held: the other hand brushing its
        // trigger would end a drag in mid-air. A press with nothing to click
        // (ignored) is no drag, and must not keep the pointer.
        if(pulling && !g.pulling[hand] && hand != g.pointingHand && !(g.heldButtons & ~g.ignoredButtons)) {
            g.pointingHand = hand;
            g.clickHold = vr_controls::ClickHold();
        }
        g.pulling[hand] = pulling;
    }

    bool buttons[BUTTON_COUNT];
    for(int b = 0; b < BUTTON_COUNT; ++b)
        buttons[b] = boolInput(g.buttonActions[b]);
    float left[2], right[2];
    stickInput(g.hands[0], left);
    stickInput(g.hands[1], right);
    // the left stick clicked in and pushed: a called shot (setKeys)
    const int stickAimed = vr_controls::stickAim(g.stickAim, buttons[BUTTON_LEFT_STICK], left);

    // A: the quad goes in front of the head; held, the sticks move it
    if(buttons[BUTTON_A] && !g.buttonDown[BUTTON_A]) {
        recentreHud();
        g.hudAdjusted = false;
    }
    if(buttons[BUTTON_A]) {
        adjustHud(left);
        g.stickActions = 0;
    } else {
        if(g.buttonDown[BUTTON_A] && g.hudAdjusted)
            printf("[XR] interface placed: MC2_XR_HUD=%.2f,%.0f,%.2f\n", g.hudDistance,
                    g.hudDown * 180.0f / 3.14159265f, g.hudWidth);
        // pointing at the interface in a menu: the right stick up and down
        // is a mouse wheel, which scrolls the list under the pointer
        // (aListBox), and turns and zooms nothing while it does. Not while a
        // mission takes orders: its panel has no lists, and there the wheel
        // would zoom in steps where the stick zooms smoothly.
        if(g.target == TARGET_HUD && g.ordersAge >= kOrdersFrames) {
            const int steps = vr_controls::scrollSteps(g.stickScroll, right[1],
                    (double)g.frame.predictedDisplayTime * 1e-9);
            if(steps != 0)
                input::addVirtualWheel((float)steps);
        } else {
            g.stickScroll = vr_controls::StickScroll();
        }
        const float noStick[2] = {0.0f, 0.0f};
        // the game camera looks where the head does: pan that way too. The
        // head the camera takes (gos_GetVRHead), so none on the tabletop or
        // with MC2_XR_FOLLOW=0, where the camera keeps its own heading, and
        // the one it holds through a click or a drag
        // clicked in (force fire, a called shot), the left stick pans nothing
        const float* panStick = g.stickAim.panHeld ? noStick : left;
        float pan[2] = {panStick[0], panStick[1]};
        float headYaw = 0.0f;
        float head[4];
        const bool follows = gos_GetVRHead(head);
        if(follows) {
            headYaw = vr_controls::yawOf(head);
            vr_controls::headRelativeStick(panStick, headYaw, pan);
        }
        const uint32_t before = g.stickActions;
        g.stickActions = vr_controls::stickActions(pan, g.stickScroll.direction != 0 ? noStick : right,
                g.stickActions);
        // the tabletop: zooming makes the battle larger or smaller on the
        // table, as the game camera's height means nothing there
        if(g.tabletop) {
            const uint32_t zoom = vr_controls::ZOOM_IN | vr_controls::ZOOM_OUT;
            const bool zooming = (g.stickActions & zoom) != 0;
            if(zooming)
                g.tableSettings.scale = table_anchor::zoomScale(g.tableSettings.scale, right[1],
                        (float)g.frame.predictedDisplayPeriod * 1e-9f);
            else if(g.tableZooming)
                printf("[XR] table at 1:%.0f (MC2_TABLE_SCALE=%.0f)\n", g.tableSettings.scale, g.tableSettings.scale);
            g.tableZooming = zooming;
            g.stickActions &= ~zoom;
        }
        // MC2_XR_STICK_LOG=1: each change of the camera keys, and why
        static const char* stickLogEnv = getenv("MC2_XR_STICK_LOG");
        static const bool stickLog = stickLogEnv && stickLogEnv[0] == '1';
        if(stickLog && g.stickActions != before)
            printf("[XR] stick keys %02x: left %.2f %.2f, head %.0f degrees (follows %d) -> %.2f %.2f, right %.2f %.2f\n",
                    (unsigned)g.stickActions, left[0], left[1], headYaw * 180.0f / 3.14159265f, (int)follows,
                    pan[0], pan[1], right[0], right[1]);
    }
    memcpy(g.buttonDown, buttons, sizeof(g.buttonDown));
    if(g.ordersAge < kOrdersFrames)
        ++g.ordersAge;
    // the right stick click: X or Y held makes it a chord; otherwise its
    // patterns. Click: select visible (E); double click: next force group
    // (`); long press: new group (ctrl + `); with X: previous group
    // (shift + `); with Y: chat (Return, in multiplayer: the screen keyboard
    // shows for the message, and its Enter sends it).
    const double now = (double)g.frame.predictedDisplayTime * 1e-9;
    const bool previousGroup = vr_controls::chordPress(g.groupChord, buttons[BUTTON_X], buttons[BUTTON_RIGHT_STICK]);
    // X wins when both are held: a click is one command, not two
    const bool chat = vr_controls::chordPress(g.chatChord, buttons[BUTTON_Y] && !buttons[BUTTON_X], buttons[BUTTON_RIGHT_STICK]);
    const uint32_t press = vr_controls::pressEvents(g.rightStickPress,
            buttons[BUTTON_RIGHT_STICK] && !g.groupChord.buttonInChord && !g.chatChord.buttonInChord, now, true);
    if(g.ordersAge < kOrdersFrames) {
        auto push = [](int key, bool shift, bool ctrl) {
            vr_controls::KeyTap tap;
            tap.key = key;
            tap.shift = shift;
            tap.ctrl = ctrl;
            vr_controls::pushTap(g.taps, tap);
        };
        if(press & vr_controls::PRESS_CLICK)
            push(SDL_SCANCODE_E, false, false);         // select visible
        if(press & vr_controls::PRESS_DOUBLE)
            push(SDL_SCANCODE_GRAVE, false, false);     // next group
        if(previousGroup)
            push(SDL_SCANCODE_GRAVE, true, false);      // previous group
        if(press & vr_controls::PRESS_LONG)
            push(SDL_SCANCODE_GRAVE, false, true);      // new group
        if(chat)
            push(SDL_SCANCODE_RETURN, false, false);    // chat
    }
    setKeys(g.stickActions, buttons, vr_controls::currentTap(g.taps, input::keyboardSamples()), stickAimed);
    g.pointerVisible = true;

    // the pointer: on the interface where the pointing hand's ray meets the
    // quad over something drawn; else in the world, where the game's pick
    // (gos_SetVRWorldPointer, answering pointerRay) puts it on its screen
    const int hand = g.pointingHand;
    const uint32_t held = (g.selectDown[hand] ? 1u : 0u) | (g.contextDown[hand] ? 4u : 0u);
    if(g.worldAge++ > 2)
        g.worldValid = false;       // the game stopped answering (no mission)
    vr_controls::Pose aim;
    float u = 0.0f, v = 0.0f;
    const bool located = locate(g.aimSpaces[hand], aim);
    g.onQuad = located && vr_controls::rayHitsQuad(aim, g.hud, quadWidth(), quadHeight(), u, v);
    if(g.onQuad) {
        g.hudU = u;
        g.hudV = v;
    }
    // without eyes the quad is the whole game, the world included
    PointerTarget target = !located ? TARGET_NONE
            : (g.onQuad && (!g.useEyes || g.hudAlpha > kInterfaceAlpha)) ? TARGET_HUD : TARGET_WORLD;
    // a press stays with what it started on until it is let go
    if(g.heldButtons && g.pressTarget != TARGET_NONE)
        target = g.pressTarget;
    if(target != g.target)
        g.clickHold = vr_controls::ClickHold();
    g.target = target;
    bool valid = target == TARGET_HUD && g.onQuad;
    // the world pick, where the window's alpha read there says no interface
    // covers it on the game's screen (the click would go to the panel). The
    // alpha comes a frame or two late: until it is read near this point, the
    // pick is not clickable. A press held on the world (a drag) follows the
    // pick without it (vr_controls::worldPickUsable), and so does a pull
    // whose click hold started there: the hold began on a checked point and
    // the click goes to it, while the hand's wobble moves the live pick. That
    // pull may already be a drag (moved past the hold) before the trigger is
    // far enough down to press: a sweep started on a checked point too
    const bool alphaHere = std::fabs(g.worldX - g.worldAlphaX) < kAlphaNear
            && std::fabs(g.worldY - g.worldAlphaY) < kAlphaNear;
    const bool heldOnWorld = target == TARGET_WORLD
            && ((g.pointerHeld && g.pressTarget == TARGET_WORLD) || g.clickHold.holding || g.clickHold.dragging);
    if(target == TARGET_WORLD
            && vr_controls::worldPickUsable(g.worldValid, alphaHere, g.worldAlpha, kInterfaceAlpha, heldOnWorld)) {
        u = g.worldX;
        v = g.worldY;
        valid = true;
    }

    // the pointer stays still through a click (pulling a trigger moves the
    // hand, and the game takes a press that moves for a drag)
    const bool wasHolding = g.clickHold.holding;
    if(valid)
        vr_controls::holdForClick(g.clickHold, pull[hand], u, v);
    else if(!g.pointerHeld)
        g.clickHold = vr_controls::ClickHold();
    // in the world, where the hold started, for the beam and dot to show
    if(g.clickHold.holding && !wasHolding && target == TARGET_WORLD)
        vr_controls::rayPoint(aim, g.worldMetres, g.heldWorldPoint);
    // a button pressed with nothing to click stays ignored until it is let
    // go: else sweeping onto a target with the trigger held would click there
    if(!valid && !g.pointerHeld)
        g.ignoredButtons |= held & ~g.heldButtons;
    g.ignoredButtons &= held;
    if(held && !g.heldButtons) {
        g.pressTarget = valid ? target : TARGET_NONE;
        if(gos_VRPickLog())     // what each press went to
            printf("[XR] press: target %d, valid %d (on quad %d, alpha %.2f; world %d at %.3f %.3f, alpha %.2f, %.1f m)\n",
                    (int)target, (int)valid, (int)g.onQuad, g.hudAlpha, (int)g.worldValid, g.worldX, g.worldY,
                    g.worldAlpha, g.worldMetres);
    } else if(!held) {
        g.pressTarget = TARGET_NONE;
    }
    g.heldButtons = held;
    const uint32_t mouseButtons = held & ~g.ignoredButtons;
    if(valid) {
        const float w = (float)Environment.drawableWidth, h = (float)Environment.drawableHeight;
        const float marginX = kPointerMargin * w / (float)Environment.screenWidth;
        const float marginY = kPointerMargin * h / (float)Environment.screenHeight;
        g.pointerX = std::min(w - marginX, std::max(marginX, u * w));
        g.pointerY = std::min(h - marginY, std::max(marginY, v * h));
        input::setVirtualPointer(g.pointerX, g.pointerY, mouseButtons);
        g.pointerHeld = mouseButtons != 0;
    } else if(g.pointerHeld && mouseButtons) {
        // dragged off its target: the cursor stays where it was until the
        // button is let go
        input::setVirtualPointer(g.pointerX, g.pointerY, mouseButtons);
    } else {
        // nothing to point at (the sky, outside the game camera's view)
        parkPointer();
        g.pointerHeld = false;
    }
}

bool pointerPulled()
{
    return g.pulling[g.pointingHand] || g.heldButtons != 0;
}

bool pointerRay(float position[3], float orientation[4])
{
    vr_controls::Pose aim;
    if(g.target != TARGET_WORLD || !locate(g.aimSpaces[g.pointingHand], aim))
        return false;
    forGame(aim.position, aim.orientation, position, orientation);
    return true;
}

void missionTakesOrders()
{
    g.ordersAge = 0;
}

void setWorldPointer(bool valid, float x, float y, float metres)
{
    g.worldValid = valid;
    g.worldX = x;
    g.worldY = y;
    g.worldMetres = metres;
    g.worldAge = 0;
}


void shutdown()
{
    Image* images[] = {&g.quad, &g.eyes[0], &g.eyes[1], &g.beamImage, &g.dotImage, &g.aimDotImage};
    for(Image* image : images) {
        if(image->fbo)
            glDeleteFramebuffers(1, &image->fbo);
        if(image->depth)
            glDeleteRenderbuffers(1, &image->depth);
        if(image->swapchain != XR_NULL_HANDLE)
            xrDestroySwapchain(image->swapchain);
    }
    for(GLsync& fence : g.probe.fence)
        if(fence)
            glDeleteSync(fence);
    if(g.probe.pbo[0])
        glDeleteBuffers(AlphaProbe::kSlots, g.probe.pbo);
    if(g.alphaProgram)
        glDeleteProgram(g.alphaProgram);
    if(g.alphaVao)
        glDeleteVertexArrays(1, &g.alphaVao);
    if(g.instance != XR_NULL_HANDLE)
        destroyPassthrough();
    for(XrSpace space : g.aimSpaces)
        if(space != XR_NULL_HANDLE)
            xrDestroySpace(space);
    if(g.actionSet != XR_NULL_HANDLE)
        xrDestroyActionSet(g.actionSet);
    if(g.viewSpace != XR_NULL_HANDLE)
        xrDestroySpace(g.viewSpace);
    if(g.space != XR_NULL_HANDLE)
        xrDestroySpace(g.space);
    if(g.localSpace != XR_NULL_HANDLE)
        xrDestroySpace(g.localSpace);
    if(g.session != XR_NULL_HANDLE)
        xrDestroySession(g.session);
    if(g.instance != XR_NULL_HANDLE)
        xrDestroyInstance(g.instance);
    g = State();
}

} // namespace gos_xr
