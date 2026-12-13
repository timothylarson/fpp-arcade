#include <fpp-pch.h>

#include "FPPBarrelClimb.h"
#include "ArcadeCanvas.h"
#include "BarrelClimbShow.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <random>
#include <vector>

#include "overlays/PixelOverlay.h"
#include "overlays/PixelOverlayModel.h"
#include "overlays/PixelOverlayEffects.h"

using ArcadeCanvas::RGB;

// Girders are one LED thick, five rows apart, each with a one-row step in the
// middle so it slopes. They alternate direction, with a gap at the low end
// that barrels drop through to the girder below. People are three LEDs tall
// (a two-LED body and a head) and a barrel is one. From the Short From level
// people are two LEDs tall (a body and a head) and the girders four rows
// apart, so there are more of them to climb. Positions are whole LEDs; speeds
// are LEDs per second, stepped one LED at a time.

namespace {

const RGB GIRDER = {1.0f, 0.15f, 0.35f};
const RGB LADDER = {0.1f, 0.8f, 1.0f};
const RGB APE = {0.6f, 0.3f, 0.08f};
const RGB FACE = {1.0f, 0.7f, 0.45f};
const RGB HEAD = {1.0f, 0.72f, 0.5f};
const RGB BODY = {1.0f, 0.08f, 0.08f};
const RGB DRESS = {1.0f, 0.3f, 0.75f};
const RGB BARREL = {0.95f, 0.5f, 0.1f};
const RGB BLUE_BARREL = {0.2f, 0.6f, 1.0f};
const RGB HEART = {1.0f, 0.08f, 0.3f};

// Shown over the wall when the climber reaches the person at the top.
const char *const HEART_ART[] = {".##.##.", "#######", "#######", ".#####.", "..###..", "...#..."};

enum : uint32_t { UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8 };

constexpr float WALK = 7.0f;
constexpr float CLIMB = 5.0f;
constexpr float FALL = 14.0f;
constexpr float JUMP_TIME = 0.6f;

}  // namespace

class BarrelClimbEffect : public FPPArcadeGameEffect {
public:
    // startEvery: seconds between barrels on level 1. Each level throws them
    // perLevel seconds sooner, down to fastestEvery.
    // showMode and goodLevel: the End Show and Good Game settings.
    // shortFrom: the first level with two-LED people and girders four rows
    // apart (0: never). extraLifeEvery: the Extra Life setting.
    BarrelClimbEffect(PixelOverlayModel *m, int lives, float startEvery, float fastestEvery, float perLevel,
                      int shortFromLevel = 6, int extraLifeEvery = 3, int showMode = 1, int goodLevel = 3, int pixelScale = 1)
        : FPPArcadeGameEffect(m), rng(std::random_device{}()), endShow(showMode), goodGame(goodLevel) {
        shortFrom = std::max(0, shortFromLevel);
        extraEvery = std::max(0, extraLifeEvery);
        sooner = std::clamp(perLevel, 0.0f, 10.0f);
        fastest = std::clamp(fastestEvery, 0.8f, 20.0f);
        slowest = std::clamp(startEvery, fastest, 30.0f);
        sizeGame(canvas, pixelScale, 16, 14, W, H);
        startLives = std::clamp(lives, 1, 9);
        newGame();
    }

    const std::string &name() const override {
        static std::string NAME = "BarrelClimb";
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
        if (pressed || released) {
            const std::string n = b.substr(0, b.find(" - "));
            uint32_t bits = 0;
            if (n == "Up") bits = UP;
            else if (n == "Down") bits = DOWN;
            else if (n == "Left") bits = LEFT;
            else if (n == "Right") bits = RIGHT;
            else if (n == "Up/Left") bits = UP | LEFT;
            else if (n == "Up/Right") bits = UP | RIGHT;
            else if (n == "Down/Left") bits = DOWN | LEFT;
            else if (n == "Down/Right") bits = DOWN | RIGHT;
            if (pressed) {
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
        if (b == "A Button - Pressed" || b == "B Button - Pressed" || b == "Fire - Pressed") {
            jumpNow.store(true);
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
            // Over: the game ends as it would have after GAME OVER.
            model->clearOverlayBuffer();
            model->flushOverlayBuffer();
            finished = true;
            return EFFECT_AFTER_NEXT_OUTPUT;
        }
        if (isPaused()) {
            drawPauseMenu();
            model->flushOverlayBuffer();
            return FRAME_MS;
        }
        const float dt = (float)(consumeElapsedMs(FRAME_MS, 100.0) / 1000.0);
        clock += dt;
        stateT += dt;
        lifeBlinkT = std::max(0.0f, lifeBlinkT - dt);
        const int cheat = state != State::Over ? takeCheat() : 0;
        if (cheat == CHEAT_NEXT_LEVEL) {
            ++level;
            startLevel();
        }
        if (cheat == CHEAT_LAST_LEVEL) {
            // The level where everything has topped out - the
            // roll speed at 9, and the barrels at their fastest setting - with
            // 9 lives.
            const int fastestAt = sooner > 0 ? 1 + (int)std::ceil((slowest - fastest) / sooner) : 1;
            level = std::clamp(fastestAt, 9, 99);
            lives = std::max(lives, 9);
            startLevel();
        }
        step(dt);
        if (show.on()) {
            resetFrameTimer();
            return 50;
        }
        if (state == State::Over && stateT > 5.0f) {
            model->clearOverlayBuffer();
            model->flushOverlayBuffer();
            finished = true;
            return EFFECT_AFTER_NEXT_OUTPUT;
        }
        beginFrame();   // drawn in passes, the text last: see beginFrame()
        render();
        endFrame();
        return FRAME_MS;
    }

private:
    static constexpr int FRAME_MS = 25;
    static constexpr float HEART_SECS = 1.0f;   // the heart, then the score
    enum class State { Intro, Play, Dying, Clear, Over };
    enum class Mode { Ground, Climb, Jump, Fall };
    enum class BMode { Roll, Fall, Ladder };

    struct Ladder {
        int x, k;   // columns x and x + 1, joining girder k to girder k + 1
    };
    struct Barrel {
        int x, y, k, dir;
        float acc;
        BMode mode;
        bool scored;
        bool blue;   // faster, and more often takes a ladder down
    };

    float rnd() { return std::uniform_real_distribution<float>(0.0f, 1.0f)(rng); }
    void sound(const char *n, float gain = 1.0f) { sfx("barrelclimb", n, gain); }

    // ---------------------------------------------------------------- the level
    // The girders for this level: five rows apart for three-LED people, four
    // for two-LED ones. The top one is at row 4 or below, leaving the rows
    // above it for the ape.
    void buildGirders() {
        tall = shortFrom > 0 && level >= shortFrom ? 2 : 3;
        base.clear();
        for (int y = H - 1; y >= 4; y -= tall + 2) {
            base.push_back(y);
        }
        top = (int)base.size() - 1;
    }

    // Barrels roll right on the top girder, and each girder below the other way.
    bool rollsRight(int k) const { return ((top - k) % 2) == 0; }
    int spanLo(int k) const { return (k == 0 || rollsRight(k)) ? 0 : 3; }
    int spanHi(int k) const { return (k == 0 || !rollsRight(k)) ? W - 1 : W - 4; }
    bool onSpan(int k, int x) const { return x >= spanLo(k) && x <= spanHi(k); }
    // The row of girder k's LEDs at column x: a step up on its high half.
    int surface(int k, int x) const {
        if (k == 0) {
            return base[0];
        }
        const bool high = rollsRight(k) ? x < W / 2 : x >= W / 2;
        return base[k] - (high ? 1 : 0);
    }
    // Either column of a ladder: the climber can use it from both.
    const Ladder *ladderAt(int x, int k) const {
        for (auto &l : ladders) {
            if ((l.x == x || l.x + 1 == x) && l.k == k) {
                return &l;
            }
        }
        return nullptr;
    }
    // Barrels only consider a ladder at its left column, so a two-wide ladder
    // isn't twice as likely to take one.
    bool barrelLadderAt(int x, int k) const {
        for (auto &l : ladders) {
            if (l.x == x && l.k == k) {
                return true;
            }
        }
        return false;
    }

    // The ladder up to the top girder comes up clear of the ape - at least
    // three LEDs from it, arms and all - and a walk from the person there, so
    // the last girder is played, not just landed on. How well x does at that
    // (negative: it doesn't).
    int topLadderFit(int x) const {
        const int apeLo = apeX - 1, apeHi = apeX + 3;   // with its arms out
        const int apeGap = x > apeHi ? x - apeHi - 1 : (x + 1 < apeLo ? apeLo - x - 2 : -1);
        const int walk = std::min(std::abs(x - goalX), std::abs(x + 1 - goalX));
        const int walkNeed = std::max(3, std::min(8, W / 6));
        return std::min(apeGap - 3, walk - walkNeed);
    }

    void buildLadders() {
        ladders.clear();
        apeX = rollsRight(top) ? 1 : W - 4;
        goalX = rollsRight(top) ? std::min(spanHi(top) - 1, W * 3 / 5) : std::max(spanLo(top) + 1, W * 2 / 5);
        const int perLevel = W >= 40 ? 2 : 1;
        std::vector<int> below;
        for (int k = 0; k < top; ++k) {
            // hi leaves room for the ladder's second column.
            const int lo = std::max(spanLo(k), spanLo(k + 1)) + 2, hi = std::min(spanHi(k), spanHi(k + 1)) - 3;
            std::vector<int> here;
            for (int tries = 0; tries < 60 && (int)here.size() < perLevel; ++tries) {
                const int x = lo + (int)(rnd() * (hi - lo + 1));
                bool ok = x != W / 2 - 1;   // both columns on the same side of the step
                for (int o : here) ok = ok && std::abs(o - x) >= 9;
                for (int o : below) ok = ok && std::abs(o - x) >= 5;   // make them walk between ladders
                ok = ok && (k < top - 1 || topLadderFit(x) >= 0);
                if (ok) {
                    here.push_back(x);
                }
            }
            if (here.empty() && k == top - 1) {
                // A wall too small for both: the best there is.
                int best = lo;
                for (int x = lo; x <= hi; ++x) {
                    if (x != W / 2 - 1 && topLadderFit(x) > topLadderFit(best)) {
                        best = x;
                    }
                }
                here.push_back(best);
            }
            if (here.empty()) {
                here.push_back(rollsRight(k + 1) ? hi : lo);
            }
            for (int x : here) {
                ladders.push_back({x, k});
            }
            below = here;
        }
    }

    // ---------------------------------------------------------------- game flow
    void newGame() {
        lifeDue = false;
        lifeBlinkT = 0;
        level = 1;
        score = 0;
        lives = startLives;
        startLevel();
    }

    void startLevel() {
        buildGirders();
        buildLadders();
        resetRun();
        state = State::Intro;
        stateT = 0;
        sfxStop("barrelclimb");
        sound("LevelStart");
    }

    void resetRun() {
        barrels.clear();
        pairT = -1;
        px = rollsRight(0) ? 1 : W - 2;
        pk = 0;
        feet = surface(0, px) - 1;
        mode = Mode::Ground;
        pacc = 0;
        throwT = 1.5f;
        bonus = 3000;
        bonusT = 0;
        jumpNow.store(false);
    }

    void die() {
        if (state == State::Dying) {
            return;
        }
        state = State::Dying;
        stateT = 0;
        sfxStop("barrelclimb");
        sound("Die");
    }

    void step(float dt) {
        switch (state) {
        case State::Intro:
            if (stateT > 1.8f) {
                state = State::Play;
                stateT = 0;
                if (lifeDue) {
                    lifeDue = false;
                    if (lives < 9) {
                        ++lives;
                        lifeBlinkT = LIFE_BLINK_SECS;
                        sound("ExtraLife");
                    }
                }
            }
            return;
        case State::Dying:
            if (stateT > 1.6f) {
                if (--lives > 0) {
                    resetRun();
                    state = State::Play;
                    stateT = 0;
                } else {
                    state = State::Over;
                    stateT = 0;
                    // A good game (reaching the Good Game level) or a new
                    // best score gets the end show instead of GAME OVER.
                    int best = 0;
                    const bool newBest = arcadeRecordBest(model->getName(), "Barrel Climb", score, &best);
                    if (arcadeWantShow(endShow, level >= goodGame, newBest)) {
                        sfxEndShow("barrelclimb");
                        show.start(model, BarrelClimbShow::config(score, level, newBest),
                                   std::make_unique<BarrelClimbShow::Story>(), canvas.S);
                    } else {
                        sound("GameOver");
                    }
                }
            }
            return;
        case State::Clear:
            if (stateT > 2.9f) {
                lifeDue = earnsExtraLife(extraEvery, level);
                ++level;
                startLevel();
            }
            return;
        case State::Over:
            return;
        case State::Play:
            break;
        }
        bonusT += dt;
        if (bonusT >= 2.0f) {
            bonusT = 0;
            bonus = std::max(0, bonus - 100);
        }

        // The ape: arms up, then a barrel - and from level 3, sometimes a
        // second one right behind it.
        throwT -= dt;
        if (throwT <= 0) {
            if (pairT < 0 && level >= 3 && rnd() < std::min(0.5f, 0.15f + 0.07f * (level - 3))) {
                pairT = 0.6f;
            }
            throwT = barrelEvery() * (0.8f + 0.4f * rnd());
            throwBarrel();
        }
        if (pairT >= 0) {
            pairT -= dt;
            if (pairT < 0) {
                throwBarrel();
            }
        }

        movePlayer(dt);
        if (state != State::Play) {
            return;
        }
        moveBarrels(dt);
        // Reaching the person at the top clears the level: beside her on a
        // wall under 40 wide, within two LEDs on a bigger one.
        const int reach = W >= 40 ? 2 : 1;
        if (state == State::Play && mode == Mode::Ground && pk == top && std::abs(px - goalX) <= reach) {
            score += bonus;
            state = State::Clear;
            stateT = 0;
            sfxStop("barrelclimb");
            sound("Rescue");
        }
    }

    float barrelEvery() const { return std::max(fastest, slowest - sooner * (level - 1)); }

    // From level 2 some barrels are blue: quicker, and they head down
    // ladders - toward you - more often.
    void throwBarrel() {
        const int x = rollsRight(top) ? apeX + 3 : apeX - 1;
        const bool blue = level >= 2 && rnd() < std::min(0.3f, 0.1f * (level - 1));
        barrels.push_back({x, surface(top, x) - 1, top, rollsRight(top) ? 1 : -1, 0, BMode::Roll, false, blue});
        sound("Throw");
    }

    bool hitsPlayer(int x, int y) const { return x == px && y <= feet && y > feet - tall; }

    bool touchingBarrel() const {
        for (auto &b : barrels) {
            if (hitsPlayer(b.x, b.y)) {
                return true;
            }
        }
        return false;
    }

    void movePlayer(float dt) {
        const uint32_t h = held.load();
        const int dir = ((h & RIGHT) ? 1 : 0) - ((h & LEFT) ? 1 : 0);
        switch (mode) {
        case Mode::Ground: {
            if ((h & UP) && ladderAt(px, pk)) {
                mode = Mode::Climb;
                climbK = pk;
                pacc = 0;
                steps = 0;
                break;
            }
            if ((h & DOWN) && pk > 0 && ladderAt(px, pk - 1)) {
                mode = Mode::Climb;
                climbK = pk - 1;
                pacc = 0;
                steps = 0;
                break;
            }
            if (jumpNow.exchange(false)) {
                mode = Mode::Jump;
                jumpT = 0;
                jumpDir = dir;
                pacc = 0;
                sound("Jump");
                break;
            }
            if (dir) {
                pacc += WALK * dt;
                while (pacc >= 1.0f) {
                    pacc -= 1.0f;
                    walkTo(px + dir);
                    if (mode != Mode::Ground) {
                        break;
                    }
                    // A footstep every other LED: every one is a buzz at walking pace.
                    if (++steps % 2 == 0) {
                        sound("Step", 0.4f);
                    }
                }
            } else {
                pacc = 0;
            }
            break;
        }
        case Mode::Climb: {
            jumpNow.store(false);
            const int upTo = surface(climbK + 1, px) - 1, downTo = surface(climbK, px) - 1;
            const int v = (h & UP) ? -1 : ((h & DOWN) ? 1 : 0);
            if (!v) {
                pacc = 0;
                break;
            }
            pacc += CLIMB * dt;
            while (pacc >= 1.0f) {
                pacc -= 1.0f;
                feet += v;
                sound(steps++ % 2 ? "Climb2" : "Climb", 0.6f);
                if (feet <= upTo) {
                    feet = upTo;
                    pk = climbK + 1;
                    mode = Mode::Ground;
                    break;
                }
                if (feet >= downTo) {
                    feet = downTo;
                    pk = climbK;
                    mode = Mode::Ground;
                    break;
                }
            }
            break;
        }
        case Mode::Jump: {
            jumpT += dt;
            if (jumpDir) {
                pacc += WALK * dt;
                while (pacc >= 1.0f) {
                    pacc -= 1.0f;
                    px = std::clamp(px + jumpDir, 0, W - 1);
                }
            }
            const int lift = (int)std::lround(2.2f * std::sin(3.14159f * std::min(1.0f, jumpT / JUMP_TIME)));
            if (jumpT >= JUMP_TIME) {
                if (onSpan(pk, px)) {
                    feet = surface(pk, px) - 1;
                    mode = Mode::Ground;
                } else {
                    startFall();
                }
            } else {
                feet = surface(pk, px) - 1 - lift;
                // Jumped clean over a barrel on this girder: 100.
                for (auto &b : barrels) {
                    if (!b.scored && b.mode == BMode::Roll && b.k == pk && b.x == px && b.y > feet) {
                        b.scored = true;
                        score += 100;
                        sound("Score");
                    }
                }
            }
            break;
        }
        case Mode::Fall: {
            pacc += FALL * dt;
            while (pacc >= 1.0f && mode == Mode::Fall) {
                pacc -= 1.0f;
                ++feet;
                for (int k = 0; k <= top; ++k) {
                    if (onSpan(k, px) && feet == surface(k, px) - 1) {
                        pk = k;
                        mode = Mode::Ground;
                        if (feet - fallFrom > tall) {
                            die();   // too far
                            return;
                        }
                    }
                }
                if (feet >= H) {
                    die();
                    return;
                }
            }
            break;
        }
        }
        if (touchingBarrel()) {
            die();
        }
    }

    void walkTo(int x) {
        if (x < 0 || x >= W) {
            return;
        }
        px = x;
        if (!onSpan(pk, px)) {
            startFall();
            return;
        }
        feet = surface(pk, px) - 1;
    }

    void startFall() {
        mode = Mode::Fall;
        fallFrom = feet;
        pacc = 0;
        sound("Fall");
    }

    void moveBarrels(float dt) {
        const float rollSpeed = std::min(16.0f, 8.0f + 1.0f * (level - 1));
        // Even at their most, barrels roll past a ladder more often than they
        // take it: with two ladders a girder, more down them made every girder
        // a wait for a gap.
        const float ladderChance = std::min(0.4f, 0.25f + 0.03f * (level - 1));
        for (size_t j = 0; j < barrels.size();) {
            Barrel &b = barrels[j];
            const float speed = b.mode == BMode::Roll ? rollSpeed * (b.blue ? 1.35f : 1.0f) : (b.mode == BMode::Fall ? FALL : 6.0f);
            b.acc += speed * dt;
            bool gone = false;
            while (b.acc >= 1.0f && !gone) {
                b.acc -= 1.0f;
                if (b.mode == BMode::Roll) {
                    // At the top of a ladder down, sometimes take it.
                    if (b.k > 0 && barrelLadderAt(b.x, b.k - 1) && rnd() < (b.blue ? 0.65f : ladderChance)) {
                        b.mode = BMode::Ladder;
                        continue;
                    }
                    b.x += b.dir;
                    if (b.x < 0 || b.x >= W) {
                        gone = true;   // off the end of the floor
                    } else if (!onSpan(b.k, b.x)) {
                        b.mode = BMode::Fall;
                    } else {
                        b.y = surface(b.k, b.x) - 1;
                    }
                } else {
                    ++b.y;
                    const int k = b.k - 1;
                    if (k < 0 || b.y >= H) {
                        gone = true;
                    } else if (onSpan(k, b.x) && b.y >= surface(k, b.x) - 1) {
                        b.y = surface(k, b.x) - 1;
                        b.k = k;
                        b.mode = BMode::Roll;
                        b.dir = rollsRight(k) ? 1 : -1;
                        // Two barrels landing together make one thump, not a doubled one.
                        if (clock - landT > 0.12f) {
                            landT = clock;
                            sound("BarrelLand", 0.7f);
                        }
                    }
                }
                if (!gone && hitsPlayer(b.x, b.y)) {
                    die();
                    return;
                }
            }
            if (gone) {
                barrels.erase(barrels.begin() + j);
            } else {
                ++j;
            }
        }
    }

    // ---------------------------------------------------------------- drawing
    void render() {
        canvas.clear();
        for (int k = 0; k <= top; ++k) {
            for (int x = spanLo(k); x <= spanHi(k); ++x) {
                canvas.add(x, surface(k, x), GIRDER, (x % 3 == 0) ? 0.55f : 0.35f);
            }
        }
        for (auto &l : ladders) {
            for (int y = surface(l.k + 1, l.x) + 1; y < surface(l.k, l.x); ++y) {
                // Two rails, a little brighter on alternate rows for rungs.
                const float k = (y & 1) ? 0.4f : 0.25f;
                canvas.add(l.x, y, LADDER, k);
                canvas.add(l.x + 1, y, LADDER, k);
            }
        }
        // The ape, with its arms up just before a throw.
        const int ay = surface(top, apeX) - 3;
        for (int y = 0; y < 3; ++y) {
            for (int x = 0; x < 3; ++x) {
                canvas.set(apeX + x, ay + y, (y == 0 && x == 1) ? FACE : APE, 0.8f);
            }
        }
        if (state == State::Play && throwT < 0.35f) {
            canvas.set(apeX - 1, ay, APE, 0.8f);
            canvas.set(apeX + 3, ay, APE, 0.8f);
        }
        // Who you're climbing for.
        const int gy = surface(top, goalX) - 1;
        for (int y = 0; y < tall - 1; ++y) {
            canvas.set(goalX, gy - y, DRESS, 0.9f);
        }
        canvas.set(goalX, gy - tall + 1, HEAD, 0.9f);
        if (std::fmod(clock, 2.0f) < 0.5f && gy - tall >= 0) {
            canvas.set(goalX + (rollsRight(top) ? 1 : -1), gy - tall, DRESS, 0.6f);   // waving for help
        }
        for (auto &b : barrels) {
            canvas.set(b.x, b.y, b.blue ? BLUE_BARREL : BARREL, (b.x & 1) ? 0.9f : 0.6f);
        }
        const bool showPlayer = state != State::Over && !(state == State::Dying && std::fmod(stateT, 0.2f) < 0.1f);
        if (showPlayer) {
            // Red shirt over blue overalls; all blue on a ladder, back to you.
            // Two LEDs tall, just the shirt (blue on a ladder) under the head.
            const bool climbing = mode == Mode::Climb;
            if (tall == 3) {
                canvas.set(px, feet, RGB{0.2f, 0.3f, 1.0f}, 1.0f);
            }
            canvas.set(px, feet - tall + 2, climbing ? RGB{0.2f, 0.3f, 1.0f} : BODY, 1.0f);
            canvas.set(px, feet - tall + 1, HEAD, 1.0f);
        }
        // Spare lives, as little people in the top right corner.
        for (int k = 0; k < lives - 1 && k < 8; ++k) {
            if (k == lives - 2 && lifeBlinkOff(lifeBlinkT)) {
                continue;
            }
            const int lx = W - 1 - 2 * k;
            canvas.set(lx, 0, HEAD, 0.6f);
            canvas.set(lx, 1, BODY, 0.6f);
        }
        if (state == State::Clear && stateT <= HEART_SECS) {
            // A heart over the wall, beating, on a black card so it reads over
            // the girders; then the score.
            const int hw = 7, hh = 6, x0 = (W - hw) / 2, y0 = (H - hh) / 2;
            for (int y = y0 - 1; y <= y0 + hh; ++y) {
                for (int x = x0 - 1; x <= x0 + hw; ++x) {
                    canvas.set(x, y, RGB{0, 0, 0});
                }
            }
            const float beat = std::fmod(stateT, 0.5f) < 0.15f ? 1.0f : 0.7f;
            for (int y = 0; y < hh; ++y) {
                for (int x = 0; x < hw; ++x) {
                    if (HEART_ART[y][x] == '#') {
                        canvas.set(x0 + x, y0 + y, HEART, beat);
                    }
                }
            }
        }
        canvas.writeTo(model);

        if (state == State::Intro) {
            textBox({"LEVEL", std::to_string(level)}, 255, 255, 255);
        } else if (state == State::Clear && stateT > HEART_SECS) {
            textBox({std::to_string(score)}, 255, 220, 0);
        } else if (state == State::Over && stateT > 1.0f) {
            textBox({"GAME", "OVER", std::to_string(score)}, 255, 255, 255);
        }
    }

    std::mt19937 rng;
    ArcadeCanvas::Canvas canvas;
    int W = 0, H = 0, top = 0;
    int tall = 3, shortFrom = 6;   // people's height this level; the level they get shorter
    int extraEvery = 3;            // the Extra Life setting
    bool lifeDue = false;          // a level cleared earns one, given as the next starts
    float lifeBlinkT = 0;
    std::vector<int> base;
    std::vector<Ladder> ladders;
    int apeX = 1, goalX = 0;
    float slowest = 6.0f, fastest = 3.2f, sooner = 0.6f;
    float pairT = -1;   // a second barrel is coming when >= 0

    State state = State::Intro;
    float stateT = 0, clock = 0, throwT = 0, bonusT = 0, landT = -1;
    int level = 1, score = 0, lives = 3, startLives = 3, bonus = 3000;

    int px = 0, pk = 0, feet = 0, climbK = 0, jumpDir = 0, fallFrom = 0;
    int steps = 0;   // LEDs walked or rungs climbed, for alternating sounds
    Mode mode = Mode::Ground;
    float pacc = 0, jumpT = 0;
    std::vector<Barrel> barrels;

    int endShow = 1, goodGame = 3;   // the End Show and Good Game settings
    ArcadeShowPlayer show;

    std::atomic<uint32_t> held{0};
    std::atomic<bool> jumpNow{false};
    bool finished = false;
};


const std::string &FPPBarrelClimb::getName() {
    static const std::string name = "Barrel Climb";
    return name;
}

void FPPBarrelClimb::button(const std::string &button) {
    PixelOverlayModel *m = PixelOverlayManager::INSTANCE.getModel(modelName);
    if (m == nullptr) {
        return;
    }
    BarrelClimbEffect *effect = dynamic_cast<BarrelClimbEffect *>(m->getRunningEffect());
    const bool starting = !effect;
    if (starting) {
        if (findOption("overlay", "Overwrite") == "Transparent") {
            m->setState(PixelOverlayState(PixelOverlayState::PixelState::TransparentRGB));
        } else {
            m->setState(PixelOverlayState(PixelOverlayState::PixelState::Enabled));
        }
        float every = 6.0f, fastestEvery = 3.2f, perLevel = 0.6f;
        try { every = std::stof(findOption("Barrels Every", "6")); } catch (...) {}
        try { fastestEvery = std::stof(findOption("Fastest Barrels", "3.2")); } catch (...) {}
        try { perLevel = std::stof(findOption("Barrels Sooner", "0.6")); } catch (...) {}
        effect = new BarrelClimbEffect(m, findIntOption("Lives", 3), every, fastestEvery, perLevel,
                                       findIntOption("Short From", 6), extraLifeOption(), endShowOption(), goodGameOption(3), arcadeGameScale(m, pixelScaleOption()));
        m->setRunningEffect(effect, 25);
    }
    // The starting press counts (a held direction walks straight away) -
    // except Start, which would pause a game that has only just begun.
    if (!starting || button.compare(0, 5, "Start") != 0) {
        effect->button(button);
    }
}
