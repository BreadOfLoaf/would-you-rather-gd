#include "WYR.hpp"

#include <algorithm>
#include <random>

using namespace geode::prelude;

namespace wyr {

// ------------------------------------------------------------- options --

std::vector<Option> const& allOptions() {
    static std::vector<Option> const options = {
        // ---------------------------------------------------- curses --
        { "speed", "Game Speed x1.1", "Everything runs 10% faster, music included.", Kind::Curse },
        { "randomizer", "Gamemode Randomizer", "Every 10 seconds you turn into a random gamemode.", Kind::Curse, false, "start-wave" },
        { "start-wave", "Start As Wave", "Every level starts in wave.", Kind::Curse, false, "randomizer" },
        { "ship-wave", "Ships Become Waves", "Every ship portal turns you into a wave instead.", Kind::Curse },
        { "lying-progress", "Lying Progress Bar", "The percentage lies to you. A lot.", Kind::Curse },
        { "meteors", "Meteor Shower", "Meteors rain down on the level. Watch for their shadows.", Kind::Curse },
        { "snacks", "Snack Run", "Snacks float ahead of you. Miss 3 in one attempt and you starve.", Kind::Curse },
        { "random-portals", "Surprise Portals", "Random portals pop up right in front of you. A way back follows.", Kind::Curse },
        { "earthquake", "Earthquake", "About every 30 seconds the ground rumbles, then the whole screen shakes.", Kind::Curse },
        { "mirror", "Mirror Mode", "Every level is mirrored, like a mirror portal at the start.", Kind::Curse, false, "fog" },
        { "tunnel-vision", "Tunnel Vision", "Everything goes dark except a circle around you. It shrinks.", Kind::Curse },
        { "fog", "Fog", "A thick fog hides what's coming. You see things late.", Kind::Curse, false, "mirror" },
        { "blackouts", "Blackouts", "Every so often the lights flicker... then go out for a moment.", Kind::Curse },
        { "jumping-spikes", "Jumping Spikes", "Spikes ahead of you shake, then jump.", Kind::Curse },
        { "chaser", "The Monster", "Every time you die, a monster shows up and eats you.", Kind::Chaos },

        // ------------------------------------------------- blessings --
        { "shield", "Shield", "Survive one hit. Recharges 30 seconds after use.", Kind::Blessing },
        { "cleanse", "Cleanse", "Remove one curse of your choice.", Kind::Blessing, true },
        { "reroll", "Reroll", "Reroll one future Would You Rather.", Kind::Blessing, true },
        { "laser-eyes", "Laser Eyes", "Your eyes zap the next spike in front of you. Recharges 30 seconds after use.", Kind::Blessing },
        { "spikey-friend", "Spikey Friend", "A little spike buddy follows you and eats a spike now and then.", Kind::Blessing },
        { "second-wind", "Second Wind", "Once per attempt, death doesn't stick: you rewind 2 seconds and keep going.", Kind::Blessing },
        { "double-jump", "Double Jump", "Jump in mid-air as a cube. Recharges 30 seconds after use.", Kind::Blessing },

        // ----------------------------------------------------- chaos --
        { "random-orbs", "Random Orbs", "Orbs pop up in front of you. Tap them like real ones.", Kind::Chaos },
        { "random-icon", "Random Icon", "A random icon every death (your real icon is safe).", Kind::Chaos },
        { "rgb", "RGB Mode", "Your icon cycles through the rainbow.", Kind::Chaos },
        { "crowd", "Crowd Cheers", "A crowd cheers every time you beat a level.", Kind::Chaos },
        { "shadow-clone", "Shadow Clone", "A ghost of your last attempt plays alongside you.", Kind::Chaos },
        { "googly-eyes", "Googly Eyes", "Your icon gets googly eyes. That's it.", Kind::Chaos },
        { "narrator", "Backseat Narrator", "Someone has opinions about every death.", Kind::Chaos },
        { "bouncy-death", "Bouncy Death", "When you die, your icon bounces away.", Kind::Chaos },
        { "robtop", "RobTop Pops Up", "RobTop drops by now and then to say hi.", Kind::Chaos },
    };
    return options;
}

Option const* findOption(std::string_view id) {
    for (auto const& opt : allOptions()) {
        if (id == opt.id) return &opt;
    }
    return nullptr;
}

// ----------------------------------------------------------------- run --

namespace {

std::mt19937& rng() {
    static std::mt19937 gen { std::random_device{}() };
    return gen;
}

std::string join(std::vector<std::string> const& items, char sep) {
    std::string out;
    for (auto const& item : items) {
        if (!out.empty()) out += sep;
        out += item;
    }
    return out;
}

std::vector<std::string> splitNonEmpty(std::string const& text, char sep) {
    std::vector<std::string> out;
    for (auto part : utils::string::split(text, std::string(1, sep))) {
        if (!part.empty()) out.emplace_back(part);
    }
    return out;
}

bool contains(std::vector<std::string> const& list, std::string_view id) {
    return std::find(list.begin(), list.end(), id) != list.end();
}

Run load() {
    Run r;
    auto mod = Mod::get();
    r.active = splitNonEmpty(mod->getSavedValue<std::string>("active", ""), ',');
    r.used = splitNonEmpty(mod->getSavedValue<std::string>("used", ""), ',');
    r.rerolls = static_cast<int>(mod->getSavedValue<int64_t>("rerolls", 0));
    r.lastLevel = mod->getSavedValue<std::string>("last-level", "");
    for (auto const& line : splitNonEmpty(mod->getSavedValue<std::string>("log", ""), '\n')) {
        auto parts = utils::string::split(line, "\t");
        if (parts.size() < 4) continue;
        r.log.push_back({ std::string(parts[0]), std::string(parts[1]), std::string(parts[2]), parts[3] == "1" ? 1 : 0 });
    }
    return r;
}

} // namespace

Run& run() {
    static Run r = load();
    return r;
}

void saveRun() {
    auto& r = run();
    auto mod = Mod::get();
    mod->setSavedValue<std::string>("active", join(r.active, ','));
    mod->setSavedValue<std::string>("used", join(r.used, ','));
    mod->setSavedValue<int64_t>("rerolls", r.rerolls);
    mod->setSavedValue<std::string>("last-level", r.lastLevel);
    std::string log;
    for (auto const& e : r.log) {
        log += fmt::format("{}\t{}\t{}\t{}\n", e.level, e.optionA, e.optionB, e.picked);
    }
    mod->setSavedValue<std::string>("log", log);
}

void resetRun() {
    run() = Run {};
    saveRun();
}

bool isActive(std::string_view id) {
    return contains(run().active, id);
}

void activate(std::string_view id) {
    auto& r = run();
    if (!contains(r.used, id)) r.used.emplace_back(id);
    auto opt = findOption(id);
    if (opt && !opt->oneShot && !contains(r.active, id)) r.active.emplace_back(id);
}

void deactivate(std::string_view id) {
    auto& a = run().active;
    a.erase(std::remove(a.begin(), a.end(), id), a.end());
}

std::vector<Option const*> drawPair() {
    auto const& r = run();
    bool anyCurse = std::any_of(r.active.begin(), r.active.end(), [](std::string const& id) {
        auto opt = findOption(id);
        return opt && opt->kind == Kind::Curse;
    });

    std::vector<Option const*> pool;
    for (auto const& opt : allOptions()) {
        if (contains(r.used, opt.id)) continue;                                  // picked before
        if (opt.conflictsWith && contains(r.active, opt.conflictsWith)) continue; // clashes with an active one
        if (std::string_view(opt.id) == "cleanse" && !anyCurse) continue;        // nothing to remove yet
        pool.push_back(&opt);
    }
    std::shuffle(pool.begin(), pool.end(), rng());

    std::vector<Option const*> pair;
    for (auto opt : pool) {
        if (pair.size() == 2) break;
        // Never offer two options that clash with each other.
        if (pair.size() == 1 && pair[0]->conflictsWith && std::string_view(pair[0]->conflictsWith) == opt->id) continue;
        pair.push_back(opt);
    }
    if (pair.size() < 2) pair.clear();
    return pair;
}

void playSound(char const* file) {
    if (auto engine = FMODAudioEngine::sharedEngine()) engine->playEffect(file);
}

} // namespace wyr
