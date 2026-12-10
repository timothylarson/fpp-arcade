#pragma once
// Demos: recordings of real games that play on a model nobody has used for a
// while, to show passers-by what the wall does.
//
// Every game played is recorded as it looks and sounds on the wall - the
// model's pixels, about 25 times a second, and the sounds it plays - from its
// start, for the Demo length (not its title, nor its pause menu). The last
// run on each model is kept in memory until the next one, and the Arcade
// Games page saves it as that game's demo on that model, in
// media/plugindata/fpp-arcade/demos/<model>/<game>.demo. A recording plays
// back exactly as it was, whatever the game's code has done since; it only
// needs the model to be the same size.
//
// With Demos on, a model nobody has played on for the idle time (no button,
// and no game on it but one waiting for players), and that is showing nothing
// of the arcade's (the sequence, or the Kinect picture) or only Orb Pop's
// ambient mode with nobody in view, plays its games' demos in turn, in the
// order of its game list, a PRESS START box coming up over them now and then.
// Any button on the model stops the demo and shows that game's title, ready
// to play. Orb Pop, set to start automatically, comes back after it. The
// When setting can hold them to set times, or to while the show is playing.
//
// Orb Pop and Shape Fit aren't recorded: they play the Kinect's people, and a
// recording of strangers' silhouettes isn't a demo.

#include <list>
#include <map>
#include <string>
#include <vector>

class FPPArcadeGame;
class PixelOverlayModel;

namespace ArcadeDemo {

// The Demos settings: start after idleMin minutes with nobody playing (0: no
// demos), wait betweenMin minutes of the sequence between one demo and the
// next (0: one after another), and record the first lengthSecs of a game.
void configure(int idleMin, int betweenMin, int lengthSecs);

// When demos may start at all (the Demos "When" setting), so a player left on
// in the day or overnight doesn't play them to an empty street:
//   "always" - any time (as before);
//   "times"  - from..to, local "HH:MM", going past midnight if to is earlier;
//   "show"   - only while the show is playing: while the FPP player at
//              showHost (blank: this one) is playing a playlist or sequence,
//              asked every few seconds. Can't reach it: no demos.
// A demo already playing finishes; none starts after it.
void configureWhen(const std::string &when, const std::string &from, const std::string &to, const std::string &showHost);
// With need on, demos also wait for a controller to be on for the model:
// a pedestal's controller whose speaker is tapping its number
// (ArcadePedestals.h), heard by this player or passed on by another whose
// receiver it joined. noteController() says one is, every couple of seconds;
// one not heard of for 10 seconds is off. A controller without taps can't be
// told on from off, so it doesn't count.
void needController(bool need);
void noteController(const std::string &model);
// Whether demos may start on a model now, and why, for the Arcade Games page.
bool allowedNow(const std::string &model, std::string &why);
// Stops the show watcher's thread (plugin unload).
void shutdown();

// A sound played (or stopped, every one of game's, or all if game is "") on a
// model, from ArcadeSound: a run being recorded there keeps it.
void noteSound(const std::string &model, bool stop, const std::string &game, const std::string &name, float gain);

// A button on a model: it's in use, so no demo for the idle time.
void noteInput(const std::string &model);

// Call often (every 40 ms or so) with every model's games, front first: it
// records what's running and starts and ends demos.
void tick(std::map<std::string, std::list<FPPArcadeGame *>> &games);

// If a demo is playing on this model, stop it and give back its game's name
// (else "").
std::string stopDemo(const std::string &model);

struct Info {
    std::string game;
    double seconds = 0;
};
// The run Save would keep on a model: the game being played, so far, or else
// the last one played (game "" if none).
Info lastRun(const std::string &model);
// Save that run as its game's demo on the model; false and a reason if not.
bool saveLastRun(const std::string &model, std::string &error);
// A model's saved demos.
std::vector<Info> demos(const std::string &model);
bool remove(const std::string &model, const std::string &game);
// Play a model's saved demo for a game now (from the Arcade Games page).
bool play(const std::string &model, const std::string &game, const std::string &overlay);

}  // namespace ArcadeDemo
