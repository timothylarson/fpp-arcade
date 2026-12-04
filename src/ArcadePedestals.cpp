#include <fpp-pch.h>

#include "ArcadePedestals.h"

#include <algorithm>
#include <arpa/inet.h>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <deque>
#include <fcntl.h>
#include <ifaddrs.h>
#include <map>
#include <mutex>
#include <net/if.h>
#include <netdb.h>
#include <random>
#include <set>
#include <sstream>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

#include "log.h"

namespace ArcadePedestals {

// ------------------------------------------------------------------ taps

void TapReader::endBurst() {
    const bool good = !spoilt && count >= 1 && count <= MAX_PEDESTAL;
    const int64_t since = burstStart - lastBurstStart;
    if (good && count == candidate && since >= EVERY_MIN_MS && since <= EVERY_MAX_MS) {
        current = count;   // the same count, on the speaker's beat
    }
    if (good) {
        if (count == current) {
            lastGood = burstStart;
        }
        candidate = count;
        lastBurstStart = burstStart;
    } else {
        candidate = 0;
    }
    count = 0;
    spoilt = false;
}

void TapReader::edge(bool pressed, int64_t ms) {
    if (pressed) {
        if (count > 0 && ms - lastPress > BURST_GAP_MS) {
            endBurst();
        }
        if (count == 0) {
            burstStart = ms;
        }
        ++count;
        lastPress = ms;
        down = true;
    } else if (down) {
        down = false;
        if (ms - lastPress > TAP_MAX_MS) {
            spoilt = true;   // held: a person, not the speaker
        }
    }
}

bool TapReader::poll(int64_t ms) {
    if (count > 0 && !down && ms - lastPress > BURST_GAP_MS) {
        endBurst();
    }
    if (current && ms - lastGood > FORGET_MS) {
        current = 0;
        candidate = 0;
    }
    const bool changed = current != reported;
    reported = current;
    return changed;
}

// ------------------------------------------------------------------ the players

namespace {

constexpr int PORT = 5571;                 // ArcadeSound's listener: the speakers' port
constexpr auto KEEP_PEDESTAL = std::chrono::minutes(10);
constexpr auto LOOKUP_EVERY = std::chrono::seconds(30);

std::mutex mu;
std::atomic<int> tapButtonNo{0};
std::string peersSetting;                  // as typed
std::vector<sockaddr_in> peerAddrs;        // looked up, plus the broadcast addresses
std::vector<std::string> peerNotes;        // for the page: each name and what it is
struct Mine {
    std::string model;
    std::chrono::steady_clock::time_point seen;
};
std::map<int, Mine> mine;                  // this player's pedestals
Runner runner;

std::mutex lookupMu;
std::condition_variable lookupCv;
std::thread lookupThread;
bool lookupRunning = false, lookupNow = false;

int sendSock = -1;
uint32_t senderId = 0;
std::atomic<uint32_t> seq{0};

std::mutex seenMu;
std::set<std::string> seenKeys;            // sender:seq of input already played, against
std::deque<std::string> seenOrder;         // the copies and the broadcast's

std::vector<std::string> splitPeers(const std::string &s) {
    std::vector<std::string> out;
    std::string cur;
    for (char c : s + " ") {
        if (c == ',' || c == ' ' || c == ';' || c == '\t' || c == '\n') {
            if (!cur.empty() && std::find(out.begin(), out.end(), cur) == out.end()) {
                out.push_back(cur);
            }
            cur.clear();
        } else {
            cur += c;
        }
    }
    return out;
}

// Off the main loop: a name of a player that's switched off can take seconds
// to fail, and a button press mustn't wait on it.
void lookupLoop() {
    std::unique_lock<std::mutex> l(lookupMu);
    while (lookupRunning) {
        l.unlock();
        std::string setting;
        {
            std::lock_guard<std::mutex> g(mu);
            setting = peersSetting;
        }
        std::vector<sockaddr_in> addrs;
        std::vector<std::string> notes;
        auto add = [&](const sockaddr_in &a) {
            for (const auto &b : addrs) {
                if (b.sin_addr.s_addr == a.sin_addr.s_addr) {
                    return;
                }
            }
            addrs.push_back(a);
        };
        for (const std::string &name : splitPeers(setting)) {
            addrinfo hints{}, *res = nullptr;
            hints.ai_family = AF_INET;
            hints.ai_socktype = SOCK_DGRAM;
            if (getaddrinfo(name.c_str(), nullptr, &hints, &res) == 0 && res) {
                sockaddr_in a = *(sockaddr_in *)res->ai_addr;
                a.sin_port = htons(PORT);
                add(a);
                char ip[INET_ADDRSTRLEN];
                inet_ntop(AF_INET, &a.sin_addr, ip, sizeof(ip));
                notes.push_back(name + (name == ip ? std::string() : " (" + std::string(ip) + ")"));
                freeaddrinfo(res);
            } else {
                notes.push_back(name + " (not found)");
            }
        }
        // And this network's broadcast address(es), for players on the same
        // network that aren't in the setting.
        ifaddrs *ifs = nullptr;
        if (getifaddrs(&ifs) == 0) {
            for (ifaddrs *i = ifs; i; i = i->ifa_next) {
                if (i->ifa_addr && i->ifa_addr->sa_family == AF_INET && (i->ifa_flags & IFF_BROADCAST) &&
                    !(i->ifa_flags & IFF_LOOPBACK) && i->ifa_broadaddr) {
                    sockaddr_in a = *(sockaddr_in *)i->ifa_broadaddr;
                    a.sin_family = AF_INET;
                    a.sin_port = htons(PORT);
                    add(a);
                }
            }
            freeifaddrs(ifs);
        }
        {
            std::lock_guard<std::mutex> g(mu);
            peerAddrs = addrs;
            peerNotes = notes;
        }
        l.lock();
        lookupCv.wait_for(l, LOOKUP_EVERY, [] { return !lookupRunning || lookupNow; });
        lookupNow = false;
    }
}

void startLookups() {
    std::lock_guard<std::mutex> l(lookupMu);
    if (lookupRunning) {
        lookupNow = true;
        lookupCv.notify_all();
        return;
    }
    lookupRunning = true;
    lookupThread = std::thread(lookupLoop);
}

void openSendSocket() {
    if (sendSock >= 0) {
        return;
    }
    sendSock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sendSock >= 0) {
        int yes = 1;
        setsockopt(sendSock, SOL_SOCKET, SO_BROADCAST, &yes, sizeof(yes));
        fcntl(sendSock, F_SETFD, FD_CLOEXEC);
    }
    std::random_device rd;
    senderId = rd() ? rd() : 1;
}

// Whether a copy of this input has been played already, and remembers it.
bool seenBefore(const std::string &key) {
    std::lock_guard<std::mutex> l(seenMu);
    if (!seenKeys.insert(key).second) {
        return true;
    }
    seenOrder.push_back(key);
    while (seenOrder.size() > 512) {
        seenKeys.erase(seenOrder.front());
        seenOrder.pop_front();
    }
    return false;
}

}  // namespace

void configure(const Json::Value &cfg) {
    {
        std::lock_guard<std::mutex> l(mu);
        peersSetting = cfg.isObject() ? cfg.get("peers", "").asString() : "";
        tapButtonNo = cfg.isObject() ? std::clamp(cfg.get("tapButton", 0).asInt(), 0, 31) : 0;
        openSendSocket();
    }
    startLookups();
}

int tapButton() { return tapButtonNo; }

void noteSpeaker(int pedestal, const std::string &model) {
    if (pedestal < 1 || pedestal > TapReader::MAX_PEDESTAL || model.empty()) {
        return;
    }
    std::lock_guard<std::mutex> l(mu);
    auto it = mine.find(pedestal);
    if (it == mine.end() || it->second.model != model) {
        LogInfo(VB_PLUGIN, "FPP Arcade: pedestal %d plays %s on this player\n", pedestal, model.c_str());
    }
    mine[pedestal] = {model, std::chrono::steady_clock::now()};
}

std::string localModel(int pedestal) {
    std::lock_guard<std::mutex> l(mu);
    auto it = mine.find(pedestal);
    if (it == mine.end()) {
        return "";
    }
    if (std::chrono::steady_clock::now() - it->second.seen > KEEP_PEDESTAL) {
        mine.erase(it);
        return "";
    }
    return it->second.model;
}

void relay(int pedestal, const std::string &command, const std::string &arg, int value) {
    std::vector<sockaddr_in> to;
    int s;
    {
        std::lock_guard<std::mutex> l(mu);
        to = peerAddrs;
        s = sendSock;
    }
    if (s < 0 || command.find_first_of("| ") != std::string::npos || arg.find('|') != std::string::npos) {
        return;
    }
    char head[64];
    snprintf(head, sizeof(head), "FAS-INPUT 1 %08x %u %d ", senderId, ++seq, pedestal);
    const std::string msg = head + command + "|" + arg + "|" + std::to_string(value);
    // Twice: a lost Released would leave a button held down on the other screen.
    for (int copy = 0; copy < 2; ++copy) {
        for (const auto &a : to) {
            sendto(s, msg.data(), msg.size(), 0, (const sockaddr *)&a, sizeof(a));
        }
    }
}

void setRunner(Runner r) {
    std::lock_guard<std::mutex> l(mu);
    runner = std::move(r);
}

void received(const char *msg, const sockaddr_in &) {
    // FAS-INPUT 1 <sender> <seq> <pedestal> <command>|<arg>|<value>
    if (strncmp(msg, "FAS-INPUT 1 ", 12) != 0) {
        return;
    }
    char sender[16] = {0};
    unsigned n = 0;
    int pedestal = 0, used = 0;
    if (sscanf(msg + 12, "%15s %u %d %n", sender, &n, &pedestal, &used) < 3 || used <= 0) {
        return;
    }
    if (strtoul(sender, nullptr, 16) == senderId) {
        return;   // our own, back through the broadcast
    }
    const std::string rest = msg + 12 + used;
    const size_t a = rest.find('|'), b = rest.rfind('|');
    if (a == std::string::npos || b == a) {
        return;
    }
    const std::string command = rest.substr(0, a), arg = rest.substr(a + 1, b - a - 1);
    const int value = atoi(rest.c_str() + b + 1);
    const std::string model = localModel(pedestal);
    if (model.empty() || seenBefore(std::string(sender) + ":" + std::to_string(n))) {
        return;   // not ours, or a copy
    }
    Runner r;
    {
        std::lock_guard<std::mutex> l(mu);
        r = runner;
    }
    if (r) {
        r(model, command, arg, value);
    }
}

std::string statusJson() {
    auto esc = [](const std::string &s) {
        std::string o;
        for (char c : s) {
            if (c == '"' || c == '\\') {
                o += '\\';
            }
            if ((unsigned char)c >= 0x20) {
                o += c;
            }
        }
        return o;
    };
    const auto now = std::chrono::steady_clock::now();
    std::lock_guard<std::mutex> l(mu);
    std::string o = "{\"tapButton\":" + std::to_string(tapButtonNo) + ",\"mine\":[";
    bool first = true;
    for (const auto &[p, m] : mine) {
        if (now - m.seen > KEEP_PEDESTAL) {
            continue;
        }
        o += std::string(first ? "" : ",") + "{\"pedestal\":" + std::to_string(p) + ",\"model\":\"" + esc(m.model) +
             "\",\"secondsAgo\":" + std::to_string(std::chrono::duration_cast<std::chrono::seconds>(now - m.seen).count()) +
             "}";
        first = false;
    }
    o += "],\"peers\":[";
    first = true;
    for (const auto &p : peerNotes) {
        o += std::string(first ? "" : ",") + "\"" + esc(p) + "\"";
        first = false;
    }
    return o + "]}";
}

void shutdown() {
    {
        std::lock_guard<std::mutex> l(lookupMu);
        lookupRunning = false;
        lookupCv.notify_all();
    }
    if (lookupThread.joinable()) {
        lookupThread.join();
    }
    std::lock_guard<std::mutex> l(mu);
    runner = nullptr;
    if (sendSock >= 0) {
        close(sendSock);
        sendSock = -1;
    }
}

}  // namespace ArcadePedestals
