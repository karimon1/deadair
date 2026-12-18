// DEAD AIR - bot brain. Bots run on the server and drive their player exclusively through
// UserCmds, using the same movement and weapon code as humans (no cheating on physics).
#pragma once

#include <memory>
#include <vector>

#include "bots/navgraph.h"
#include "core/rng.h"
#include "gameplay/game_world.h"

namespace da {

class Bot {
public:
    Bot(int playerId, int skill, uint64_t seed);
    int playerId() const { return id_; }
    int skill() const { return skill_; }
    UserCmd think(const GameWorld& world, const NavGraph& nav);

private:
    struct Target {
        int id = -1;
        uint32_t seenSinceMs = 0;   // first time continuously visible
        Vec3 lastSeenPos;
        uint32_t lastSeenMs = 0;
    };

    void chooseGoal(const GameWorld& world, const NavGraph& nav, const Player& self);
    void updateTarget(const GameWorld& world, const Player& self);
    Vec3 followPath(const GameWorld& world, const NavGraph& nav, const Player& self, bool& wantJump);
    int chooseWeapon(const Player& self, float dist) const;

    int id_;
    int skill_;
    Rng rng_;
    uint32_t seq_ = 0;

    std::vector<int> path_;
    size_t pathIdx_ = 0;
    int goalNode_ = -1;
    uint32_t goalSetMs_ = 0;
    uint32_t lastProgressMs_ = 0;
    float bestGoalDist_ = 1e9f;

    Target target_;
    float aimYaw_ = 0, aimPitch_ = 0;
    float aimErrYaw_ = 0, aimErrPitch_ = 0;
    uint32_t nextAimErrMs_ = 0;
    int strafeDir_ = 1;
    uint32_t nextStrafeFlipMs_ = 0;
    uint32_t nextJumpMs_ = 0;
    uint8_t lastSpawnCount_ = 255;
};

// Fixed pool of bot names.
const char* botName(int index);

}  // namespace da
