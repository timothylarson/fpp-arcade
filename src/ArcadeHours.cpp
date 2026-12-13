#include <fpp-pch.h>

// Open and closed; see ArcadeHours.h.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cctype>
#include <cmath>
#include <ctime>
#include <mutex>
#include <sys/stat.h>
#include <vector>

#include "ArcadeHours.h"
#include "FPPArcade.h"

#include "common.h"
#include "settings.h"
#include "log.h"

#include "overlays/PixelOverlayModel.h"
#include "overlays/PixelOverlay.h"

#include "ArcadeSound.h"
#include "ArcadeDemo.h"

namespace ArcadeHours {
namespace {

int64_t steadyMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Words onto lines at the largest letter size at which they all fit on a W x H
// model: "THANKS FOR PLAYING!" is two lines of the small letters on a 60 x 25
// wall. Text too long for the model at any size loses its last lines.
void layoutText(const std::string &text, int W, int H, std::vector<std::string> &lines, int &scl) {
    std::vector<std::string> words;
    std::string word;
    for (char ch : text + " ") {
        if (ch == ' ') {
            if (!word.empty()) {
                words.push_back(word);
            }
            word.clear();
        } else {
            word += (char)std::toupper((unsigned char)ch);
        }
    }
    auto wrap = [&](int maxChars) {
        lines.clear();
        std::string line;
        for (std::string w : words) {
            while ((int)w.size() > maxChars) {   // only at the smallest size: a word wider than the model
                if (!line.empty()) {
                    lines.push_back(line);
                    line.clear();
                }
                lines.push_back(w.substr(0, maxChars));
                w = w.substr(maxChars);
            }
            if (!line.empty() && (int)(line.size() + 1 + w.size()) > maxChars) {
                lines.push_back(line);
                line.clear();
            }
            line += (line.empty() ? "" : " ") + w;
        }
        if (!line.empty()) {
            lines.push_back(line);
        }
    };
    for (scl = std::max(1, H / 6); scl > 1; --scl) {
        const int maxChars = (W + scl) / (4 * scl);
        if (maxChars < 1 || std::any_of(words.begin(), words.end(), [&](const std::string &w) { return (int)w.size() > maxChars; })) {
            continue;
        }
        wrap(maxChars);
        if ((int)lines.size() * 6 * scl - scl <= H) {
            return;
        }
    }
    scl = 1;
    wrap(std::max(1, (W + 1) / 4));
    const size_t fit = (size_t)std::max(1, (H + 1) / 6);
    if (lines.size() > fit) {
        lines.resize(fit);
    }
}

// The message on a model, over black, until its time is up; then the model is
// switched off again, as a game leaves it. festive: the thanks screen, in the
// end shows' theme colours with a glint crossing the letters and snow falling
// round them; otherwise plain amber letters (the closed message).
class NoticeEffect : public RunningEffect {
public:
    NoticeEffect(PixelOverlayModel *m, const std::string &text, int64_t ms, bool fest)
        : RunningEffect(m), untilMs(steadyMs() + ms), festive(fest), startMs(steadyMs()) {
        W = m->getWidth();
        H = m->getHeight();
        layoutText(text, W, H, lines, scl);
        const int blockH = (int)lines.size() * 6 * scl - scl;
        top = std::max(0, (H - blockH) / 2);
        bottom = top + blockH;
        left = W;
        right = 0;
        for (const auto &l : lines) {
            const int w = (int)l.size() * 4 * scl - scl;
            left = std::min(left, std::max(0, (W - w) / 2));
            right = std::max(right, std::min(W, (W - w) / 2 + w));
        }
        if (festive) {
            flakes.resize(std::max(6, W * H / 45));
            for (auto &f : flakes) {
                f.x = (float)(rnd() % std::max(1, W));
                f.y = (float)(rnd() % std::max(1, H));
                f.speed = 2.0f + (rnd() % 40) / 10.0f;   // LEDs a second
            }
        }
    }

    const std::string &name() const override {
        static std::string NAME = "ArcadeNotice";
        return NAME;
    }

    void endNow() { untilMs.store(0); }

    int32_t update() override {
        if (clearing) {
            model->setState(PixelOverlayState(PixelOverlayState::PixelState::Disabled));
            return EFFECT_DONE;
        }
        const int64_t now = steadyMs();
        if (now >= untilMs.load()) {
            model->clearOverlayBuffer();
            model->flushOverlayBuffer();
            clearing = true;
            return EFFECT_AFTER_NEXT_OUTPUT;
        }
        // Over black: letters over a moving sequence can't be read.
        model->setState(PixelOverlayState(PixelOverlayState::PixelState::Enabled));
        model->clearOverlayBuffer();
        const double t = (now - startMs) / 1000.0;
        const double dt = lastMs ? std::min(0.25, (now - lastMs) / 1000.0) : 0.0;
        lastMs = now;

        struct RGB {
            int r, g, b;
        };
        RGB a{255, 170, 0}, b{255, 170, 0}, snow{0, 0, 0};
        if (festive) {
            switch (arcadeShowTheme()) {
            case ShowTheme::Halloween:
                a = {255, 110, 0}, b = {170, 60, 255}, snow = {70, 30, 0};
                break;
            case ShowTheme::Everyday:
                a = {255, 210, 60}, b = {80, 200, 255}, snow = {30, 50, 80};
                break;
            default:
                a = {255, 45, 35}, b = {50, 255, 70}, snow = {70, 70, 95};
                break;
            }
            for (auto &f : flakes) {
                f.y += f.speed * (float)dt;
                if (f.y >= H) {
                    f.y -= H;
                    f.x = (float)(rnd() % std::max(1, W));
                }
                const int x = (int)f.x, y = (int)f.y;
                // Not through the letters, nor right against them.
                if (x >= left - 1 && x <= right && y >= top - 1 && y <= bottom) {
                    continue;
                }
                if (x >= 0 && x < W && y >= 0 && y < H) {
                    model->setOverlayPixelValue(x, y, snow.r, snow.g, snow.b);
                }
            }
        }
        // The glint: a white band crossing the letters every few seconds.
        const double glint = festive ? std::fmod(t * 30.0, W + 90.0) - 5.0 : -100.0;
        int y0 = top;
        for (size_t k = 0; k < lines.size(); ++k) {
            const std::string &l = lines[k];
            const RGB c = (k % 2) ? b : a;
            int x0 = (W - ((int)l.size() * 4 * scl - scl)) / 2;
            for (char ch : l) {
                const int gw = arcadeGlyphWidth(ch, scl);
                for (int py = 0; py < 5 * scl; ++py) {
                    for (int px = 0; px < gw; ++px) {
                        const int x = x0 + px, y = y0 + py;
                        if (x < 0 || x >= W || y < 0 || y >= H || !arcadeGlyphScaled(ch, px, py, scl)) {
                            continue;
                        }
                        const bool lit = std::fabs((x + (y - top) * 0.5) - glint) < 2.0;
                        model->setOverlayPixelValue(x, y, lit ? 255 : c.r, lit ? 255 : c.g, lit ? 255 : c.b);
                    }
                }
                x0 += 4 * scl;
            }
            y0 += 6 * scl;
        }
        model->flushOverlayBuffer();
        return 50;
    }

private:
    uint32_t rnd() {
        seed = seed * 1664525u + 1013904223u;
        return seed >> 8;
    }
    struct Flake {
        float x, y, speed;
    };
    std::atomic<int64_t> untilMs;
    bool festive;
    int64_t startMs, lastMs = 0;
    int W = 0, H = 0, scl = 1, top = 0, bottom = 0, left = 0, right = 0;
    std::vector<std::string> lines;
    std::vector<Flake> flakes;
    uint32_t seed = 12345;
    bool clearing = false;
};

enum Phase { OPEN, FINISHING, THANKS, CLOSED };
const char *const PHASES[] = {"open", "finishing", "thanks", "closed"};

struct State {
    Phase phase = OPEN;
    time_t since = 0, finishUntil = 0, thanksUntil = 0;
    std::string message, closedMessage;
    // Not saved:
    bool fresh = false;   // just closed: a demo playing has yet to be stopped
    bool shown = false;   // its message has gone up (or is another model's to show)
};

const char *const ALL = "*";   // every model without a state of its own
// Every model with games gets its own state once it's closed (tick), so each
// goes from finishing to thanks to closed in its own time.
std::recursive_mutex lock;
std::map<std::string, State> states;
const int CLOSED_NOTICE_MS = 4000;

std::string stateFile() { return FPP_DIR_MEDIA("/plugindata/fpp-arcade/hours.json"); }

void save() {
    Json::Value root(Json::objectValue);
    for (const auto &s : states) {
        Json::Value v;
        v["state"] = PHASES[s.second.phase];
        v["since"] = (double)s.second.since;
        v["finishUntil"] = (double)s.second.finishUntil;
        v["thanksUntil"] = (double)s.second.thanksUntil;
        v["message"] = s.second.message;
        v["closedMessage"] = s.second.closedMessage;
        root[s.first] = v;
    }
    const std::string dir = FPP_DIR_MEDIA("/plugindata/fpp-arcade");
    mkdir(dir.c_str(), 0775);
    SaveJsonToFile(root, stateFile());
}

const State *find(const std::string &model) {
    auto it = states.find(model);
    if (it == states.end()) {
        it = states.find(ALL);
    }
    return it == states.end() ? nullptr : &it->second;
}

// A model's channels, {first, count}; count 0 if it isn't there.
std::pair<int, int> range(const std::string &model) {
    PixelOverlayModel *m = PixelOverlayManager::INSTANCE.getModel(model);
    return m ? std::make_pair(m->getStartChannel(), m->getChannelCount()) : std::make_pair(0, 0);
}

// The model's running effect, if it's a notice. Call with its effect lock held.
NoticeEffect *noticeOn(PixelOverlayModel *m) { return dynamic_cast<NoticeEffect *>(m->getRunningEffect()); }

void endNotice(const std::string &model) {
    if (PixelOverlayModel *m = PixelOverlayManager::INSTANCE.getModel(model)) {
        std::lock_guard<std::recursive_mutex> el(m->getRunningEffectMutex());
        if (NoticeEffect *n = noticeOn(m)) {
            n->endNow();
        }
    }
}

}  // namespace

void load() {
    std::lock_guard<std::recursive_mutex> l(lock);
    states.clear();
    Json::Value root;
    if (!FileExists(stateFile()) || !LoadJsonFromFile(stateFile(), root) || !root.isObject()) {
        return;
    }
    for (const std::string &k : root.getMemberNames()) {
        const Json::Value &v = root[k];
        State s;
        const std::string p = v["state"].asString();
        s.phase = p == "finishing" ? FINISHING : p == "thanks" ? THANKS : p == "closed" ? CLOSED : OPEN;
        s.since = (time_t)v["since"].asDouble();
        s.finishUntil = (time_t)v["finishUntil"].asDouble();
        s.thanksUntil = (time_t)v["thanksUntil"].asDouble();
        s.message = v["message"].asString();
        s.closedMessage = v["closedMessage"].asString();
        states[k] = s;
        if (s.phase != OPEN) {
            LogInfo(VB_PLUGIN, "FPP Arcade: %s closed (%s) since before fppd started\n", k == ALL ? "every model" : k.c_str(),
                    PHASES[s.phase]);
        }
    }
}

// Both commands can be run again and again (a schedule row that repeats, so a
// player that was off at opening time still opens): opening what's open, or
// closing what's closed or closing, changes nothing.
void open(const std::string &model) {
    std::lock_guard<std::recursive_mutex> l(lock);
    if (model.empty() ? (states.size() == 1 && states.count(ALL) && states[ALL].phase == OPEN)
                      : (find(model) && find(model)->phase == OPEN)) {
        return;
    }
    std::vector<std::string> ended;
    if (model.empty()) {
        for (const auto &s : states) {
            ended.push_back(s.first);
        }
        states.clear();
    } else {
        ended.push_back(model);
    }
    State s;
    s.since = time(nullptr);
    states[model.empty() ? ALL : model] = s;
    save();
    for (const std::string &m : ended) {
        endNotice(m);
    }
    LogInfo(VB_PLUGIN, "FPP Arcade: %s open\n", model.empty() ? "every model" : model.c_str());
}

void close(const std::string &model, const CloseOptions &o) {
    std::lock_guard<std::recursive_mutex> l(lock);
    if (model.empty()) {
        const bool anyOpen = states.empty() || std::any_of(states.begin(), states.end(), [](const auto &s) { return s.second.phase == OPEN; });
        if (!anyOpen) {
            return;
        }
    } else if (find(model) && find(model)->phase != OPEN) {
        return;
    }
    State s;
    s.since = time(nullptr);
    s.phase = FINISHING;   // tick() moves a model on at once if nothing is being played
    s.finishUntil = s.since + std::clamp(o.finishMinutes, 0, 120) * 60;
    s.thanksUntil = o.message.empty() ? s.since : s.since + std::clamp(o.thanksMinutes, 0, 1440) * 60;
    s.message = o.message;
    s.closedMessage = o.closedMessage;
    s.fresh = true;
    if (model.empty()) {
        states.clear();
    }
    states[model.empty() ? ALL : model] = s;
    save();
    LogInfo(VB_PLUGIN, "FPP Arcade: %s closing (a game may finish for %d min, \"%s\" for %d min)\n",
            model.empty() ? "every model" : model.c_str(), o.finishMinutes, o.message.c_str(), o.thanksMinutes);
}

bool isOpen(const std::string &model) {
    std::lock_guard<std::recursive_mutex> l(lock);
    const State *s = find(model);
    return !s || s->phase == OPEN;
}

bool takesInput(std::list<FPPArcadeGame *> &games, bool pressed) {
    if (games.empty()) {
        return true;
    }
    std::lock_guard<std::recursive_mutex> l(lock);
    const std::string &model = games.front()->getModelName();
    const State *s = find(model);
    if (!s || s->phase == OPEN) {
        return true;
    }
    if (s->phase == FINISHING) {
        return games.front()->isRunning();   // the game being finished; nothing new starts
    }
    if (s->phase == CLOSED && pressed && !s->closedMessage.empty()) {
        if (PixelOverlayModel *m = PixelOverlayManager::INSTANCE.getModel(model)) {
            bool free;
            {
                std::lock_guard<std::recursive_mutex> el(m->getRunningEffectMutex());
                RunningEffect *re = m->getRunningEffect();
                free = !re || re->name() == "KinectBlit";
            }
            if (free) {
                m->setRunningEffect(new NoticeEffect(m, s->closedMessage, CLOSED_NOTICE_MS, false), 20);
            }
        }
    }
    return false;
}

void tick(std::map<std::string, std::list<FPPArcadeGame *>> &games) {
    std::lock_guard<std::recursive_mutex> l(lock);
    if (states.empty()) {
        return;   // never closed
    }
    static int64_t last = 0;
    const int64_t ms = steadyMs();
    if (ms - last < 250) {
        return;
    }
    last = ms;
    const time_t now = time(nullptr);
    bool changed = false;
    // Every model its own state first: the overlap check below looks at them all.
    for (auto &a : games) {
        auto all = states.find(ALL);
        if (!a.second.empty() && !states.count(a.first) && all != states.end() && all->second.phase != OPEN) {
            states[a.first] = all->second;
            changed = true;
        }
    }
    for (auto &a : games) {
        if (a.second.empty() || !states.count(a.first)) {
            continue;
        }
        const std::string &model = a.first;
        State &s = states[model];
        if (s.phase == OPEN || s.phase == CLOSED) {
            continue;
        }
        PixelOverlayModel *m = PixelOverlayManager::INSTANCE.getModel(model);
        if (!m) {
            continue;   // fppd hasn't loaded its models yet
        }
        if (s.phase == FINISHING) {
            if (s.fresh) {
                s.fresh = false;
                ArcadeDemo::stopDemo(model);
            }
            bool inPlay = false, arcades = false;
            {
                std::lock_guard<std::recursive_mutex> el(m->getRunningEffectMutex());
                RunningEffect *re = m->getRunningEffect();
                FPPArcadeGameEffect *e = dynamic_cast<FPPArcadeGameEffect *>(re);
                arcades = e != nullptr;   // a game, its title, or Orb Pop waiting for people
                inPlay = e && re->name() != "ArcadeTitle" && !e->waitingForPlayers();
            }
            if (inPlay && now < s.finishUntil) {
                continue;
            }
            if (arcades) {
                LogInfo(VB_PLUGIN, "FPP Arcade: %s is closed, stopping %s\n", model.c_str(),
                        inPlay ? "the game (its time to finish is up)" : "what it showed");
                a.second.front()->stop();
                ArcadeSound::stopAll("", model);
            }
            s.phase = now < s.thanksUntil ? THANKS : CLOSED;
            s.shown = false;
            changed = true;
        }
        if (s.phase == THANKS) {
            if (now >= s.thanksUntil) {
                s.phase = CLOSED;
                changed = true;
                continue;
            }
            if (s.shown) {
                continue;
            }
            // One message where models overlap: on the largest, and not until a
            // game still finishing on any of them has ended.
            const auto mine = range(model);
            bool covered = false, wait = false;
            for (auto &o : games) {
                auto os = states.find(o.first);
                if (o.first == model || o.second.empty() || os == states.end() || os->second.phase == OPEN) {
                    continue;
                }
                const auto theirs = range(o.first);
                if (theirs.second <= 0 || theirs.first >= mine.first + mine.second || mine.first >= theirs.first + theirs.second) {
                    continue;   // apart
                }
                wait = wait || os->second.phase == FINISHING;
                covered = covered || (theirs.second > mine.second && theirs.first <= mine.first &&
                                      theirs.first + theirs.second >= mine.first + mine.second);
            }
            if (covered) {
                s.shown = true;
            } else if (!wait) {
                s.shown = true;
                m->setRunningEffect(new NoticeEffect(m, s.message, (int64_t)(s.thanksUntil - now) * 1000, true), 20);
                ArcadeSound::play("arcade", "ThanksForPlaying", 1.0f, model);
                LogInfo(VB_PLUGIN, "FPP Arcade: \"%s\" on %s for %ld s\n", s.message.c_str(), model.c_str(),
                        (long)(s.thanksUntil - now));
            }
        }
    }
    if (changed) {
        save();
    }
}

std::vector<Status> status(std::map<std::string, std::list<FPPArcadeGame *>> &games) {
    std::lock_guard<std::recursive_mutex> l(lock);
    std::vector<Status> all;
    for (auto &a : games) {
        if (a.second.empty()) {
            continue;
        }
        const State *s = find(a.first);
        Status e;
        e.model = a.first;
        e.state = PHASES[s ? s->phase : OPEN];
        e.since = s ? (long long)s->since : 0;
        e.until = !s ? 0 : s->phase == FINISHING ? (long long)s->finishUntil : s->phase == THANKS ? (long long)s->thanksUntil : 0;
        e.message = s ? s->message : "";
        all.push_back(e);
    }
    return all;
}

}  // namespace ArcadeHours
