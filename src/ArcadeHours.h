#pragma once
// Open and closed: the arcade's hours, set by two FPP commands (FPP Arcade
// Open, FPP Arcade Close) so they can go in FPP's schedule, or in a playlist,
// like anything else the show does.
//
// Closing a model:
//   - a game being played may finish, for up to the command's minutes; no new
//     one starts (a title, a demo, or Orb Pop waiting for people stops at once);
//   - then the message (THANKS FOR PLAYING!) is on the model until the
//     command's minutes after the close are up - through the post show, say;
//   - then the model is the show's again. Buttons do nothing but bring up the
//     closed message (GAMES CLOSED) for a few seconds; no demos, and Orb Pop
//     doesn't start itself.
// Opening puts everything back as it was.
//
// A command names one model, or none for every model with games. The state is
// kept in media/plugindata/fpp-arcade/hours.json, so fppd restarting doesn't
// reopen a closed arcade (or close an open one). With no command ever run,
// the arcade is open, as it always was.
//
// Of models that overlap (the wall and its Left and Right halves), the
// message goes on the largest one only.

#include <list>
#include <map>
#include <string>
#include <vector>

class FPPArcadeGame;

namespace ArcadeHours {

struct CloseOptions {
    std::string message = "THANKS FOR PLAYING!";
    int thanksMinutes = 5;                        // the message stays up this long after the close; 0: no message
    int finishMinutes = 2;                        // a game being played may go on this long; 0: it stops at once
    std::string closedMessage = "GAMES CLOSED";   // a button's answer once closed; blank: nothing
};

// Reads the saved state (plugin start).
void load();

// model "": every model.
void open(const std::string &model);
void close(const std::string &model, const CloseOptions &o);

// Fully open: demos may play, and Orb Pop may start itself.
bool isOpen(const std::string &model);

// A button or axis for a model's games (front first). True if the games may
// have it. Closed, a press (not a release) brings up the closed message.
bool takesInput(std::list<FPPArcadeGame *> &games, bool pressed);

// Call often, with every model's games: lets games finish, and puts the
// message up and takes it down.
void tick(std::map<std::string, std::list<FPPArcadeGame *>> &games);

// Each model with games: its state (open, finishing, thanks or closed), since
// when, until when (Unix seconds; 0: no end), and its message.
struct Status {
    std::string model, state, message;
    long long since = 0, until = 0;
};
std::vector<Status> status(std::map<std::string, std::list<FPPArcadeGame *>> &games);

}  // namespace ArcadeHours
