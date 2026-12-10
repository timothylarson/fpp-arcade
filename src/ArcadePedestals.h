#pragma once
// Which pedestal a controller is, and getting its buttons to that pedestal's
// screen whichever player's receiver it joined.
//
// The pedestals' controllers are 2.4 GHz pads, each with a USB receiver on one
// FPP player. A pad goes back to the receiver it last used, but when that one
// isn't there (its player restarting) it joins any free receiver in range and
// keeps it - so after a restart two pedestals can be playing each other's
// screens, and the receivers can't say which pad is which.
//
// Each pedestal's controller speaker (speaker/ArcadeSpeaker, firmware 1.9 and
// later) is wired to its pad's X button, which the pedestals don't use, and
// every two seconds taps X as many times as its pedestal number (1-9). Its
// hello tells its own player that number and the model it plays for. So:
//
//   - A player reads the taps on each of its controllers (TapReader) and knows
//     which pedestal each one is.
//   - A pedestal whose speaker says hello here plays this player's model for
//     it, whichever of this player's controllers it's on.
//   - A pedestal that isn't this player's has its arcade input sent to the
//     other players (relay()), and the one whose speaker it is plays it:
//       "FAS-INPUT 1 <sender> <seq> <pedestal> <command>|<arg>|<value>"
//     to UDP 5571 (the speakers' port; ArcadeSound's listener passes these
//     on to received()), sent twice, to each player in the Other players
//     setting and to the local network's broadcast address. command is
//     Button, Axis or Select, with FPP Arcade's argument (a button such as
//     "Start - Pressed", an axis, a game number) and the axis value; or On,
//     every two seconds while the pedestal taps there, saying its controller
//     is on (for the demos; a player older than that ignores it).
//   - A controller with no taps (no speaker wired to it, or switched off)
//     works as its mapping on the Controllers page says, as before.

#include <cstdint>
#include <functional>
#include <string>

namespace Json {
class Value;
}
struct sockaddr_in;

namespace ArcadePedestals {

// One controller's taps. A burst is presses less than BURST_GAP_MS apart,
// each let go within TAP_MAX_MS (a person's press is longer). The same count
// in two bursts a speaker's two seconds apart sets the pedestal, so a tap lost
// to the radio, or someone pressing X, doesn't move a controller to another
// screen; no burst for FORGET_MS and it's no pedestal again (switched off, or
// another controller has the receiver).
class TapReader {
public:
    static constexpr int64_t BURST_GAP_MS = 300;
    static constexpr int64_t TAP_MAX_MS = 150;
    static constexpr int64_t EVERY_MIN_MS = 1500, EVERY_MAX_MS = 2600;   // the speaker taps every 2 s
    static constexpr int64_t FORGET_MS = 7000;
    static constexpr int MAX_PEDESTAL = 9;

    // The tap button went down (pressed) or up, at ms on a steady clock.
    void edge(bool pressed, int64_t ms);
    // Ends a burst that's over and forgets a pedestal that's stopped tapping;
    // true if pedestal() changed since the last call.
    bool poll(int64_t ms);
    int pedestal() const { return current; }

private:
    void endBurst();
    int64_t burstStart = 0, lastPress = 0, lastBurstStart = -100000, lastGood = 0;
    bool down = false, spoilt = false;
    int count = 0;       // taps in the burst under way
    int candidate = 0;   // the last good burst's count
    int current = 0, reported = 0;
};

// The "pedestals" object of plugin.fpp-arcade.json: peers (the other players,
// names or addresses separated by commas or spaces) and tapButton (the
// controller button the taps arrive on, as the Controllers page numbers it;
// default 0, the SNES pads' X).
void configure(const Json::Value &cfg);
int tapButton();

// A speaker on this player said hello with its pedestal number. Kept for ten
// minutes after its last hello, so a speaker that drops off the Wi-Fi for a
// while doesn't take its pedestal's controls with it.
void noteSpeaker(int pedestal, const std::string &model);
// The model a pedestal plays on this player; "" if it isn't this player's.
std::string localModel(int pedestal);

// Arcade input for a pedestal that isn't this player's, to the other players.
void relay(int pedestal, const std::string &command, const std::string &arg, int value);

// What received() does with input for one of this player's pedestals: model,
// then command, arg and value as relay() took them. Runs on ArcadeSound's
// listener thread. Set to nullptr before the plugin goes.
using Runner = std::function<void(const std::string &, const std::string &, const std::string &, int)>;
void setRunner(Runner r);
// A FAS-INPUT datagram, from ArcadeSound's listener.
void received(const char *msg, const sockaddr_in &from);

// For the Arcade Games page: this player's pedestals and the other players.
std::string statusJson();

// Stops the name lookups' thread. Called before FPP unloads the plugin.
void shutdown();

}  // namespace ArcadePedestals
