#include <fpp-pch.h>

#include "FPPSnowballFight.h"
#include "ArcadeCanvas.h"
#include "SnowballFightShow.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <random>
#include <string>
#include <vector>

#include "log.h"
#include "overlays/PixelOverlay.h"
#include "overlays/PixelOverlayModel.h"
#include "overlays/PixelOverlayEffects.h"

using ArcadeCanvas::RGB;
using SnowballFightShow::HAT;

// Two teams of elves on snowy hills over icy water, taking turns, in the
// spirit of the artillery games with worms: on a team's turn its next elf
// can walk, hop, aim and throw one snowball. The snowball flies on a real
// arc - gravity and the wind, which changes every turn - and wherever it
// lands it blows a crater out of the snow, so the hills wear away as the
// fight goes on. A direct hit costs an elf 2 health, a near miss 1; either
// knocks it away from the blast, and an elf knocked off a ledge can land
// hard (1 more) or in the water (out). The team with an elf left wins.
//
// Turns alternate, so whoever's turn it is has the whole controller:
// Left/Right walk (or turn round), Up/Down aim, hold A to charge and let go
// to throw, B hops. The red team is whoever started the game; the computer
// plays green, and at the start of each of its turns A takes the team over
// for a second player. A person who stops playing for a turn hands their
// team to the computer the same way.
//
// Everything is in LEDs and seconds, and the flight is stepped at a fixed
// rate, so the computer's practice throws come out exactly as real ones do.

namespace {

const char *const SFX = "snowballfight";
constexpr int FRAME_MS = 25;
constexpr int MAX_TEAM = 3;               // elves a team, at most
constexpr float SIM_DT = 1.0f / 240.0f;   // the flight's fixed step: a quarter LED at most
constexpr float CHARGE_S = 1.6f;          // empty to full power, holding the button
constexpr float SPLASH = 1.5f;            // how near an elf a snowball must land to hurt it
constexpr float KNOCK_R = 3.5f;           // and to knock it away
constexpr float SAFE_S = 0.3f;            // your own snowball can't hit you this soon
constexpr float JOIN_S = 1.6f;            // the computer's turn opens with A: PLAY this long
constexpr float IDLE_TAKEOVER_S = 8.0f;   // a two-player turn nobody touches: the computer steps in
constexpr float ABANDON_S = 60.0f;        // no presses at all: everybody's gone home
constexpr float AIM_SPEED = 45.0f;        // degrees a second, holding
constexpr float AIM_REPEAT_S = 0.2f;      // a tap is one degree; holding longer sweeps
constexpr float WALK_SPEED = 5.0f;        // LEDs a second
constexpr float HURT_FALL = 7.0f;         // rows: a fall this far costs a health
constexpr float SETTLE_S = 1.4f;          // the pause after a throw, everything still

// Dim: the snow is a third of the wall, and the elves, the snowball, the
// aim line and the pips have to stand out against it. The sky is left black
// - a coloured fill just looks washed out on the lights.
// The hills' surface, then all but black below it (2% at most): a filled
// hill washes out on the real wall, and the line shows its shape and craters.
const RGB SNOW_TOP = {0.16f, 0.19f, 0.26f};
const RGB SNOW_DEEP = {0.006f, 0.008f, 0.02f};
const RGB WATER_TOP = {0.05f, 0.25f, 0.6f};
const RGB WATER = {0.01f, 0.04f, 0.14f};
const RGB MOON = {1.0f, 0.93f, 0.7f};
const RGB AIM_IDLE = {1.0f, 0.95f, 0.7f};
const RGB POWER_LO = {1.0f, 0.9f, 0.2f};
const RGB POWER_HI = {1.0f, 0.15f, 0.05f};
const RGB WIND = {0.45f, 0.8f, 1.0f};
const RGB WHITE = {1.0f, 1.0f, 1.0f};

// Held buttons, as bits: the D-pad's, then A and B.
enum : uint32_t { LEFT = 1, RIGHT = 2, UP = 4, DOWN = 8, A_BTN = 16, B_BTN = 32 };

}  // namespace

class SnowballFightEffect : public FPPArcadeGameEffect {
public:
    // health: each elf's to start with; perTeam: elves a team (fewer on a
    // narrow wall); turnSecs: the turn timer; maxWind: the strongest the
    // wind gets, 0-10; skill: the computer's, 1-5.
    SnowballFightEffect(PixelOverlayModel *m, int health, int perTeam, int turnSecs, int maxWind, int skill,
                        int showMode, int good)
        : FPPArcadeGameEffect(m), endShow(showMode), goodGame(good), rng(std::random_device{}()) {
        model->getSize(W, H);
        W = std::max(20, W);
        H = std::max(16, H);
        canvas.resize(W, H);
        startHealth = std::clamp(health, 1, 9);
        // Three elves need 40 LEDs or so to stand apart; two, 24.
        teamSize = std::clamp(perTeam, 1, W >= 40 ? MAX_TEAM : (W >= 24 ? 2 : 1));
        turnTime = (float)std::clamp(turnSecs, 5, 60);
        windMax = std::clamp(maxWind, 0, 10);
        cpuSkill = std::clamp(skill, 1, 5);
        // Gravity for the height and throwing speed for the width, so that a
        // full-power throw at 45 degrees carries about 1.1 widths on the flat:
        // across the wall into a stiff headwind, with a little to spare, and
        // up to a second and a half in the air on a 60 x 25 wall.
        g = 55.0f * H / 25.0f;
        vMax = std::sqrt(1.1f * W * g);
        // The strongest wind moves a cross-wall throw nine or ten LEDs.
        windUnit = 1.3f * W / 60.0f;
        craterR = W >= 40 ? 2.4f : 2.0f;
        // The bottom two rows are icy water, seen wherever the snow is gone.
        waterTop = H - 2.0f;
        newGame();
    }

    const std::string &name() const override {
        static std::string NAME = "SnowballFight";
        return NAME;
    }

    void button(const std::string &b) override {
        if (show.on()) {
            if (b.find("Pressed") != std::string::npos) {
                show.skip();
            }
            return;
        }
        const bool pressed = b.size() > 8 && b.compare(b.size() - 8, 8, " Pressed") == 0;
        const bool released = b.size() > 9 && b.compare(b.size() - 9, 9, " Released") == 0;
        uint32_t bits = 0;
        if (pressed || released) {
            const std::string n = b.substr(0, b.find(" - "));
            if (n == "Left") bits = LEFT;
            else if (n == "Right") bits = RIGHT;
            else if (n == "Up") bits = UP;
            else if (n == "Down") bits = DOWN;
            else if (n == "Up/Left") bits = UP | LEFT;
            else if (n == "Up/Right") bits = UP | RIGHT;
            else if (n == "Down/Left") bits = DOWN | LEFT;
            else if (n == "Down/Right") bits = DOWN | RIGHT;
            else if (n == "A Button" || n == "Fire" || n == "Fire Button") bits = A_BTN;
            else if (n == "B Button") bits = B_BTN;
            if (pressed) {
                // A stick can swing from one side to the other without
                // letting go in between, so a direction replaces its opposite.
                uint32_t clear = 0;
                if (bits & LEFT) clear |= RIGHT;
                if (bits & RIGHT) clear |= LEFT;
                if (bits & UP) clear |= DOWN;
                if (bits & DOWN) clear |= UP;
                held.fetch_and(~clear);
                held.fetch_or(bits);
            } else {
                held.fetch_and(~bits);
            }
        }
        const bool wasPaused = paused;
        FPPArcadeGameEffect::button(b);
        if (wasPaused || paused) {
            return;
        }
        if (pressed) {
            // The game sees these once each, on its own thread.
            newPresses.fetch_or(bits);
        }
    }

    void restart() override {
        newGame();
        resetFrameTimer();
    }

    int32_t update() override {
        if (finished) {
            model->setState(PixelOverlayState(PixelOverlayState::PixelState::Disabled));
            return EFFECT_DONE;
        }
        if (show.on()) {
            if (show.step(model, consumeElapsedMs(50.0))) {
                return 50;
            }
            // Over: the game ends as it would have after the result.
            return finish();
        }
        if (isPaused()) {
            drawPauseMenu();
            model->flushOverlayBuffer();
            return FRAME_MS;
        }
        const float dt = (float)(consumeElapsedMs(FRAME_MS, 100.0) / 1000.0);
        clock += dt;
        stateT += dt;
        const int cheat = takeCheat();
        if (cheat && state != State::Over && state != State::Intro) {
            useCheat(cheat);
        }
        step(dt);
        if (show.on()) {
            resetFrameTimer();   // the game ended well: the show starts next frame
            return 50;
        }
        if (state == State::Over && stateT > (winner < 0 ? 2.5f : 5.0f)) {
            return finish();
        }
        beginFrame();   // drawn in passes, the text last: see beginFrame()
        render();
        endFrame();
        return FRAME_MS;
    }

private:
    enum class State { Intro, Aim, Flight, Settle, Over };

    struct Elf {
        float x = 0;           // the middle column; the sprite is cx-1 .. cx+1
        float y = 0;           // feet: the sprite fills the four rows above
        float vx = 0, vy = 0;
        bool air = false;      // in the air: hopping, knocked, or falling
        float peakY = 0;       // the highest it got since it left the snow, for a hard landing
        int team = 0;
        int facing = 1;        // +1 throws to the right
        int health = 4;
        bool drowned = false;
        float angle = 45;      // degrees above the horizontal, the way it faces
        float lastAngle = -1, lastPower = -1;   // its last throw, shown faintly next time
        int lastFacing = 1;
        float flashT = 0;
    };
    struct Team {
        bool human = false;
        bool hinted = false;   // its player has seen how to throw
        int throws = 0;
        int next = 0;          // whose turn it is in the team, as an index into members
        std::vector<int> members;
    };
    struct Ball {
        float x, y, vx, vy, t;
        int owner;   // the elf that threw it
    };
    // Where a flight ended: hit an elf (who), landed (who -1), flew off the
    // side or ran out of time (who -2), or went into the water (who -3).
    struct Landing {
        float x, y, t;
        int who;
    };
    struct Spark {
        float x, y, vx, vy, age, life;
        RGB col;
        float gravity;
    };
    struct Flake {
        float x, y, vy, phase;
    };
    struct Star {
        int x, y;
        float phase;
    };
    // The computer's turn: a moment to think (and for A: PLAY), swing the
    // aim round, charge.
    struct Cpu {
        float angle = 45, power = 0.5f;
        int facing = 1;
        int phase = 0;
        float t = 0, aimSoundAt = 0;
    };

    float rnd() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng); }
    float gauss() { return std::normal_distribution<float>(0.0f, 1.0f)(rng); }

    // ---------------------------------------------------------------- game flow
    void newGame() {
        makeHills();
        elves.clear();
        for (int t = 0; t < 2; ++t) {
            team[t] = Team();
            // Red is whoever started the game; the computer plays green
            // until someone takes it with A.
            team[t].human = t == 0;
            team[t].next = teamSize - 1;   // so the first turn is its first elf's
        }
        // Spread across each side, red from the left and green from the
        // right, so the middle is no-man's-land.
        const float spread = teamSize > 1 ? (W >= 40 ? 0.13f : 0.2f) : 0.0f;
        for (int t = 0; t < 2; ++t) {
            for (int i = 0; i < teamSize; ++i) {
                Elf e;
                e.team = t;
                e.health = startHealth;
                e.facing = t == 0 ? 1 : -1;
                const int fromEdge = (int)std::lround(W * (0.08f + spread * i)) + (int)(rnd() * 2);
                e.x = (float)(t == 0 ? fromEdge : W - 1 - fromEdge);
                e.y = -2.0f - 2.5f * (2 * i + t);   // they drop in from the sky, one after another
                e.peakY = e.y;
                e.air = true;
                team[t].members.push_back((int)elves.size());
                elves.push_back(e);
                flattenUnder((int)e.x);
            }
        }
        curTeam = 1;   // so the first turn is red's
        act = 0;
        winner = -1;
        wind = 0;
        windTarget = 0;
        sparks.clear();
        trail.clear();
        ballOn = false;
        giant = false;
        word.clear();
        wordT = 0;
        anyPressAt = 0;
        clock = 0;
        newPresses.store(0);
        makeSky();
        state = State::Intro;
        stateT = 0;
        sfxStop(SFX);
        sfx(SFX, "Start");
    }

    // Rolling hills over the water: two waves of different lengths, and in
    // the middle a gap down to the water, a big hill, or a dip, so that some
    // fights need a high lob and some a knock into the drink. Now and then a
    // ledge with steep sides on one side or the other.
    void makeHills() {
        ground.assign(W, 0.0f);
        const float p1 = rnd() * 6.283f, p2 = rnd() * 6.283f;
        const float f1 = 0.8f + rnd() * 0.8f, f2 = 2.0f + rnd() * 1.5f;
        const float roll = rnd();
        const float bump = (roll < 0.5f ? -1.0f : 0.5f) * H * (0.08f + rnd() * 0.1f);
        const float landLow = H - 3.5f;   // dry land never comes down to the water
        for (int x = 0; x < W; ++x) {
            const float u = (x + 0.5f) / W;
            const float mid = (u - 0.5f) / 0.14f;
            float y = H * 0.66f + H * 0.11f * std::sin(6.283f * u * f1 + p1) + H * 0.045f * std::sin(6.283f * u * f2 + p2) +
                      bump * std::exp(-mid * mid);
            ground[x] = std::clamp(y, H * 0.45f, landLow);
        }
        // A ledge: a run of columns raised flat with sheer sides.
        if (rnd() < 0.5f) {
            const int len = std::max(4, W / 10), side = rnd() < 0.5f ? 0 : 1;
            const int x0 = side == 0 ? (int)(W * (0.22f + rnd() * 0.1f)) : (int)(W * (0.68f - rnd() * 0.1f)) - len;
            float top = (float)H;
            for (int x = x0; x < x0 + len; ++x) {
                top = std::min(top, ground[std::clamp(x, 0, W - 1)]);
            }
            top = std::max(H * 0.4f, std::round(top - H * 0.12f));
            for (int x = std::max(0, x0); x < std::min(W, x0 + len); ++x) {
                ground[x] = top;
            }
        }
        // Half the fields have a gap down to the water in the middle.
        if (roll < 0.5f) {
            const int half = std::max(2, W / 20), c = W / 2 + (int)((rnd() - 0.5f) * W * 0.1f);
            for (int x = c - half; x <= c + half; ++x) {
                if (x >= 0 && x < W) {
                    ground[x] = H - 1.0f;
                }
            }
        }
    }
    // A little level patch to stand on, high and dry.
    void flattenUnder(int cx) {
        float sum = 0;
        int n = 0;
        for (int x = cx - 2; x <= cx + 2; ++x) {
            if (x >= 0 && x < W) {
                sum += std::min(ground[x], waterTop - 3.0f);
                ++n;
            }
        }
        const float level = std::round(sum / std::max(1, n));
        for (int x = cx - 2; x <= cx + 2; ++x) {
            if (x >= 0 && x < W) {
                ground[x] = level;
            }
        }
        // Eases into the hill either side, so there's no step.
        for (int d = 3; d <= 4; ++d) {
            for (int x : {cx - d, cx + d}) {
                if (x >= 0 && x < W && ground[x] < waterTop) {
                    ground[x] = ground[x] + (level - ground[x]) * (d == 3 ? 0.6f : 0.3f);
                }
            }
        }
    }

    void makeSky() {
        stars.clear();
        const int n = std::max(6, W * H / 90);
        for (int i = 0; i < n; ++i) {
            stars.push_back({(int)(rnd() * W), (int)(1 + rnd() * H * 0.4f), rnd() * 6.28f});
        }
        flakes.clear();
        const int f = std::max(6, W * H / 80);
        for (int i = 0; i < f; ++i) {
            flakes.push_back({rnd() * W, rnd() * H, 2.0f + rnd() * 2.5f, rnd() * 6.28f});
        }
        // Up on the red side, clear of the wind arrow in the middle of the top.
        moonX = W * 0.3f;
        moonY = H * 0.17f;
        moonR = std::max(1.6f, H / 12.0f);
    }

    bool alive(const Elf &e) const { return e.health > 0 && !e.drowned; }
    int standing(int t) const {
        int n = 0;
        for (int i : team[t].members) {
            n += alive(elves[i]) ? 1 : 0;
        }
        return n;
    }

    // The other team's turn, with its next elf still standing: new wind,
    // and whoever has its control.
    void nextTurn() {
        curTeam = 1 - curTeam;
        Team &tm = team[curTeam];
        const int n = (int)tm.members.size();
        for (int k = 1; k <= n; ++k) {
            const int at = (tm.next + k) % n;
            if (alive(elves[tm.members[at]])) {
                tm.next = at;
                act = tm.members[at];
                break;
            }
        }
        // The wind shifts a few steps each turn, drifting back toward calm,
        // so a fight has calm spells and gales without leaping from one to
        // the other or sitting at a gale. It always changes, so every turn
        // needs a fresh look at the arrow.
        if (windMax > 0) {
            const int was = windTarget;
            for (int tries = 0; tries < 8 && windTarget == was; ++tries) {
                windTarget = std::clamp((int)std::lround(was * 0.6f + gauss() * windMax * 0.45f), -windMax, windMax);
            }
        }
        turnLeft = turnTime;
        turnStart = clock;
        ticked = (int)turnTime;
        power = 0;
        charging = false;
        aimHoldT = 0;
        walkAcc = 0;
        steps = 0;
        aimSoundAt = elves[act].angle;
        if (!tm.human) {
            planCpu();
        }
        state = State::Aim;
        stateT = 0;
        sfx(SFX, "Turn", 0.8f);
        if (std::abs(windTarget) >= 3) {
            sfx(SFX, "Wind", 0.35f + 0.08f * std::abs(windTarget));
        }
    }

    // The turn's wind, as it acts on a snowball: the same from the start of
    // the turn to the end, so the computer's practice throws match its real one.
    float windAccel() const { return windTarget * windUnit; }
    float speedFor(float p) const {
        // The square root makes distance grow evenly with how long the
        // button's held, which is easier to judge than speed.
        return vMax * std::sqrt(0.04f + 0.96f * std::clamp(p, 0.0f, 1.0f));
    }
    static int cx(const Elf &e) { return (int)std::lround(e.x); }
    float handX(const Elf &e, int facing) const { return cx(e) + 0.5f + 2.0f * facing; }
    float handY(const Elf &e) const { return e.y - 1.5f; }
    int feet(const Elf &e) const { return (int)std::lround(e.y); }
    // Where an elf at column c stands: on the highest of the three columns under it.
    float standAt(int c) const {
        float y = (float)H;
        for (int x = c - 1; x <= c + 1; ++x) {
            if (x >= 0 && x < W) {
                y = std::min(y, ground[x]);
            }
        }
        return y;
    }
    float standY(const Elf &e) const { return standAt(cx(e)); }
    bool still() const {
        for (const Elf &e : elves) {
            if (!e.drowned && (e.air || std::fabs(e.y - standY(e)) > 0.05f)) {
                return false;
            }
        }
        return true;
    }

    void step(float dt) {
        stepSparks(dt);
        stepFlakes(dt);
        physics(dt);
        wordT = std::max(0.0f, wordT - dt);
        for (auto &e : elves) {
            e.flashT = std::max(0.0f, e.flashT - dt);
        }
        // The arrow (and the falling snow) swing round to the new wind at the
        // start of a turn; the snowball only ever feels the new one.
        wind += std::clamp((float)windTarget - wind, -8.0f * dt, 8.0f * dt);

        const uint32_t press = newPresses.exchange(0);
        if (press) {
            anyPressAt = clock;
            padAt = clock;
        }
        if (state != State::Over && clock - anyPressAt > ABANDON_S) {
            // Nobody's touched the controls for a long while: everybody's
            // gone, so end it quietly.
            winner = -1;
            state = State::Over;
            stateT = 0;
            return;
        }

        switch (state) {
        case State::Intro:
            // The elves drop in (physics() does that); then it's red's turn.
            if (stateT > 1.0f && still()) {
                nextTurn();
            }
            return;
        case State::Aim:
            aim(dt, press);
            return;
        case State::Flight:
            fly(dt);
            return;
        case State::Settle:
            if (stateT > SETTLE_S && still()) {
                const int r = standing(0), gr = standing(1);
                if (!r || !gr) {
                    // Both out at once: the throwing team took itself out too.
                    gameOver(!r && !gr ? 1 - curTeam : (r ? 0 : 1));
                    return;
                }
                nextTurn();
            }
            return;
        case State::Over:
            if (stateT > 2.0f && showDue) {
                showDue = false;
                sfxStop(SFX);
                sfxEndShow(SFX);
                const int cpuSide = !team[0].human ? 0 : (!team[1].human ? 1 : -1);
                show.start(model, SnowballFightShow::config(winner, team[winner].throws, standing(winner), cpuSide),
                           std::make_unique<SnowballFightShow::Story>(winner));
            }
            return;
        }
    }

    // The elf whose turn it is: a person on the controller, or the computer.
    void aim(float dt, uint32_t press) {
        Elf &e = elves[act];
        Team &tm = team[curTeam];
        const uint32_t h = held.load();
        turnLeft -= dt;
        if (!alive(e)) {
            // Knocked out on its own turn (a hop into the water): it passes.
            state = State::Settle;
            stateT = 0;
            return;
        }
        if (tm.human) {
            const bool onSnow = !e.air;
            // Left/Right walk; the first press the other way turns round.
            const int dir = ((h & RIGHT) ? 1 : 0) - ((h & LEFT) ? 1 : 0);
            const int tapDir = (press & RIGHT) ? 1 : ((press & LEFT) ? -1 : 0);
            if (!charging && onSnow) {
                if (tapDir) {
                    walkAcc = 0;
                    if (tapDir != e.facing) {
                        e.facing = tapDir;
                    } else {
                        walk(e, tapDir);
                    }
                } else if (dir) {
                    walkAcc += WALK_SPEED * dt;
                    if (walkAcc > 1.0f + AIM_REPEAT_S * WALK_SPEED) {
                        walkAcc -= 1.0f;
                        if (dir != e.facing) {
                            e.facing = dir;
                        } else {
                            walk(e, dir);
                        }
                    }
                } else {
                    walkAcc = 0;
                }
                if (press & B_BTN) {
                    hop(e);
                }
            }
            // Up raises the aim, Down lowers it.
            const int up = ((h & UP) ? 1 : 0) - ((h & DOWN) ? 1 : 0);
            const int tapUp = (press & UP) ? 1 : ((press & DOWN) ? -1 : 0);
            if (tapUp) {
                aimHoldT = 0;
                turnAim(e, (float)tapUp, true);
            } else if (up) {
                aimHoldT += dt;
                if (aimHoldT > AIM_REPEAT_S) {
                    turnAim(e, up * AIM_SPEED * dt);
                }
            }
            if (!charging && (press & A_BTN) && onSnow) {
                startCharge();
                tm.hinted = true;
            }
            if (charging) {
                power = std::min(1.0f, power + dt / CHARGE_S);
                if (!(h & A_BTN) || power >= 1.0f) {
                    throwBall();
                    return;
                }
            }
            // Two people playing, and this one has walked off: the computer
            // takes the turn and the team, until A at the start of one of
            // its turns.
            if (!charging && team[1 - curTeam].human && clock - turnStart > IDLE_TAKEOVER_S && padAt < turnStart) {
                tm.human = false;
                planCpu();
            }
        } else {
            // A at the start of the computer's turn: a person takes the team.
            if (cpu.phase == 0 && (press & A_BTN)) {
                tm.human = true;
                tm.hinted = false;
                sfx(SFX, "Join");
                turnLeft = turnTime;
                turnStart = clock;
                return;
            }
            cpuStep(dt);
            if (state != State::Aim) {
                return;
            }
        }
        // The last five seconds tick.
        if (tm.human && turnLeft < ticked && ticked <= 5 && ticked > 0) {
            sfx(SFX, "Tick", 0.5f);
        }
        while (ticked > turnLeft && ticked > 0) {
            --ticked;
        }
        if (turnLeft <= 0) {
            if (charging) {
                throwBall();   // out of time with it wound up: away it goes
                return;
            }
            sfx(SFX, "TimeUp");
            word = "TIME!";
            wordT = 1.0f;
            state = State::Settle;
            stateT = 0;
        }
    }

    // One LED along: up a step of one LED at most (more needs a hop), and
    // over an edge it drops.
    void walk(Elf &e, int dir) {
        const int to = cx(e) + dir;
        if (to - 1 < 0 || to + 1 >= W) {
            return;
        }
        if (standAt(to) < e.y - 1.01f) {
            return;   // too steep
        }
        e.x = (float)to;
        if (++steps % 2 == 0) {
            sfx(SFX, "Step", 0.35f);
        }
    }

    // A hop the way it faces: about three LEDs up and over.
    void hop(Elf &e) {
        e.vy = -std::sqrt(2.0f * g * 3.2f);
        e.vx = e.facing * 6.0f;
        e.air = true;
        e.peakY = e.y;
        sfx(SFX, "Jump", 0.7f);
    }

    // tap: a single press, which always ticks.
    void turnAim(Elf &e, float by, bool tap = false) {
        const float was = e.angle;
        e.angle = std::clamp(e.angle + by, 0.0f, 90.0f);
        // A soft tick every few degrees, so the aim can be felt as well as seen.
        if (e.angle != was && (tap || std::fabs(e.angle - aimSoundAt) >= 4.0f)) {
            aimSoundAt = e.angle;
            sfx(SFX, "Aim", 0.35f);
        }
    }

    void startCharge() {
        charging = true;
        power = 0;
        sfx(SFX, "Charge", 0.5f);
    }

    void throwBall() {
        Elf &e = elves[act];
        charging = false;
        const float v = speedFor(power), a = e.angle * 3.14159265f / 180.0f;
        ball = {handX(e, e.facing), handY(e), e.facing * v * std::cos(a), -v * std::sin(a), 0.0f, act};
        ballOn = true;
        simAcc = 0;
        trail.clear();
        e.lastAngle = e.angle;
        e.lastPower = power;
        e.lastFacing = e.facing;
        ++team[curTeam].throws;
        team[curTeam].hinted = true;
        sfxStop(SFX);   // the charge's rising note
        sfx(SFX, "Throw");
        state = State::Flight;
        stateT = 0;
    }

    // One fixed step of a snowball's flight. True once it's come down, with
    // where in l. Shared by the real flight and the computer's planning.
    bool advance(Ball &b, Landing &l) const {
        b.vx += windAccel() * SIM_DT;
        b.vy += g * SIM_DT;
        b.x += b.vx * SIM_DT;
        b.y += b.vy * SIM_DT;
        b.t += SIM_DT;
        if (b.x < -2.0f || b.x > W + 2.0f || b.t > 10.0f) {
            l = {b.x, b.y, b.t, -2};
            return true;
        }
        for (int i = 0; i < (int)elves.size(); ++i) {
            const Elf &e = elves[i];
            if (!alive(e) || (i == b.owner && b.t < SAFE_S)) {
                continue;
            }
            const float fy = std::round(e.y);
            if (b.x >= cx(e) - 1 && b.x < cx(e) + 2 && b.y >= fy - 4 && b.y < fy) {
                l = {b.x, b.y, b.t, i};
                return true;
            }
        }
        const int xi = (int)std::floor(b.x);
        if (b.y >= H - 0.5f || (xi >= 0 && xi < W && b.y >= ground[xi])) {
            l = {b.x, std::min(b.y, (float)H - 0.5f), b.t, -1};
            return true;
        }
        if (xi >= 0 && xi < W && b.y >= waterTop && ground[xi] > waterTop) {
            l = {b.x, waterTop, b.t, -3};
            return true;
        }
        return false;
    }

    // How far a landing is from an elf: 0 inside its sprite.
    float distanceTo(const Elf &e, float x, float y) const {
        const float fy = std::round(e.y);
        const float dx = std::max({(float)(cx(e) - 1) - x, 0.0f, x - (float)(cx(e) + 2)});
        const float dy = std::max({(fy - 4) - y, 0.0f, y - fy});
        return std::hypot(dx, dy);
    }

    void fly(float dt) {
        simAcc += dt;
        Landing l;
        while (simAcc >= SIM_DT) {
            simAcc -= SIM_DT;
            if (advance(ball, l)) {
                land(l);
                return;
            }
        }
        // A short fading trail behind it.
        if (trail.empty() || std::hypot(trail.back().first - ball.x, trail.back().second - ball.y) >= 1.0f) {
            trail.push_back({ball.x, ball.y});
            if (trail.size() > 4) {
                trail.erase(trail.begin());
            }
        }
    }

    void land(const Landing &l) {
        ballOn = false;
        trail.clear();
        state = State::Settle;
        stateT = 0;
        const bool big = giant;
        giant = false;
        if (l.who == -2) {
            sfx(SFX, "Miss");
            return;
        }
        if (l.who == -3) {
            sfx(SFX, "Splash", 0.6f);
            burst(l.x, waterTop, WATER_TOP, 8, 30.0f);
            return;
        }
        const float r = big ? craterR * 2.2f : craterR;
        crater(l.x, l.y, r);
        bool hit = false;
        for (int i = 0; i < (int)elves.size(); ++i) {
            Elf &e = elves[i];
            if (!alive(e) || (i == ball.owner && l.t < SAFE_S)) {
                continue;
            }
            const float d = l.who == i ? 0.0f : distanceTo(e, l.x, l.y);
            const float knockR = big ? KNOCK_R * 2.0f : KNOCK_R;
            if (d > knockR) {
                continue;
            }
            // Hurt: 2 for a direct hit, 1 for a near miss (more for the giant).
            const int dmg = l.who == i ? (big ? 3 : 2) : (d <= (big ? 4.0f : SPLASH) ? (big ? 2 : 1) : 0);
            if (dmg > 0) {
                hurt(e, dmg);
                hit = true;
            }
            // Knocked away from the blast, harder the nearer it was.
            const float side = (cx(e) + 0.5f) - l.x;
            const int away = std::fabs(side) > 0.3f ? (side > 0 ? 1 : -1) : (ball.vx > 0 ? 1 : -1);
            const float k = 1.0f - d / knockR;
            e.vx = away * (5.0f + 9.0f * k) * (big ? 1.4f : 1.0f);
            e.vy = -(5.0f + 9.0f * k);
            if (!e.air) {
                e.air = true;
                e.peakY = e.y;
            }
        }
        sfx(SFX, hit ? "Hit" : "Splat");
    }

    void hurt(Elf &e, int dmg) {
        e.health = std::max(0, e.health - dmg);
        e.flashT = 0.5f;
        burst(cx(e) + 0.5f, std::round(e.y) - 2, HAT[e.team], 14, 9.0f);
        burst(cx(e) + 0.5f, std::round(e.y) - 2, WHITE, 10, 9.0f);
        if (e.health <= 0) {
            sfx(SFX, "KO");
            LogInfo(VB_PLUGIN, "Snowball Fight: a %s elf is knocked out\n", SnowballFightShow::NAME[e.team]);
        }
    }

    // Blows a round hole out of the snow. Any snow above the hole in a
    // column falls into it, so the hills stay a height map: each column
    // simply loses as much snow as the hole overlapped. One row is always
    // left at the bottom, under the water.
    void crater(float cx, float cy, float r) {
        for (int x = (int)std::floor(cx - r); x <= (int)std::ceil(cx + r); ++x) {
            if (x < 0 || x >= W) {
                continue;
            }
            const float dx = x + 0.5f - cx;
            if (std::fabs(dx) >= r) {
                continue;
            }
            const float h = std::sqrt(r * r - dx * dx);
            const float overlap = std::min(cy + h, (float)H) - std::max(cy - h, ground[x]);
            if (overlap > 0) {
                ground[x] = std::min((float)H - 1.0f, ground[x] + overlap);
            }
        }
        // Snow sprays up out of it.
        const int n = (int)(8 + r * 4);
        for (int k = 0; k < n; ++k) {
            const float a = -3.14159f * (0.1f + 0.8f * rnd());
            const float sp = 6.0f + rnd() * 10.0f;
            sparks.push_back({cx, cy - 0.5f, std::cos(a) * sp, std::sin(a) * sp, 0.0f, 0.5f + rnd() * 0.5f,
                              {0.8f, 0.88f, 1.0f}, 40.0f});
        }
    }

    // Elves in the air fly and fall; on the snow they stand on it, and drop
    // when it goes from under them. A hard landing hurts, and the water
    // takes an elf out.
    void physics(float dt) {
        for (int i = 0; i < (int)elves.size(); ++i) {
            Elf &e = elves[i];
            if (e.drowned) {
                continue;
            }
            const float to = standY(e);
            if (!e.air && e.y < to - 0.01f) {
                e.air = true;   // the snow went from under it
                e.peakY = e.y;
                e.vx = 0;
            }
            if (!e.air) {
                e.y = to;
                e.vy = 0;
                continue;
            }
            e.vy += g * dt;
            if (e.vx != 0) {
                // Sideways, but not into snow higher than its middle, nor
                // off the wall.
                const float nx = e.x + e.vx * dt;
                const int ncx = (int)std::lround(nx);
                const int dir = e.vx > 0 ? 1 : -1;
                if (ncx != cx(e)) {
                    const int lead = ncx + dir;
                    if (lead < 0 || lead >= W || ground[lead] < e.y - 2.0f) {
                        e.vx = 0;
                    } else {
                        e.x = nx;
                    }
                } else {
                    e.x = nx;
                }
            }
            e.y += e.vy * dt;
            e.peakY = std::min(e.peakY, e.y);
            const float under = standY(e);
            if (e.vy >= 0 && e.y >= under) {
                e.y = under;
                e.x = (float)cx(e);
                e.vx = e.vy = 0;
                e.air = false;
                if (under >= waterTop) {
                    drown(e);
                    continue;
                }
                if (state == State::Intro) {
                    sfx(SFX, "Land", 0.4f);
                    burst(cx(e) + 0.5f, under - 0.5f, {0.8f, 0.88f, 1.0f}, 6, 30.0f);
                } else if (alive(e) && e.y - e.peakY >= HURT_FALL) {
                    sfx(SFX, "Ouch");
                    hurt(e, 1);
                } else if (e.y - e.peakY > 1.5f) {
                    sfx(SFX, "Land", 0.6f);
                }
            }
            if (e.y > H + 1) {
                drown(e);
            }
        }
    }

    void drown(Elf &e) {
        const bool was = alive(e);
        e.drowned = true;
        e.health = 0;
        e.air = false;
        sfx(SFX, "Splash");
        burst(cx(e) + 0.5f, waterTop, WATER_TOP, 12, 25.0f);
        burst(cx(e) + 0.5f, waterTop, WHITE, 6, 25.0f);
        if (was) {
            word = "SPLASH!";
            wordT = 1.0f;
            LogInfo(VB_PLUGIN, "Snowball Fight: a %s elf is in the water\n", SnowballFightShow::NAME[e.team]);
        }
    }

    void gameOver(int win) {
        winner = win;
        state = State::Over;
        stateT = 0;
        sfxStop(SFX);
        // Good: beating the computer, or, between two people, winning with
        // at least goodGame elves still standing.
        const Team &w = team[win], &l = team[1 - win];
        bool good = false;
        if (w.human && !l.human) {
            good = true;
        } else if (w.human && l.human) {
            good = standing(win) >= goodGame;
        }
        showDue = arcadeWantShow(endShow, good, false) && (w.human || l.human);
        sfx(SFX, w.human ? "Win" : "GameOver");
        LogInfo(VB_PLUGIN, "Snowball Fight: %s wins with %d standing, after %d throws to %d\n",
                SnowballFightShow::NAME[win], standing(win), w.throws, l.throws);
    }

    // The cheat codes: the next level knocks out the team whose turn it
    // isn't (whoever's playing wins on the spot); the last level makes the
    // next throw a giant snowball, with a crater to match.
    void useCheat(int cheat) {
        if (cheat == CHEAT_NEXT_LEVEL) {
            for (int i : team[1 - curTeam].members) {
                Elf &e = elves[i];
                if (alive(e)) {
                    e.health = 0;
                    e.flashT = 0.5f;
                    crater(cx(e) + 0.5f, std::round(e.y), craterR * 1.5f);
                    burst(cx(e) + 0.5f, std::round(e.y) - 2, HAT[e.team], 20, 9.0f);
                }
            }
            ballOn = false;
            sfx(SFX, "KO");
            state = State::Settle;
            stateT = 0;
        } else if (cheat == CHEAT_LAST_LEVEL) {
            giant = true;
            word = "GIANT!";
            wordT = 1.2f;
            sfx(SFX, "Giant");
        }
    }

    // ---------------------------------------------------------------- the computer
    // Its elf stays put and tries throws both ways until it finds the one
    // that does the other team the most harm - a direct hit, a hurt elf, one
    // near the water to knock in - and none to its own, in this very wind
    // and over these very hills, then spoils it a little: a lot at first,
    // less with every throw it makes, so the first throw or two are sighting
    // shots and it gets dangerous as the fight goes on. Well ahead, it eases
    // off.
    void planCpu() {
        const Elf &me = elves[act];
        const int mine = me.team;
        // A favourite angle for this throw, so it doesn't always lob the same.
        const float like = 35.0f + rnd() * 25.0f;
        // How much an elf near the water is worth knocking: the drop beside it.
        auto nearWater = [&](const Elf &e) {
            for (int d = 2; d <= 6; ++d) {
                for (int x : {cx(e) - d, cx(e) + d}) {
                    if (x >= 0 && x < W && ground[x] > waterTop) {
                        return 1.0f - (d - 2) / 5.0f;
                    }
                }
            }
            return 0.0f;
        };
        auto score = [&](float a, float p, int facing) {
            const float v = speedFor(p), r = a * 3.14159265f / 180.0f;
            Ball b = {handX(me, facing), handY(me), facing * v * std::cos(r), -v * std::sin(r), 0.0f, act};
            Landing l;
            while (!advance(b, l)) {
            }
            if (l.who < -1) {
                return -1.0f;   // off the side, or into the water
            }
            float s = 0, nearest = 1e9f;
            for (int i = 0; i < (int)elves.size(); ++i) {
                const Elf &e = elves[i];
                if (!alive(e) || (i == act && l.t < SAFE_S)) {
                    continue;
                }
                const float d = l.who == i ? 0.0f : distanceTo(e, l.x, l.y);
                const float harm = l.who == i ? 2.0f : (d <= SPLASH ? 1.0f : (d <= KNOCK_R ? 0.3f : 0.0f));
                if (e.team == mine) {
                    s -= 3.0f * harm;   // never its own
                } else {
                    // A weak one finished off, or one knocked into the water.
                    s += harm * (1.0f + (harm >= e.health ? 1.0f : 0.0f) + nearWater(e));
                    nearest = std::min(nearest, d);
                }
            }
            // A little credit for coming close, so a miss is still a near one.
            return s + 0.3f / (1.0f + nearest);
        };
        float bestA = 45, bestP = 0.7f, bestScore = -1e9f;
        int bestF = me.facing;
        for (int facing : {-1, 1}) {
            for (float a = 12.0f; a <= 78.0f; a += 3.0f) {
                float pBest = 0, sBest = -1e9f;
                for (float p = 0.0f; p <= 1.0f; p += 0.025f) {
                    const float sc = score(a, p, facing);
                    if (sc > sBest) {
                        sBest = sc;
                        pBest = p;
                    }
                }
                for (float p = pBest - 0.025f; p <= pBest + 0.025f; p += 0.005f) {
                    const float sc = score(a, std::clamp(p, 0.0f, 1.0f), facing);
                    if (sc > sBest) {
                        sBest = sc;
                        pBest = std::clamp(p, 0.0f, 1.0f);
                    }
                }
                // Equally good throws: the one nearest the angle it fancies.
                const float total = sBest - std::fabs(a - like) * 0.001f;
                if (total > bestScore) {
                    bestScore = total;
                    bestA = a;
                    bestP = pBest;
                    bestF = facing;
                }
            }
        }
        static const float SKILL[5] = {1.8f, 1.35f, 1.0f, 0.75f, 0.5f};
        float wobble = SKILL[cpuSkill - 1] * (1.0f + 2.5f * std::pow(0.6f, (float)team[mine].throws));
        if (standing(mine) - standing(1 - mine) >= 2) {
            wobble *= 1.5f;
        }
        // On a narrow wall the other elf is a bigger share of the distance,
        // so the same slip in power misses by less: slip more.
        const float narrow = std::sqrt(60.0f / std::max(20, W));
        cpu = Cpu();
        cpu.facing = bestF;
        cpu.angle = std::clamp(bestA + gauss() * 4.0f * wobble, 5.0f, 85.0f);
        cpu.power = std::clamp(bestP + gauss() * 0.06f * wobble * narrow, 0.05f, 1.0f);
        cpu.aimSoundAt = me.angle;
    }

    void cpuStep(float dt) {
        Elf &e = elves[act];
        cpu.t += dt;
        switch (cpu.phase) {
        case 0:   // thinking, with A: PLAY up for a person to take the team
            if (cpu.t > JOIN_S) {
                cpu.phase = 1;
                e.facing = cpu.facing;
            }
            break;
        case 1: {   // swinging the aim round to where it wants it
            const float d = cpu.angle - e.angle;
            e.angle += std::clamp(d, -70.0f * dt, 70.0f * dt);
            if (std::fabs(e.angle - cpu.aimSoundAt) >= 4.0f) {
                cpu.aimSoundAt = e.angle;
                sfx(SFX, "Aim", 0.25f);
            }
            if (std::fabs(d) < 0.01f) {
                cpu.phase = 2;
                cpu.t = 0;
            }
            break;
        }
        default:   // a beat, then charging up to the power it chose
            if (cpu.t < 0.3f) {
                break;
            }
            if (!charging) {
                startCharge();
            }
            power += dt / CHARGE_S;
            if (power >= cpu.power) {
                power = cpu.power;
                throwBall();
            }
            break;
        }
    }

    // ---------------------------------------------------------------- effects
    void burst(float x, float y, const RGB &col, int n, float gravity) {
        for (int k = 0; k < n; ++k) {
            const float a = rnd() * 6.2832f, sp = 4.0f + rnd() * 8.0f;
            sparks.push_back({x, y, std::cos(a) * sp, std::sin(a) * sp, 0.0f, 0.4f + rnd() * 0.4f, col, gravity});
        }
    }
    void stepSparks(float dt) {
        for (auto &s : sparks) {
            s.age += dt;
            s.vy += s.gravity * dt;
            s.x += s.vx * dt;
            s.y += s.vy * dt;
        }
        sparks.erase(std::remove_if(sparks.begin(), sparks.end(), [](const Spark &s) { return s.age >= s.life; }),
                     sparks.end());
    }
    // Falling snow, blown by the wind: the easiest way to see which way it's
    // blowing and how hard.
    void stepFlakes(float dt) {
        for (auto &f : flakes) {
            f.y += f.vy * dt;
            f.x += (wind * windUnit * 0.9f + std::sin(clock * 1.5f + f.phase) * 0.6f) * dt;
            const int xi = (int)std::floor(f.x);
            if (f.y >= std::min((float)H, waterTop + 0.5f) || (xi >= 0 && xi < W && f.y >= ground[xi])) {
                f.y = -rnd() * 2.0f;
                f.x = rnd() * W;
            }
            if (f.x < 0) {
                f.x += W;
            } else if (f.x >= W) {
                f.x -= W;
            }
        }
    }

    // ---------------------------------------------------------------- drawing
    // Light spread over the four LEDs nearest (x, y), so a dot can sit
    // between them and a slowly turning aim line moves smoothly.
    void splat(float x, float y, const RGB &col, float k) {
        const float fx = x - 0.5f, fy = y - 0.5f;
        const int x0 = (int)std::floor(fx), y0 = (int)std::floor(fy);
        const float ax = fx - x0, ay = fy - y0;
        canvas.add(x0, y0, col, k * (1 - ax) * (1 - ay));
        canvas.add(x0 + 1, y0, col, k * ax * (1 - ay));
        canvas.add(x0, y0 + 1, col, k * (1 - ax) * ay);
        canvas.add(x0 + 1, y0 + 1, col, k * ax * ay);
    }

    // From the hand out along the angle: four LEDs long while aiming, out to
    // thirteen at full power, yellow turning red as it charges.
    void drawAimLine(const Elf &e, int facing, float angle, float pw, bool live, float k) {
        const float a = angle * 3.14159265f / 180.0f;
        const float dx = facing * std::cos(a), dy = -std::sin(a);
        const float len = 4.0f + 9.0f * pw;
        const RGB col = live && charging ? ArcadeCanvas::mix(POWER_LO, POWER_HI, pw) : AIM_IDLE;
        for (float d = 1.0f; d <= len + 0.01f; d += 1.0f) {
            // Idle, a glint runs out along it so it reads as "aim here".
            float b = live && charging ? 0.75f : 0.45f;
            if (live && !charging) {
                b += 0.35f * std::max(0.0f, std::cos((d - std::fmod(clock * 6.0f, len + 3.0f)) * 1.2f));
            }
            splat(handX(e, facing) + dx * d, handY(e) + dy * d, col, b * k);
        }
    }

    void render() {
        canvas.clear();
        // The night: a black sky with stars and the moon.
        for (auto &s : stars) {
            if (s.y < ground[s.x] - 1) {
                canvas.add(s.x, s.y, {0.9f, 0.9f, 1.0f}, 0.1f + 0.08f * std::sin(clock * 2.0f + s.phase));
            }
        }
        for (int y = (int)(moonY - moonR - 1); y <= (int)(moonY + moonR + 1); ++y) {
            for (int x = (int)(moonX - moonR - 1); x <= (int)(moonX + moonR + 1); ++x) {
                const float in = ArcadeCanvas::clamp01(moonR - std::hypot(x + 0.5f - moonX, y + 0.5f - moonY) + 0.5f);
                canvas.add(x, y, MOON, 0.4f * in);
            }
        }
        // The snow: soft-edged on top, darker deeper down, with now and then
        // a sparkle on the surface. Where it's gone below the water line, the
        // water: a rippling surface over the dark.
        const int wTop = (int)waterTop;
        for (int x = 0; x < W; ++x) {
            const float g0 = ground[x];
            for (int y = std::max(0, (int)std::floor(g0)); y < H; ++y) {
                const float cover = ArcadeCanvas::clamp01(y + 1 - g0);
                const float depth = std::clamp((y - g0) / 1.5f, 0.0f, 1.0f);
                canvas.set(x, y, ArcadeCanvas::mix(SNOW_TOP, SNOW_DEEP, depth), cover);
            }
            if (g0 > waterTop) {
                for (int y = wTop; y < std::min(H, (int)std::ceil(g0)); ++y) {
                    const float ripple = y == wTop ? 0.55f + 0.35f * std::sin(clock * 3.0f + x * 0.9f) : 1.0f;
                    canvas.set(x, y, y == wTop ? WATER_TOP : WATER, ripple);
                }
            } else {
                const int top = (int)std::floor(g0);
                const float tw = std::sin(clock * 0.9f + x * 12.9898f) * 43758.5f;
                if (tw - std::floor(tw) > 0.985f && top >= 0 && top < H) {
                    canvas.add(x, top, WHITE, 0.3f);
                }
            }
        }
        for (auto &f : flakes) {
            canvas.add((int)std::floor(f.x), (int)std::floor(f.y), WHITE, 0.16f);
        }

        // Its last throw's aim, faintly, to adjust from; then the live one.
        const Elf &me = elves[act];
        if (state == State::Aim && alive(me) && !me.air) {
            if (team[curTeam].human && me.lastPower >= 0 && me.lastFacing == me.facing) {
                drawAimLine(me, me.facing, me.lastAngle, me.lastPower, false, 0.25f);
            }
            if (team[curTeam].human || cpu.phase > 0) {
                drawAimLine(me, me.facing, me.angle, charging ? power : 0.0f, true, 1.0f);
            }
        }

        // The elves: the one whose turn it is blinks its hat as the turn
        // starts; the winners hop; a knocked-out one lies flat with stars
        // going round its head; one in the water is gone.
        for (int i = 0; i < (int)elves.size(); ++i) {
            const Elf &e = elves[i];
            if (e.drowned) {
                continue;
            }
            int fy = feet(e);
            if (state == State::Over && e.team == winner && alive(e) && std::fmod(stateT + i * 0.13f, 0.5f) < 0.25f) {
                fy -= 1;
            }
            const bool blink = state == State::Aim && i == act && stateT < 0.8f && std::fmod(stateT, 0.2f) < 0.1f;
            const float flash = e.flashT > 0 && std::fmod(e.flashT, 0.16f) < 0.08f ? 0.8f : 0.0f;
            SnowballFightShow::drawElf(canvas, cx(e), fy, e.facing, HAT[e.team], 1.0f, !alive(e), flash, blink ? 0.7f : 0.0f);
            if (!alive(e)) {
                const float a = clock * 5.0f;
                splat(cx(e) + 0.5f - e.facing * 1.5f + std::cos(a) * 1.5f, fy - 2.5f + std::sin(a) * 0.6f, {1.0f, 0.9f, 0.3f}, 0.7f);
            } else {
                if (state == State::Aim && i == act && !e.air) {
                    canvas.set((int)std::floor(handX(e, e.facing)), (int)std::floor(handY(e)), WHITE, 0.8f);   // the snowball in hand
                }
                drawPips(e, i == act && state == State::Aim);
            }
        }

        if (ballOn) {
            for (size_t i = 0; i < trail.size(); ++i) {
                splat(trail[i].first, trail[i].second, WHITE, 0.08f + 0.08f * i);
            }
            if (ball.y < 0) {
                // Up over the top: a marker on the top row shows where it is.
                if (std::fmod(clock, 0.2f) < 0.12f) {
                    canvas.add((int)std::floor(ball.x), 0, WHITE, 0.5f);
                }
            } else if (giant) {
                for (int dy = -1; dy <= 0; ++dy) {
                    for (int dx = -1; dx <= 0; ++dx) {
                        canvas.set((int)std::floor(ball.x) + dx + 1, (int)std::floor(ball.y) + dy + 1, WHITE, 1.0f);
                    }
                }
            } else {
                canvas.set((int)std::floor(ball.x), (int)std::floor(ball.y), WHITE, 1.0f);
            }
        }
        for (auto &s : sparks) {
            canvas.add((int)std::floor(s.x), (int)std::floor(s.y), s.col, 0.8f * (1.0f - s.age / s.life));
        }
        drawWind();
        drawTimer();
        canvas.writeTo(model);

        if (state == State::Over && stateT > 0.8f) {
            if (winner < 0) {
                textBox({"GAME", "OVER"}, 255, 255, 255);
            } else {
                const RGB &c = HAT[winner];
                textBox({SnowballFightShow::NAME[winner], "WINS!"}, (int)(c.r * 255), (int)(c.g * 255), (int)(c.b * 255));
            }
        } else if (wordT > 0) {
            textBox({word}, 255, 255, 255);
        } else if (state == State::Aim && !team[curTeam].human && cpu.phase == 0) {
            drawWords("A: PLAY", HAT[curTeam]);
        } else if (state == State::Aim && team[curTeam].human && !team[curTeam].hinted && stateT > 0.6f) {
            static const char *const HINTS[] = {"HOLD A", "UP DN AIM", "WALK", "B HOPS"};
            drawWords(HINTS[(int)(stateT / 1.2f) % 4], HAT[curTeam]);
        }
    }

    // Health over an elf's head, in its team's colour, lost health dim:
    // spaced dots for three or fewer, a bar for more. The elf whose turn it
    // is has its brighter.
    void drawPips(const Elf &e, bool mine) {
        const int n = startHealth, gap = n <= 3 ? 2 : 1;
        const int y = feet(e) - 6;   // a row clear of the bobble, so they don't look like part of the hat
        const int x0 = std::clamp(cx(e) - (n - 1) * gap / 2, 0, std::max(0, W - 1 - (n - 1) * gap));
        for (int i = 0; i < n; ++i) {
            // Red's run out from the right, green's from the left, both from
            // the middle of the wall.
            const bool full = e.team == 0 ? i < e.health : (n - 1 - i) < e.health;
            canvas.add(x0 + i * gap, y, full ? HAT[e.team] : RGB{0.3f, 0.3f, 0.35f}, full ? (mine ? 0.9f : 0.55f) : 0.25f);
        }
    }

    // The wind in the middle of the top: an arrow as long as it's strong,
    // with light running along it the way it blows, and a chevron head.
    // Calm is a single dot.
    void drawWind() {
        const int cxw = W / 2, y = 2;
        const int level = (int)std::lround(wind);
        if (level == 0) {
            canvas.add(cxw, y, WIND, 0.35f);
            return;
        }
        const int dir = level > 0 ? 1 : -1;
        // At least four long, so even a breeze reads as an arrow, not a cross.
        const int len = std::abs(level) * (W >= 40 ? 2 : 1) + (W >= 40 ? 2 : 3);
        const int start = cxw - dir * (len / 2);
        for (int i = 0; i < len; ++i) {
            const int x = start + dir * i;
            const float run = 0.5f + 0.5f * std::sin(i * 1.1f - clock * 9.0f);
            canvas.add(x, y, WIND, 0.25f + 0.35f * run);
        }
        const int tip = start + dir * (len - 1);
        canvas.add(tip, y, WIND, 0.3f);
        for (int i = 1; i <= 2; ++i) {
            canvas.add(tip - dir * i, y - i, WIND, 0.55f);
            canvas.add(tip - dir * i, y + i, WIND, 0.55f);
        }
    }

    // The turn timer along the top row, from the team's edge toward the
    // middle; red and blinking for its last five seconds.
    void drawTimer() {
        if (state != State::Aim || !team[curTeam].human) {
            return;
        }
        const int full = std::max(3, W / 2 - 6);
        const int n = (int)std::ceil(std::max(0.0f, turnLeft) / turnTime * full);
        const bool late = turnLeft < 5.0f;
        if (late && std::fmod(turnLeft, 0.5f) < 0.2f) {
            return;
        }
        for (int i = 0; i < n; ++i) {
            const int x = curTeam == 0 ? i : W - 1 - i;
            canvas.add(x, 0, late ? POWER_HI : HAT[curTeam], late ? 0.6f : 0.3f);
        }
    }

    // A few words in the sky over the team whose turn it is: how to play on
    // its player's first turn, or A: PLAY while the computer has it.
    void drawWords(const std::string &s, const RGB &c) {
        const int w = (int)s.size() * 4 - 1;
        int x = curTeam == 0 ? 1 : W - 1 - w;
        if (w > W / 2) {
            x = (W - w) / 2;
        }
        float top = (float)H;
        for (const Elf &e : elves) {
            if (!e.drowned) {
                top = std::min(top, e.y);
            }
        }
        const int y = std::max(3, (int)top - 13);
        PanelTransform pt(this);
        outputString(s, x, y, (int)(c.r * 200), (int)(c.g * 200), (int)(c.b * 200), 1);
    }

    int32_t finish() {
        model->clearOverlayBuffer();
        model->flushOverlayBuffer();
        finished = true;
        return EFFECT_AFTER_NEXT_OUTPUT;
    }

    int endShow = 1, goodGame = 2;   // the End Show and Good Game (elves left standing) settings
    ArcadeShowPlayer show;
    bool showDue = false;

    std::mt19937 rng;
    ArcadeCanvas::Canvas canvas;
    int W = 0, H = 0;
    int startHealth = 4, teamSize = MAX_TEAM, windMax = 5, cpuSkill = 3;
    float turnTime = 20.0f;
    float g = 55, vMax = 60, windUnit = 1.3f, craterR = 2.4f, waterTop = 23;

    State state = State::Intro;
    float stateT = 0, clock = 0;
    std::vector<float> ground;   // the top of the snow in each column, in rows from the top
    std::vector<Elf> elves;
    Team team[2];
    int curTeam = 0, act = 0, winner = -1;
    int windTarget = 0;   // this turn's wind, -windMax .. windMax
    float wind = 0;       // the wind as the arrow shows it, easing to windTarget

    float turnLeft = 20, turnStart = 0, power = 0, aimHoldT = 0, aimSoundAt = 0, walkAcc = 0;
    int ticked = 20, steps = 0;
    bool charging = false;
    Cpu cpu;
    float padAt = 0, anyPressAt = 0;

    Ball ball{0, 0, 0, 0, 0, 0};
    bool ballOn = false, giant = false;
    float simAcc = 0;
    std::vector<std::pair<float, float>> trail;

    std::vector<Spark> sparks;
    std::vector<Flake> flakes;
    std::vector<Star> stars;
    float moonX = 0, moonY = 0, moonR = 2;
    std::string word;
    float wordT = 0;

    std::atomic<uint32_t> held{0}, newPresses{0};
    bool finished = false;
};


const std::string &FPPSnowballFight::getName() {
    static const std::string name = "Snowball Fight";
    return name;
}

void FPPSnowballFight::button(const std::string &button) {
    PixelOverlayModel *m = PixelOverlayManager::INSTANCE.getModel(modelName);
    if (m == nullptr) {
        return;
    }
    SnowballFightEffect *effect = dynamic_cast<SnowballFightEffect *>(m->getRunningEffect());
    if (!effect) {
        if (findOption("overlay", "Overwrite") == "Transparent") {
            m->setState(PixelOverlayState(PixelOverlayState::PixelState::TransparentRGB));
        } else {
            m->setState(PixelOverlayState(PixelOverlayState::PixelState::Enabled));
        }
        effect = new SnowballFightEffect(m, findIntOption("Health", 4), findIntOption("Elves", 3),
                                         findIntOption("Turn Time", 20), findIntOption("Wind", 5),
                                         findIntOption("Computer Skill", 3), endShowOption(), goodGameOption(2));
        m->setRunningEffect(effect, FRAME_MS);
        // The press that started it only starts it.
        return;
    }
    effect->button(button);
}
