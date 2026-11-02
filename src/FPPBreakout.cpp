#include <fpp-pch.h>

#include "FPPBreakout.h"
#include "ArcadeSound.h"
#include "BreakoutCredits.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <ctime>
#include <list>
#include <random>
#include <unordered_map>
#include <vector>
#include <string>

#include "overlays/PixelOverlay.h"
#include "overlays/PixelOverlayModel.h"
#include "overlays/PixelOverlayEffects.h"
#include "log.h"  // FPP logging

// Toggle to 0 if you don't want the little on-screen counter HUD
#define BREAKOUT_DEBUG_HUD 0

struct BrickTemplate {
    uint32_t color;
    int hitPoints;
    bool indestructible;
};

struct LevelDefinition {
    std::vector<std::string> rows;
};

static const std::unordered_map<char, BrickTemplate> BRICK_TYPES = {
    {'.', {0x000000, 0, false}},
    {'R', {0xFF4C4C, 1, false}},
    {'G', {0x4CFF79, 1, false}},
    {'B', {0x4CB0FF, 1, false}},
    {'Y', {0xFFF24C, 1, false}},
    {'O', {0xFF964C, 1, false}},
    {'P', {0xFF4CFF, 1, false}},
    {'C', {0x4CFFF2, 1, false}},
    {'W', {0xFFFFFF, 1, false}},
    // Metal, as in Arkanoid: silver takes more than one hit (2 here, 3 for H),
    // gold can't be broken. Darker than the white and yellow bricks, with a
    // shine (see Block::draw) so they read as metal on the LEDs.
    {'2', {0x8C96AF, 2, false}},   // silver
    {'H', {0x8C96AF, 3, false}},   // silver, a hit tougher
    {'I', {0xA87000, 1, true}},    // gold
};

static const std::vector<LevelDefinition> LEVEL_LAYOUTS = {
    {   // Level 1: rainbow bands
        {
            "RRRRRRRRRRRRRRR",
            "YYYYYYYYYYYYYYY",
            "GGGGGGGGGGGGGGG",
            "BBBBBBBBBBBBBBB",
            "PPPPPPPPPPPPPPP"
        }
    },
    {   // Level 2: doorway pattern with two-hit cores
        {
            "..RRRR...RRRR..",
            "..RRRR...RRRR..",
            "G..22GGGGG22..G",
            "G..22GGGGG22..G",
            "BBBBBBBBBBBBBBB"
        }
    },
    {   // Level 3: space invader style with indestructible core
        {
            "..PP......PP...",
            "..PPPP...PPPP..",
            "..PPPPHHHPPPP..",
            "PPPPPHHHHHPPPPP",
            "PP..PP...PP..PP",
            "...PP.....PP..."
        }
    },
    {   // Level 4: diagonal dashes (good carom angles)
        {
            ".R..R..R..R..R.",
            "Y..Y..Y..Y..Y..",
            "..G..G..G..G..G",
            ".B..B..B..B..B.",
            "P..P..P..P..P.."
        }
    },
    {   // Level 5: checker with edge pillars + tougher core
        {
            "I.W2W2W2W2W2W.I",
            "W.W.W.W.W.W.W.W",
            "I.W2W2W2W2W2W.I",
            "W.W.W.W.W.W.W.W",
            "I.W2W2W2W2W2W.I"
        }
    },
    {   // Level 6: rainbow lanes with 2-hit guards
        {
            "..RRRRR2RRRRR..",
            "..YYYYY2YYYYY..",
            "..GGGGG2GGGGG..",
            "..BBBBB2BBBBB..",
            "..PPPPP2PPPPP.."
        }
    },
    {   // Level 7: tunnel (indestructible walls, 2-hit doors)
        {
            "...222...222...",
            "...222...222...",
            "...222...222...",
            "...222...222..."
        }
    },
    {   // Level 8: staggered columns (mix of 1/2/3-hit)
        {
            "R..2..H..2..R..",
            ".R..2..H..2..R.",
            "..Y..2..H..2..Y",
            "G..H..2..H..G..",
            ".B..2..H..2..B.",
            "..P..H..2..H..P"
        }
    },
    {   // Level 9: zipper (fast side play)
        {
            "RR..RR..RR..RR.",
            ".YY..YY..YY..YY",
            "..GG..GG..GG..G",
            ".BB..BB..BB..BB",
            "PP..PP..PP..PP."
        }
    },
    {   // Level 10: center shield (break the core)
        {
            "......HHH......",
            ".....H222H.....",
            "....H21112H....",
            ".....H222H.....",
            "......HHH......"
        }
    },
    {   // Level 11: canyon (safe gutters, tough ridge)
        {
            "....CCCCCCC....",
            "...C2222222C...",
            "..C222HHH222C..",
            ".C222HHHHH222C.",
            "C.............C"
        }
    },
    {   // Level 12: maze with indestructible walls (the gold box comes late:
        // its bottom wall is the way in, with a five-brick door in the middle)
        {
            "IPIIIIRRIIIIIPI",
            "I.............I",
            "I.RRGGPPCCYYO.I",
            "I.RRGGPPCCYYO.I",
            "I.............I",
            "IPIIIRRRRRIIIPI"
        }
    },
    {   // Level 13: rainbow chevrons (five rows, so the bricks stay two tall)
        {
            "RRRRR...RRRRR..",
            ".YYYYY...YYYYY.",
            "..GGGGG...GGGGG",
            ".BBBBB...BBBBB.",
            "PPPPP...PPPPP.."
        }
    },
    {   // Level 14: window panes (lasers feel great here)
        {
            "IIIIIIIIIIIIIII",
            "I..RRR.I.GGG..I",
            "I..R2R.I.G2G..I",
            "I..RRR.I.GGG..I",
            "I.----III----.I",
            "I.............I"
        }
    },
    {   // Level 15: diamond core (seven rows, so the bricks stay two tall)
        {
            ".......W.......",
            "......WWW......",
            "....WWW2WWW....",
            "..W2W22222W2W..",
            "....WWW2WWW....",
            "......WWW......",
            ".......W......."
        }
    }
};

// The final boss, after the last level: an evil snowman, as Arkanoid ends
// with DOH. No bricks - the field is laid out from an empty layout like the
// others - just him at the top, to be hit Boss Hits times while he throws
// snowballs at the paddle. Coal is LEDs left off (eyes, angry brows, the
// frown); S is a stick arm, B the snowball in a hand as he winds up.
static const LevelDefinition BOSS_LAYOUT = {
    {"...............", "...............", "...............", "...............", "..............."}
};
static const char *const SNOWMAN[] = {
    "......HHHHHHH.......",
    "......HHHHHHH.......",
    "......HHHHHHH.......",
    "......RRRRRRR.......",
    "....HHHHHHHHHHH.....",
    "......WWWWWWW.......",
    ".....WWWWWWWWW......",
    "....WW.WWWWW.WW.....",
    "....WWW..W..WWW....B",
    "B..WWWWWWNNNNWWW..S.",
    "S..WWWWWWWWWWWWW..S.",
    ".S.WWWW.....WWWW.S..",
    "..S.WW.WWWWW.WW.S...",
    ".....WWWWWWWWW......",
    "......WWWWWWW.......",
};
static constexpr int SNOWMAN_W = 20, SNOWMAN_H = 15;
static constexpr int SNOWMAN_HANDS[2][2] = {{19, 8}, {0, 9}};   // the B cells, right then left

FPPBreakout::FPPBreakout(Json::Value &config)
    : FPPArcadeGame(config)
{
    // Defaults
    brickPixelWidth = 2;
    brickSpacing = true;
    maxBricksPerRow = 15;
    paddleWidth = 0; // 0 means auto-size based on model width
    ballSpeed = 0.8f;  // default speed multiplier

    // Look for 'options' array and parse values
    if (config.isMember("options") && config["options"].isArray()) {
        for (const auto &opt : config["options"]) {
            if (!opt.isMember("name") || !opt.isMember("value")) continue;
            std::string name = opt["name"].asString();
            std::string value = opt["value"].asString();
            if (name == "Brick Width") {
                brickPixelWidth = std::stoi(value);
            } else if (name == "Brick Spacing") {
                brickSpacing = (value == "1" || value == "true" || value == "True");
            } else if (name == "Max Bricks") {
                maxBricksPerRow = std::stoi(value);
            } else if (name == "Paddle Width") {
                paddleWidth = std::stoi(value);
            } else if (name == "Ball Speed") {
                ballSpeed = std::stof(value);
            } else if (name == "Top Speed") {
                topSpeed = std::clamp(std::stof(value), 1.0f, 5.0f);
            } else if (name == "Paddle Speed") {
                paddleSpeed = std::clamp(std::stof(value), 0.3f, 3.0f);
            } else if (name == "Capsule Chance") {
                capsuleChance = std::clamp(std::atoi(value.c_str()), 0, 100);
            } else if (name == "Boss Hits") {
                bossHits = std::clamp(std::atoi(value.c_str()), 0, 99);
            } else if (name == "Win Credits") {
                winCredits = value != "0";
            } else if (name == "Credits") {
                credits = value;
            } else if (name == "Special Thanks") {
                thanks = value;
            } else if (name == "Row Gap") {
                rowGaps = value != "0";
            } else if (name == "Space Above") {
                topSpace = std::clamp(std::atoi(value.c_str()), 0, 50);
            }
        }
    }
}

struct Block {
    int r = 255;
    int g = 255;
    int b = 255;

    float y = 0;
    float x = 0;
    float width = 0;
    float height = 0;
    int row = -1;
    int col = -1;
    int hitPoints = 1;
    int maxHitPoints = 1;
    bool indestructible = false;
    double shineMs = 0.0;   // a metal brick flashes for a moment when it's hit

    bool metal() const { return indestructible || maxHitPoints > 1; }

    float left() const { return x; }
    float top() const { return y; }
    float right() const { return x + width - 0.1f; }
    float bottom() const { return y + height - 0.1f; }

    // glintX: where the shine crossing the metal bricks is (a diagonal band,
    // its x at the top row); a hit flash lights the whole brick.
    void draw(PixelOverlayModel *m, float brightness = 1.0f, float glintX = -1000.0f) const {
        float hpScalar = maxHitPoints > 0 ? (0.6f + 0.4f * (static_cast<float>(hitPoints) / maxHitPoints)) : 1.0f;
        float adjusted = std::clamp(brightness * hpScalar, 0.0f, 1.0f);
        const float flash = metal() ? (float)std::clamp(shineMs / 150.0, 0.0, 1.0) : 0.0f;
        for (int xp = 0; xp < (int)width; xp++) {
            for (int yp = 0; yp < (int)height; yp++) {
                float w = flash;
                if (metal()) {
                    const float d = std::fabs((x + xp) - 0.5f * (y + yp) - glintX);
                    w = std::max(w, 0.6f * std::clamp(1.0f - d / 1.5f, 0.0f, 1.0f));
                }
                auto ch = [&](int c) { return std::clamp(static_cast<int>((c + (255 - c) * w) * adjusted), 0, 255); };
                m->setOverlayPixelValue((int)(xp + x), (int)(yp + y), ch(r), ch(g), ch(b));
            }
        }
    }

    bool intersects(const Block &mB) const {
        return right() >= mB.left() && left() <= mB.right() &&
               bottom() >= mB.top() && top() <= mB.bottom();
    }
};

struct Ball {
    float x = 0;
    float y = 0;
    float width = 0;
    float height = 0;
    float directionX = 0.25f;
    float directionY = 0.75f;
    float speed = 1.0f;
    bool stuck = false;
    float stickOffset = 0; // relative to paddle center
    double stuckTimerMs = 0.0; // time the ball has been stuck (ms)

    float left() const { return x; }
    float right() const { return x + width - 0.1f; }
    float top() const { return y; }
    float bottom() const { return y + height - 0.1f; }

    void move(float scalar = 1.0f) {
        if (stuck) {
            return;
        }
        x += directionX * speed * scalar;
        y += directionY * speed * scalar;
    }
};

struct Laser {
    float x = 0;
    float y = 0;
    float speed = 4.0f;
};

class PowerUp {
public:
    enum class Type { Expand, Slow, Break, Sticky, Laser, Triple, ExtraLife, Portal };

    PowerUp(Type t, float px, float py, float size, float fall)
        : type(t), x(px), y(py), width(size), height(size), fallSpeed(fall) {
        switch (type) {
            case Type::Expand:
                r = 0; g = 60; b = 255;      // blue
                break;
            case Type::Slow:
                r = 255; g = 100; b = 0;
                break;
            case Type::Break:
                r = 255; g = 255; b = 0;
                break;
            case Type::Sticky:
                r = 0; g = 255; b = 120;
                break;
            case Type::Laser:
                r = 255; g = 0; b = 0;       // red, like the paddle's cannons
                break;
            case Type::Triple:
                r = 0; g = 255; b = 255;     // cyan
                break;
            case Type::ExtraLife:
                r = 255; g = 255; b = 255;   // white, checked with red: a candy cane
                break;
            case Type::Portal:
                r = 255; g = 0;  b = 255;
                break;
        }
    }

    void draw(PixelOverlayModel *m, float brightness = 1.0f) const {
        float scaled = std::clamp(brightness, 0.0f, 1.0f);
        int rr = std::clamp(static_cast<int>(r * scaled), 0, 255);
        int gg = std::clamp(static_cast<int>(g * scaled), 0, 255);
        int bb = std::clamp(static_cast<int>(b * scaled), 0, 255);
        int ix = static_cast<int>(std::round(x));
        int iy = static_cast<int>(std::round(y));
        const int red = std::clamp(static_cast<int>(255 * scaled), 0, 255);
        for (int xp = 0; xp < (int)width; xp++) {
            for (int yp = 0; yp < (int)height; yp++) {
                if (type == Type::ExtraLife && ((xp + yp) & 1)) {
                    m->setOverlayPixelValue(ix + xp, iy + yp, red, 0, 0);
                } else {
                    m->setOverlayPixelValue(ix + xp, iy + yp, rr, gg, bb);
                }
            }
        }
    }

    Type type;
    float x;
    float y;
    float width;
    float height;
    float fallSpeed;
    int r = 255;
    int g = 255;
    int b = 255;
};

class BreakoutEffect : public FPPArcadeGameEffect {
public:
    int userBrickWidth = 2;
    bool spacingEnabled = true;
    bool spaced = true;        // spacingEnabled, unless the row had to drop its gaps to fit
    bool rowGaps = false;      // a gap between rows, or rows stacked edge to edge
    int topSpace = 3;          // with stacked rows: LEDs above the top row for the ball
    int maxBricksPerRow = 15;
    int userPaddleWidth = 0;
        BreakoutEffect(PixelOverlayModel *m, int brickW, bool spacing, int maxBricks, int paddleW, float initialBallSpeed, int playfieldW,
                       bool rowGap = false, int spaceAbove = 3)
        : FPPArcadeGameEffect(m),
            userBrickWidth(brickW),
            spacingEnabled(spacing),
            rowGaps(rowGap),
            topSpace(std::max(0, spaceAbove)),
            maxBricksPerRow(maxBricks),
            userPaddleWidth(paddleW),
            configuredBallSpeed(initialBallSpeed)
    {
        userPlayfieldW = playfieldW;
        int w = m->getWidth();
        int h = m->getHeight();
        if (userPaddleWidth > 0) {
            paddle.width = userPaddleWidth;
        } else {
            paddle.width = w / 8;
        }
        paddle.x = (w - paddle.width) / 2;
        paddle.height = h / 64;
        if (paddle.height < 1) {
            paddle.height = 1;
        }
        paddle.y = h - 1 - paddle.height;
    basePaddleWidth = paddle.width;
    baseBallSpeed = std::max(1.0f, static_cast<float>(paddle.height));
    ballSpeedMultiplier = configuredBallSpeed;

        // Start new game with 3 lives
        lives = 3;

    // Seed PRNG so jitter is different each run
    std::srand(static_cast<unsigned int>(std::time(nullptr)));

    fieldX = 0.0f;
    fieldW = static_cast<float>(w);

    loadLevel(0);
    }
    ~BreakoutEffect() {
    }

    const std::string &name() const override {
        static std::string NAME = "Breakout";
        return NAME;
    }

    // Spawn a fresh ball centered on the paddle; optionally stuck until button press
    void spawnBallOnPaddle(bool stuck = true) {
        Ball ball;
        ball.width  = paddle.height;
        ball.height = paddle.height;
        ball.speed  = baseBallSpeed * ballSpeedMultiplier;
        ball.x = paddle.x + paddle.width / 2.0f - ball.width / 2.0f;
        ball.y = paddle.y - ball.height - 1.0f;
        ball.directionX = 0.3f;
        ball.directionY = -0.7f;
        vec2_norm(ball.directionX, ball.directionY);
        ball.stuck = stuck;
        ball.stuckTimerMs = 0.0;
        if (stuck) {
            float ballCenter = ball.x + ball.width / 2.0f;
            float paddleCenter = paddle.x + paddle.width / 2.0f;
            ball.stickOffset = ballCenter - paddleCenter;
            ball.y = paddle.y - ball.height;
        }
        balls.clear();
        balls.push_back(ball);
        setAllBallSpeeds();
    }
    void loadLevel(int levelIndex) {
        currentLevel = levelIndex;
        const LevelDefinition &level = bossOn() ? BOSS_LAYOUT : LEVEL_LAYOUTS[currentLevel % LEVEL_LAYOUTS.size()];

        blocks.clear();
        powerUps.clear();
        snowballs.clear();
        bossCells.clear();
        bossMeltMs = bossFlashMs = 0.0;
        lasers.clear(); 
        bricksAlive.clear();
        columnStarts.clear();
        rowStarts.clear();
        remainingDestructible = 0;

        paddle.width = basePaddleWidth;
        paddle.x = fieldX + (fieldW - paddle.width) / 2.0f;
        paddle.y = model->getHeight() - 1 - paddle.height;
        direction = 0;
        tapped = 0;
        paddleMoving = 0;

        // Reset any lingering portal state so a portal collected on the previous
        // level doesn't immediately trigger another level advance here.
        portalActive = false;
        portalTouched = false;
        portalTouchedTimerMs = 0.0;

    // Apply level-based scaling on top of the configured multiplier
    ballSpeedMultiplier = levelSpeed();
        slowTimerMs = expandTimerMs = breakTimerMs = stickyTimerMs = laserTimerMs = 0.0;
        powerBallActive = false;
        stickyActive = false;
        laserActive = false;

        brickRows = (int)level.rows.size();
        brickCols = brickRows ? (int)level.rows.front().size() : 0;
        columnStarts.resize(brickCols, 0.0f);
        rowStarts.resize(brickRows, 0.0f);
        bricksAlive.assign(brickRows, std::vector<bool>(brickCols, false));

        if (brickCols == 0 || brickRows == 0) {
            return;
        }

        float w = static_cast<float>(model->getWidth());
        float h = static_cast<float>(model->getHeight());

        // Max Bricks Per Row at 0 means "however many the level asks for".
        int maxBricks = maxBricksPerRow > 0 ? maxBricksPerRow : brickCols;
        brickCols = std::max(1, std::min(brickCols, maxBricks));

        // Brick Width at 0 auto-sizes so the row spans the panel, the way the
        // upstream plugin has always worked. A fixed width is still honoured -
        // it just no longer decides how much of the matrix gets used.
        int brickW;
        if (userBrickWidth > 0) {
            brickW = userBrickWidth;
        } else {
            const float gapAllowance = spacingEnabled ? (brickCols + 1) : 0;
            brickW = static_cast<int>(std::floor((w - gapAllowance) / brickCols));
            brickW = std::max(1, brickW);
        }
        brickWidth = brickW;

        float remainingWidth = w - brickWidth * brickCols;
        // Fix: No black pixel gap when spacing is disabled
        spaced = spacingEnabled;
        float horizontalGap = 0.0f;
        if (spaced) {
            horizontalGap = std::max(1.0f, std::floor(remainingWidth / (brickCols + 1)));
        }

        // A row wider than the field put its last columns past the edge, where
        // the ball can't reach them and the level can't be cleared (15 two-LED
        // bricks with gaps need 46 LEDs; the halves are 30). The gap on the
        // right may go, as it always has, but no brick: the gaps go first, then
        // the bricks narrow, then columns come off both ends.
        const int avail = (userPlayfieldW > 0 && userPlayfieldW <= (int)w) ? userPlayfieldW : (int)w;
        auto overflows = [&] { return brickCols * (brickWidth + horizontalGap) > avail; };
        int firstCol = 0;
        if (overflows() && spaced) {
            spaced = false;
            horizontalGap = 0.0f;
        }
        if (overflows()) {
            brickWidth = std::max(1, avail / brickCols);
        }
        if (overflows()) {
            firstCol = (brickCols - avail) / 2;
            brickCols = avail;
        }

        // Width the laid-out row actually occupies, including the outer gaps.
        // Flooring the gap leaves a remainder, which used to pile up on the right
        // and pushed the whole field off-centre; centring the span fixes that and
        // gives the ball a wall it can see.
        float span = brickCols * brickWidth + (spaced ? (brickCols + 1) * horizontalGap : 0.0f);
        if (span > w) {
            span = w;
        }
        fieldW = (userPlayfieldW > 0 && userPlayfieldW <= (int)w) ? (float)userPlayfieldW : span;
        fieldX = std::floor((w - fieldW) / 2.0f);

        // Calculate X positions for each column, inside the centred field
        float curX = fieldX + (spaced ? horizontalGap : 0.0f);
        for (int c = 0; c < brickCols; ++c) {
            columnStarts[c] = curX;
            curX += brickWidth + horizontalGap;
        }

        // Calculate Y positions for each row
        float computedHeight = std::max(1.0f, std::floor((h * 0.35f) / brickRows));
        brickHeight = static_cast<int>(computedHeight);
        if (rowGaps) {
            float playableHeight = static_cast<float>(paddle.y) - brickHeight;
            float remainingHeight = std::max(0.0f, playableHeight - brickRows * brickHeight);
            float verticalGap = std::max(1.0f, std::floor(remainingHeight / std::max(1, brickRows + 1)));
            float curY = verticalGap;
            for (int r = 0; r < brickRows; ++r) {
                rowStarts[r] = curY;
                curY += brickHeight + verticalGap;
            }
        } else {
            // Rows stacked edge to edge, as in Arkanoid, below an open strip
            // the ball can get into once it breaks through. Every level's
            // bricks are the same height - two LEDs on a 25-tall wall, more on
            // a taller one - as long as the field ends above the lower third,
            // which is the paddle's. (They used to come from the level's row
            // count: 3 LEDs on a four-row level, 1 on a nine-row one.)
            const int limit = std::max(1, (int)(paddle.y * 2 / 3) + 1);
            brickHeight = std::max(1, (int)std::lround(h * 2 / 25.0f));
            // The space above gives way first, down to 2 LEDs (still room for
            // the ball): on a 25-tall wall that fits seven rows two tall.
            while (brickHeight > 1 && std::min({topSpace, 2, limit}) + brickRows * brickHeight > limit) {
                --brickHeight;
            }
            const int lowest = std::max(0, limit - brickRows * brickHeight);
            const float top = (float)std::min(topSpace, lowest);
            for (int r = 0; r < brickRows; ++r) {
                rowStarts[r] = top + r * brickHeight;
            }
        }

        // Build blocks based on the level definition
        for (int row = 0; row < brickRows; ++row) {
            const std::string &line = level.rows[row];
            for (int col = 0; col < brickCols && firstCol + col < (int)line.size(); ++col) {
                char ch = line[firstCol + col];
                auto tmplIt = BRICK_TYPES.find(ch);
                if (tmplIt == BRICK_TYPES.end()) {
                    continue;
                }

                const BrickTemplate &tmpl = tmplIt->second;
                if (tmpl.hitPoints <= 0) {
                    continue;
                }

                Block b;
                b.x = columnStarts[col];
                b.y = rowStarts[row];
                b.width = brickWidth;
                b.height = brickHeight;
                // Extract base RGB and apply alternating dimming if spacing is disabled
                int baseR = (tmpl.color >> 16) & 0xFF;
                int baseG = (tmpl.color >> 8) & 0xFF;
                int baseB = tmpl.color & 0xFF;

                float brightnessFactor = 1.0f;
                if (!spaced && (col % 2 == 1)) {
                    brightnessFactor = 0.5f;
                }

                b.r = std::clamp(static_cast<int>(baseR * brightnessFactor), 0, 255);
                b.g = std::clamp(static_cast<int>(baseG * brightnessFactor), 0, 255);
                b.b = std::clamp(static_cast<int>(baseB * brightnessFactor), 0, 255);
                b.row = row;
                b.col = col;
                b.hitPoints = tmpl.hitPoints;
                b.maxHitPoints = tmpl.hitPoints;
                b.indestructible = tmpl.indestructible;

                blocks.push_back(b);
                bricksAlive[row][col] = true;

                if (!b.indestructible) {
                    ++remainingDestructible;
                }
            }
        }

        if (bossOn()) {
            setupBoss();
        }

        // Start level with ball staged on the paddle
        spawnBallOnPaddle(/*stuck=*/true);

        showingLevelIntro = true;
        // Each level opens with its jingle, the last one with its own.
        stopSounds();
        playLevelStartSound();
        levelIntroTimerMs = 1500.0;
        levelIntroText = bossOn() ? "FINAL BOSS" : "LEVEL " + std::to_string(currentLevel + 1);
        GameOn = true;
        WaitingUntilOutput = false;
        resetFrameTimer();

        LogInfo(VB_PLUGIN, "[Breakout] Level %d loaded: destructible=%d, totalBlocks=%zu",
                currentLevel + 1, remainingDestructible, blocks.size());
    }


    void moveBalls(float frameScalar) {
        auto ballIt = balls.begin();
        while (ballIt != balls.end()) {
            Ball &ball = *ballIt;
            if (ball.stuck) {
                float paddleCenter = paddle.x + paddle.width / 2.0f;
                float newCenter = paddleCenter + ball.stickOffset;
                ball.x = newCenter - ball.width / 2.0f;
                ball.y = paddle.y - ball.height;
                ++ballIt;
                continue;
            }
            // Move in steps of at most half an LED, checking for bricks after
            // each. In one jump a fast ball (or any ball on a late frame, up to
            // five frames' worth) could land past a brick's corner or past the
            // seam between two bricks, and slip through the wall.
            const float dist = ball.speed * frameScalar;
            const int steps = std::clamp((int)std::ceil(dist / 0.5f), 1, 40);
            for (int s = 0; s < steps && ball.y < model->getHeight(); ++s) {
                ball.move(frameScalar / steps);
                collideBall(ball);
                collideBoss(ball);
            }

            if (ball.y >= model->getHeight()) {
                ballIt = balls.erase(ballIt);
                continue;
            }

            ++ballIt;
        }
    }

    // The top and side walls.
    void bounceOffWalls(Ball &ball) {
        if (ball.y < 0) {
            ball.directionY = std::fabs(ball.directionY);
            ball.y = 0;
        }
        if (ball.x < fieldX) {
            ball.directionX = std::fabs(ball.directionX);
            ball.x = fieldX;
        }
        if (ball.x >= fieldRight()) {
            ball.directionX = -std::fabs(ball.directionX);
            ball.x = fieldRight() - 1;
        }
    }

    // Walls, bricks and the seams between bricks, after the ball has moved.
    void collideBall(Ball &ball) {
        // Use tighter collision when spacing is disabled so ball can pass cleanly
        float gapPadding = spaced ? 1.0f : 0.0f;
        {
            bounceOffWalls(ball);

            bool brickHit = false;
            auto it = blocks.begin();
            while (it != blocks.end()) {
                float bLeft = it->left() - gapPadding;
                float bRight = it->right() + gapPadding;
                float bTop = it->top() - gapPadding;
                float bBottom = it->bottom() + gapPadding;

                    // Tight hit rect: if spacing disabled we don't expand the brick area
                    float adjLeft = bLeft;
                    float adjRight = bRight;
                    float adjTop = bTop;
                    float adjBottom = bBottom;

                    bool overlaps = (ball.right() >= adjLeft && ball.left() <= adjRight &&
                                   ball.bottom() >= adjTop && ball.top() <= adjBottom);
                    if (!overlaps) {
                        ++it;
                        continue;
                    }
                    if (!powerBallActive || it->indestructible) {
                    float overlapLeft = ball.right() - bLeft;
                    float overlapRight = bRight - ball.left();
                    float overlapTop = ball.bottom() - bTop;
                    float overlapBottom = bBottom - ball.top();

                    float minHoriz = std::min(overlapLeft, overlapRight);
                    float minVert = std::min(overlapTop, overlapBottom);
                    // A sideways bounce that would put the ball outside the
                    // field (in the gap between a wall and the first bricks)
                    // bounces it up or down instead; pushing it sideways is
                    // what showed it an LED off the edge for a frame.
                    const float sideX = overlapLeft < overlapRight ? bLeft - ball.width : bRight;
                    const bool sideFits = sideX >= fieldX && sideX + ball.width <= fieldRight();
                    if (minHoriz < minVert && sideFits) {
                        if (overlapLeft < overlapRight) {
                            ball.directionX = -std::fabs(ball.directionX);
                            ball.x = bLeft - ball.width;
                        } else {
                            ball.directionX = std::fabs(ball.directionX);
                            ball.x = bRight;
                        }
                    } else {
                        if (overlapTop < overlapBottom) {
                            ball.directionY = -std::fabs(ball.directionY);
                            ball.y = bTop - ball.height;
                        } else {
                            ball.directionY = std::fabs(ball.directionY);
                            ball.y = bBottom;
                        }
                    }
                }

                        // --- Anti-stuck jitter: apply a small random perturbation when
                        // bouncing off indestructible bricks, when we've detected repeated
                        // identical bounces, or periodically every few seconds.
                        bool shouldPerturb = false;
                        if (it->indestructible) shouldPerturb = true;
                        if (bounceRandomNextCollision) shouldPerturb = true;
                        // detect repeats: compare resulting direction to last recorded
                        float curDX = ball.directionX;
                        float curDY = ball.directionY;
                        if (std::fabs(curDX - lastBounceDirX) < 0.01f && std::fabs(curDY - lastBounceDirY) < 0.01f
                            && (totalElapsedMs - lastBounceTimeMs) < 2000.0) {
                            ++repeatBounceCount;
                            if (repeatBounceCount >= 3) shouldPerturb = true;
                        } else {
                            repeatBounceCount = 0;
                        }

                        if (shouldPerturb) {
                            // small random jitter to X direction in range [-0.15, 0.15]
                            float jitter = 0.15f * ((static_cast<float>(std::rand()) / RAND_MAX) * 2.0f - 1.0f);
                            ball.directionX += jitter;
                            // Keep the general vertical sign but renormalize
                            if (ball.directionY > 0) ball.directionY = std::fabs(ball.directionY);
                            else ball.directionY = -std::fabs(ball.directionY);
                            vec2_norm(ball.directionX, ball.directionY);
                            // consume the one-shot periodic flag and reset repeat detector
                            bounceRandomNextCollision = false;
                            lastBounceTimeMs = totalElapsedMs;
                            lastBounceDirX = ball.directionX;
                            lastBounceDirY = ball.directionY;
                            repeatBounceCount = 0;
                        } else {
                            // record the last bounce direction/time for repeat detection
                            lastBounceTimeMs = totalElapsedMs;
                            lastBounceDirX = ball.directionX;
                            lastBounceDirY = ball.directionY;
                        }

                bool destroyed = false;
                if (!it->indestructible) {
                    if (powerBallActive) {
                        destroyed = true;
                    } else {
                        if (it->hitPoints > 1) {
                            it->hitPoints--;
                        } else {
                            destroyed = true;
                        }
                    }
                }
                brickSound(*it, destroyed);

                if (destroyed) {
                    if (remainingDestructible > 0) --remainingDestructible;
                    ++bricksBroken;
                    maybeSpawnPowerUp(*it);
                    markBrickGone(it->row, it->col);
                    it = blocks.erase(it);
                    LogDebug(VB_PLUGIN, "[Breakout] destroyed by ball, remainingDestructible=%d", remainingDestructible);
                    } else {
                        ++it;
                        continue;
                    }
                brickHit = true;
                break;
            }

            if (!brickHit) {
                handleGapCollision(ball);
            }
            bounceOffWalls(ball);   // nothing above may leave it outside the field
        }
    }

    void handleGapCollision(Ball &ball) {
        if (brickRows == 0 || brickCols <= 1) return;

        // If the ball overlaps the y-band of any brick row and its center is
        // inside the seam between two *alive* bricks, reflect vertically to block passage.
        const float bxCenter = ball.x + ball.width * 0.5f;

        for (int row = 0; row < brickRows; ++row) {
            float topY = rowStarts[row];
            float bottomY = topY + brickHeight;
            if (ball.bottom() < topY || ball.top() > bottomY) continue;

            for (int col = 0; col < brickCols - 1; ++col) {
                if (!(bricksAlive[row][col] && bricksAlive[row][col + 1])) continue;

                // Seam between adjacent bricks in this row
                float gapStart = columnStarts[col] + brickWidth;
                float gapEnd   = columnStarts[col + 1];

                // Treat the seam as CLOSED by giving it a small thickness.
                // This keeps the ball from entering visually dotted rows.
                    // Use a smaller gap closure when spacing is disabled
                    float gapClosureSize = spaced ? 0.5f : 0.2f;
                    float closedStart = gapStart - gapClosureSize;
                    float closedEnd   = gapEnd   + gapClosureSize;

                if (bxCenter >= closedStart && bxCenter <= closedEnd) {
                    // Bounce off the “seam” like it were a solid band
                    if (ball.directionY > 0) {
                        ball.directionY = -std::fabs(ball.directionY);
                        ball.y = topY - ball.height;
                    } else {
                        ball.directionY =  std::fabs(ball.directionY);
                        ball.y = bottomY;
                    }
                    return;
                }
            }
        }
    }

    void markBrickGone(int row, int col) {
        if (row >= 0 && row < (int)bricksAlive.size() &&
            col >= 0 && col < (int)bricksAlive[row].size()) {
            bricksAlive[row][col] = false;
        }
    }

    // Helper: dump any remaining destructible bricks with coords/HP
    void dumpRemainingBricks() const {
        for (const auto& b : blocks) {
            if (!b.indestructible) {
                LogInfo(VB_PLUGIN, "[Breakout] remaining brick row=%d col=%d x=%.1f y=%.1f hp=%d",
                        b.row, b.col, b.x, b.y, b.hitPoints);
            }
        }
    }

    int32_t handleLevelClear() {
        currentLevel++;
        if (currentLevel < levelCount()) {
            LogInfo(VB_PLUGIN, "[Breakout] Advancing to level %d", currentLevel + 1);
            lives = std::min(MAX_LIVES, lives + 2);   // two extra lives for every level cleared
            loadLevel(currentLevel);
            CopyToModel();
            return 50;
        }

        GameOn = false;
        showingLevelIntro = false;
        stopSounds();
        sound("WonGame");
        if (winCredits) {
            // The show lasts as long as the music (30 s with no sound).
            const int music = ArcadeSound::lengthMs("breakout", "WonGame");
            const double len = music > 0 ? std::clamp((double)music, 15000.0, 180000.0) : 30000.0;
            creditsCanvas.resize(model->getWidth(), model->getHeight());
            credits.start(model->getWidth(), model->getHeight(), bricksBroken, playMs, thanksLines, creditLines, len);
            creditsSkip.store(false);
            creditsOn.store(true);
            resetFrameTimer();
            return 50;
        }
        int scl = fitTextScale({"YOU", "WIN"}, std::max(1, (int)paddle.height));
        CopyToModel(0.2f, false);
        outputString("YOU", centeredTextX("YOU", scl),
                    (model->getHeight()/2 - (6 * scl)) / scl, 255, 255, 255, scl);
        outputString("WIN", centeredTextX("WIN", scl),
                    (model->getHeight()/2) / scl, 255, 255, 255, scl);
        model->flushOverlayBuffer();
        return 2000;
    }

    // ---- The snowman (see SNOWMAN) ----------------------------------------
    int levelCount() const { return (int)LEVEL_LAYOUTS.size() + (bossHits > 0 ? 1 : 0); }
    bool bossOn() const { return bossHits > 0 && currentLevel == (int)LEVEL_LAYOUTS.size(); }
    float bossDamage() const { return bossHits > 0 ? 1.0f - (float)bossHp / bossHits : 0.0f; }
    // A sound if there's a file for it, else another (an older name, or one
    // Breakout has).
    void soundOr(const char *name, const char *fallback) {
        sound(ArcadeSound::lengthMs("breakout", name) > 0 ? name : fallback);
    }

    void setupBoss() {
        bossScale = std::max(1, (int)paddle.height);
        bossX = std::floor(fieldX + (fieldW - SNOWMAN_W * bossScale) / 2.0f);
        bossY = 0.0f;   // the hat against the top, so the ball can't skim above him
        bossCells.clear();
        for (int r = 0; r < SNOWMAN_H; ++r) {
            // Solid across each row of him (the coal too), and the arms.
            const std::string row = SNOWMAN[r];
            const size_t a = row.find_first_of("HRWN"), b = row.find_last_of("HRWN");
            for (int c = 0; c < SNOWMAN_W; ++c) {
                const bool body = a != std::string::npos && c >= (int)a && c <= (int)b;
                if (body || row[c] == 'S') {
                    bossCells.push_back({bossX + c * bossScale, bossY + r * bossScale});
                }
            }
        }
        bossHp = bossHits;
        bossFlashMs = bossMeltMs = 0.0;
        bossThrowMs = BOSS_FIRST_THROW_MS;
        bossHand = 0;
        snowballs.clear();
    }

    // The ball against him: it bounces off whichever side of the LED it hit.
    void collideBoss(Ball &ball) {
        if (!bossOn() || bossMeltMs > 0.0) {
            return;
        }
        const float sc = (float)bossScale;
        for (const auto &cell : bossCells) {
            const float cl = cell.first, ct = cell.second, cr = cl + sc - 0.1f, cb = ct + sc - 0.1f;
            if (ball.right() < cl || ball.left() > cr || ball.bottom() < ct || ball.top() > cb) {
                continue;
            }
            const float oL = ball.right() - cl, oR = cr - ball.left(), oT = ball.bottom() - ct, oB = cb - ball.top();
            if (std::min(oL, oR) < std::min(oT, oB)) {
                ball.directionX = oL < oR ? -std::fabs(ball.directionX) : std::fabs(ball.directionX);
                ball.x = oL < oR ? cl - ball.width : cl + sc;
            } else {
                ball.directionY = oT < oB ? -std::fabs(ball.directionY) : std::fabs(ball.directionY);
                ball.y = oT < oB ? ct - ball.height : ct + sc;
            }
            // Never straight back the way it came: from the paddle's middle
            // the ball goes straight up, and it would bounce between his face
            // and a paddle that never moved. A little randomness, and an angle.
            ball.directionX += 0.4f * ((float)std::rand() / RAND_MAX - 0.5f);
            if (std::fabs(ball.directionX) < 0.3f) {
                ball.directionX = ball.directionX < 0.0f ? -0.3f : 0.3f;
            }
            vec2_norm(ball.directionX, ball.directionY);
            bounceOffWalls(ball);
            bossHit();
            return;
        }
    }

    // A hit counts once a flash is over, so one bounce is one hit.
    void bossHit() {
        if (bossFlashMs > 0.0 || bossHp <= 0) {
            return;
        }
        --bossHp;
        ++bricksBroken;   // he counts, for the credits
        bossFlashMs = 250.0;
        if (bossHp > 0) {
            soundOr("HitEnemy", "HitNoBreak");   // the enemy-hit sound, once called HitNoBreak
            return;
        }
        // Beaten: he melts away, then the credits. The ball goes in
        // updateBoss() - this runs while the balls are being moved.
        stopSounds();
        soundOr("BossDefeated", "BreakRegularBrick");
        bossMeltMs = BOSS_MELT_MS;
    }

    void throwSnowball() {
        const int *hand = SNOWMAN_HANDS[bossHand];
        bossHand ^= 1;
        const float hx = bossX + hand[0] * bossScale, hy = bossY + hand[1] * bossScale;
        // At the paddle, give or take, quicker and more often as he weakens.
        const float tx = paddle.x + paddle.width / 2.0f + (float)(std::rand() % 9 - 4);
        const float vy = BOSS_SNOWBALL_SPEED * bossScale * (1.0f + 0.4f * bossDamage());
        const float t = std::max(0.3f, (paddle.y - hy) / vy);
        snowballs.push_back({hx, hy, (tx - hx) / t, vy});
        soundOr("BossThrow", "FireLaser");
        bossThrowMs = 2800.0 - 1400.0 * bossDamage();
    }

    bool bossThrowing() const { return bossMeltMs <= 0.0 && !balls.empty() && !anyBallStuck() && restartSoundMs <= 0.0; }

    // Returns true once he's melted away.
    bool updateBoss(double elapsedMs) {
        bossFlashMs = std::max(0.0, bossFlashMs - elapsedMs);
        if (bossMeltMs > 0.0) {
            balls.clear();
            snowballs.clear();
            bossMeltMs -= elapsedMs;
            return bossMeltMs <= 0.0;
        }
        // Snowballs fall; one on the paddle costs a life, as a lost ball does
        // (update() takes it when it finds no ball).
        const float dt = (float)(elapsedMs / 1000.0), sz = (float)bossScale;
        for (auto it = snowballs.begin(); it != snowballs.end();) {
            it->x += it->vx * dt;
            it->y += it->vy * dt;
            if (it->y + sz > paddle.y && it->y < paddle.y + paddle.height &&
                it->x + sz > paddle.x && it->x < paddle.x + paddle.width) {
                snowballs.clear();
                balls.clear();
                return false;
            }
            it = it->y >= model->getHeight() ? snowballs.erase(it) : std::next(it);
        }
        // He throws only while the ball is in play, not at a serve.
        if (bossThrowing()) {
            bossThrowMs -= elapsedMs;
            if (bossThrowMs <= 0.0) {
                throwSnowball();
            }
        }
        return false;
    }

    void drawBoss(float scaled) {
        const int sc = bossScale;
        auto put = [&](float x, float y, int r, int g, int b, float k) {
            k *= scaled;
            for (int dy = 0; dy < sc; ++dy) {
                for (int dx = 0; dx < sc; ++dx) {
                    model->setOverlayPixelValue((int)x + dx, (int)y + dy, std::clamp((int)(r * k), 0, 255),
                                                std::clamp((int)(g * k), 0, 255), std::clamp((int)(b * k), 0, 255));
                }
            }
        };
        // Melting: he sinks into his base, fading, as the puddle spreads.
        const float melt = bossMeltMs > 0.0 ? 1.0f - (float)(bossMeltMs / BOSS_MELT_MS) : 0.0f;
        const int sink = (int)(melt * SNOWMAN_H);
        const float fade = 1.0f - 0.6f * melt;
        const bool flash = bossFlashMs > 0.0 && bossMeltMs <= 0.0;
        const bool windUp = bossThrowing() && bossThrowMs < 700.0;   // a snowball in hand: one's coming
        for (int r = 0; r + sink < SNOWMAN_H; ++r) {
            for (int c = 0; c < SNOWMAN_W; ++c) {
                const char ch = SNOWMAN[r][c];
                const float x = bossX + c * sc, y = bossY + (r + sink) * sc;
                switch (ch) {
                    case 'H': put(x, y, 55, 55, 70, fade); break;
                    case 'R': put(x, y, 220, 20, 20, fade); break;
                    case 'N': put(x, y, 255, 120, 0, fade); break;
                    case 'S': put(x, y, 120, 70, 20, fade); break;
                    case 'W': flash ? put(x, y, 255, 90, 90, 1.0f) : put(x, y, 200, 215, 240, fade); break;
                    case 'B':
                        if (windUp && c == SNOWMAN_HANDS[bossHand][0] && r == SNOWMAN_HANDS[bossHand][1]) {
                            put(x, y, SNOWBALL.r, SNOWBALL.g, SNOWBALL.b, 1.0f);
                        }
                        break;
                    default: break;
                }
            }
        }
        if (melt > 0.0f) {
            const int half = 3 + (int)(melt * 7);
            const float py = bossY + (SNOWMAN_H - 1) * sc, mid = bossX + SNOWMAN_W * sc / 2.0f;
            for (int i = -half; i <= half; ++i) {
                put(mid + i * sc, py, 170, 190, 230, fade);
            }
            for (int i = 0; i < 3; ++i) {   // sparkles
                put(bossX + std::rand() % (SNOWMAN_W * sc), bossY + std::rand() % (SNOWMAN_H * sc), 255, 255, 255, 1.0f - melt);
            }
        }
        for (const auto &sb : snowballs) {
            put(sb.x, sb.y, SNOWBALL.r, SNOWBALL.g, SNOWBALL.b, 1.0f);
        }
        // His health along the bottom row, under the paddle.
        const int barW = std::min(bossHits, std::max(1, (int)fieldW - 4));
        const int full = (int)std::ceil(barW * (float)bossHp / bossHits);
        const float x0 = std::floor(fieldX + (fieldW - barW) / 2.0f);
        for (int i = 0; i < barW; ++i) {
            const bool on = i < full;
            model->setOverlayPixelValue((int)x0 + i, model->getHeight() - 1, on ? (int)(220 * scaled) : (int)(35 * scaled), on ? (int)(30 * scaled) : 0, 0);
        }
    }

    // Capsules as in Arkanoid: one falling at a time, none while more than
    // one ball is in play, and never the power the paddle already has.
    void maybeSpawnPowerUp(const Block &from) {
        if (!powerUps.empty() || balls.size() > 1) {
            return;
        }
        PowerUp::Type selected;
        if (!pickPowerUp(selected)) {
            return;
        }
        float size = std::max(2.0f, paddle.height * 1.5f);
        float px = from.x + (from.width / 2.0f) - (size / 2.0f);
        float py = from.y + from.height; // start just below the brick
        float fall = std::max(0.25f, static_cast<float>(model->getHeight()) / 160.0f);
        powerUps.emplace_back(selected, px, py, size, fall);
    }

    bool pickPowerUp(PowerUp::Type &type) {
        struct Entry { PowerUp::Type type; int weight; };
        static const std::array<Entry, 8> table = {{
            {PowerUp::Type::Triple,    12},
            {PowerUp::Type::Expand,    10},
            {PowerUp::Type::Slow,       7},
            {PowerUp::Type::Sticky,     6},
            {PowerUp::Type::Laser,      5},
            {PowerUp::Type::Break,      4},
            {PowerUp::Type::ExtraLife,  2},
            {PowerUp::Type::Portal,     2}
        }};
        if ((std::rand() % 100) >= capsuleChance) {
            return false;
        }
        auto have = [this](PowerUp::Type t) {
            switch (t) {
                case PowerUp::Type::Expand: return expandTimerMs > 0.0;
                case PowerUp::Type::Slow:   return slowTimerMs > 0.0;
                case PowerUp::Type::Break:  return powerBallActive;
                case PowerUp::Type::Sticky: return stickyActive;
                case PowerUp::Type::Laser:  return laserActive;
                default:                    return false;
            }
        };
        int totalWeight = 0;
        for (const auto &entry : table) totalWeight += have(entry.type) ? 0 : entry.weight;
        if (totalWeight <= 0) {
            return false;
        }
        int roll = std::rand() % totalWeight;
        int accum = 0;
        for (const auto &entry : table) {
            if (have(entry.type)) continue;
            accum += entry.weight;
            if (roll < accum) {
                type = entry.type;
                return true;
            }
        }
        return false;
    }

    // Draws the field and pushes it to the wall - unless flush is false, for
    // a screen that puts text over it and pushes once that's on. (Pushing the
    // field and then again with the text let a frame without the text reach
    // the wall now and then: LEVEL 1 blinked.)
    void CopyToModel(float brightness = 1.0f, bool flush = true) {
        float scaled = std::clamp(brightness, 0.0f, 1.0f);
        model->clearOverlayBuffer();
        // The shine crosses the field every 3.5 s, then waits off the right.
        const float glintX = fieldX - 8.0f + (float)std::fmod(totalElapsedMs, 3500.0) / 3500.0f * (fieldW + 40.0f);
        for (auto &b : blocks) {
            b.draw(model, scaled, glintX);
        }
        if (bossOn()) {
            drawBoss(scaled);
        }
        paddle.draw(model, scaled);
        if (laserActive) {
            // Red cannons at both ends while the laser is armed, blinking in
            // its last two seconds, so it's clear that A or B will fire.
            const bool off = laserTimerMs < 2000.0 && std::fmod(laserTimerMs, 300.0) < 150.0;
            if (!off) {
                const int red = std::clamp(static_cast<int>(255 * scaled), 0, 255);
                for (int y = 0; y < std::max(1, (int)paddle.height); ++y) {
                    model->setOverlayPixelValue((int)paddle.x, (int)paddle.y + y, red, 0, 0);
                    model->setOverlayPixelValue((int)(paddle.x + paddle.width - 1), (int)paddle.y + y, red, 0, 0);
                }
            }
        }
        int ballColor = std::clamp(static_cast<int>(255 * scaled), 0, 255);
        for (auto &ball : balls) {
            int ix = static_cast<int>(std::round(ball.x));
            int iy = static_cast<int>(std::round(ball.y));
            int bw = std::max(1, static_cast<int>(std::round(ball.width)));
            int bh = std::max(1, static_cast<int>(std::round(ball.height)));
            for (int xp = 0; xp < bw; xp++) {
                for (int yp = 0; yp < bh; yp++) {
                    model->setOverlayPixelValue(ix + xp, iy + yp, ballColor, ballColor, ballColor);
                }
            }
        }
        for (auto &p : powerUps) {
            p.draw(model, scaled);
        }
        // Draw laser beams - ensure they're visible even on small matrices
        int laserColor = std::clamp(static_cast<int>(255 * scaled), 0, 255);
        for (auto &l : lasers) {
            int ix = static_cast<int>(std::round(l.x));
            int tip = static_cast<int>(std::round(l.y));
            
            // Always show at least 2 pixels of beam length
            int minBeamLength = 2;
            int beamLength = std::max(minBeamLength, model->getHeight() / 16); // Scale with matrix height
            
            int start = std::clamp(tip - beamLength, 0, model->getHeight() - 1);
            int end = std::clamp(tip + 1, 0, model->getHeight() - 1);
            
            // Make beam width adapt to matrix size (min 1px, max 3px wide)
            int beamWidth = std::clamp((int)fieldW / 32, 1, 3);
            for (int x = ix - (beamWidth/2); x <= ix + (beamWidth/2); x++) {
                if (x >= 0 && x < model->getWidth()) {
                    for (int y = end; y >= start; --y) {
                        model->setOverlayPixelValue(x, y, laserColor, 0, 0);
                    }
                }
            }
        }

        // --- Life indicator: top-left of the PLAYFIELD, one pixel per life ---
        // Anchored to fieldX, not the panel, so it sits with the bricks instead
        // of floating in the dead margin beside them.
        for (int i = 0; i < lives; ++i) {
            model->setOverlayPixelValue((int)fieldX + i, 0, 255, 255, 255);
        }

        // Draw the portal if open/active/touched: three pulsing vertical pixels at bottom-right
        if (portalActive || portalTouched) {
            int x = std::max(0, (int)fieldRight() - 1);
            int h = model->getHeight();
            float pulse = 0.5f + 0.5f * std::sin(portalPulsePhase);
            int pr = static_cast<int>(255 * pulse);
            int pg = static_cast<int>(20  * pulse);
            int pb = static_cast<int>(147 * pulse);
            for (int i = 0; i < 3; ++i) {
                int y = std::max(0, h - 1 - i);
                model->setOverlayPixelValue(x, y, pr, pg, pb);
            }
        }

#if BREAKOUT_DEBUG_HUD
        // Bottom-left tiny HUD showing remaining destructible bricks (scaled to glyph grid)
        int scl = std::max(1, (int)paddle.height);
        int gridH = model->getHeight() / scl;
        int hudY = std::max(0, gridH - 6);
        outputString(std::to_string(std::max(0, remainingDestructible)), 0, hudY, 255, 255, 255, scl);
#endif

        if (flush) {
            model->flushOverlayBuffer();
        }
    }

    void updatePowerUps(float frameScalar) {
        auto it = powerUps.begin();
        while (it != powerUps.end()) {
            it->y += it->fallSpeed * frameScalar;
            if (it->y >= model->getHeight()) {
                it = powerUps.erase(it);
                continue;
            }
            bool caught = (it->y + it->height) >= paddle.y &&
                          (it->x + it->width) >= paddle.x &&
                          it->x <= (paddle.x + paddle.width);
            if (caught) {
                applyPowerUp(it->type);
                it = powerUps.erase(it);
            } else {
                ++it;
            }
        }
    }

    // Sounds are played by name from the Breakout sound folder; see
    // ArcadeSound.h. A name with no file there is simply silent. They go to
    // this model's controller speakers, so each player hears their own game.
    void sound(const char *name) { ArcadeSound::play("breakout", name, 1.0f, model->getName()); }

    // Each level speeds the ball (and the paddle) up 10%, up to Top Speed.
    float levelFactor() const { return std::min(1.0f + 0.1f * currentLevel, topSpeed); }
    float levelSpeed() const { return configuredBallSpeed * levelFactor(); }

    void setCapsuleChance(int pct) { capsuleChance = pct; }
    void setBossHits(int n) { bossHits = n; }
    void setExtras(float top, float paddle, bool credits, const std::string &lines, const std::string &thanks) {
        topSpeed = std::max(1.0f, top);
        paddleSpeed = paddle;
        winCredits = credits;
        creditLines = splitLines(lines);
        thanksLines = splitLines(thanks);
        ballSpeedMultiplier = levelSpeed();
        setAllBallSpeeds();
    }
    // "A|B|C" from the settings, trimmed, blanks dropped.
    static std::vector<std::string> splitLines(const std::string &s) {
        std::vector<std::string> out;
        size_t i = 0;
        while (i <= s.size()) {
            const size_t j = std::min(s.find('|', i), s.size());
            std::string l = s.substr(i, j - i);
            l.erase(0, l.find_first_not_of(' '));
            l.erase(l.find_last_not_of(' ') + 1);
            if (!l.empty()) {
                out.push_back(l);
            }
            i = j + 1;
        }
        return out;
    }
    void playLevelStartSound() {
        restartSoundMs = 0.0;
        const char *name = currentLevel + 1 >= levelCount() ? "LastLevel" : "StartLevel";
        sound(name);
        // The ball doesn't launch by itself until the jingle is over.
        launchHoldMs = ArcadeSound::lengthMs("breakout", name);
    }
    void stopSounds() { ArcadeSound::stopAll("breakout", model->getName()); }

    // A brick that took a hit: it breaks (tough ones with their own sound) or
    // it holds.
    // Silver and gold ring when hit, and flash; a silver brick breaking
    // sounds like any other brick breaking. (HitMetalBrick was called
    // BreakMetalicBrick; a player with the old file still hears it.)
    void brickSound(Block &b, bool destroyed) {
        if (destroyed) {
            sound("BreakRegularBrick");
        } else {
            soundOr("HitMetalBrick", "BreakMetalicBrick");
            b.shineMs = 150.0;
        }
    }

    void applyPowerUp(PowerUp::Type type) {
        constexpr int durationMs = 8000;
        // As in Arkanoid, any capsule ends the paddle's power - sticky (letting
        // go of a held ball), expand or laser - so it has one at a time. Slow
        // and the power ball run on.
        if (stickyActive) {
            releaseStuckBalls();
        }
        if (expandTimerMs > 0.0) {
            paddle.width = basePaddleWidth;
            expandTimerMs = 0.0;
            enforcePaddleBounds();
        }
        laserActive = false;
        laserTimerMs = 0.0;
        switch (type) {
            case PowerUp::Type::Expand:    sound("GrowPaddle"); break;
            case PowerUp::Type::ExtraLife: sound("ExtraLife"); break;
            case PowerUp::Type::Break:     sound("Shrill"); break;    // the power ball
            default:                       sound("Coin"); break;
        }
        switch (type) {
            case PowerUp::Type::Expand:
                paddle.width = std::min<float>(fieldW * 0.8f,
                                               paddle.width + basePaddleWidth * 0.5f);
                expandTimerMs = durationMs;
                enforcePaddleBounds();
                break;
            case PowerUp::Type::Slow:
                ballSpeedMultiplier = levelSpeed() * 0.6f;
                setAllBallSpeeds();
                slowTimerMs = durationMs;
                break;
            case PowerUp::Type::Break:
                powerBallActive = true;
                breakTimerMs = durationMs;
                break;
            case PowerUp::Type::Sticky:
                stickyActive = true;
                stickyTimerMs = durationMs;
                break;
            case PowerUp::Type::Laser:
                laserActive = true;
                laserTimerMs = durationMs;
                break;
            case PowerUp::Type::Triple:
                spawnTripleBalls();
                break;
            case PowerUp::Type::ExtraLife:
                if (lives < MAX_LIVES) {
                    ++lives;
                }
                break;
            case PowerUp::Type::Portal:
                // Open at once: the paddle goes through the moment it reaches
                // the right edge. (It used to open after 1.5 s, so an early
                // arrival waited - and a ball lost meanwhile cost a life.)
                portalActive = true;
                break;
        }
    }

    void enforcePaddleBounds() {
        if (paddle.x < fieldX) {
            paddle.x = fieldX;
        }
        if ((paddle.x + paddle.width) > fieldRight()) {
            paddle.x = fieldRight() - paddle.width;
        }
    }

    void updatePowerUpTimers(double elapsedMs) {
        if (slowTimerMs > 0.0) {
            slowTimerMs -= elapsedMs;
            if (slowTimerMs <= 0.0) {
                ballSpeedMultiplier = levelSpeed();
                setAllBallSpeeds();
                slowTimerMs = 0.0;
            }
        }
        if (expandTimerMs > 0.0) {
            expandTimerMs -= elapsedMs;
            if (expandTimerMs <= 0.0) {
                paddle.width = basePaddleWidth;
                enforcePaddleBounds();
                expandTimerMs = 0.0;
            }
        }
        if (breakTimerMs > 0.0) {
            breakTimerMs -= elapsedMs;
            if (breakTimerMs <= 0.0) {
                powerBallActive = false;
                breakTimerMs = 0.0;
            }
        }
        if (stickyTimerMs > 0.0) {
            stickyTimerMs -= elapsedMs;
            if (stickyTimerMs <= 0.0) {
                releaseStuckBalls();
                stickyTimerMs = 0.0;
            }
        }
        if (laserTimerMs > 0.0) {
            laserTimerMs -= elapsedMs;
            if (laserTimerMs <= 0.0) {
                laserActive = false;
                laserTimerMs = 0.0;
            }
        }
    }

    void setAllBallSpeeds() {
        for (auto &ball : balls) {
            ball.speed = baseBallSpeed * ballSpeedMultiplier;
        }
    }

    // Which way a ball leaves the paddle: by where it sits on it, as off the
    // paddle in play, but never straight up - from the middle (a serve) it
    // goes off at a slight angle, either way, as Arkanoid's does.
    float launchDirX(const Ball &ball) const {
        float t = paddle.width > 0.0f ? ball.stickOffset / (paddle.width * 0.5f) : 0.0f;
        t = std::clamp(t, -1.0f, 1.0f);
        if (std::fabs(t) < 0.3f) {
            // Within half an LED of the middle it's a serve: pick a side.
            const float o = ball.stickOffset;
            t = o >= 0.5f ? 0.3f : o <= -0.5f ? -0.3f : (std::rand() & 1 ? 0.3f : -0.3f);
        }
        return t;
    }

    void releaseStuckBalls(bool keepEffect = false) {
        if (anyBallStuck()) {
            sound("BounceFromPaddle");   // leaving the paddle sounds like hitting it
        }
        for (auto &ball : balls) {
            if (!ball.stuck) continue;
            // release immediately if minStuckMs < 0 (default behavior)
            ball.stuck = false;
            ball.directionX = launchDirX(ball);

            float dirY = ball.directionY;
            if (std::fabs(dirY) < 0.1f) dirY = -0.75f;
            dirY = -std::fabs(dirY);
            ball.directionY = dirY;
            vec2_norm(ball.directionX, ball.directionY);
            ball.x = (paddle.x + paddle.width / 2.0f) + ball.stickOffset - ball.width / 2.0f;
            ball.y = paddle.y - ball.height;
            ball.stuckTimerMs = 0.0;
        }
        if (!keepEffect) {
            stickyActive = false;
            stickyTimerMs = 0.0;
        }
    }

    void spawnTripleBalls() {
        std::vector<Ball> additions;
        for (auto &ball : balls) {
            Ball left = ball;
            Ball right = ball;
            left.stuck = right.stuck = false;
            left.directionX -= 0.3f;
            right.directionX += 0.3f;
            left.directionY = -std::fabs(left.directionY == 0 ? 0.75f : left.directionY);
            right.directionY = -std::fabs(right.directionY == 0 ? 0.75f : right.directionY);
            vec2_norm(left.directionX, left.directionY);
            vec2_norm(right.directionX, right.directionY);
            left.speed = right.speed = baseBallSpeed * ballSpeedMultiplier;
            additions.push_back(left);
            additions.push_back(right);
        }
        balls.insert(balls.end(), additions.begin(), additions.end());
    }

    void fireLasers() {
        if (!laserActive) return;
        sound("FireLaser");
        // Two beams, one from each end of the paddle, as in Arkanoid. Slow
        // enough to see: at 4 LEDs a frame they reached the bricks in two
        // frames and were gone before anyone noticed them.
        for (float x : {paddle.x, paddle.x + paddle.width - 1.0f}) {
            Laser l;
            l.x = std::round(x);   // on a whole LED, where it's drawn, so it hits what it's seen to hit
            l.y = paddle.y - 1;
            l.speed = 1.5f;
            lasers.push_back(l);
        }
    }

    void updateLasers(float frameScalar) {
        auto it = lasers.begin();
        while (it != lasers.end()) {
            float prevY = it->y;
            it->y -= it->speed * frameScalar;
            if (it->y < 0) {
                it = lasers.erase(it);
                continue;
            }

            auto targetIt = blocks.end();
            float bestBottom = -1;
            for (auto brickIt = blocks.begin(); brickIt != blocks.end(); ++brickIt) {
                if (it->x >= brickIt->left() && it->x <= brickIt->right()) {
                    // Only a brick whose bottom edge the beam crossed this
                    // frame. Without the second test a beam hit the nearest
                    // brick above it on its first frame, however far away, and
                    // vanished before it was ever drawn.
                    if (brickIt->bottom() < prevY && brickIt->bottom() >= it->y && brickIt->bottom() > bestBottom) {
                        bestBottom = brickIt->bottom();
                        targetIt = brickIt;
                    }
                }
            }
            if (targetIt != blocks.end()) {
                bool destroyed = false;
                if (!targetIt->indestructible) {
                    if (targetIt->hitPoints > 1) {
                        targetIt->hitPoints--;
                    } else {
                        destroyed = true;
                    }
                }
                brickSound(*targetIt, destroyed);
                if (destroyed) {
                    if (remainingDestructible > 0) --remainingDestructible;
                    ++bricksBroken;
                    maybeSpawnPowerUp(*targetIt);
                    markBrickGone(targetIt->row, targetIt->col);
                    blocks.erase(targetIt);
                    LogDebug(VB_PLUGIN, "[Breakout] destroyed by laser, remainingDestructible=%d", remainingDestructible);
                }
                it = lasers.erase(it);
            } else {
                ++it;
            }
        }
    }

    void removeLostBalls() {
        balls.erase(std::remove_if(balls.begin(), balls.end(), [&](const Ball &ball) {
            return ball.y >= model->getHeight();
        }), balls.end());
    }

    int centeredTextX(const std::string &text, float scl) const {
        if (scl <= 0) return 0;
        int glyphWidth = 4;
        int gridWidth = (int)(model->getWidth() / scl);
        int textWidth = glyphWidth * (int)text.size();
        int pos = (gridWidth - textWidth) / 2;
        return std::max(0, pos);
    }

    // Count live destructible bricks (belt & suspenders for win detect)
    int countDestructible() const {
        return std::count_if(blocks.begin(), blocks.end(),
            [](const Block& b){ return !b.indestructible; });
    }

    virtual int32_t update() override {
        if (isPaused()) {
            drawPauseMenu();
            model->flushOverlayBuffer();
            return 50;
        }

        if (creditsOn) {
            const double dt = consumeElapsedMs(50.0);
            // Any button skips the rest, once it has had a moment to be seen.
            if (creditsSkip.exchange(false) && credits.elapsedMs() > 2000.0) {
                credits.finish();
                stopSounds();
            }
            credits.step(dt, creditsCanvas);
            creditsCanvas.writeTo(model);
            model->flushOverlayBuffer();
            if (credits.over()) {
                creditsOn.store(false);   // then the usual ending below
            }
            return 50;
        }

        if (!GameOn) {
            model->clearOverlayBuffer();
            model->flushOverlayBuffer();
            if (WaitingUntilOutput) {
                model->setState(PixelOverlayState(PixelOverlayState::PixelState::Disabled));
                return 0;
            }
            WaitingUntilOutput = true;
            return -1;
        }
        const int cheat = takeCheat();
        if (cheat == CHEAT_LAST_LEVEL) {
            // The final level (the snowman, unless he's turned off), with every life there is.
            loadLevel(levelCount() - 1);
            lives = MAX_LIVES;
        } else if (cheat == CHEAT_NEXT_LEVEL) {
            return handleLevelClear();   // as if cleared: two more lives, or the credits after the last
        }
        constexpr double baseFrameMs = 50.0;
        double elapsedMs = consumeElapsedMs(baseFrameMs);
        if (elapsedMs <= 0.0) elapsedMs = baseFrameMs;
        double frameScalar = elapsedMs / baseFrameMs;
        frameScalar = std::clamp(frameScalar, 0.1, 5.0);

        // Track total elapsed time and periodically enable a one-shot random
        // perturbation to help escape repeating trajectories.
        totalElapsedMs += elapsedMs;
        for (auto &b : blocks) {
            b.shineMs = std::max(0.0, b.shineMs - elapsedMs);
        }
        playMs += elapsedMs;
        bounceRandomMsAccumulator += elapsedMs;
        if (bounceRandomMsAccumulator >= 5000.0) {
            bounceRandomNextCollision = true;
            bounceRandomMsAccumulator -= 5000.0;
        }

        launchHoldMs = std::max(0.0, launchHoldMs - elapsedMs);
        if (showingLevelIntro) {
            levelIntroTimerMs -= elapsedMs;
            CopyToModel(0.2f, false);
            // On two lines, as GAME OVER is, when one won't fit: FINAL BOSS
            // is 39 LEDs and LEVEL 10 31, and the halves are 30 wide.
            std::vector<std::string> introLines{levelIntroText};
            const size_t space = levelIntroText.find(' ');
            if (space != std::string::npos && (int)levelIntroText.size() * 4 - 1 > model->getWidth()) {
                introLines = {levelIntroText.substr(0, space), levelIntroText.substr(space + 1)};
            }
            int scl = fitTextScale(introLines, std::max(1, (int)paddle.height));
            int introY = (int)((model->getHeight()/2 - (6 * scl)) / scl);
            if (introY < 0) introY = 0;
            for (const std::string &line : introLines) {
                outputString(line, centeredTextX(line, scl), introY, 255, 255, 255, scl);
                introY += 6;
            }
            model->flushOverlayBuffer();
            if (levelIntroTimerMs <= 0.0) {
                showingLevelIntro = false;
                resetFrameTimer();
            }
            return 50;
        }

        if (restartSoundMs > 0.0) {
            restartSoundMs -= elapsedMs;
            if (restartSoundMs <= 0.0) {
                playLevelStartSound();
            }
        }

        // Advance portal pulse and handle portal touch mechanics.
        portalPulsePhase += elapsedMs * 0.02;

        // The paddle goes through as soon as its right end is lit on the
        // portal's column, the field's last LED (as both are drawn).
        if (portalActive && !portalTouched) {
            int portalX = std::max(0, (int)fieldRight() - 1);
            int portalTop = std::max(0, model->getHeight() - 1 - 2);
            const int paddleRightLed = (int)(paddle.x + paddle.width - 1);
            if (paddleRightLed >= portalX && (paddle.y + paddle.height) >= portalTop) {
                sound("LevelPortal");
                portalTouched = true;
                portalTouchedTimerMs = portalTouchDurationMs;
                portalTouchStartX = paddle.x;
                portalTouchStartY = paddle.y;
                // Clear all balls when portal is touched to prevent deaths
                balls.clear();
            }
        }

        // If portal was touched, animate the paddle being sucked into the portal and delay level advance.
        if (portalTouched) {
            portalTouchedTimerMs -= elapsedMs;
            double progress = 1.0 - std::max(0.0, portalTouchedTimerMs) / portalTouchDurationMs;
            int portalX = std::max(0, (int)fieldRight() - 1);
            float targetX = fieldRight() + paddle.width + 2.0f; // Move just off screen to the right
            
            // Move paddle horizontally to the right while maintaining vertical position
            paddle.x = portalTouchStartX + (targetX - portalTouchStartX) * (float)progress;
            // Keep paddle at same vertical position
            paddle.y = portalTouchStartY;
            
            // Gradually fade out the paddle by shrinking its width
            paddle.width = std::max(1.0f, basePaddleWidth * (1.0f - 0.8f * (float)progress));

            if (portalTouchedTimerMs <= 0.0) {
                return handleLevelClear();
            }
        }

        // The paddle speeds up with the level as the ball does, so it can
        // still get under the ball on the last levels, from Paddle Speed at
        // level 1. Not while the portal is taking it, which would pull it
        // back inside the field.
        // When it stops it stays on the LED it's drawn at (floor), but at
        // least one from where the press began, so even a quick tap moves it
        // one (a frame's move is under an LED); a press let go before any
        // frame saw it moves it one too.
        const int dir = direction.load(), tap = tapped.exchange(0);
        if (!portalTouched) {
            if (dir != 0) {
                if (paddleMoving != dir) {
                    paddleFrom = std::round(paddle.x);
                }
                paddle.x += dir * paddle.height * paddleSpeed * levelFactor() * frameScalar;
                paddleMoving = dir;
            } else if (paddleMoving != 0) {
                const float shown = std::floor(paddle.x);
                paddle.x = paddleMoving > 0 ? std::max(paddleFrom + 1.0f, shown) : std::min(paddleFrom - 1.0f, shown);
                paddleMoving = 0;
            } else if (tap != 0) {
                paddle.x = std::round(paddle.x) + tap * paddle.height;
            }
            if (paddle.x < fieldX) paddle.x = fieldX;
            else if ((paddle.x + paddle.width) >= fieldRight()) paddle.x = fieldRight() - paddle.width;
        }

        // Auto-release any ball that has been stuck to the paddle for >= 3000 ms,
        // and not while the level's start jingle (or the wait for it after a
        // lost life) is still going. A button launches it any time.
        for (auto &ball : balls) {
            if (!ball.stuck) continue;
            ball.stuckTimerMs += elapsedMs;
            if (ball.stuckTimerMs >= 3000.0 && launchHoldMs <= 0.0 && restartSoundMs <= 0.0) {
                // Release this ball now (same logic as releaseStuckBalls)
                sound("BounceFromPaddle");
                ball.stuck = false;
                ball.directionX = launchDirX(ball);
                float dirY = ball.directionY;
                if (std::fabs(dirY) < 0.1f) dirY = -0.75f;
                dirY = -std::fabs(dirY);
                ball.directionY = dirY;
                vec2_norm(ball.directionX, ball.directionY);
                ball.x = (paddle.x + paddle.width / 2.0f) + ball.stickOffset - ball.width / 2.0f;
                ball.y = paddle.y - ball.height;
                ball.stuckTimerMs = 0.0;
            }
        }

        moveBalls((float)frameScalar);
        updatePowerUps((float)frameScalar);
        if (!portalTouched) {
            // Expand running out mid-way would put the paddle back to full
            // width inside the field, pulling it out of the portal.
            updatePowerUpTimers(elapsedMs);
        }
        updateLasers((float)frameScalar);
        if (bossOn() && updateBoss(elapsedMs)) {
            return handleLevelClear();   // he's melted away: the credits
        }

        for (auto &ball : balls) {
            if (ball.bottom() >= paddle.y && ball.left() <= (paddle.x + paddle.width) && ball.right() >= paddle.x && ball.directionY > 0) {
                sound(stickyActive ? "StickToPaddle" : "BounceFromPaddle");
                if (!stickyActive) {
                    // Use ball CENTER relative to paddle center so left/right bias is reduced
                    float ballCenter = ball.x + ball.width / 2.0f;
                    float paddleCenter = paddle.x + paddle.width / 2.0f;
                    float t = (ballCenter - paddleCenter) / (paddle.width * 0.5f);
                    t = std::clamp(t, -1.0f, 1.0f);
                    ball.directionY = -std::fabs(ball.directionY);
                    ball.directionX = t;
                    vec2_norm(ball.directionX, ball.directionY);
                } else {
                    ball.stuck = true;
                    ball.directionX = 0;
                    ball.directionY = 0;
                    float ballCenter = ball.x + ball.width / 2.0f;
                    float paddleCenter = paddle.x + paddle.width / 2.0f;
                    ball.stickOffset = ballCenter - paddleCenter;
                    ball.y = paddle.y - ball.height;
                    ball.stuckTimerMs = 0.0;
                }
            }
        }

        removeLostBalls();

        // When close to clear, log both counters and dump any stragglers
        if (remainingDestructible <= 10) {
            int liveDestructibleDbg = countDestructible();
            LogInfo(VB_PLUGIN, "[Breakout] Near clear: rem=%d live=%d blocks=%zu",
                    std::max(0, remainingDestructible), liveDestructibleDbg, blocks.size());
            if (liveDestructibleDbg > 0 && liveDestructibleDbg <= 6) {
                dumpRemainingBricks();
            }
        }

        // ✅ Win condition (counter or live scan)
        if (remainingDestructible < 0) remainingDestructible = 0;
        int liveDestructible = countDestructible();
        if (!bossOn() && (remainingDestructible == 0 || liveDestructible == 0 || blocks.empty())) {
            LogInfo(VB_PLUGIN, "[Breakout] LEVEL CLEARED (level=%d) rem=%d live=%d size=%zu",
                    currentLevel + 1, remainingDestructible, liveDestructible, blocks.size());
            return handleLevelClear();
        }

        // Draw the frame only if we’re staying on this level
        CopyToModel();

        // ❌ Loss condition (no balls left). Not while the portal is taking the
        // paddle: it removes the balls on purpose, and counting that as a lost
        // ball took a life every few frames of the animation - Game Over.
        if (balls.empty() && !portalTouched && bossMeltMs <= 0.0) {
            if (lives > 0) {
                --lives;
                sound("LoseLife");
                LogInfo(VB_PLUGIN, "[Breakout] Life lost. Lives remaining=%d (level %d)", lives, currentLevel + 1);

                // The paddle's powers end; a capsule still falling keeps
                // falling, to be caught after the respawn, and an open portal
                // stays open - what's out on the field isn't lost.
                lasers.clear();
                powerBallActive = false;
                stickyActive = false;
                laserActive = false;
                slowTimerMs = 0.0;
                expandTimerMs = 0.0;
                breakTimerMs = 0.0;
                stickyTimerMs = 0.0;
                laserTimerMs = 0.0;

                snowballs.clear();
                bossThrowMs = BOSS_FIRST_THROW_MS;

                // Reset paddle to base size so Expand doesn't persist after death
                paddle.width = basePaddleWidth;
                enforcePaddleBounds();

                // The level's start jingle again for the new ball, once
                // LoseLife has finished.
                restartSoundMs = 1000.0;

                // Re-center paddle, respawn a stuck ball
                paddle.x = fieldX + (fieldW - paddle.width) / 2.0f;
                enforcePaddleBounds();
                spawnBallOnPaddle(/*stuck=*/true);

                // Brief pause so the player perceives the life loss
                CopyToModel(0.2f);
                model->flushOverlayBuffer();
                return 300; // or 250 if you prefer snappier
            } else {
                GameOn = false;
                stopSounds();
                sound("LoseGame");
                LogInfo(VB_PLUGIN, "[Breakout] GAME OVER on level %d", currentLevel + 1);
                int scl = fitTextScale({"GAME", "OVER"}, std::max(1, (int)paddle.height));
                CopyToModel(0.2f, false);
                outputString("GAME", centeredTextX("GAME", scl),
                             (model->getHeight()/2-(6 * scl)) / scl, 255, 255, 255, scl);
                outputString("OVER", centeredTextX("OVER", scl),
                             (model->getHeight()/2) / scl, 255, 255, 255, scl);
                model->flushOverlayBuffer();
                return 2000;
            }
        }

        // 25 ms frames, as FPP outputs them: the paddle answers a press sooner
        // than at 50, and everything moves by elapsed time anyway.
        return 25;
    } // end update()

    // Returns true if at least one ball is currently stuck to the paddle.
    // This lets us launch the ball on A/B even when Sticky isn't active.
    bool anyBallStuck() const {
        for (const auto& b : balls) {
            if (b.stuck) return true;
        }
        return false;
    }

    void vec2_norm(float& x, float &y) {
        float length = std::sqrt((x * x) + (y * y));
        if (length != 0.0f) {
            length = 1.0f / length;
            x *= length;
            y *= length;
        }
    }

    void button(const std::string &button) {
        if (creditsOn) {
            if (button.find("Pressed") != std::string::npos) {
                creditsSkip.store(true);
            }
            return;
        }
        // If we're in a pause state, let base class handle ALL input
        if (GameOn && isPaused()) {
            FPPArcadeGameEffect::button(button);
            return;
        }
        // For non-paused state, let base handle pause toggling first
        if (GameOn) {
            FPPArcadeGameEffect::button(button);
            // If that put us into pause, we're done
            if (isPaused()) return;
        }
        // Normalize a couple common variants so we're tolerant of old/new emitters.
        const bool isPressed = (button.find("Pressed") != std::string::npos) || (button == "Fire");
        const bool isLeftPress   = (button == "Left - Pressed");
        const bool isLeftRelease = (button == "Left - Released");
        const bool isRightPress  = (button == "Right - Pressed");
        const bool isRightRelease= (button == "Right - Released");

        // Back-compat: treat "Fire - Pressed" (and plain "Fire") the same as A/B.
        const bool isFirePress =
            isPressed && (
                button == "A Button - Pressed" ||
                button == "B Button - Pressed" ||
                button == "Fire - Pressed"     ||
                button == "Fire"               ||
                button == "Fire Button - Pressed"
            );

        if (isLeftPress) {
            direction = -1;
            tapped = -1;
        } else if (isLeftRelease) {
            int d = -1;
            direction.compare_exchange_strong(d, 0);
        } else if (isRightPress) {
            direction = 1;
            tapped = 1;
        } else if (isRightRelease) {
            int d = 1;
            direction.compare_exchange_strong(d, 0);
        } else if (isFirePress) {
            // Launch if any ball is stuck; otherwise fire lasers when active.
            if (anyBallStuck()) {
                // keepEffect=true so Sticky (if active) continues counting down.
                releaseStuckBalls(/*keepEffect=*/true);
            } else if (laserActive) {
                fireLasers();
            }
        }
    }

    void restart() override {
        // Reset to initial game state: full lives and first level
        lives = 3;
        restartSoundMs = 0.0;
        launchHoldMs = 0.0;
        bricksBroken = 0;
        playMs = 0.0;
        currentLevel = 0;
        // Clear all powerups and effects
        powerUps.clear();
        lasers.clear();
        powerBallActive = false;
        stickyActive = false;
        laserActive = false;
        slowTimerMs = 0.0;
        expandTimerMs = 0.0;
        breakTimerMs = 0.0;
        stickyTimerMs = 0.0;
        laserTimerMs = 0.0;
        ballSpeedMultiplier = 1.0f;
        // Reset game state
        loadLevel(0);
        GameOn = true;
        WaitingUntilOutput = false;
        resetFrameTimer();
    }
    std::list<Block> blocks;
    std::vector<Ball> balls;
    std::list<PowerUp> powerUps;
    std::vector<Laser> lasers;
    Block paddle;  // The player's paddle
    int brickRows = 0;
    int brickCols = 0;
    int brickWidth = 0;
    int brickHeight = 0;
    std::vector<float> columnStarts;
    std::vector<float> rowStarts;
    std::vector<std::vector<bool>> bricksAlive;
    int remainingDestructible = 0;
    // Set by button() on the command thread, read by update().
    std::atomic<int> direction{0};
    std::atomic<int> tapped{0};   // the last press, until a frame has moved the paddle for it
    int paddleMoving = 0;         // update() only: the way it went last frame
    float paddleFrom = 0.0f;      // and the LED it set off from
    float basePaddleWidth = 0;
    // Horizontal playfield in panel pixels. The ball, the paddle and the portal
    // all bound against this rather than the model, so the ball can never travel
    // through dead panel beside the brick field. Defaults to the whole panel and
    // is narrowed to the brick span (or an explicit Playfield Width) in
    // loadLevel().
    float fieldX = 0.0f;
    float fieldW = 0.0f;
    float fieldRight() const { return fieldX + fieldW; }
    int   userPlayfieldW = 0;   // 0 = derive from the brick field
    float baseBallSpeed = 0;
    float configuredBallSpeed = 1.0f;
    float ballSpeedMultiplier = 1.0f;
    double slowTimerMs = 0.0;
    double expandTimerMs = 0.0;
    double breakTimerMs = 0.0;
    double stickyTimerMs = 0.0;
    double laserTimerMs = 0.0;
    bool powerBallActive = false;
    bool stickyActive = false;
    bool laserActive = false;
    int currentLevel = 0;
    bool showingLevelIntro = false;
    double levelIntroTimerMs = 0.0;
    double restartSoundMs = 0.0;   // counts down to the start jingle after a life is lost
    float topSpeed = 1.3f;
    float paddleSpeed = 1.4f;
    int capsuleChance = 20;
    int bossHits = 16;
    bool winCredits = true;
    std::vector<std::string> creditLines;
    std::vector<std::string> thanksLines;
    int bricksBroken = 0;
    double playMs = 0.0;           // time actually playing, for the credits
    // The credits after the last level. creditsOn is read by button() on the
    // command thread; the show itself only runs in update().
    std::atomic<bool> creditsOn{false};
    std::atomic<bool> creditsSkip{false};
    BreakoutCredits credits;
    ArcadeCanvas::Canvas creditsCanvas;
    double launchHoldMs = 0.0;     // the start jingle still playing: no auto-launch yet
    std::string levelIntroText;
    // Timers and state to avoid pathological repeat bounces
    double totalElapsedMs = 0.0;
    double bounceRandomMsAccumulator = 0.0; // accumulate to trigger periodic randomness
    bool bounceRandomNextCollision = false;
    double lastBounceTimeMs = 0.0;
    float lastBounceDirX = 0.0f;
    float lastBounceDirY = 0.0f;
    int repeatBounceCount = 0;

    // --- Lives ---
    int lives = 3;
    static constexpr int MAX_LIVES = 9;   // level bonuses and capsules stop here

    bool GameOn = true;
    bool WaitingUntilOutput = false;
    // Portal visuals/timer
    double portalPulsePhase = 0.0;
    bool portalActive = false;         // true when portal is open and awaiting touch
    bool portalTouched = false;        // true when paddle has touched portal and animation is running
    double portalTouchedTimerMs = 0.0; // countdown for the suck animation
    double portalTouchDurationMs = 1000.0; // animation duration (ms)
    float portalTouchStartX = 0.0f;
    float portalTouchStartY = 0.0f;

    // The snowman, on the level after the last (see SNOWMAN)
    struct Snowball {
        float x, y, vx, vy;   // LEDs, and LEDs a second
    };
    static constexpr double BOSS_MELT_MS = 2500.0;
    static constexpr double BOSS_FIRST_THROW_MS = 3000.0;
    static constexpr float BOSS_SNOWBALL_SPEED = 9.0f;   // LEDs a second, falling
    // Icy blue, not white: white snowballs looked like the ball.
    struct Rgb { int r, g, b; };
    static constexpr Rgb SNOWBALL = {60, 160, 255};
    int bossHp = 0, bossScale = 1, bossHand = 0;
    float bossX = 0.0f, bossY = 0.0f;
    double bossFlashMs = 0.0, bossMeltMs = 0.0, bossThrowMs = 0.0;
    std::vector<std::pair<float, float>> bossCells;   // the LEDs the ball bounces off, top-left corners
    std::vector<Snowball> snowballs;
};

const std::string &FPPBreakout::getName() {
    static std::string name = "Breakout";
    return name;
}

void FPPBreakout::button(const std::string &button) {
    PixelOverlayModel *m = PixelOverlayManager::INSTANCE.getModel(modelName);
    if (m != nullptr) {
        BreakoutEffect *effect = dynamic_cast<BreakoutEffect*>(m->getRunningEffect());
        if (!effect) {
            if (findOption("overlay", "Overwrite") == "Transparent") {
                m->setState(PixelOverlayState(PixelOverlayState::PixelState::TransparentRGB));
            } else {
                m->setState(PixelOverlayState(PixelOverlayState::PixelState::Enabled));
            }
            effect = new BreakoutEffect(
                m,
                getBrickPixelWidth(),
                getBrickSpacing(),
                getMaxBricksPerRow(),
                getPaddleWidth(),
                getBallSpeed(),
                playfieldWidthOption(),
                getRowGaps(),
                getTopSpace()
            );
            effect->setExtras(getTopSpeed(), getPaddleSpeed(), getWinCredits(), getCredits(), getThanks());
            effect->setCapsuleChance(getCapsuleChance());
            effect->setBossHits(getBossHits());
            m->setRunningEffect(effect, 25);
        } else {
            effect->button(button);
        }
    }
}
