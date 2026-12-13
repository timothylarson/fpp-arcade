#pragma once
// A float RGB buffer the size of the model, for games that build a frame by
// adding light (glows, fades, things drawn over each other) and then write it
// out in one pass. Values are 0..1 per channel; anything outside is clamped
// when written, so a layer can also darken by adding a negative amount.

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

#include "overlays/PixelOverlayModel.h"

namespace ArcadeCanvas {

struct RGB {
    float r, g, b;
};
inline RGB mix(const RGB &a, const RGB &b, float t) {
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}
inline float clamp01(float v) {
    return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v);
}
const RGB WHITE = {1.0f, 1.0f, 1.0f};

// The canvas can be bigger than the game. With a scale S each game pixel is
// S x S LEDs: a game on a 128 x 64 panel at scale 2 plays on 64 x 32, as it
// does on a wall that size, with W and H the game's size. add(), set() and
// get() are in game pixels and fill the whole block, so a game drawn with
// them alone is simply that many times bigger. What a game wants drawn finer
// than that - a round ball, a bird with an eye - it draws with the calls
// below that work in LEDs (disc(), rect(), art()), in the same game
// coordinates. Where the model isn't a whole number of game pixels the game
// is centred on it.
class Canvas {
public:
    // The same size as the model, an LED to a game pixel.
    void resize(int w, int h) { resize(w, h, 1); }
    // On a model of ledsW x ledsH, each game pixel scale x scale LEDs.
    void resize(int ledsW, int ledsH, int scale) {
        S = std::max(1, scale);
        PW = ledsW;
        PH = ledsH;
        W = std::max(1, PW / S);
        H = std::max(1, PH / S);
        OX = std::max(0, (PW - W * S) / 2);
        OY = std::max(0, (PH - H * S) / 2);
        R.assign(PW * PH, 0.0f);
        G.assign(PW * PH, 0.0f);
        B.assign(PW * PH, 0.0f);
    }
    void clear() {
        std::fill(R.begin(), R.end(), 0.0f);
        std::fill(G.begin(), G.end(), 0.0f);
        std::fill(B.begin(), B.end(), 0.0f);
    }
    // Off-canvas pixels are ignored.
    void add(int x, int y, const RGB &c, float k = 1.0f) {
        if (x < 0 || y < 0 || x >= W || y >= H) {
            return;
        }
        for (int j = 0; j < S; ++j) {
            int i = (OY + y * S + j) * PW + OX + x * S;
            for (int n = 0; n < S; ++n, ++i) {
                R[i] += c.r * k;
                G[i] += c.g * k;
                B[i] += c.b * k;
            }
        }
    }
    void set(int x, int y, const RGB &c, float k = 1.0f) {
        if (x < 0 || y < 0 || x >= W || y >= H) {
            return;
        }
        for (int j = 0; j < S; ++j) {
            int i = (OY + y * S + j) * PW + OX + x * S;
            for (int n = 0; n < S; ++n, ++i) {
                R[i] = c.r * k;
                G[i] = c.g * k;
                B[i] = c.b * k;
            }
        }
    }
    // The game pixel's top left LED: the whole of it, unless something finer
    // has been drawn there.
    RGB get(int x, int y) const {
        if (x < 0 || y < 0 || x >= W || y >= H) {
            return {0.0f, 0.0f, 0.0f};
        }
        const int i = (OY + y * S) * PW + OX + x * S;
        return {R[i], G[i], B[i]};
    }
    void scale(float k) {
        for (size_t i = 0; i < R.size(); ++i) {
            R[i] *= k;
            G[i] *= k;
            B[i] *= k;
        }
    }

    // ------------------------------------------------------------- by the LED
    // One LED of the game's area: (0, 0) is the top left LED of game pixel
    // (0, 0), and there are W * S by H * S of them.
    void addLed(int px, int py, const RGB &c, float k = 1.0f) {
        if (px < 0 || py < 0 || px >= W * S || py >= H * S) {
            return;
        }
        const int i = (OY + py) * PW + OX + px;
        R[i] += c.r * k;
        G[i] += c.g * k;
        B[i] += c.b * k;
    }
    void setLed(int px, int py, const RGB &c, float k = 1.0f) {
        if (px < 0 || py < 0 || px >= W * S || py >= H * S) {
            return;
        }
        const int i = (OY + py) * PW + OX + px;
        R[i] = c.r * k;
        G[i] = c.g * k;
        B[i] = c.b * k;
    }
    // A filled circle, centre and radius in game pixels (the middle of game
    // pixel (3, 4) is (3.5, 4.5)), its edge softened to the LED. Added to
    // what's there.
    void disc(float cx, float cy, float r, const RGB &c, float k = 1.0f) {
        const float pcx = cx * S, pcy = cy * S, pr = r * S;
        for (int py = (int)std::floor(pcy - pr - 1); py <= (int)std::ceil(pcy + pr + 1); ++py) {
            for (int px = (int)std::floor(pcx - pr - 1); px <= (int)std::ceil(pcx + pr + 1); ++px) {
                const float d = std::hypot(px + 0.5f - pcx, py + 0.5f - pcy);
                const float cover = clamp01(pr - d + 0.5f);
                if (cover > 0.0f) {
                    addLed(px, py, c, k * cover);
                }
            }
        }
    }
    // A filled rectangle from (x0, y0) to (x1, y1) in game pixels, to the
    // nearest LED. Added to what's there.
    void rect(float x0, float y0, float x1, float y1, const RGB &c, float k = 1.0f) {
        for (int py = (int)std::lround(y0 * S); py < (int)std::lround(y1 * S); ++py) {
            for (int px = (int)std::lround(x0 * S); px < (int)std::lround(x1 * S); ++px) {
                addLed(px, py, c, k);
            }
        }
    }
    // A picture: rows of characters, each a key into the palette ("B" the
    // body's colour, say), anything not in it see-through. Its top left goes
    // at (x, y) in game pixels, and each character is `cell` game pixels
    // square: 1 for a picture drawn a character to a game pixel, 0.5 for one
    // drawn at twice the detail, which is what a canvas with S of 2 or more
    // can show (at S = 2 a character is an LED; at 3 and up the nearest
    // character to each LED). flip mirrors it left to right. It replaces
    // what's there.
    struct Ink {
        char key;
        RGB c;
    };
    template <size_t ROWS, size_t INKS>
    void art(float x, float y, const char *const (&rows)[ROWS], float cell, const Ink (&inks)[INKS], float k = 1.0f,
             bool flip = false) {
        const int cols = (int)std::char_traits<char>::length(rows[0]);
        const int px0 = (int)std::lround(x * S), py0 = (int)std::lround(y * S);
        const int pw = std::max(1, (int)std::lround(cols * cell * S)), ph = std::max(1, (int)std::lround(ROWS * cell * S));
        for (int j = 0; j < ph; ++j) {
            const char *row = rows[std::min((int)ROWS - 1, j * (int)ROWS / ph)];
            for (int i = 0; i < pw; ++i) {
                const int col = std::min(cols - 1, i * cols / pw);
                const char ch = row[flip ? cols - 1 - col : col];
                for (const Ink &ink : inks) {
                    if (ink.key == ch) {
                        setLed(px0 + i, py0 + j, ink.c, k);
                        break;
                    }
                }
            }
        }
    }

    // brightness scales the whole picture.
    void writeTo(PixelOverlayModel *m, float brightness = 1.0f) const {
        const float k = 255.0f * brightness;
        for (int y = 0; y < PH; ++y) {
            for (int x = 0; x < PW; ++x) {
                const int i = y * PW + x;
                m->setOverlayPixelValue(x, y, std::clamp((int)(R[i] * k + 0.5f), 0, 255),
                                        std::clamp((int)(G[i] * k + 0.5f), 0, 255),
                                        std::clamp((int)(B[i] * k + 0.5f), 0, 255));
            }
        }
    }
    int W = 0, H = 0;     // the game's size, in game pixels
    int S = 1;            // LEDs to a game pixel, each way
    int PW = 0, PH = 0;   // the model's size, in LEDs
    int OX = 0, OY = 0;   // the game's top left LED on the model

private:
    std::vector<float> R, G, B;
};

}  // namespace ArcadeCanvas
