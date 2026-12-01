#include "vr_controls.h"
#include "vr_math.h"

#include <algorithm>
#include <cmath>

namespace vr_controls {

using vr_math::rotate;
using vr_math::rotateInverse;

namespace {

// one stick axis: +1, -1 or 0, with hysteresis on whether it was on before
int axisDirection(float value, bool wasPositive, bool wasNegative)
{
    const float kStart = 0.5f, kStop = 0.3f;
    if(value >= (wasPositive ? kStop : kStart))
        return 1;
    if(value <= -(wasNegative ? kStop : kStart))
        return -1;
    return 0;
}

}

bool rayHitsQuad(const Pose& ray, const Pose& quad, float width, float height, float& u, float& v,
                 float* distance)
{
    const float forward[3] = {0.0f, 0.0f, -1.0f};
    float dir[3];
    rotate(ray.orientation, forward, dir);
    const float offset[3] = {ray.position[0] - quad.position[0],
                             ray.position[1] - quad.position[1],
                             ray.position[2] - quad.position[2]};
    // in the quad's frame: its surface is z = 0, its front faces +z
    float o[3], d[3];
    rotateInverse(quad.orientation, offset, o);
    rotateInverse(quad.orientation, dir, d);
    if(o[2] <= 0.0f || d[2] >= 0.0f)
        return false;
    const float t = -o[2] / d[2];
    const float x = o[0] + t * d[0];
    const float y = o[1] + t * d[1];
    u = 0.5f + x / width;
    v = 0.5f - y / height;
    if(distance)
        *distance = t;      // dir is a unit vector
    return u >= 0.0f && u <= 1.0f && v >= 0.0f && v <= 1.0f;
}

void quadPoint(const Pose& quad, float width, float height, float u, float v, float out[3])
{
    const float local[3] = {(u - 0.5f) * width, (0.5f - v) * height, 0.0f};
    rotate(quad.orientation, local, out);
    for(int i = 0; i < 3; ++i)
        out[i] += quad.position[i];
}

void rayPoint(const Pose& ray, float distance, float out[3])
{
    const float forward[3] = {0.0f, 0.0f, -1.0f};
    float dir[3];
    rotate(ray.orientation, forward, dir);
    for(int i = 0; i < 3; ++i)
        out[i] = ray.position[i] + distance * dir[i];
}

Pose beamPose(const float from[3], const float to[3], const float eye[3], float& length)
{
    Pose pose;
    float y[3] = {to[0] - from[0], to[1] - from[1], to[2] - from[2]};
    length = std::sqrt(y[0] * y[0] + y[1] * y[1] + y[2] * y[2]);
    for(int i = 0; i < 3; ++i)
        pose.position[i] = 0.5f * (from[i] + to[i]);
    if(length < 1e-6f) {
        pose.orientation[0] = pose.orientation[1] = pose.orientation[2] = 0.0f;
        pose.orientation[3] = 1.0f;
        return pose;
    }
    for(float& c : y)
        c /= length;
    // the face: towards the eye, with the part along the beam taken out. From
    // the near end, which gives the same answer: from the middle of a beam a
    // kilometre long, floats lose the eye's few centimetres off the line, the
    // quaternion stops being unit and OpenXR refuses the frame
    float z[3] = {eye[0] - from[0], eye[1] - from[1], eye[2] - from[2]};
    float along = z[0] * y[0] + z[1] * y[1] + z[2] * y[2];
    for(int i = 0; i < 3; ++i)
        z[i] -= along * y[i];
    float n = std::sqrt(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]);
    if(n < 1e-6f) {
        // the eye is on the beam's line: any face square to it
        const float up[3] = {std::fabs(y[1]) < 0.9f ? 0.0f : 1.0f, std::fabs(y[1]) < 0.9f ? 1.0f : 0.0f, 0.0f};
        along = up[0] * y[0] + up[1] * y[1];
        for(int i = 0; i < 3; ++i)
            z[i] = up[i] - along * y[i];
        n = std::sqrt(z[0] * z[0] + z[1] * z[1] + z[2] * z[2]);
    }
    for(float& c : z)
        c /= n;
    const float x[3] = {y[1] * z[2] - y[2] * z[1], y[2] * z[0] - y[0] * z[2], y[0] * z[1] - y[1] * z[0]};

    vr_math::fromAxes(x, y, z, pose.orientation);
    return pose;
}

Pose hudPose(const float origin[3], float yaw, float distance, float down)
{
    const float sy = std::sin(0.5f * yaw), cy = std::cos(0.5f * yaw);
    const float sp = std::sin(-0.5f * down), cp = std::cos(-0.5f * down);
    Pose pose;
    // yaw about +y after pitch about +x
    pose.orientation[0] = cy * sp;
    pose.orientation[1] = sy * cp;
    pose.orientation[2] = -sy * sp;
    pose.orientation[3] = cy * cp;
    const float ahead = distance * std::cos(down);
    pose.position[0] = origin[0] - ahead * std::sin(yaw);
    pose.position[1] = origin[1] - distance * std::sin(down);
    pose.position[2] = origin[2] - ahead * std::cos(yaw);
    return pose;
}

void holdForClick(ClickHold& hold, float pull, float& u, float& v, float dragDistance)
{
    if(pull < 0.1f) {
        hold.holding = hold.dragging = false;
        return;
    }
    if(!hold.holding && !hold.dragging && pull > 0.15f) {
        hold.holding = true;
        hold.u = u;
        hold.v = v;
    }
    if(!hold.holding)
        return;
    if(std::fabs(u - hold.u) > dragDistance || std::fabs(v - hold.v) > dragDistance) {
        hold.holding = false;
        hold.dragging = true;
        return;
    }
    u = hold.u;
    v = hold.v;
}

bool worldPickUsable(bool pickValid, bool alphaReadHere, float alpha, float interfaceAlpha, bool heldOnWorld)
{
    if(!pickValid)
        return false;
    if(heldOnWorld)
        return true;
    return alphaReadHere && alpha <= interfaceAlpha;
}

bool rayHitsGround(const float origin[3], const float dir[3], float (*height)(void* context, float x, float y),
                   void* context, float step, float maxDistance, float& distance)
{
    // above the ground at t, by how much (negative: below)
    auto above = [&](float t) {
        return origin[2] + t * dir[2] - height(context, origin[0] + t * dir[0], origin[1] + t * dir[1]);
    };
    // starts under the ground (on the tabletop the hand can be inside a
    // hill): from where it comes out
    float tNear = 0.0f;
    while(above(tNear) <= 0.0f) {
        tNear += step;
        if(tNear >= maxDistance)
            return false;
    }
    for(float tFar = tNear + step; tNear < maxDistance; tFar += step) {
        tFar = std::min(tFar, maxDistance);
        if(above(tFar) <= 0.0f) {
            // the crossing is between tNear and tFar
            for(int i = 0; i < 16; ++i) {
                const float mid = 0.5f * (tNear + tFar);
                if(above(mid) > 0.0f)
                    tNear = mid;
                else
                    tFar = mid;
            }
            distance = tFar;
            return true;
        }
        tNear = tFar;
    }
    return false;
}

bool rayHitsSphere(const float origin[3], const float dir[3], const float centre[3], float radius,
                   float& distance)
{
    const float oc[3] = {centre[0] - origin[0], centre[1] - origin[1], centre[2] - origin[2]};
    const float along = oc[0] * dir[0] + oc[1] * dir[1] + oc[2] * dir[2];
    const float offAxis2 = oc[0] * oc[0] + oc[1] * oc[1] + oc[2] * oc[2] - along * along;
    const float r2 = radius * radius;
    if(offAxis2 > r2)
        return false;
    const float t = along - std::sqrt(r2 - offAxis2);
    if(t < 0.0f)
        return false;       // behind, or the origin is inside it
    distance = t;
    return true;
}

bool rayHitsBox(const float origin[3], const float dir[3], const float boxMin[3], const float boxMax[3],
                float& distance, float* leaving)
{
    float enter = -1.0e30f, leave = 1.0e30f;
    for(int i = 0; i < 3; ++i) {
        if(std::fabs(dir[i]) < 1.0e-7f) {       // parallel to this pair of faces
            if(origin[i] < boxMin[i] || origin[i] > boxMax[i])
                return false;
            continue;
        }
        const float a = (boxMin[i] - origin[i]) / dir[i];
        const float b = (boxMax[i] - origin[i]) / dir[i];
        enter = std::max(enter, std::min(a, b));
        leave = std::min(leave, std::max(a, b));
    }
    if(enter > leave || enter < 0.0f)
        return false;       // misses, behind, or the origin is inside it
    distance = enter;
    if(leaving)
        *leaving = leave;
    return true;
}

void boxPickSphere(const float corner0[3], const float corner1[3], float minRadius, float centre[3],
                   float& radius)
{
    float largest = 0.0f;
    for(int i = 0; i < 3; ++i) {
        centre[i] = (corner0[i] + corner1[i]) * 0.5f;
        largest = std::max(largest, std::fabs(corner1[i] - corner0[i]) * 0.5f);
    }
    radius = std::max(minRadius, largest * 1.2f);
}

float yawOf(const float orientation[4])
{
    const float forward[3] = {0.0f, 0.0f, -1.0f};
    float f[3];
    rotate(orientation, forward, f);
    // forward = (-sin(yaw), ., -cos(yaw)) for a pure yaw
    return std::atan2(-f[0], -f[2]);
}

Pose levelPose(const Pose& head)
{
    const float yaw = yawOf(head.orientation);
    Pose pose;
    for(int i = 0; i < 3; ++i)
        pose.position[i] = head.position[i];
    pose.orientation[0] = 0.0f;
    pose.orientation[1] = std::sin(0.5f * yaw);
    pose.orientation[2] = 0.0f;
    pose.orientation[3] = std::cos(0.5f * yaw);
    return pose;
}

bool headSettled(HeadSettle& settle, const Pose& head, double seconds, double hold)
{
    const float maxTurn = 2.0f * 3.14159265f / 180.0f;
    const float maxMove = 0.05f;
    const float yaw = yawOf(head.orientation);
    float turn = std::fabs(yaw - settle.yaw);
    if(turn > 3.14159265f)      // either side of straight behind
        turn = 2.0f * 3.14159265f - turn;
    const float dx = head.position[0] - settle.position[0];
    const float dy = head.position[1] - settle.position[1];
    const float dz = head.position[2] - settle.position[2];
    if(!settle.started || turn > maxTurn || dx * dx + dy * dy + dz * dz > maxMove * maxMove) {
        settle.started = true;
        settle.yaw = yaw;
        for(int i = 0; i < 3; ++i)
            settle.position[i] = head.position[i];
        settle.since = seconds;
        return false;
    }
    return seconds - settle.since >= hold;
}

uint32_t stickActions(const float leftStick[2], const float rightStick[2], uint32_t previous)
{
    uint32_t actions = 0;
    const int turn = axisDirection(rightStick[0], (previous & ROTATE_RIGHT) != 0, (previous & ROTATE_LEFT) != 0);
    const int zoom = axisDirection(rightStick[1], (previous & ZOOM_IN) != 0, (previous & ZOOM_OUT) != 0);
    if(turn != 0)
        return turn > 0 ? ROTATE_RIGHT : ROTATE_LEFT;
    if(zoom > 0)
        actions |= ZOOM_IN;
    else if(zoom < 0)
        actions |= ZOOM_OUT;

    const int side = axisDirection(leftStick[0], (previous & PAN_RIGHT) != 0, (previous & PAN_LEFT) != 0);
    const int ahead = axisDirection(leftStick[1], (previous & PAN_UP) != 0, (previous & PAN_DOWN) != 0);
    if(side > 0)
        actions |= PAN_RIGHT;
    else if(side < 0)
        actions |= PAN_LEFT;
    if(ahead > 0)
        actions |= PAN_UP;
    else if(ahead < 0)
        actions |= PAN_DOWN;
    return actions;
}

namespace {

// how far the stick is pushed towards an aim's direction
float aimPush(int aim, const float stick[2])
{
    switch(aim) {
    case AIM_HEAD: return stick[1];
    case AIM_LEGS: return -stick[1];
    case AIM_LEFT_ARM: return -stick[0];
    case AIM_RIGHT_ARM: return stick[0];
    default: return 0.0f;
    }
}

}

int stickAim(StickAim& state, bool clicked, const float stick[2])
{
    const float kStart = 0.5f, kStop = 0.3f, kSwitch = 0.25f;
    const float x = std::fabs(stick[0]), y = std::fabs(stick[1]);
    if(!clicked) {
        state.aim = AIM_NONE;
        if(state.panHeld && x < kStop && y < kStop)
            state.panHeld = false;
        return AIM_NONE;
    }
    state.panHeld = true;

    int best = AIM_NONE;
    if(y >= x && y >= kStart)
        best = stick[1] > 0.0f ? AIM_HEAD : AIM_LEGS;
    else if(x > y && x >= kStart)
        best = stick[0] > 0.0f ? AIM_RIGHT_ARM : AIM_LEFT_ARM;

    const float own = aimPush(state.aim, stick);
    if(state.aim != AIM_NONE && own >= kStop
            && (best == AIM_NONE || aimPush(best, stick) < own + kSwitch))
        return state.aim;
    state.aim = best;
    return best;
}

int scrollSteps(StickScroll& scroll, float stickY, double seconds)
{
    const int direction = axisDirection(stickY, scroll.direction > 0, scroll.direction < 0);
    if(direction == 0) {
        scroll.direction = 0;
        return 0;
    }
    // a new push, or straight over to the other way: a step at once
    if(direction != scroll.direction) {
        scroll.direction = direction;
        scroll.next = seconds + kScrollDelay;
        return direction;
    }
    int steps = 0;
    while(seconds >= scroll.next && steps < kScrollMaxSteps) {
        ++steps;
        scroll.next += 1.0 / kScrollRate;
    }
    // a long frame: carry on at the rate from now, not with a backlog
    if(seconds >= scroll.next)
        scroll.next = seconds + 1.0 / kScrollRate;
    return direction * steps;
}

void headRelativeStick(const float stick[2], float headYaw, float game[2])
{
    // seen from above, x right and y ahead: turning left turns the stick
    // anticlockwise
    const float c = std::cos(headYaw);
    const float s = std::sin(headYaw);
    game[0] = c * stick[0] - s * stick[1];
    game[1] = s * stick[0] + c * stick[1];
    // stickActions tests each axis on its own, so a push turned part way
    // shares itself out and can fall under the threshold on both (0.6 at 45
    // degrees is 0.42 each): stretch it so the larger axis carries the whole
    // push, and the thresholds act on how far the stick is pushed
    const float larger = std::max(std::fabs(game[0]), std::fabs(game[1]));
    if(larger > 0.0f) {
        const float stretch = std::sqrt(stick[0] * stick[0] + stick[1] * stick[1]) / larger;
        game[0] *= stretch;
        game[1] *= stretch;
    }
}

uint32_t pressEvents(PressPattern& press, bool down, double seconds, bool hasLong)
{
    uint32_t events = 0;
    if(down && !press.down) {
        press.down = true;
        press.downAt = seconds;
        press.used = false;
        if(press.clickUpAt >= 0.0 && seconds - press.clickUpAt <= kDoubleClick) {
            events |= PRESS_DOUBLE;
            press.used = true;
        } else if(!hasLong) {
            events |= PRESS_CLICK;
        }
    } else if(down) {
        if(hasLong && !press.used && seconds - press.downAt >= kLongPress) {
            events |= PRESS_LONG;
            press.used = true;
        }
    } else if(press.down) {
        press.down = false;
        if(!press.used && hasLong)
            events |= PRESS_CLICK;
        press.clickUpAt = press.used ? -1.0 : seconds;
    }
    return events;
}

bool chordPress(Chord& chord, bool modifier, bool button)
{
    const bool pressed = modifier && button && !chord.buttonWas;
    if(pressed) {
        chord.modifierUsed = true;
        chord.buttonInChord = true;
    }
    if(!button)
        chord.buttonInChord = false;
    if(!modifier)
        chord.modifierUsed = false;
    chord.buttonWas = button;
    return pressed;
}

void pushTap(TapQueue& queue, const KeyTap& tap)
{
    if(queue.count < TapQueue::kSize)
        queue.taps[queue.count++] = tap;
}

const KeyTap* currentTap(TapQueue& queue, uint32_t samples)
{
    if(queue.count == 0)
        return nullptr;
    if(!queue.holding) {
        queue.holding = true;
        queue.since = samples;
        return &queue.taps[0];
    }
    if(samples == queue.since)
        return &queue.taps[0];
    // read: let it go, and the next one waits a frame
    for(int i = 1; i < queue.count; ++i)
        queue.taps[i - 1] = queue.taps[i];
    --queue.count;
    queue.holding = false;
    return nullptr;
}

}
