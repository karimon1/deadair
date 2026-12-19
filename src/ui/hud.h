// DEAD AIR - in-game heads-up display, styled as a hostile broadcast overlay.
#pragma once

#include <deque>
#include <string>
#include <vector>

#include "networking/protocol.h"
#include "ui/ui_draw.h"

namespace da {

struct KillFeedEntry {
    std::string killer, victim;
    int weapon;
    float age;
    bool involvesMe;
    bool headshot = false;
};

struct CenterMessage {
    std::string text;
    std::string sub;
    float age = 0, duration = 0;
    Vec4 color{1, 1, 1, 1};
};

struct HudData {
    // vitals
    int health = 100, armor = 0;
    int weapon = 0;
    int ammo = 0;              // held weapon
    float weaponNameAge = 99;  // seconds since it was drawn
    bool alive = true;
    float respawnIn = 0;
    // match
    MatchState matchState = MatchState::Warmup;
    int timeLeftMs = 0;
    int fragLimit = 0;
    int myId = -1;
    const ScoresMsg* scores = nullptr;
    std::string mapName, serverName;
    bool showScores = false;
    // net / perf
    int ping = 0;
    float inBps = 0, outBps = 0, loss = 0;
    int snapsPerSec = 0;
    float fps = 0, frameMs = 0;
    float predError = 0;
    bool netGraph = true;
    bool singlePlayer = false;
    // effects
    float hitMarker = 0;
    bool hitMarkerHead = false;
    float damageDir = 0;
    float speed = 0;
    int crosshair = 1;
    float redDot = 0, scope = 0;  // optic raised, 0..1
    Vec4 crosshairColor{0.6f, 1.0f, 0.6f, 0.9f};
    std::deque<KillFeedEntry>* killFeed = nullptr;
    std::deque<std::pair<std::string, float>>* chat = nullptr;
    CenterMessage* center = nullptr;
    std::string chatInput;
    bool chatting = false;
    std::string pickupText;
    float pickupAge = 99;
    std::string shaderError;
};

void drawHud(UIDraw& ui, const HudData& d, float time);
void drawScoreboard(UIDraw& ui, const HudData& d, float time, bool intermission);
std::string formatClock(int ms);

}  // namespace da
