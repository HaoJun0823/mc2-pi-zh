// tests/unit/test_vr_controls.cpp
//
// vr_controls: the Quest controllers of the VR plan (Phase 3). A pointing
// ray from a controller becomes the mouse where it meets the interface quad,
// the quad can be placed in front of the head, and the sticks become the
// camera keys. All in OpenXR's axes (x right, y up, z back). A sign error
// here puts the cursor on the wrong side of the panel, or scrolls the map
// the wrong way, so the directions are pinned.

#include "doctest.h"

#include "utils/vr_controls.h"

#include <cmath>

namespace {

const float kPi = 3.14159265f;

// a rotation of 'angle' radians about OpenXR axis 0 (x), 1 (y) or 2 (z)
void axisQuat(int axis, float angle, float q[4])
{
	q[0] = q[1] = q[2] = 0.0f;
	q[axis] = std::sin(angle * 0.5f);
	q[3] = std::cos(angle * 0.5f);
}

// q = a then b (b applied after a, both in the parent frame): b * a
void compose(const float b[4], const float a[4], float q[4])
{
	q[0] = b[3] * a[0] + b[0] * a[3] + b[1] * a[2] - b[2] * a[1];
	q[1] = b[3] * a[1] - b[0] * a[2] + b[1] * a[3] + b[2] * a[0];
	q[2] = b[3] * a[2] + b[0] * a[1] - b[1] * a[0] + b[2] * a[3];
	q[3] = b[3] * a[3] - b[0] * a[0] - b[1] * a[1] - b[2] * a[2];
}

vr_controls::Pose pose(float x, float y, float z, const float q[4])
{
	vr_controls::Pose p;
	p.position[0] = x; p.position[1] = y; p.position[2] = z;
	for(int i = 0; i < 4; ++i)
		p.orientation[i] = q[i];
	return p;
}

const float kIdentity[4] = {0.0f, 0.0f, 0.0f, 1.0f};
const float kOrigin[3] = {0.0f, 0.0f, 0.0f};

}

TEST_SUITE("VRControls") {

TEST_CASE("a ray straight ahead hits the middle of a quad ahead") {
	// quad 1.5 m ahead, facing back at the viewer (its +z towards them)
	const vr_controls::Pose quad = pose(0.0f, 0.0f, -1.5f, kIdentity);
	const vr_controls::Pose ray = pose(0.0f, 0.0f, 0.0f, kIdentity);
	float u = -1.0f, v = -1.0f;
	REQUIRE(vr_controls::rayHitsQuad(ray, quad, 2.0f, 1.5f, u, v));
	CHECK(u == doctest::Approx(0.5f));
	CHECK(v == doctest::Approx(0.5f));
}

TEST_CASE("pointing right moves u right, pointing up moves v up (v counts from the top)") {
	const vr_controls::Pose quad = pose(0.0f, 0.0f, -1.5f, kIdentity);
	float q[4];
	// turning about +y is to the left, so -0.3 rad is to the right
	axisQuat(1, -0.3f, q);
	float u = 0.0f, v = 0.0f;
	REQUIRE(vr_controls::rayHitsQuad(pose(0.0f, 0.0f, 0.0f, q), quad, 2.0f, 1.5f, u, v));
	CHECK(u == doctest::Approx(0.5f + 1.5f * std::tan(0.3f) / 2.0f));
	CHECK(v == doctest::Approx(0.5f));

	// turning about +x lifts -z upwards
	axisQuat(0, 0.2f, q);
	REQUIRE(vr_controls::rayHitsQuad(pose(0.0f, 0.0f, 0.0f, q), quad, 2.0f, 1.5f, u, v));
	CHECK(u == doctest::Approx(0.5f));
	CHECK(v == doctest::Approx(0.5f - 1.5f * std::tan(0.2f) / 1.5f));
}

TEST_CASE("the ray's position counts, not only its direction") {
	const vr_controls::Pose quad = pose(0.0f, 0.0f, -1.5f, kIdentity);
	float u = 0.0f, v = 0.0f;
	// a hand 0.5 m to the left and 0.25 m down, pointing straight ahead
	REQUIRE(vr_controls::rayHitsQuad(pose(-0.5f, -0.25f, 0.0f, kIdentity), quad, 2.0f, 1.5f, u, v));
	CHECK(u == doctest::Approx(0.25f));
	CHECK(v == doctest::Approx(0.5f + 0.25f / 1.5f));
}

TEST_CASE("missing the quad, pointing away and hitting it from behind are misses") {
	const vr_controls::Pose quad = pose(0.0f, 0.0f, -1.5f, kIdentity);
	float u = 0.0f, v = 0.0f, q[4];
	// past the right edge
	axisQuat(1, -1.0f, q);
	CHECK_FALSE(vr_controls::rayHitsQuad(pose(0.0f, 0.0f, 0.0f, q), quad, 2.0f, 1.5f, u, v));
	// pointing backwards
	axisQuat(1, kPi, q);
	CHECK_FALSE(vr_controls::rayHitsQuad(pose(0.0f, 0.0f, 0.0f, q), quad, 2.0f, 1.5f, u, v));
	// standing behind the quad, pointing the same way
	CHECK_FALSE(vr_controls::rayHitsQuad(pose(0.0f, 0.0f, -3.0f, kIdentity), quad, 2.0f, 1.5f, u, v));
}

TEST_CASE("the hit distance runs along the ray to the quad") {
	const vr_controls::Pose quad = pose(0.0f, 0.0f, -1.5f, kIdentity);
	float u = 0.0f, v = 0.0f, distance = 0.0f, q[4];
	REQUIRE(vr_controls::rayHitsQuad(pose(0.0f, 0.0f, 0.0f, kIdentity), quad, 2.0f, 1.5f, u, v, &distance));
	CHECK(distance == doctest::Approx(1.5f));
	axisQuat(1, -0.3f, q);
	REQUIRE(vr_controls::rayHitsQuad(pose(0.0f, 0.0f, 0.0f, q), quad, 2.0f, 1.5f, u, v, &distance));
	CHECK(distance == doctest::Approx(1.5f / std::cos(0.3f)));

	// and that far along the ray is on the quad, where u says
	float p[3];
	vr_controls::rayPoint(pose(0.0f, 0.0f, 0.0f, q), distance, p);
	CHECK(p[2] == doctest::Approx(-1.5f));
	CHECK(p[0] == doctest::Approx((u - 0.5f) * 2.0f));
}

TEST_CASE("quadPoint is where a ray hitting u, v meets the quad, on a turned HUD too") {
	const float origin[3] = {0.1f, 1.5f, 0.2f};
	const vr_controls::Pose hud = vr_controls::hudPose(origin, 0.6f, 1.5f, 0.52f);
	float yq[4], pq[4], q[4];
	axisQuat(1, 0.7f, yq);
	axisQuat(0, -0.45f, pq);
	compose(yq, pq, q);
	const vr_controls::Pose ray = pose(origin[0], origin[1], origin[2], q);
	float u = 0.0f, v = 0.0f, distance = 0.0f;
	REQUIRE(vr_controls::rayHitsQuad(ray, hud, 2.0f, 1.5f, u, v, &distance));
	float onQuad[3], onRay[3];
	vr_controls::quadPoint(hud, 2.0f, 1.5f, u, v, onQuad);
	vr_controls::rayPoint(ray, distance, onRay);
	for(int i = 0; i < 3; ++i)
		CHECK(onQuad[i] == doctest::Approx(onRay[i]));
}

namespace {

// the quad's axis 0 (x), 1 (y) or 2 (z) in the parent frame
void quadAxis(const vr_controls::Pose& p, int axis, float out[3])
{
	const float* q = p.orientation;
	// columns of the rotation matrix
	const float m[3][3] = {
		{1 - 2 * (q[1] * q[1] + q[2] * q[2]), 2 * (q[0] * q[1] + q[2] * q[3]), 2 * (q[0] * q[2] - q[1] * q[3])},
		{2 * (q[0] * q[1] - q[2] * q[3]), 1 - 2 * (q[0] * q[0] + q[2] * q[2]), 2 * (q[1] * q[2] + q[0] * q[3])},
		{2 * (q[0] * q[2] + q[1] * q[3]), 2 * (q[1] * q[2] - q[0] * q[3]), 1 - 2 * (q[0] * q[0] + q[1] * q[1])},
	};
	for(int i = 0; i < 3; ++i)
		out[i] = m[axis][i];
}

}

TEST_CASE("the beam runs from the hand to its end and faces the eye") {
	const float from[3] = {0.2f, -0.3f, -0.2f};
	const float to[3] = {0.2f, -0.3f, -2.2f};
	const float eye[3] = {0.0f, 0.0f, 0.0f};
	float length = 0.0f;
	const vr_controls::Pose beam = vr_controls::beamPose(from, to, eye, length);
	CHECK(length == doctest::Approx(2.0f));
	CHECK(beam.position[0] == doctest::Approx(0.2f));
	CHECK(beam.position[1] == doctest::Approx(-0.3f));
	CHECK(beam.position[2] == doctest::Approx(-1.2f));
	float y[3], z[3];
	quadAxis(beam, 1, y);
	quadAxis(beam, 2, z);
	// its length (the quad's height) along the beam
	CHECK(std::fabs(y[2]) == doctest::Approx(1.0f));
	// its face towards the eye, square to the beam: the eye is up and left
	// of the beam, so the face points that way
	CHECK(z[2] == doctest::Approx(0.0f).epsilon(1e-5));
	CHECK(z[0] == doctest::Approx(-0.2f / std::sqrt(0.13f)));
	CHECK(z[1] == doctest::Approx(0.3f / std::sqrt(0.13f)));
}

TEST_CASE("the beam has a pose even when the eye is on its line") {
	const float from[3] = {0.0f, 0.0f, -0.5f};
	const float to[3] = {0.0f, 0.0f, -2.0f};
	const float eye[3] = {0.0f, 0.0f, 0.0f};
	float length = 0.0f;
	const vr_controls::Pose beam = vr_controls::beamPose(from, to, eye, length);
	const float* q = beam.orientation;
	CHECK(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3] == doctest::Approx(1.0f));
	CHECK(length == doctest::Approx(1.5f));
}

TEST_CASE("the HUD pose at yaw 0 is the fixed one gos_xr used before") {
	const float down = 0.52f, distance = 1.5f;
	const vr_controls::Pose hud = vr_controls::hudPose(kOrigin, 0.0f, distance, down);
	CHECK(hud.position[0] == doctest::Approx(0.0f));
	CHECK(hud.position[1] == doctest::Approx(-distance * std::sin(down)));
	CHECK(hud.position[2] == doctest::Approx(-distance * std::cos(down)));
	CHECK(hud.orientation[0] == doctest::Approx(-std::sin(0.5f * down)));
	CHECK(hud.orientation[1] == doctest::Approx(0.0f));
	CHECK(hud.orientation[2] == doctest::Approx(0.0f));
	CHECK(hud.orientation[3] == doctest::Approx(std::cos(0.5f * down)));
}

TEST_CASE("a ray along the HUD's direction hits its middle, whatever the yaw") {
	const float origin[3] = {0.3f, 1.6f, -0.2f};
	const float yaws[] = {0.0f, 0.8f, -2.0f, 3.0f};
	for(float yaw : yaws) {
		const vr_controls::Pose hud = vr_controls::hudPose(origin, yaw, 1.5f, 0.52f);
		float yq[4], pq[4], q[4];
		axisQuat(1, yaw, yq);
		axisQuat(0, -0.52f, pq);
		compose(yq, pq, q);
		float u = 0.0f, v = 0.0f;
		REQUIRE(vr_controls::rayHitsQuad(pose(origin[0], origin[1], origin[2], q), hud, 2.0f, 1.5f, u, v));
		CHECK(u == doctest::Approx(0.5f));
		CHECK(v == doctest::Approx(0.5f));
	}
}

TEST_CASE("turning left (positive yaw) puts the HUD to the left") {
	const vr_controls::Pose hud = vr_controls::hudPose(kOrigin, 0.5f * kPi, 1.5f, 0.0f);
	CHECK(hud.position[0] == doctest::Approx(-1.5f));
	CHECK(hud.position[2] == doctest::Approx(0.0f).epsilon(1e-5));
}

TEST_CASE("yawOf reads the heading and ignores looking up or down and tilting") {
	float yq[4], pq[4], rq[4], q[4], q2[4];
	axisQuat(1, 0.7f, yq);
	CHECK(vr_controls::yawOf(yq) == doctest::Approx(0.7f));
	axisQuat(0, -0.6f, pq);
	compose(yq, pq, q);
	CHECK(vr_controls::yawOf(q) == doctest::Approx(0.7f));
	axisQuat(2, 0.3f, rq);
	compose(q, rq, q2);
	CHECK(vr_controls::yawOf(q2) == doctest::Approx(0.7f).epsilon(1e-3));
	axisQuat(1, -2.5f, yq);
	CHECK(vr_controls::yawOf(yq) == doctest::Approx(-2.5f));
}

TEST_CASE("levelPose keeps the head's position and heading, and stays upright") {
	float yq[4], pq[4], rq[4], q[4], q2[4];
	axisQuat(1, 2.1f, yq);
	axisQuat(0, -0.5f, pq);
	compose(yq, pq, q);
	axisQuat(2, 0.3f, rq);
	compose(q, rq, q2);
	vr_controls::Pose head;
	head.position[0] = 1.5f; head.position[1] = 0.25f; head.position[2] = -3.0f;
	for(int i = 0; i < 4; ++i)
		head.orientation[i] = q2[i];

	const vr_controls::Pose level = vr_controls::levelPose(head);
	CHECK(level.position[0] == doctest::Approx(1.5f));
	CHECK(level.position[1] == doctest::Approx(0.25f));
	CHECK(level.position[2] == doctest::Approx(-3.0f));
	CHECK(vr_controls::yawOf(level.orientation) == doctest::Approx(vr_controls::yawOf(q2)));
	// about +y only: looking down and tilting are not part of "forward"
	CHECK(level.orientation[0] == doctest::Approx(0.0f));
	CHECK(level.orientation[2] == doctest::Approx(0.0f));
	const float length = level.orientation[1] * level.orientation[1] + level.orientation[3] * level.orientation[3];
	CHECK(length == doctest::Approx(1.0f));
}

static vr_controls::Pose headAt(float yaw, float x)
{
	vr_controls::Pose head;
	head.position[0] = x; head.position[1] = 0.0f; head.position[2] = 0.0f;
	axisQuat(1, yaw, head.orientation);
	return head;
}

TEST_CASE("headSettled waits for the head to hold still") {
	vr_controls::HeadSettle settle;
	// the first sight of it only starts the wait
	CHECK_FALSE(vr_controls::headSettled(settle, headAt(0.0f, 0.0f), 10.0));
	CHECK_FALSE(vr_controls::headSettled(settle, headAt(0.0f, 0.0f), 10.5));
	CHECK(vr_controls::headSettled(settle, headAt(0.0f, 0.0f), 10.8));
	// a breath and a small tremor do not restart it
	vr_controls::HeadSettle tremor;
	CHECK_FALSE(vr_controls::headSettled(tremor, headAt(0.0f, 0.0f), 0.0));
	CHECK_FALSE(vr_controls::headSettled(tremor, headAt(0.02f, 0.02f), 0.4));
	CHECK(vr_controls::headSettled(tremor, headAt(-0.02f, -0.02f), 0.8));
}

TEST_CASE("headSettled starts again while the headset is being pulled on") {
	vr_controls::HeadSettle settle;
	CHECK_FALSE(vr_controls::headSettled(settle, headAt(0.0f, 0.0f), 0.0));
	// turning: never long enough at one heading
	CHECK_FALSE(vr_controls::headSettled(settle, headAt(0.3f, 0.0f), 0.5));
	CHECK_FALSE(vr_controls::headSettled(settle, headAt(0.6f, 0.0f), 1.0));
	// moving without turning counts too
	CHECK_FALSE(vr_controls::headSettled(settle, headAt(0.6f, 0.3f), 1.5));
	// still from here: the wait runs from the last move
	CHECK_FALSE(vr_controls::headSettled(settle, headAt(0.6f, 0.3f), 2.0));
	CHECK(vr_controls::headSettled(settle, headAt(0.6f, 0.3f), 2.3));
}

TEST_CASE("headSettled is not fooled by a heading either side of straight behind") {
	vr_controls::HeadSettle settle;
	CHECK_FALSE(vr_controls::headSettled(settle, headAt(3.13f, 0.0f), 0.0));
	CHECK(vr_controls::headSettled(settle, headAt(-3.13f, 0.0f), 0.8));
}

TEST_CASE("click hold: the pointer stays put while the trigger is pulled") {
	vr_controls::ClickHold hold;
	float u = 0.40f, v = 0.50f;
	// trigger at rest: the pointer follows the hand
	vr_controls::holdForClick(hold, 0.0f, u, v);
	CHECK(u == doctest::Approx(0.40f));
	// the pull starts: held from here
	u = 0.41f;
	vr_controls::holdForClick(hold, 0.3f, u, v);
	CHECK(u == doctest::Approx(0.41f));
	// the hand wobbles as the trigger goes down: still held
	u = 0.425f; v = 0.515f;
	vr_controls::holdForClick(hold, 1.0f, u, v);
	CHECK(u == doctest::Approx(0.41f));
	CHECK(v == doctest::Approx(0.50f));
	// let go: follows again
	u = 0.43f;
	vr_controls::holdForClick(hold, 0.05f, u, v);
	CHECK(u == doctest::Approx(0.43f));
}

TEST_CASE("click hold: moving well away is a drag, and then the pointer follows") {
	vr_controls::ClickHold hold;
	float u = 0.40f, v = 0.50f;
	vr_controls::holdForClick(hold, 1.0f, u, v);
	u = 0.50f;
	vr_controls::holdForClick(hold, 1.0f, u, v);
	CHECK(u == doctest::Approx(0.50f));
	// coming back near the start does not hold it again until let go
	u = 0.41f;
	vr_controls::holdForClick(hold, 1.0f, u, v);
	CHECK(u == doctest::Approx(0.41f));
	vr_controls::holdForClick(hold, 0.0f, u, v);
	u = 0.45f;
	vr_controls::holdForClick(hold, 0.5f, u, v);
	u = 0.46f;
	vr_controls::holdForClick(hold, 1.0f, u, v);
	CHECK(u == doctest::Approx(0.45f));
}

namespace {

// ground for the world pick tests: flat at 10, with a 50 high wall for x > 500
float testGround(void*, float x, float)
{
	return x > 500.0f ? 50.0f : 10.0f;
}

}

TEST_CASE("world pick: a ray down onto flat ground meets it where it should") {
	// from (0, 0, 110), 45 degrees down along +x: meets z = 10 at x = 100
	const float s = std::sqrt(0.5f);
	const float origin[3] = {0.0f, 0.0f, 110.0f};
	const float dir[3] = {s, 0.0f, -s};
	float distance = 0.0f;
	REQUIRE(vr_controls::rayHitsGround(origin, dir, testGround, nullptr, 25.0f, 5000.0f, distance));
	CHECK(distance * s == doctest::Approx(100.0f).epsilon(0.01));
}

TEST_CASE("world pick: a wall in the way stops the ray at the wall") {
	// level at height 30: passes over the ground at 10, meets the wall at x = 500
	const float origin[3] = {0.0f, 0.0f, 30.0f};
	const float dir[3] = {1.0f, 0.0f, 0.0f};
	float distance = 0.0f;
	REQUIRE(vr_controls::rayHitsGround(origin, dir, testGround, nullptr, 25.0f, 5000.0f, distance));
	CHECK(distance == doctest::Approx(500.0f).epsilon(0.01));
}

TEST_CASE("world pick: a ray up, or one that runs out, meets nothing") {
	const float origin[3] = {0.0f, 0.0f, 30.0f};
	const float up[3] = {0.0f, 0.0f, 1.0f};
	float distance = 0.0f;
	CHECK_FALSE(vr_controls::rayHitsGround(origin, up, testGround, nullptr, 25.0f, 5000.0f, distance));
	const float level[3] = {1.0f, 0.0f, 0.0f};
	CHECK_FALSE(vr_controls::rayHitsGround(origin, level, testGround, nullptr, 25.0f, 400.0f, distance));
}

TEST_CASE("world pick: a ray from inside the ground comes out and meets it further on") {
	// the tabletop: the hand can be inside a hill on the table. From (0, 0, 5),
	// under the ground at 10, a ray rising at 45 degrees comes out and never
	// meets the ground again
	const float s = std::sqrt(0.5f);
	const float origin[3] = {0.0f, 0.0f, 5.0f};
	const float out[3] = {s, 0.0f, s};
	float distance = 0.0f;
	CHECK_FALSE(vr_controls::rayHitsGround(origin, out, testGround, nullptr, 25.0f, 5000.0f, distance));
	// from inside the wall (x > 500, ground at 50), down along -x at 45
	// degrees: out of the wall's face at x = 500 (z 25), then down onto the
	// low ground (10) at x = 485
	const float inWall[3] = {520.0f, 0.0f, 45.0f};
	const float downOut[3] = {-s, 0.0f, -s};
	REQUIRE(vr_controls::rayHitsGround(inWall, downOut, testGround, nullptr, 5.0f, 5000.0f, distance));
	CHECK(distance * s == doctest::Approx(35.0f).epsilon(0.01));
}

TEST_CASE("world pick: spheres are hit on their near side, missed beside, ignored behind") {
	const float origin[3] = {0.0f, 0.0f, 0.0f};
	const float dir[3] = {1.0f, 0.0f, 0.0f};
	const float centre[3] = {100.0f, 0.0f, 0.0f};
	float distance = 0.0f;
	REQUIRE(vr_controls::rayHitsSphere(origin, dir, centre, 20.0f, distance));
	CHECK(distance == doctest::Approx(80.0f));
	const float beside[3] = {100.0f, 30.0f, 0.0f};
	CHECK_FALSE(vr_controls::rayHitsSphere(origin, dir, beside, 20.0f, distance));
	const float behind[3] = {-100.0f, 0.0f, 0.0f};
	CHECK_FALSE(vr_controls::rayHitsSphere(origin, dir, behind, 20.0f, distance));
}

TEST_CASE("rayHitsBox: where a ray first meets a box") {
	const float boxMin[3] = {90.0f, -10.0f, -20.0f};
	const float boxMax[3] = {110.0f, 10.0f, 20.0f};
	const float origin[3] = {0.0f, 0.0f, 0.0f};
	const float along[3] = {1.0f, 0.0f, 0.0f};
	float distance = 0.0f;
	REQUIRE(vr_controls::rayHitsBox(origin, along, boxMin, boxMax, distance));
	CHECK(distance == doctest::Approx(90.0f));

	// beside it, and pointing away from it
	const float beside[3] = {0.0f, 11.0f, 0.0f};
	CHECK_FALSE(vr_controls::rayHitsBox(beside, along, boxMin, boxMax, distance));
	const float away[3] = {-1.0f, 0.0f, 0.0f};
	CHECK_FALSE(vr_controls::rayHitsBox(origin, away, boxMin, boxMax, distance));

	// at an angle: enters through the top
	const float above[3] = {100.0f, 50.0f, 0.0f};
	const float down[3] = {0.0f, -1.0f, 0.0f};
	REQUIRE(vr_controls::rayHitsBox(above, down, boxMin, boxMax, distance));
	CHECK(distance == doctest::Approx(40.0f));

	// a slanted ray that passes over the corner misses
	const float s = 0.7071068f;
	const float slanted[3] = {s, s, 0.0f};
	const float low[3] = {0.0f, 0.0f, 0.0f};
	CHECK_FALSE(vr_controls::rayHitsBox(low, slanted, boxMin, boxMax, distance));

	// where it leaves, when asked: straight through the 20-long box
	float leaving = 0.0f;
	REQUIRE(vr_controls::rayHitsBox(origin, along, boxMin, boxMax, distance, &leaving));
	CHECK(distance == doctest::Approx(90.0f));
	CHECK(leaving == doctest::Approx(110.0f));
	// through a corner region: leaves by a side face, sooner than the far end
	const float tilt[3] = {0.8944272f, 0.4472136f, 0.0f};
	const float start[3] = {80.0f, 0.0f, 0.0f};
	REQUIRE(vr_controls::rayHitsBox(start, tilt, boxMin, boxMax, distance, &leaving));
	CHECK(distance == doctest::Approx(11.18034f));
	CHECK(leaving == doctest::Approx(22.36068f));

	// from inside: not a hit, as rayHitsSphere
	const float inside[3] = {100.0f, 0.0f, 0.0f};
	CHECK_FALSE(vr_controls::rayHitsBox(inside, along, boxMin, boxMax, distance));
}

TEST_CASE("boxPickSphere: centred on a unit's box, sized by it") {
	// a mech-sized box: 60 tall, the sphere 1.2 times its largest half extent
	const float mechMin[3] = {-10.0f, -8.0f, 0.0f};
	const float mechMax[3] = {10.0f, 8.0f, 60.0f};
	float centre[3] = {0.0f, 0.0f, 0.0f};
	float radius = 0.0f;
	vr_controls::boxPickSphere(mechMin, mechMax, 10.0f, centre, radius);
	CHECK(centre[0] == doctest::Approx(0.0f));
	CHECK(centre[1] == doctest::Approx(0.0f));
	CHECK(centre[2] == doctest::Approx(30.0f));
	CHECK(radius == doctest::Approx(36.0f));

	// power armour: a small box low down, so the centre is on it, not 6 m up;
	// the sphere is no smaller than minRadius
	const float paMin[3] = {102.0f, 48.0f, 5.0f};
	const float paMax[3] = {106.0f, 52.0f, 15.0f};
	vr_controls::boxPickSphere(paMin, paMax, 10.0f, centre, radius);
	CHECK(centre[0] == doctest::Approx(104.0f));
	CHECK(centre[1] == doctest::Approx(50.0f));
	CHECK(centre[2] == doctest::Approx(10.0f));
	CHECK(radius == doctest::Approx(10.0f));

	// corners given either way round (rotated or mirrored boxes)
	vr_controls::boxPickSphere(paMax, paMin, 1.0f, centre, radius);
	CHECK(centre[2] == doctest::Approx(10.0f));
	CHECK(radius == doctest::Approx(6.0f));
}

TEST_CASE("sticks: small deflections do nothing, full ones give their direction") {
	const float centre[2] = {0.0f, 0.0f};
	const float nudge[2] = {0.2f, -0.2f};
	CHECK(vr_controls::stickActions(nudge, nudge, 0) == 0u);

	const float up[2] = {0.0f, 1.0f};
	const float right[2] = {1.0f, 0.0f};
	const float downLeft[2] = {-0.8f, -0.8f};
	CHECK(vr_controls::stickActions(up, centre, 0) == vr_controls::PAN_UP);
	CHECK(vr_controls::stickActions(right, centre, 0) == vr_controls::PAN_RIGHT);
	CHECK(vr_controls::stickActions(downLeft, centre, 0) == (vr_controls::PAN_DOWN | vr_controls::PAN_LEFT));
	// right stick: x turns, up zooms in
	CHECK(vr_controls::stickActions(centre, right, 0) == vr_controls::ROTATE_RIGHT);
	const float left[2] = {-1.0f, 0.0f};
	CHECK(vr_controls::stickActions(centre, left, 0) == vr_controls::ROTATE_LEFT);
	CHECK(vr_controls::stickActions(centre, up, 0) == vr_controls::ZOOM_IN);
	const float down[2] = {0.0f, -1.0f};
	CHECK(vr_controls::stickActions(centre, down, 0) == vr_controls::ZOOM_OUT);
}

TEST_CASE("sticks: hysteresis keeps a direction on until the stick is mostly back") {
	const float centre[2] = {0.0f, 0.0f};
	const float half[2] = {0.4f, 0.0f};
	// 0.4 does not start a direction
	CHECK(vr_controls::stickActions(half, centre, 0) == 0u);
	// but keeps one going
	CHECK(vr_controls::stickActions(half, centre, vr_controls::PAN_RIGHT) == vr_controls::PAN_RIGHT);
	const float low[2] = {0.2f, 0.0f};
	CHECK(vr_controls::stickActions(low, centre, vr_controls::PAN_RIGHT) == 0u);
}

TEST_CASE("sticks: turning wins over panning and zoom (turning holds shift, which changes those keys)") {
	const float up[2] = {0.0f, 1.0f};
	const float right[2] = {1.0f, 0.0f};
	CHECK(vr_controls::stickActions(up, right, 0) == vr_controls::ROTATE_RIGHT);
	const float upRight[2] = {0.8f, 0.8f};
	CHECK(vr_controls::stickActions(up, upRight, 0) == vr_controls::ROTATE_RIGHT);
}

TEST_CASE("sticks: the left stick pans the way the head faces, not the game camera") {
	const float centre[2] = {0.0f, 0.0f};
	const float up[2] = {0.0f, 1.0f};
	const float right[2] = {1.0f, 0.0f};
	float game[2];

	// facing straight ahead: as it is
	vr_controls::headRelativeStick(up, 0.0f, game);
	CHECK(game[0] == doctest::Approx(0.0f));
	CHECK(game[1] == doctest::Approx(1.0f));

	// turned left (positive yaw, as yawOf): ahead of the head is the game's left
	vr_controls::headRelativeStick(up, 0.5f * kPi, game);
	CHECK(vr_controls::stickActions(game, centre, 0) == vr_controls::PAN_LEFT);
	// and the head's right is the game's ahead
	vr_controls::headRelativeStick(right, 0.5f * kPi, game);
	CHECK(vr_controls::stickActions(game, centre, 0) == vr_controls::PAN_UP);

	// turned round: pushing ahead pans the game's down, not up (the inverted pan)
	vr_controls::headRelativeStick(up, kPi, game);
	CHECK(vr_controls::stickActions(game, centre, 0) == vr_controls::PAN_DOWN);
	vr_controls::headRelativeStick(up, -kPi, game);
	CHECK(vr_controls::stickActions(game, centre, 0) == vr_controls::PAN_DOWN);

	// half way between: both keys, the nearest of the eight directions
	vr_controls::headRelativeStick(up, -0.25f * kPi, game);
	CHECK(vr_controls::stickActions(game, centre, 0) == (vr_controls::PAN_UP | vr_controls::PAN_RIGHT));

	// a small deflection stays small, whatever the heading
	const float nudge[2] = {0.2f, 0.2f};
	vr_controls::headRelativeStick(nudge, 1.0f, game);
	CHECK(vr_controls::stickActions(game, centre, 0) == 0u);
}

TEST_CASE("sticks: a part push pans at any heading") {
	const float centre[2] = {0.0f, 0.0f};
	float game[2];
	// past the start threshold, but turned 45 degrees each axis alone would
	// be under it (0.42): the push still pans, both ways at once
	const float push[2] = {0.0f, 0.6f};
	vr_controls::headRelativeStick(push, 0.25f * kPi, game);
	CHECK(vr_controls::stickActions(game, centre, 0) == (vr_controls::PAN_UP | vr_controls::PAN_LEFT));
	// a little off ahead is still ahead alone
	vr_controls::headRelativeStick(push, 0.15f, game);
	CHECK(vr_controls::stickActions(game, centre, 0) == vr_controls::PAN_UP);
	// under the start threshold nothing starts, at any heading
	const float light[2] = {0.0f, 0.45f};
	for (int i = 0; i < 16; ++i) {
		vr_controls::headRelativeStick(light, (float)i * kPi / 8.0f, game);
		CHECK(vr_controls::stickActions(game, centre, 0) == 0u);
	}
	// a push let back to over the stop threshold keeps panning, diagonally too
	const uint32_t upLeft = vr_controls::PAN_UP | vr_controls::PAN_LEFT;
	const float held[2] = {0.0f, 0.4f};
	vr_controls::headRelativeStick(held, 0.25f * kPi, game);
	CHECK(vr_controls::stickActions(game, centre, upLeft) == upLeft);
}

}

TEST_CASE("a beam to a far pick still has a valid orientation")
{
	// OpenXR refuses a whole frame over a layer whose quaternion is not unit
	// (XR_ERROR_POSE_INVALID, Quest): a world pick can be a kilometre or more
	// away, and the eye only centimetres from the beam's line
	int worst = 0;
	float worstError = 0.0f;
	for (int i = 0; i < 2000; ++i)
	{
		const float a = 0.0031f * (float)i;
		const float from[3] = {0.2f + 0.1f * std::sin(a), -0.3f, -0.2f + 0.1f * std::cos(a * 3.0f)};
		const float dir[3] = {std::sin(a * 7.0f), -0.3f - 0.2f * std::cos(a), -std::cos(a * 7.0f)};
		const float metres = 50.0f + 1.0f * (float)i;
		const float to[3] = {from[0] + dir[0] * metres, from[1] + dir[1] * metres, from[2] + dir[2] * metres};
		// the eye just off the line, as when sighting along the controller
		const float off = 0.002f + 0.00002f * (float)(i % 500);
		const float eye[3] = {from[0] + off, from[1] + off, from[2] - off};
		float length = 0.0f;
		const vr_controls::Pose pose = vr_controls::beamPose(from, to, eye, length);
		const float* q = pose.orientation;
		const float norm = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
		const float error = std::fabs(norm - 1.0f);
		if (!(error <= worstError))
		{
			worstError = error;
			worst = i;
		}
	}
	INFO("worst at step ", worst);
	CHECK(worstError < 0.001f);
}

TEST_SUITE("VRControls") {

namespace {

// feeds one button through a press pattern: each step is (down, seconds)
uint32_t step(vr_controls::PressPattern& p, bool down, double t, bool hasLong)
{
	return vr_controls::pressEvents(p, down, t, hasLong);
}

}

TEST_CASE("press patterns: without a long press a click fires on the way down")
{
	vr_controls::PressPattern p;
	CHECK(step(p, true, 1.0, false) == vr_controls::PRESS_CLICK);
	CHECK(step(p, true, 2.0, false) == 0u);		// held: nothing more, ever
	CHECK(step(p, false, 2.1, false) == 0u);
}

TEST_CASE("press patterns: with a long press the click waits for the release")
{
	vr_controls::PressPattern p;
	CHECK(step(p, true, 1.0, true) == 0u);
	CHECK(step(p, true, 1.2, true) == 0u);
	CHECK(step(p, false, 1.3, true) == vr_controls::PRESS_CLICK);
}

TEST_CASE("press patterns: a long press fires once while held, and no click")
{
	vr_controls::PressPattern p;
	CHECK(step(p, true, 1.0, true) == 0u);
	CHECK(step(p, true, 1.49, true) == 0u);
	CHECK(step(p, true, 1.5, true) == vr_controls::PRESS_LONG);
	CHECK(step(p, true, 2.5, true) == 0u);
	CHECK(step(p, false, 2.6, true) == 0u);
	// and a quick press after it is a click, not a double
	CHECK(step(p, true, 2.7, true) == 0u);
	CHECK(step(p, false, 2.8, true) == vr_controls::PRESS_CLICK);
}

TEST_CASE("press patterns: a double click is a click, then a double on the second press")
{
	vr_controls::PressPattern p;
	CHECK(step(p, true, 1.0, true) == 0u);
	CHECK(step(p, false, 1.1, true) == vr_controls::PRESS_CLICK);
	CHECK(step(p, true, 1.35, true) == vr_controls::PRESS_DOUBLE);
	CHECK(step(p, true, 2.0, true) == 0u);		// no long press on the second press
	CHECK(step(p, false, 2.1, true) == 0u);		// nor a click
	// a third press soon after is a click again
	CHECK(step(p, true, 2.2, true) == 0u);
	CHECK(step(p, false, 2.3, true) == vr_controls::PRESS_CLICK);
}

TEST_CASE("press patterns: a slow second press is two clicks")
{
	vr_controls::PressPattern p;
	step(p, true, 1.0, false);
	step(p, false, 1.1, false);
	CHECK(step(p, true, 1.45, false) == vr_controls::PRESS_CLICK);
	CHECK(step(p, false, 1.5, false) == 0u);
	CHECK(step(p, true, 1.7, false) == vr_controls::PRESS_DOUBLE);
}

TEST_CASE("chords: the button with the modifier held, repeated until the modifier is let go")
{
	vr_controls::Chord c;
	CHECK_FALSE(vr_controls::chordPress(c, true, false));
	CHECK_FALSE(c.modifierUsed);
	CHECK(vr_controls::chordPress(c, true, true));
	CHECK(c.modifierUsed);
	CHECK(c.buttonInChord);
	CHECK_FALSE(vr_controls::chordPress(c, true, true));	// held: once
	CHECK_FALSE(vr_controls::chordPress(c, true, false));
	CHECK_FALSE(c.buttonInChord);
	CHECK(c.modifierUsed);
	CHECK(vr_controls::chordPress(c, true, true));		// again, modifier still held
	vr_controls::chordPress(c, true, false);
	CHECK_FALSE(vr_controls::chordPress(c, false, false));
	CHECK_FALSE(c.modifierUsed);
}

TEST_CASE("taps: held until the game reads the keyboard, then a frame up before the next")
{
	vr_controls::TapQueue q;
	CHECK(vr_controls::currentTap(q, 5) == nullptr);
	vr_controls::KeyTap e;
	e.key = 8;
	vr_controls::KeyTap grave;
	grave.key = 53;
	grave.shift = true;
	vr_controls::pushTap(q, e);
	vr_controls::pushTap(q, grave);
	// several headset frames before the game's next step: still E
	for (int frame = 0; frame < 3; ++frame)
	{
		const vr_controls::KeyTap* t = vr_controls::currentTap(q, 5);
		REQUIRE(t != nullptr);
		CHECK(t->key == 8);
	}
	// the game read it: up for a frame, then the next one
	CHECK(vr_controls::currentTap(q, 6) == nullptr);
	const vr_controls::KeyTap* t = vr_controls::currentTap(q, 6);
	REQUIRE(t != nullptr);
	CHECK(t->key == 53);
	CHECK(t->shift);
	CHECK(vr_controls::currentTap(q, 6) != nullptr);
	CHECK(vr_controls::currentTap(q, 7) == nullptr);
	CHECK(vr_controls::currentTap(q, 8) == nullptr);
}

TEST_CASE("taps: a full queue drops the newest")
{
	vr_controls::TapQueue q;
	for (int i = 1; i <= vr_controls::TapQueue::kSize + 2; ++i)
	{
		vr_controls::KeyTap t;
		t.key = i;
		vr_controls::pushTap(q, t);
	}
	CHECK(q.count == vr_controls::TapQueue::kSize);
	CHECK(q.taps[vr_controls::TapQueue::kSize - 1].key == vr_controls::TapQueue::kSize);
}

TEST_CASE("chords: the modifier let go first keeps the button out of its own patterns")
{
	vr_controls::Chord c;
	CHECK(vr_controls::chordPress(c, true, true));
	CHECK_FALSE(vr_controls::chordPress(c, false, true));
	CHECK_FALSE(c.modifierUsed);
	CHECK(c.buttonInChord);
	vr_controls::chordPress(c, false, false);
	CHECK_FALSE(c.buttonInChord);
	// pressed alone, it is no chord
	CHECK_FALSE(vr_controls::chordPress(c, false, true));
	CHECK_FALSE(c.buttonInChord);
}

TEST_CASE("stick scroll: a step as the stick goes up or down, then repeats after a pause")
{
	vr_controls::StickScroll s;
	CHECK(vr_controls::scrollSteps(s, 0.0f, 0.0) == 0);
	CHECK(vr_controls::scrollSteps(s, 0.2f, 0.0) == 0);       // under the threshold
	// up is a wheel step up, at once
	CHECK(vr_controls::scrollSteps(s, 0.6f, 1.0) == 1);
	CHECK(vr_controls::scrollSteps(s, 0.9f, 1.1) == 0);
	// held past the pause: kScrollRate a second
	const double first = 1.0 + vr_controls::kScrollDelay;
	CHECK(vr_controls::scrollSteps(s, 0.9f, first) == 1);
	CHECK(vr_controls::scrollSteps(s, 0.9f, first + 0.5 / vr_controls::kScrollRate) == 0);
	CHECK(vr_controls::scrollSteps(s, 0.9f, first + 1.0 / vr_controls::kScrollRate) == 1);
	// let go, then down: a step down at once
	CHECK(vr_controls::scrollSteps(s, 0.0f, 2.0) == 0);
	CHECK(vr_controls::scrollSteps(s, -0.7f, 2.1) == -1);
	CHECK(vr_controls::scrollSteps(s, -0.7f, 2.2) == 0);
}

TEST_CASE("stick scroll: the threshold does not flicker, and a reversal steps at once")
{
	vr_controls::StickScroll s;
	CHECK(vr_controls::scrollSteps(s, 0.6f, 0.0) == 1);
	// sagging to 0.4 still holds it (stops below 0.3, as the camera's sticks)
	CHECK(vr_controls::scrollSteps(s, 0.4f, 0.1) == 0);
	CHECK(vr_controls::scrollSteps(s, 0.4f, vr_controls::kScrollDelay) == 1);
	// straight over to down
	CHECK(vr_controls::scrollSteps(s, -0.6f, vr_controls::kScrollDelay + 0.01) == -1);
	CHECK(vr_controls::scrollSteps(s, 0.2f, 1.0) == 0);
	CHECK(s.direction == 0);
}

TEST_CASE("stick scroll: a long frame gives a few steps, not a jump")
{
	vr_controls::StickScroll s;
	CHECK(vr_controls::scrollSteps(s, 1.0f, 0.0) == 1);
	const int steps = vr_controls::scrollSteps(s, 1.0f, 10.0);
	CHECK(steps >= 1);
	CHECK(steps <= vr_controls::kScrollMaxSteps);
	// and it carries on at the rate from there
	CHECK(vr_controls::scrollSteps(s, 1.0f, 10.0 + 0.5 / vr_controls::kScrollRate) == 0);
	CHECK(vr_controls::scrollSteps(s, 1.0f, 10.0 + 1.0 / vr_controls::kScrollRate) == 1);
}

TEST_CASE("world pick: a new press waits for the alpha read, a held drag does not")
{
	using vr_controls::worldPickUsable;
	const float panel = 0.1f;
	// a new press: only where the read says no interface covers the pick
	CHECK(worldPickUsable(true, true, 0.0f, panel, false));
	CHECK_FALSE(worldPickUsable(true, true, 0.8f, panel, false));	// over the panel
	CHECK_FALSE(worldPickUsable(true, false, 0.0f, panel, false));	// read not caught up
	// held on the world: the pick moves every frame and the read lags, so
	// the drag follows the pick (it stuck at the press point before)
	CHECK(worldPickUsable(true, false, 0.0f, panel, true));
	CHECK(worldPickUsable(true, true, 0.8f, panel, true));
	// no pick (the sky, behind the head): never
	CHECK_FALSE(worldPickUsable(false, true, 0.0f, panel, true));
	CHECK_FALSE(worldPickUsable(false, true, 0.0f, panel, false));
}

TEST_CASE("stick aim: clicked in and pushed, the stick picks a called shot; up is the head")
{
	using namespace vr_controls;
	const float centre[2] = {0.0f, 0.0f};
	const float up[2] = {0.1f, 0.8f}, down[2] = {-0.1f, -0.8f};
	const float left[2] = {-0.8f, 0.1f}, right[2] = {0.8f, -0.1f};

	StickAim a;
	CHECK(stickAim(a, false, up) == AIM_NONE);		// not clicked: the stick pans
	CHECK(stickAim(a, true, centre) == AIM_NONE);	// clicked, not pushed: force fire
	CHECK(stickAim(a, true, up) == AIM_HEAD);
	a = StickAim();
	CHECK(stickAim(a, true, down) == AIM_LEGS);
	a = StickAim();
	CHECK(stickAim(a, true, left) == AIM_LEFT_ARM);
	a = StickAim();
	CHECK(stickAim(a, true, right) == AIM_RIGHT_ARM);
	CHECK(a.aim == AIM_RIGHT_ARM);
	CHECK(stickAim(a, false, right) == AIM_NONE);	// let go: no aim
	CHECK(a.aim == AIM_NONE);
}

TEST_CASE("stick aim: a chosen part holds as the push eases, and on the diagonal")
{
	using namespace vr_controls;
	StickAim a;
	const float up[2] = {0.0f, 0.8f};
	CHECK(stickAim(a, true, up) == AIM_HEAD);
	const float easing[2] = {0.0f, 0.4f};		// under the start, over the stop
	CHECK(stickAim(a, true, easing) == AIM_HEAD);
	const float diagonal[2] = {0.6f, 0.6f};		// as far right as up: stays
	CHECK(stickAim(a, true, diagonal) == AIM_HEAD);
	const float mostlyRight[2] = {0.9f, 0.3f};	// clearly further right
	CHECK(stickAim(a, true, mostlyRight) == AIM_RIGHT_ARM);
	const float back[2] = {0.1f, 0.2f};			// nearly centred
	CHECK(stickAim(a, true, back) == AIM_NONE);
	const float weak[2] = {0.0f, 0.4f};			// a new push must reach the start
	CHECK(stickAim(a, true, weak) == AIM_NONE);
}

TEST_CASE("stick aim: after a click the stick pans only once back near the centre")
{
	using namespace vr_controls;
	StickAim a;
	const float centre[2] = {0.0f, 0.0f};
	const float down[2] = {0.0f, -0.9f};
	CHECK_FALSE(a.panHeld);
	stickAim(a, false, down);
	CHECK_FALSE(a.panHeld);						// an ordinary pan
	stickAim(a, true, down);
	CHECK(a.panHeld);							// clicked in: no panning
	stickAim(a, false, down);
	CHECK(a.panHeld);							// let go still pushed: no sudden pan
	const float nearCentre[2] = {0.1f, -0.2f};
	stickAim(a, false, nearCentre);
	CHECK_FALSE(a.panHeld);
	stickAim(a, false, down);
	CHECK_FALSE(a.panHeld);
	stickAim(a, true, centre);
	CHECK(a.panHeld);							// a plain click (force fire) holds it too
}

}
