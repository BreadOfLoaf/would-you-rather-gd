#pragma once

#include <Geode/Geode.hpp>

#include <functional>
#include <string>
#include <string_view>
#include <vector>

namespace wyr {

// -------------------------------------------------------------- options --

enum class Kind {
    Curse,    // makes the run harder
    Blessing, // helps you
    Chaos,    // mostly funny / cosmetic
};

struct Option {
    char const* id;
    char const* name;        // big text on the card
    char const* description; // small text under it
    Kind kind;
    bool oneShot = false;    // happens once when picked (Cleanse, Reroll) instead of staying active
    char const* conflictsWith = nullptr; // can't be active together with this option
};

std::vector<Option> const& allOptions();
Option const* findOption(std::string_view id);

// ------------------------------------------------------------------ run --

struct LogEntry {
    std::string level;
    std::string optionA;
    std::string optionB;
    int picked = 0; // 0 = A, 1 = B
};

struct Run {
    std::vector<std::string> active; // stacked effects, in the order you picked them
    std::vector<std::string> used;   // everything ever picked (can't be picked again)
    std::vector<LogEntry> log;
    int rerolls = 0;
    std::string lastLevel;           // level that last showed a prompt
};

Run& run();
void saveRun();
void resetRun();

bool isActive(std::string_view id);
void activate(std::string_view id);
void deactivate(std::string_view id);

// Two different options that can still be picked right now. Empty if the
// pool has run dry.
std::vector<Option const*> drawPair();

bool freestyle(); // safe mode: nothing gets saved

// ---------------------------------------------------------------- popups --

// The big red-vs-blue choice. onDone runs after the pick (and any follow-up
// like Cleanse) has been applied.
void showChoice(std::string levelName, std::function<void()> onDone);
void showRunLog();
void showDebug(std::function<void()> onClose); // pick any choice (Debug mode)
bool debugMode();

void playSound(char const* file);

} // namespace wyr
