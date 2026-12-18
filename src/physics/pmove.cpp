#include "physics/pmove.h"

#include <cmath>

namespace da {

namespace {
constexpr float kOverclip = 1.001f;
constexpr float kMinWalkNormal = 0.7f;
constexpr int kMaxClipPlanes = 5;

Vec3 clipVelocity(const Vec3& in, const Vec3& normal, float overbounce) {
    float backoff = dot(in, normal);
    backoff = backoff < 0 ? backoff * overbounce : backoff / overbounce;
    return in - normal * backoff;
}

struct Ctx {
    PlayerMove& pm;
    const UserCmd& cmd;
    const CollisionWorld& world;
    const MoveParams& p;
    Vec3 mins, maxs;
    bool groundPlane = false;
    Vec3 groundNormal{0, 1, 0};
    float dt = kTickDt;
    PmoveEvents ev;

    TraceResult trace(const Vec3& a, const Vec3& b) const { return world.trace(a, b, mins, maxs, MASK_PLAYER); }
};

void groundTrace(Ctx& c) {
    Vec3 down = c.pm.origin - Vec3{0, 0.25f, 0};
    TraceResult tr = c.trace(c.pm.origin, down);
    c.groundPlane = false;
    if (tr.allSolid || tr.fraction == 1.0f) {
        c.pm.flags &= ~PMF_ON_GROUND;
        return;
    }
    // Moving up fast (jump / pad) - not grounded yet.
    if (c.pm.velocity.y > 0 && dot(c.pm.velocity, tr.normal) > 10.0f) {
        c.pm.flags &= ~PMF_ON_GROUND;
        return;
    }
    if (tr.normal.y < kMinWalkNormal) {
        c.pm.flags &= ~PMF_ON_GROUND;  // steep slope: slide
        c.groundPlane = true;
        c.groundNormal = tr.normal;
        return;
    }
    c.groundPlane = true;
    c.groundNormal = tr.normal;
    if (!(c.pm.flags & PMF_ON_GROUND)) {
        c.ev.landed = true;
        c.ev.landSpeed = -c.pm.velocity.y;
        c.pm.flags &= ~PMF_PAD_LAUNCH;
    }
    c.pm.flags |= PMF_ON_GROUND;
}

// Quake-style slide move: up to 4 bumps, clipping velocity against touched planes.
bool slideMove(Ctx& c, bool gravity) {
    Vec3 planes[kMaxClipPlanes];
    int numPlanes = 0;
    Vec3 endVelocity;
    if (gravity) {
        endVelocity = c.pm.velocity;
        endVelocity.y -= c.p.gravity * c.dt;
        c.pm.velocity.y = (c.pm.velocity.y + endVelocity.y) * 0.5f;
        if (c.groundPlane) c.pm.velocity = clipVelocity(c.pm.velocity, c.groundNormal, kOverclip);
    }
    float timeLeft = c.dt;
    if (c.groundPlane) planes[numPlanes++] = c.groundNormal;
    planes[numPlanes++] = normalize(c.pm.velocity);

    int bump;
    for (bump = 0; bump < 4; ++bump) {
        Vec3 end = c.pm.origin + c.pm.velocity * timeLeft;
        TraceResult tr = c.trace(c.pm.origin, end);
        if (tr.allSolid) {
            c.pm.velocity.y = 0;
            return true;
        }
        if (tr.fraction > 0) c.pm.origin = tr.endpos;
        if (tr.fraction == 1.0f) break;
        timeLeft -= timeLeft * tr.fraction;
        if (numPlanes >= kMaxClipPlanes) {
            c.pm.velocity = Vec3{};
            return true;
        }
        int i;
        for (i = 0; i < numPlanes; ++i) {
            if (dot(tr.normal, planes[i]) > 0.99f) {
                c.pm.velocity += tr.normal;  // nudge off the same plane
                break;
            }
        }
        if (i < numPlanes) continue;
        planes[numPlanes++] = tr.normal;

        for (i = 0; i < numPlanes; ++i) {
            float into = dot(c.pm.velocity, planes[i]);
            if (into >= 0.1f) continue;
            Vec3 clipVel = clipVelocity(c.pm.velocity, planes[i], kOverclip);
            Vec3 endClip = gravity ? clipVelocity(endVelocity, planes[i], kOverclip) : Vec3{};
            for (int j = 0; j < numPlanes; ++j) {
                if (j == i) continue;
                if (dot(clipVel, planes[j]) >= 0.1f) continue;
                clipVel = clipVelocity(clipVel, planes[j], kOverclip);
                if (gravity) endClip = clipVelocity(endClip, planes[j], kOverclip);
                if (dot(clipVel, planes[i]) >= 0) continue;
                Vec3 dir = normalize(cross(planes[i], planes[j]));
                clipVel = dir * dot(dir, c.pm.velocity);
                if (gravity) endClip = dir * dot(dir, endVelocity);
                for (int k = 0; k < numPlanes; ++k) {
                    if (k == i || k == j) continue;
                    if (dot(clipVel, planes[k]) >= 0.1f) continue;
                    c.pm.velocity = Vec3{};
                    return true;
                }
            }
            c.pm.velocity = clipVel;
            if (gravity) endVelocity = endClip;
            break;
        }
    }
    if (gravity) c.pm.velocity = endVelocity;
    return bump != 0;
}

void stepSlideMove(Ctx& c, bool gravity) {
    Vec3 startO = c.pm.origin, startV = c.pm.velocity;
    if (!slideMove(c, gravity)) return;  // moved without collision

    Vec3 down = startO - Vec3{0, c.p.stepHeight, 0};
    TraceResult tr = c.trace(startO, down);
    // never step up while still moving up off non-walkable ground
    if (startV.y > 0 && (tr.fraction == 1.0f || tr.normal.y < kMinWalkNormal)) return;

    Vec3 slidO = c.pm.origin, slidV = c.pm.velocity;
    Vec3 up = startO + Vec3{0, c.p.stepHeight, 0};
    tr = c.trace(startO, up);
    if (tr.allSolid) return;
    float stepSize = tr.endpos.y - startO.y;
    c.pm.origin = tr.endpos;
    c.pm.velocity = startV;
    slideMove(c, gravity);

    down = c.pm.origin - Vec3{0, stepSize, 0};
    tr = c.trace(c.pm.origin, down);
    if (!tr.allSolid) c.pm.origin = tr.endpos;
    if (tr.fraction < 1.0f) c.pm.velocity = clipVelocity(c.pm.velocity, tr.normal, kOverclip);

    // Keep the stepped result only if it got us further horizontally.
    Vec3 dStep = c.pm.origin - startO, dSlide = slidO - startO;
    dStep.y = dSlide.y = 0;
    if (lengthSq(dStep) + 0.01f < lengthSq(dSlide)) {
        c.pm.origin = slidO;
        c.pm.velocity = slidV;
    } else if (c.pm.origin.y - startO.y > 1.0f) {
        c.ev.stepped = true;
    }
}

void applyFriction(Ctx& c) {
    Vec3 v = c.pm.velocity;
    if (c.pm.flags & PMF_ON_GROUND) v.y = 0;
    float speed = length(v);
    if (speed < 1.0f) {
        c.pm.velocity.x = 0;
        c.pm.velocity.z = 0;
        return;
    }
    float drop = 0;
    if (c.pm.flags & PMF_ON_GROUND) {
        float control = speed < c.p.stopSpeed ? c.p.stopSpeed : speed;
        drop += control * c.p.friction * c.dt;
    }
    float newSpeed = std::max(0.0f, speed - drop) / speed;
    c.pm.velocity *= newSpeed;
}

void accelerate(Ctx& c, const Vec3& wishdir, float wishspeed, float accel) {
    float current = dot(c.pm.velocity, wishdir);
    float add = wishspeed - current;
    if (add <= 0) return;
    float accelSpeed = std::min(accel * c.dt * wishspeed, add);
    c.pm.velocity += wishdir * accelSpeed;
}

// CPM-style air control: steer velocity toward wishdir while holding only forward/back.
void airControl(Ctx& c, const Vec3& wishdir, float wishspeed) {
    if (c.cmd.forward == 0 || c.cmd.right != 0 || wishspeed == 0) return;
    float zspeed = c.pm.velocity.y;
    Vec3 v{c.pm.velocity.x, 0, c.pm.velocity.z};
    float speed = length(v);
    if (speed < 1.0f) return;
    v = v / speed;
    float d = dot(v, wishdir);
    float k = 32.0f * c.p.airControl * d * d * c.dt;
    if (d > 0) {
        v = normalize(v * speed + wishdir * k);
        c.pm.velocity = v * speed;
        c.pm.velocity.y = zspeed;
    }
}

bool checkJump(Ctx& c) {
    if (!(c.cmd.buttons & BTN_JUMP)) {
        c.pm.flags &= ~PMF_JUMP_HELD;
        return false;
    }
    if ((c.pm.flags & PMF_JUMP_HELD) && !c.p.autoHop) return false;
    c.pm.flags |= PMF_JUMP_HELD;
    c.pm.flags &= ~PMF_ON_GROUND;
    c.groundPlane = false;
    // Keep upward ramp velocity (ramp jumps) and add jump impulse.
    c.pm.velocity.y = std::max(c.pm.velocity.y, 0.0f) + c.p.jumpVelocity;
    c.ev.jumped = true;
    return true;
}

void checkCrouch(Ctx& c) {
    if (c.cmd.buttons & BTN_CROUCH) {
        c.pm.flags |= PMF_CROUCHED;
    } else if (c.pm.flags & PMF_CROUCHED) {
        // try to stand up
        TraceResult tr = c.world.trace(c.pm.origin, c.pm.origin, kPlayerMins, kPlayerMaxs, MASK_PLAYER);
        if (!tr.allSolid && !tr.startSolid) c.pm.flags &= ~PMF_CROUCHED;
    }
    c.mins = kPlayerMins;
    c.maxs = playerMaxs(c.pm);
}

void touchJumpPads(Ctx& c) {
    if (c.pm.padCooldown > 0) {
        --c.pm.padCooldown;
        return;
    }
    AABB box{c.pm.origin + c.mins, c.pm.origin + c.maxs};
    for (const JumpPad& pad : c.world.jumpPads) {
        if (pad.box.overlaps(box)) {
            c.pm.velocity = pad.launch;
            c.pm.flags &= ~PMF_ON_GROUND;
            c.pm.flags |= PMF_PAD_LAUNCH;
            c.pm.padCooldown = 12;
            c.ev.padLaunched = true;
            return;
        }
    }
}
}  // namespace

PmoveEvents pmove(PlayerMove& pm, const UserCmd& cmd, const CollisionWorld& world, const MoveParams& params) {
    Ctx c{pm, cmd, world, params, kPlayerMins, kPlayerMaxs};
    if (!isFinite(pm.origin) || !isFinite(pm.velocity)) {
        pm.velocity = Vec3{};
    }
    if (pm.flags & PMF_DEAD) {
        c.maxs = kPlayerCrouchMaxs;
        groundTrace(c);
        if (pm.flags & PMF_ON_GROUND) applyFriction(c);
        stepSlideMove(c, !(pm.flags & PMF_ON_GROUND));
        return c.ev;
    }
    checkCrouch(c);

    float fmove = cmd.forward / 127.0f, smove = cmd.right / 127.0f;
    Vec3 fwd = anglesToForward(cmd.yaw, 0);
    Vec3 right = yawToRight(cmd.yaw);
    Vec3 wishvel = fwd * fmove + right * smove;
    wishvel.y = 0;
    float wishspeed = length(wishvel);
    Vec3 wishdir = wishspeed > 1e-4f ? wishvel / wishspeed : Vec3{};
    float maxSpeed = (pm.flags & PMF_CROUCHED) ? params.crouchSpeed : params.maxSpeed;
    wishspeed = std::min(wishspeed, 1.0f) * maxSpeed;

    groundTrace(c);

    if ((pm.flags & PMF_ON_GROUND) && checkJump(c)) {
        // jumped: run air movement this tick so the jump is never eaten by friction
    } else if (!(cmd.buttons & BTN_JUMP)) {
        pm.flags &= ~PMF_JUMP_HELD;
    }

    if (pm.flags & PMF_ON_GROUND) {
        applyFriction(c);
        accelerate(c, wishdir, wishspeed, params.groundAccel);
        pm.velocity = clipVelocity(pm.velocity, c.groundNormal, kOverclip);
        if (lengthSq(pm.velocity) > 0) stepSlideMove(c, false);
    } else {
        float accel = dot(pm.velocity, wishdir) < 0 ? params.airStopAccel : params.airAccel;
        float wish = wishspeed;
        if (cmd.forward == 0 && cmd.right != 0) {
            wish = std::min(wish, params.strafeWishCap);
            accel = params.strafeAccel;
        }
        accelerate(c, wishdir, wish, accel);
        airControl(c, wishdir, wishspeed);
        stepSlideMove(c, true);
    }

    groundTrace(c);
    touchJumpPads(c);
    return c.ev;
}

}  // namespace da
