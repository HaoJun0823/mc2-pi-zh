#ifndef VR_CONTROLS_H
#define VR_CONTROLS_H

// The Quest controllers of the VR plan's Phase 3
// (planning/future-features/VR-TABLETOP.md). GL-free so it can be unit
// tested. Everything is in OpenXR's axes: x right, y up, z back, metres.

#include <cstdint>

namespace vr_controls {

// A position and an orientation quaternion (x, y, z, w).
struct Pose {
    float position[3];
    float orientation[4];
};

// Where a pointing ray meets a quad, as the quad's image coordinates: u from
// its left edge, v from its top, both 0 to 1. The ray starts at ray.position
// and points along the pose's -z (as OpenXR's aim pose does); the quad is
// width x height, centred on quad.position, facing along the pose's +z. False
// when the ray misses, points away, or comes from behind the quad. distance,
// when given, is how far along the ray the hit is.
bool rayHitsQuad(const Pose& ray, const Pose& quad, float width, float height, float& u, float& v,
                 float* distance = nullptr);

// The point on a quad at image coordinates u, v (as rayHitsQuad gives them).
void quadPoint(const Pose& quad, float width, float height, float u, float v, float out[3]);

// The point distance metres along a ray (its pose's -z).
void rayPoint(const Pose& ray, float distance, float out[3]);

// The pointer's beam as a quad: centred between from and to, its height
// (y) along the beam, length long, turned about the beam to face eye.
Pose beamPose(const float from[3], const float to[3], const float eye[3], float& length);

// A quad 'distance' metres from origin, 'down' radians below the horizontal,
// in the direction 'yaw' (radians about +y, so positive is to the left; 0
// is -z), facing back at origin.
Pose hudPose(const float origin[3], float yaw, float distance, float down);

// Holding the pointer still through a click. Pulling a trigger moves the
// hand, and the game takes a press that moves more than 1.7% of the screen
// for a drag (a selection box instead of a move order). From when a trigger
// or grip starts to move (pull past 0.15) until it is let go (below 0.1),
// the pointer stays where the pull started, unless it moves more than
// dragDistance from there (in u, v units): that is a drag, and the pointer
// follows the hand until it is let go.
struct ClickHold {
    bool holding = false;
    bool dragging = false;
    float u = 0.0f, v = 0.0f;
};
void holdForClick(ClickHold& hold, float pull, float& u, float& v, float dragDistance = 0.05f);

// Whether the game's world pick (pickValid) can take the pointer. A press
// needs the window's alpha read at the pick to say no interface covers it
// (alpha at most interfaceAlpha), or the click would go to the panel. That
// read comes a frame or two late and counts only where it was taken
// (alphaReadHere), so a pick that moves every frame never has one: a press
// already held on the world (a drag), or a pull whose click hold started
// on a checked pick, follows the pick without it: else the pointer stuck
// where the trigger was pulled and no box was drawn, or the press was
// ignored as the hand's wobble moved the pick off the read.
bool worldPickUsable(bool pickValid, bool alphaReadHere, float alpha, float interfaceAlpha, bool heldOnWorld);

// World picking (in the game's world: z up, any units). Where a ray from
// origin along the unit vector dir first meets the ground: height(context,
// x, y) is the ground's height there. Marches in steps of 'step' up to
// maxDistance, then narrows the crossing down. False when it meets nothing.
// A ray that starts under the ground counts from where it comes out.
bool rayHitsGround(const float origin[3], const float dir[3], float (*height)(void* context, float x, float y),
                   void* context, float step, float maxDistance, float& distance);

// Where a ray (unit dir) first meets a sphere in front of its origin.
bool rayHitsSphere(const float origin[3], const float dir[3], const float centre[3], float radius,
                   float& distance);

// Where a ray (unit dir) first meets an axis-aligned box in front of its
// origin, and, when asked, where it leaves. False from inside the box, as for
// a sphere.
bool rayHitsBox(const float origin[3], const float dir[3], const float boxMin[3], const float boxMax[3],
                float& distance, float* leaving = nullptr);

// A sphere to point at a unit by, from the world box its selection box is
// projected from (corners either way round): centred on the box, so the game's
// own picking aimed at the centre lands inside the selection box, with a
// radius of 1.2 times the box's largest half extent and at least minRadius.
void boxPickSphere(const float corner0[3], const float corner1[3], float minRadius, float centre[3],
                   float& radius);

// The heading of an orientation: the angle about +y of its -z axis, seen
// from above. Looking up or down and tilting the head do not change it.
float yawOf(const float orientation[4]);

// The same position and heading, upright: what "straight ahead" means for a
// head pose, whatever it is looking up at or tilted by.
Pose levelPose(const Pose& head);

// Waiting for a head to settle. The headset says it is on as it nears the
// face, while it is still being pulled on and pointing anywhere: true once
// the head has stayed within 2 degrees of heading and 5 cm for 'hold' seconds.
struct HeadSettle {
    bool started = false;
    float yaw = 0.0f;
    float position[3] = {0.0f, 0.0f, 0.0f};
    double since = 0.0;
};
bool headSettled(HeadSettle& settle, const Pose& head, double seconds, double hold = 0.75);

// The camera moves the thumbsticks ask for. The left stick pans, the right
// stick turns (x) and zooms (y, up is in). A direction starts at a
// deflection of 0.5 and stops below 0.3, given the previous result, so it
// does not flicker at the threshold. Turning stops the panning and the
// zoom: the game turns on shift + arrow, so an arrow held for panning would
// turn as well, and its zoom keys do nothing while shift is down.
enum : uint32_t {
    PAN_UP = 1u << 0,
    PAN_DOWN = 1u << 1,
    PAN_LEFT = 1u << 2,
    PAN_RIGHT = 1u << 3,
    ROTATE_LEFT = 1u << 4,
    ROTATE_RIGHT = 1u << 5,
    ZOOM_IN = 1u << 6,
    ZOOM_OUT = 1u << 7,
};
uint32_t stickActions(const float leftStick[2], const float rightStick[2], uint32_t previous);

// A list scrolled with a stick (the right one, pointing at the interface):
// held up or down it gives mouse wheel steps, positive up, as a wheel turned
// away from you. One step as it passes the camera's threshold (above), then
// after kScrollDelay seconds kScrollRate a second while it is held; a long
// frame gives at most kScrollMaxSteps.
const double kScrollDelay = 0.4;
const double kScrollRate = 8.0;
const int kScrollMaxSteps = 3;
struct StickScroll {
    int direction = 0;      // 1 up, -1 down, 0 not scrolling
    double next = 0.0;      // when the next repeat is due
};
// The wheel steps for this frame, given the stick's y and the time in seconds.
int scrollSteps(StickScroll& scroll, float stickY, double seconds);

// The left stick as the game's camera keys see it. The view turns with the
// head, but the arrow keys pan along the game camera's own heading (straight
// ahead), so with the head turned round, pushing ahead panned backwards.
// headYaw is the head's heading from straight ahead (yawOf, positive to the
// left); the stick (x right, y ahead) turns by it, then stretches so its
// larger axis is the whole push (a part push pans at any heading).
void headRelativeStick(const float stick[2], float headYaw, float game[2]);

// Called shots on the left stick. Clicked in, it is force fire; clicked in
// and pushed, it aims at a part of the mech clicked on next: up the head,
// down the legs, left or right that arm. The larger axis wins; a direction
// starts at a deflection of 0.5, then holds while its own push stays over 0.3
// unless another is pushed 0.25 further, so it does not flicker as the thumb
// eases or rolls round. panHeld: the stick pans nothing from its click until
// it is let go and back within 0.3 of the centre, so letting go of a push
// does not scroll the map.
enum : int {
    AIM_NONE = 0,
    AIM_HEAD,
    AIM_LEGS,
    AIM_LEFT_ARM,
    AIM_RIGHT_ARM,
};
struct StickAim {
    int aim = AIM_NONE;
    bool panHeld = false;
};
// The aim this frame, given whether the stick is clicked in and where it is.
int stickAim(StickAim& state, bool clicked, const float stick[2]);

// Press patterns on a tap button (one with no job while held): a click, a
// double click (a second press within kDoubleClick seconds of a click's
// release) and a long press (held kLongPress seconds). A button without a
// long press clicks as it goes down; with one, it clicks on release, so a
// long press never clicks first. A long press fires once, while still held.
// The second press of a double click gives only PRESS_DOUBLE, and a third
// press is a click again.
enum : uint32_t {
    PRESS_CLICK = 1u << 0,
    PRESS_DOUBLE = 1u << 1,
    PRESS_LONG = 1u << 2,
};
const double kDoubleClick = 0.3;
const double kLongPress = 0.5;
struct PressPattern {
    bool down = false;
    bool used = false;          // this press already gave a double or long press
    double downAt = 0.0;
    double clickUpAt = -1.0;    // when the last click's press ended (< 0: none)
};
// The events of one frame, given the button now and the time in seconds.
uint32_t pressEvents(PressPattern& press, bool down, double seconds, bool hasLong);

// A chord: a button pressed while a modifier on the other hand is held.
// chordPress is true on the frame the button goes down with the modifier
// held. From then until the modifier is let go, modifierUsed says the
// modifier's own key should stay up; until the button is let go,
// buttonInChord says the button's own press patterns should not see it.
struct Chord {
    bool modifierUsed = false;
    bool buttonInChord = false;
    bool buttonWas = false;
};
bool chordPress(Chord& chord, bool modifier, bool button);

// Keys a button event presses once, with the Shift and Ctrl the game must see
// with them. Each is held until the game has read the keyboard (its read
// count moves on), then all keys are up for a frame so the next tap is a new
// press. While a tap is held its Shift state wins over Shift held for other
// reasons (turning the camera), so a next group is never a previous group.
struct KeyTap {
    int key = 0;            // SDL scancode
    bool shift = false;
    bool ctrl = false;
};
struct TapQueue {
    enum { kSize = 4 };
    KeyTap taps[kSize];
    int count = 0;
    bool holding = false;   // taps[0] is down, since the read count 'since'
    uint32_t since = 0;
};
// A tap to press; dropped when kSize are already waiting.
void pushTap(TapQueue& queue, const KeyTap& tap);
// The tap to hold down this frame, given the game's keyboard read count;
// nullptr when none (or for the frame between two taps).
const KeyTap* currentTap(TapQueue& queue, uint32_t samples);

}

#endif // VR_CONTROLS_H
