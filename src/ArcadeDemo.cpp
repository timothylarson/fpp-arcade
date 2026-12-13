#include <fpp-pch.h>

#include "ArcadeDemo.h"
#include "ArcadeHours.h"
#include "FPPArcade.h"
#include "ArcadeSound.h"

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <deque>
#include <dirent.h>
#include <fcntl.h>
#include <fstream>
#include <mutex>
#include <netdb.h>
#include <poll.h>
#include <set>
#include <sys/socket.h>
#include <sys/stat.h>
#include <thread>
#include <unistd.h>

#include "common.h"
#include "settings.h"
#include "log.h"
#include "overlays/PixelOverlay.h"
#include "overlays/PixelOverlayModel.h"
#include "overlays/PixelOverlayEffects.h"

namespace ArcadeDemo {
namespace {

using Clock = std::chrono::steady_clock;

constexpr int SAMPLE_MS = 40;         // 25 pictures a second
constexpr double MIN_SECS = 5.0;      // anything shorter isn't worth showing
const char MAGIC[] = "FPPARCADEDEMO2\n";

// One picture: how long it was up (ms), and its pixels run-length coded -
// runs of up to 255 of the same colour as [count, r, g, b] - which makes a
// mostly black wall a few hundred bytes.
// A sound, played or stopped, as ArcadeSound::play() and stopAll() take it.
struct Sound {
    bool stop;
    std::string game, name;
    float gain;
};
struct Frame {
    uint32_t ms = 0;
    std::string rle;
    std::vector<Sound> sounds;   // started as it comes up
};
struct Recording {
    std::string game;
    int w = 0, h = 0;
    std::deque<Frame> frames;
    double secs = 0;
};
struct ModelState {
    Recording cur, last;
    Clock::time_point lastSample, lastInput = Clock::now(), demoEnded;
    bool sampled = false, demoOn = false, everDemo = false;
    std::string lastDemo;   // the game whose demo played last, for taking turns
    Clock::time_point lastCheck;
    Clock::time_point controllerSeen;   // a pedestal's controller last said to be on
    bool everController = false;
};

std::recursive_mutex lock;
std::map<std::string, ModelState> models;
int idleMinutes = 0, betweenMinutes = 0;
double lengthSecs = 60;

// Sounds since the last picture, by model. Their own lock, taken with no
// other held: sounds come from the games' own thread, which holds the model's
// effect lock, while tick() holds ours and then takes that one.
std::mutex soundLock;
std::map<std::string, std::vector<Sound>> pendingSounds;
std::vector<Sound> takeSounds(const std::string &model) {
    std::lock_guard<std::mutex> l(soundLock);
    auto it = pendingSounds.find(model);
    if (it == pendingSounds.end()) {
        return {};
    }
    std::vector<Sound> out = std::move(it->second);
    pendingSounds.erase(it);
    return out;
}

bool kinectGame(const std::string &g) { return g == "Orb Pop" || g == "Shape Fit"; }

// ------------------------------------------------------ when demos may start
enum When { ALWAYS, TIMES, SHOW };
std::atomic<int> whenMode{ALWAYS};
std::atomic<int> fromMinute{0}, toMinute{0};   // minutes after midnight, local time

// The show watcher: a thread that asks the show's player how it is every few
// seconds, so tick() never waits on the network. Started the first time the
// setting is "show"; it sits idle while it's anything else.
constexpr auto WATCH_EVERY = std::chrono::seconds(5);
std::mutex watchMu;
std::condition_variable watchCv;
std::thread watchThread;
bool watchRunning = false, watchNow = false;
std::string watchHost;                 // the player it asks ("" for this one)
bool showPlaying = false;              // what it last heard
std::string showNote = "not asked yet";

#ifndef MSG_NOSIGNAL
#define MSG_NOSIGNAL 0
#endif

bool waitFd(int fd, short ev, int ms) {
    pollfd p{fd, ev, 0};
    return poll(&p, 1, ms) == 1 && (p.revents & (ev | POLLHUP | POLLERR));
}

// A GET over plain HTTP/1.0 to host (port 80, or host:port), with short
// timeouts; the body of a 200 reply.
bool httpGet(const std::string &hostPort, const std::string &path, std::string &body) {
    body.clear();
    // host, or host:port
    const size_t colon = hostPort.rfind(':');
    const std::string host = colon == std::string::npos ? hostPort : hostPort.substr(0, colon);
    const std::string port = colon == std::string::npos ? "80" : hostPort.substr(colon + 1);
    addrinfo hints{}, *res = nullptr;
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host.c_str(), port.c_str(), &hints, &res) != 0 || !res) {
        return false;
    }
    sockaddr_storage to{};
    const socklen_t toLen = res->ai_addrlen;
    memcpy(&to, res->ai_addr, std::min((size_t)toLen, sizeof(to)));
    freeaddrinfo(res);
    const int fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) {
        return false;
    }
    fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
    fcntl(fd, F_SETFD, FD_CLOEXEC);
    bool ok = false;
    std::string reply;
    if (connect(fd, (const sockaddr *)&to, toLen) == 0 || (errno == EINPROGRESS && waitFd(fd, POLLOUT, 2000))) {
        int err = 0;
        socklen_t len = sizeof(err);
        getsockopt(fd, SOL_SOCKET, SO_ERROR, &err, &len);
        const std::string req = "GET " + path + " HTTP/1.0\r\nHost: " + hostPort + "\r\nConnection: close\r\n\r\n";
        size_t sent = 0;
        while (!err && sent < req.size() && waitFd(fd, POLLOUT, 2000)) {
            const ssize_t n = send(fd, req.data() + sent, req.size() - sent, MSG_NOSIGNAL);
            if (n <= 0) {
                break;
            }
            sent += (size_t)n;
        }
        char buf[4096];
        while (sent == req.size() && reply.size() < 262144 && waitFd(fd, POLLIN, 3000)) {
            const ssize_t n = recv(fd, buf, sizeof(buf), 0);
            if (n <= 0) {
                ok = n == 0;   // closed: the whole reply is in
                break;
            }
            reply.append(buf, (size_t)n);
        }
    }
    close(fd);
    const size_t head = reply.find("\r\n\r\n");
    if (!ok || head == std::string::npos || reply.compare(0, 5, "HTTP/") != 0) {
        return false;
    }
    const size_t sp = reply.find(' ');
    if (sp == std::string::npos || atoi(reply.c_str() + sp + 1) != 200) {
        return false;
    }
    body = reply.substr(head + 4);
    return true;
}

// The string value of the first "key" in some JSON at or after from (FPP's
// status, which needs no more than this).
std::string jsonString(const std::string &json, const std::string &key, size_t from = 0) {
    size_t k = json.find("\"" + key + "\"", from);
    if (k == std::string::npos) {
        return "";
    }
    k = json.find(':', k + key.size() + 2);
    if (k == std::string::npos) {
        return "";
    }
    k = json.find_first_not_of(" \t\r\n", k + 1);
    if (k == std::string::npos || json[k] != '"') {
        return "";
    }
    std::string out;
    for (size_t i = k + 1; i < json.size() && json[i] != '"'; ++i) {
        if (json[i] == '\\' && i + 1 < json.size()) {
            ++i;
        }
        out += json[i];
    }
    return out;
}

// Ask the show's player how it is: FPP's api/fppd/status, where status_name is
// "playing" (or "stopping gracefully...", finishing the playlist) while a
// playlist or sequence runs, and "idle" otherwise.
void askShow(const std::string &host, bool &playing, std::string &note) {
    const std::string who = host.empty() ? std::string("this player") : host;
    std::string body;
    playing = false;
    if (!httpGet(host.empty() ? "127.0.0.1" : host, "/api/fppd/status", body)) {
        note = "can't reach " + who;
        return;
    }
    const std::string status = jsonString(body, "status_name");
    if (status.empty()) {
        note = who + " didn't say how it is";
        return;
    }
    playing = status == "playing" || status.rfind("stopping gracefully", 0) == 0;
    std::string what;
    const size_t cp = body.find("\"current_playlist\"");
    if (cp != std::string::npos) {
        what = jsonString(body, "playlist", cp + 18);
    }
    if (what.empty()) {
        what = jsonString(body, "current_sequence");
    }
    note = who + " is " + status + (playing && !what.empty() ? " (" + what + ")" : "");
}

void watchLoop() {
    std::unique_lock<std::mutex> l(watchMu);
    while (watchRunning) {
        if (whenMode == SHOW) {
            const std::string host = watchHost;
            l.unlock();
            bool playing = false;
            std::string note;
            askShow(host, playing, note);
            l.lock();
            if (host == watchHost) {   // not changed while it was asking
                showPlaying = playing;
                showNote = note;
            }
        }
        watchCv.wait_for(l, WATCH_EVERY, [] { return !watchRunning || watchNow; });
        watchNow = false;
    }
}

int minuteOfDay(const std::string &hhmm) {
    int h = 0, m = 0;
    if (sscanf(hhmm.c_str(), "%d:%d", &h, &m) < 1) {
        return 0;
    }
    return std::clamp(h, 0, 23) * 60 + std::clamp(m, 0, 59);
}
std::string hhmm(int minute) {
    char b[8];
    snprintf(b, sizeof(b), "%02d:%02d", minute / 60 % 24, minute % 60);
    return b;
}

// The Only with a controller on setting (needController()).
std::atomic<bool> needCtrl{false};
constexpr auto CONTROLLER_FOR = std::chrono::seconds(10);

bool whenAllows(std::string *why) {
    switch (whenMode.load()) {
    case TIMES: {
        const time_t t = time(nullptr);
        tm lt{};
        localtime_r(&t, &lt);
        const int now = lt.tm_hour * 60 + lt.tm_min, from = fromMinute, to = toMinute;
        // From after To runs past midnight; the same time both ends is all day.
        const bool in = from == to || (from < to ? now >= from && now < to : now >= from || now < to);
        if (why) {
            *why = "from " + hhmm(from) + " to " + hhmm(to) + ": " + (in ? "yes" : "not") + " now (" + hhmm(now) + ")";
        }
        return in;
    }
    case SHOW: {
        std::lock_guard<std::mutex> l(watchMu);
        if (why) {
            *why = (showPlaying ? "the show is playing: " : "not while the show is off: ") + showNote;
        }
        return showPlaying;
    }
    default:
        if (why) {
            *why = "any time";
        }
        return true;
    }
}

std::string safeName(std::string s) {
    for (char &c : s) {
        if (c == '/' || c == '\\' || c == ':' || (unsigned char)c < 32) {
            c = '_';
        }
    }
    if (s.empty() || s[0] == '.') {
        s = "_" + s;
    }
    return s;
}
std::string dirFor(const std::string &model) { return FPP_DIR_MEDIA("/plugindata/fpp-arcade/demos/") + safeName(model); }
std::string fileFor(const std::string &model, const std::string &game) { return dirFor(model) + "/" + safeName(game) + ".demo"; }

std::string encode(PixelOverlayModel *m, int w, int h) {
    std::string o;
    int n = 0, pr = -1, pg = -1, pb = -1;
    auto flush = [&]() {
        if (n) {
            o += (char)n;
            o += (char)pr;
            o += (char)pg;
            o += (char)pb;
        }
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            int r, g, b;
            m->getOverlayPixelValue(x, y, r, g, b);
            if (r == pr && g == pg && b == pb && n < 255) {
                ++n;
            } else {
                flush();
                pr = r;
                pg = g;
                pb = b;
                n = 1;
            }
        }
    }
    flush();
    return o;
}

void decode(PixelOverlayModel *m, int w, int h, const std::string &rle) {
    int i = 0;
    for (size_t k = 0; k + 4 <= rle.size(); k += 4) {
        const int n = (unsigned char)rle[k];
        const int r = (unsigned char)rle[k + 1], g = (unsigned char)rle[k + 2], b = (unsigned char)rle[k + 3];
        for (int j = 0; j < n && i < w * h; ++j, ++i) {
            m->setOverlayPixelValue(i % w, i / w, r, g, b);
        }
    }
}

// --------------------------------------------------------------- the file
void put32(std::string &o, uint32_t v) {
    for (int k = 0; k < 4; ++k) o += (char)((v >> (8 * k)) & 255);
}
void putStr(std::string &o, const std::string &s) {
    o += (char)std::min<size_t>(s.size(), 255);
    o += s.substr(0, 255);
}
bool getStr(std::istream &in, std::string &s) {
    char n;
    if (!in.get(n)) return false;
    s.resize((unsigned char)n);
    return !n || (bool)in.read(&s[0], (unsigned char)n);
}
bool get32(std::istream &in, uint32_t &v) {
    unsigned char b[4];
    if (!in.read((char *)b, 4)) return false;
    v = b[0] | (b[1] << 8) | (b[2] << 16) | ((uint32_t)b[3] << 24);
    return true;
}

// The header: MAGIC, then width, height, frame count, total ms and the game's
// name (length first); then each frame's ms, length and bytes, and its
// sounds: how many, then each one's stop flag, game, name and gain (x1000).
bool readHeader(std::istream &in, Recording &r, uint32_t &count, double &secs) {
    char magic[sizeof(MAGIC) - 1];
    uint32_t w, h, ms, len;
    if (!in.read(magic, sizeof(magic)) || std::memcmp(magic, MAGIC, sizeof(magic)) != 0 ||
        !get32(in, w) || !get32(in, h) || !get32(in, count) || !get32(in, ms) || !get32(in, len) || len > 200) {
        return false;
    }
    r.game.resize(len);
    if (len && !in.read(&r.game[0], len)) return false;
    r.w = (int)w;
    r.h = (int)h;
    secs = ms / 1000.0;
    return true;
}
bool load(const std::string &file, Recording &r) {
    std::ifstream in(file, std::ios::binary);
    uint32_t count;
    double secs;
    if (!readHeader(in, r, count, secs) || count > 100000) {
        return false;
    }
    r.secs = secs;
    for (uint32_t i = 0; i < count; ++i) {
        Frame f;
        uint32_t len;
        if (!get32(in, f.ms) || !get32(in, len) || len > 1u << 20) return false;
        f.rle.resize(len);
        if (len && !in.read(&f.rle[0], len)) return false;
        char n;
        if (!in.get(n)) return false;
        for (int k = 0; k < (unsigned char)n; ++k) {
            char stop;
            Sound s;
            uint32_t gain;
            if (!in.get(stop) || !getStr(in, s.game) || !getStr(in, s.name) || !get32(in, gain)) return false;
            s.stop = stop != 0;
            s.gain = gain / 1000.0f;
            f.sounds.push_back(std::move(s));
        }
        r.frames.push_back(std::move(f));
    }
    return true;
}
bool save(const std::string &model, const Recording &r) {
    mkdir(FPP_DIR_MEDIA("/plugindata").c_str(), 0775);
    mkdir(FPP_DIR_MEDIA("/plugindata/fpp-arcade").c_str(), 0775);
    mkdir(FPP_DIR_MEDIA("/plugindata/fpp-arcade/demos").c_str(), 0775);
    mkdir(dirFor(model).c_str(), 0775);
    std::string o(MAGIC, sizeof(MAGIC) - 1);
    put32(o, r.w);
    put32(o, r.h);
    put32(o, (uint32_t)r.frames.size());
    put32(o, (uint32_t)(r.secs * 1000));
    put32(o, (uint32_t)r.game.size());
    o += r.game;
    for (const auto &f : r.frames) {
        put32(o, f.ms);
        put32(o, (uint32_t)f.rle.size());
        o += f.rle;
        const size_t n = std::min<size_t>(f.sounds.size(), 255);
        o += (char)n;
        for (size_t k = 0; k < n; ++k) {
            const Sound &s = f.sounds[k];
            o += (char)(s.stop ? 1 : 0);
            putStr(o, s.game);
            putStr(o, s.name);
            put32(o, (uint32_t)std::lround(std::clamp(s.gain, 0.0f, 4.0f) * 1000));
        }
    }
    const std::string file = fileFor(model, r.game), tmp = file + ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out.write(o.data(), o.size())) {
            return false;
        }
    }
    return std::rename(tmp.c_str(), file.c_str()) == 0;
}

// --------------------------------------------------------------- playing one
class DemoEffect : public RunningEffect {
public:
    DemoEffect(PixelOverlayModel *m, Recording &&r) : RunningEffect(m), rec(std::move(r)) {}

    const std::string &name() const override {
        static std::string NAME = "ArcadeDemo";
        return NAME;
    }
    const std::string &game() const { return rec.game; }
    std::atomic<bool> stopNow{false};   // ends at its next frame

    int32_t update() override {
        if (ending) {
            model->setState(PixelOverlayState(PixelOverlayState::PixelState::Disabled));
            return EFFECT_DONE;
        }
        if (next >= rec.frames.size() || stopNow) {
            for (const std::string &g : played) {
                ArcadeSound::stopAll(g, model->getName());   // the end show's music, say
            }
            model->clearOverlayBuffer();
            model->flushOverlayBuffer();
            ending = true;
            return EFFECT_AFTER_NEXT_OUTPUT;
        }
        const Frame &f = rec.frames[next++];
        decode(model, rec.w, rec.h, f.rle);
        for (const Sound &s : f.sounds) {
            if (s.stop) {
                ArcadeSound::stopAll(s.game, model->getName());
            } else {
                ArcadeSound::play(s.game, s.name, s.gain, model->getName());
                played.insert(s.game);
            }
        }
        // PRESS START for three seconds of every fifteen, from the fourth.
        const int cycle = (int)(playedMs % 15000);
        if (cycle >= 4000 && cycle < 7000) {
            pressStart();
        }
        model->flushOverlayBuffer();
        const uint32_t ms = std::clamp<uint32_t>(f.ms, 10, 2000);
        playedMs += ms;
        return (int32_t)ms;
    }

private:
    // A black box with PRESS START (or PRESS over START, if narrow) in yellow.
    void pressStart() {
        std::vector<std::string> lines = {"PRESS START"};
        if ((int)lines[0].size() * 4 + 1 > rec.w) {
            lines = {"PRESS", "START"};
        }
        int tw = 0;
        for (const auto &l : lines) tw = std::max(tw, (int)l.size() * 4 - 1);
        const int th = (int)lines.size() * 6 - 1;
        const int x0 = (rec.w - tw) / 2, y0 = (rec.h - th) / 2;
        for (int y = y0 - 1; y <= y0 + th; ++y) {
            for (int x = x0 - 1; x <= x0 + tw; ++x) {
                model->setOverlayPixelValue(x, y, 0, 0, 0);
            }
        }
        for (size_t li = 0; li < lines.size(); ++li) {
            const std::string &l = lines[li];
            const int lx = (rec.w - ((int)l.size() * 4 - 1)) / 2, ly = y0 + (int)li * 6;
            for (size_t i = 0; i < l.size(); ++i) {
                for (int py = 0; py < 5; ++py) {
                    for (int px = 0; px < 3; ++px) {
                        if (arcadeGlyph(l[i], px, py)) {
                            model->setOverlayPixelValue(lx + (int)i * 4 + px, ly + py, 255, 220, 0);
                        }
                    }
                }
            }
        }
    }

    Recording rec;
    std::set<std::string> played;   // the games' sound folders it has played from
    size_t next = 0;
    uint64_t playedMs = 0;
    bool ending = false;
};

bool startDemo(PixelOverlayModel *m, const std::string &model, const std::string &game, const std::string &overlay) {
    Recording r;
    if (!load(fileFor(model, game), r) || r.frames.empty()) {
        return false;
    }
    if (r.w != m->getWidth() || r.h != m->getHeight()) {
        LogWarn(VB_PLUGIN, "FPP Arcade: the %s demo on %s is %dx%d, the model %dx%d; not played\n", game.c_str(),
                model.c_str(), r.w, r.h, m->getWidth(), m->getHeight());
        return false;
    }
    LogInfo(VB_PLUGIN, "FPP Arcade: playing the %s demo on %s\n", game.c_str(), model.c_str());
    m->setState(PixelOverlayState(overlay == "Transparent" ? PixelOverlayState::PixelState::TransparentRGB
                                                           : PixelOverlayState::PixelState::Enabled));
    m->setRunningEffect(new DemoEffect(m, std::move(r)), 1);
    return true;
}

// --------------------------------------------------------------- recording
void finishRun(ModelState &st) {
    if (!st.cur.game.empty() && st.cur.secs >= MIN_SECS) {
        st.last = std::move(st.cur);
    }
    st.cur = Recording();
    st.sampled = false;
}

void record(ModelState &st, PixelOverlayModel *m, const std::string &game, bool paused, Clock::time_point now) {
    std::vector<Sound> sounds = takeSounds(m->getName());
    if (game != st.cur.game) {
        finishRun(st);
        st.cur.game = game;
    }
    if (game.empty() || paused || st.cur.secs >= lengthSecs) {
        st.sampled = false;   // the time on the pause menu isn't kept, nor its jingles
        return;
    }
    int dt = SAMPLE_MS;
    if (st.sampled) {
        dt = (int)std::chrono::duration_cast<std::chrono::milliseconds>(now - st.lastSample).count();
        if (dt < SAMPLE_MS - 5) {
            if (!st.cur.frames.empty()) {   // too soon for a picture: its sounds go with the last one
                auto &to = st.cur.frames.back().sounds;
                for (auto &s : sounds) {
                    if (s.game != "arcade") to.push_back(std::move(s));
                }
            }
            return;
        }
        dt = std::min(dt, 1000);
    }
    st.lastSample = now;
    st.sampled = true;
    const int w = m->getWidth(), h = m->getHeight();
    if (st.cur.frames.empty()) {
        st.cur.w = w;
        st.cur.h = h;
    }
    std::string rle = encode(m, w, h);
    Recording &r = st.cur;
    // The pause menu's jingles (sounds/arcade) aren't the game's.
    sounds.erase(std::remove_if(sounds.begin(), sounds.end(), [](const Sound &s) { return s.game == "arcade"; }),
                 sounds.end());
    if (!r.frames.empty()) {
        r.frames.back().ms += dt;   // the last picture was up until now
        r.secs += dt / 1000.0;
        if (r.frames.back().rle == rle && sounds.empty()) {
            return;
        }
    }
    r.frames.push_back({0, std::move(rle), std::move(sounds)});
}

// --------------------------------------------------------------- taking turns
void schedule(ModelState &st, const std::string &model, PixelOverlayModel *m, std::list<FPPArcadeGame *> &list,
              bool free, Clock::time_point now) {
    if (st.demoOn) {
        return;
    }
    if (idleMinutes <= 0 || !free || now - st.lastInput < std::chrono::minutes(idleMinutes)) {
        return;
    }
    if (st.everDemo && now - st.demoEnded < std::chrono::minutes(betweenMinutes)) {
        return;
    }
    if (!whenAllows(nullptr) || !ArcadeHours::isOpen(model)) {
        return;
    }
    if (needCtrl && (!st.everController || now - st.controllerSeen > CONTROLLER_FOR)) {
        return;
    }
    // The model's games in its list order (Select turns the list round).
    std::vector<FPPArcadeGame *> order(list.begin(), list.end());
    std::sort(order.begin(), order.end(), [](FPPArcadeGame *a, FPPArcadeGame *b) { return a->getIdx() < b->getIdx(); });
    std::vector<FPPArcadeGame *> have;
    for (FPPArcadeGame *g : order) {
        struct stat sb;
        if (!kinectGame(g->getName()) && stat(fileFor(model, g->getName()).c_str(), &sb) == 0) {
            have.push_back(g);
        }
    }
    if (have.empty()) {
        return;
    }
    size_t pick = 0;
    for (size_t i = 0; i < have.size(); ++i) {
        if (have[i]->getName() == st.lastDemo) {
            pick = (i + 1) % have.size();
        }
    }
    for (size_t k = 0; k < have.size(); ++k) {
        FPPArcadeGame *g = have[(pick + k) % have.size()];
        if (startDemo(m, model, g->getName(), g->overlayMode())) {
            st.lastDemo = g->getName();
            st.demoOn = st.everDemo = true;
            return;
        }
    }
}

}  // namespace

void configure(int idleMin, int betweenMin, int lengthSec) {
    std::lock_guard<std::recursive_mutex> l(lock);
    idleMinutes = std::clamp(idleMin, 0, 24 * 60);
    betweenMinutes = std::clamp(betweenMin, 0, 24 * 60);
    lengthSecs = std::clamp(lengthSec, 10, 600);
}

void configureWhen(const std::string &when, const std::string &from, const std::string &to, const std::string &showHost) {
    fromMinute = minuteOfDay(from);
    toMinute = minuteOfDay(to);
    whenMode = when == "times" ? TIMES : when == "show" ? SHOW : ALWAYS;
    std::lock_guard<std::mutex> l(watchMu);
    std::string host = showHost;
    host.erase(0, host.find_first_not_of(" \t"));
    host.erase(host.find_last_not_of(" \t") + 1);
    if (host != watchHost) {
        watchHost = host;
        showPlaying = false;
        showNote = "not asked yet";
    }
    if (whenMode == SHOW) {
        watchNow = true;   // ask now, not in a few seconds
        if (!watchRunning) {
            watchRunning = true;
            watchThread = std::thread(watchLoop);
        }
        watchCv.notify_all();
    }
}

void needController(bool need) { needCtrl = need; }

void noteController(const std::string &model) {
    if (model.empty()) {
        return;
    }
    std::lock_guard<std::recursive_mutex> l(lock);
    ModelState &st = models[model];
    st.controllerSeen = Clock::now();
    st.everController = true;
}

bool allowedNow(const std::string &model, std::string &why) {
    bool ok = whenAllows(&why);
    if (!ArcadeHours::isOpen(model)) {
        why += "; the arcade is closed (FPP Arcade Close)";
        ok = false;
    }
    if (needCtrl) {
        std::lock_guard<std::recursive_mutex> l(lock);
        auto it = models.find(model);
        const bool on = it != models.end() && it->second.everController &&
                        Clock::now() - it->second.controllerSeen <= CONTROLLER_FOR;
        why += on ? "; its controller is on" : "; no controller on for it (no pedestal taps)";
        ok = ok && on;
    }
    return ok;
}

void shutdown() {
    {
        std::lock_guard<std::mutex> l(watchMu);
        watchRunning = false;
        watchCv.notify_all();
    }
    if (watchThread.joinable()) {
        watchThread.join();
    }
}

void noteSound(const std::string &model, bool stop, const std::string &game, const std::string &name, float gain) {
    if (model.empty()) {
        return;
    }
    std::lock_guard<std::mutex> l(soundLock);
    std::vector<Sound> &v = pendingSounds[model];
    if (v.size() < 64) {   // nobody's recording takes them otherwise; don't pile up
        v.push_back({stop, game, name, gain});
    }
}

void noteInput(const std::string &model) {
    std::lock_guard<std::recursive_mutex> l(lock);
    models[model].lastInput = Clock::now();
}

void tick(std::map<std::string, std::list<FPPArcadeGame *>> &games) {
    std::lock_guard<std::recursive_mutex> l(lock);
    const auto now = Clock::now();
    for (auto &a : games) {
        if (a.second.empty()) {
            continue;
        }
        PixelOverlayModel *m = PixelOverlayManager::INSTANCE.getModel(a.first);
        if (!m) {
            continue;
        }
        ModelState &st = models[a.first];
        FPPArcadeGame *front = a.second.front();
        std::string game;
        bool paused = false, demo = false, free = false;
        {
            std::lock_guard<std::recursive_mutex> el(m->getRunningEffectMutex());
            RunningEffect *re = m->getRunningEffect();
            FPPArcadeGameEffect *e = dynamic_cast<FPPArcadeGameEffect *>(re);
            if (front->isRunning() && !kinectGame(front->getName())) {
                game = front->getName();
                paused = e && e->isPaused();
            }
            demo = re && re->name() == "ArcadeDemo";
            // Orb Pop started by itself, with nobody in front of it, is as
            // good as the sequence: it would hold the model for good. Any
            // other game on the model is being played, buttons or not.
            const bool waiting = e && e->waitingForPlayers();
            if (e && !waiting) {
                st.lastInput = now;
            }
            free = !re || re->name() == "KinectBlit" || waiting;
            // Under the model's effect lock, which FPP holds while the game
            // draws, so a picture is never caught half drawn (the score not
            // on it yet).
            record(st, m, game, paused, now);
        }
        if (st.demoOn && !demo) {
            st.demoOn = false;   // it ended
            st.demoEnded = now;
        }
        if (now - st.lastCheck >= std::chrono::seconds(1)) {
            st.lastCheck = now;
            schedule(st, a.first, m, a.second, free, now);
        }
    }
}

std::string stopDemo(const std::string &model) {
    PixelOverlayModel *m = PixelOverlayManager::INSTANCE.getModel(model);
    if (!m) {
        return "";
    }
    std::string game;
    {
        std::lock_guard<std::recursive_mutex> el(m->getRunningEffectMutex());
        DemoEffect *d = dynamic_cast<DemoEffect *>(m->getRunningEffect());
        if (!d) {
            return "";
        }
        game = d->game();
        d->stopNow = true;   // and anything put on the model now replaces it
    }
    std::lock_guard<std::recursive_mutex> l(lock);   // after the model's: tick() takes them the other way round
    ModelState &st = models[model];
    st.demoOn = false;
    st.demoEnded = Clock::now();
    return game;
}

// The run to save: the one being played, so far, if there is one, else the
// last one finished.
static const Recording *runToSave(const std::string &model) {
    auto it = models.find(model);
    if (it == models.end()) {
        return nullptr;
    }
    if (!it->second.cur.game.empty() && it->second.cur.secs >= MIN_SECS) {
        return &it->second.cur;
    }
    return it->second.last.game.empty() ? nullptr : &it->second.last;
}

Info lastRun(const std::string &model) {
    std::lock_guard<std::recursive_mutex> l(lock);
    const Recording *r = runToSave(model);
    return r ? Info{r->game, r->secs} : Info{};
}

bool saveLastRun(const std::string &model, std::string &error) {
    std::lock_guard<std::recursive_mutex> l(lock);
    const Recording *r = runToSave(model);
    if (!r) {
        error = "Nothing has been played on " + model + " since FPP started.";
        return false;
    }
    if (!save(model, *r)) {
        error = "Couldn't write " + fileFor(model, r->game);
        return false;
    }
    LogInfo(VB_PLUGIN, "FPP Arcade: saved a %.0f s %s demo for %s\n", r->secs, r->game.c_str(), model.c_str());
    return true;
}

std::vector<Info> demos(const std::string &model) {
    std::vector<Info> out;
    DIR *d = opendir(dirFor(model).c_str());
    if (!d) {
        return out;
    }
    while (struct dirent *e = readdir(d)) {
        const std::string n = e->d_name;
        if (n.size() < 6 || n.compare(n.size() - 5, 5, ".demo") != 0) {
            continue;
        }
        std::ifstream in(dirFor(model) + "/" + n, std::ios::binary);
        Recording r;
        uint32_t count;
        double secs;
        if (readHeader(in, r, count, secs)) {
            out.push_back({r.game, secs});
        }
    }
    closedir(d);
    std::sort(out.begin(), out.end(), [](const Info &a, const Info &b) { return a.game < b.game; });
    return out;
}

bool remove(const std::string &model, const std::string &game) {
    stopDemo(model);
    return std::remove(fileFor(model, game).c_str()) == 0;
}

bool play(const std::string &model, const std::string &game, const std::string &overlay) {
    PixelOverlayModel *m = PixelOverlayManager::INSTANCE.getModel(model);
    if (!m) {
        return false;
    }
    std::lock_guard<std::recursive_mutex> l(lock);
    if (!startDemo(m, model, game, overlay)) {
        return false;
    }
    ModelState &st = models[model];
    st.demoOn = st.everDemo = true;
    st.lastDemo = game;
    return true;
}

}  // namespace ArcadeDemo
