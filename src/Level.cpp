#include "WYR.hpp"

#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PlayerObject.hpp>

#include <Geode/ui/NineSlice.hpp>
#include <random>

using namespace geode::prelude;

namespace {

using namespace wyr;

std::mt19937& rng() {
    static std::mt19937 gen { std::random_device{}() };
    return gen;
}

int randInt(int lo, int hi) {
    return std::uniform_int_distribution<int>(lo, hi)(rng());
}

float randf(float lo, float hi) {
    return std::uniform_real_distribution<float>(lo, hi)(rng());
}

ccColor3B hsv(float h) {
    h = std::fmod(h, 1.f) * 6.f;
    float x = 1.f - std::abs(std::fmod(h, 2.f) - 1.f);
    float r = 0, g = 0, b = 0;
    switch (static_cast<int>(h)) {
        case 0: r = 1; g = x; break;
        case 1: r = x; g = 1; break;
        case 2: g = 1; b = x; break;
        case 3: g = x; b = 1; break;
        case 4: r = x; b = 1; break;
        default: r = 1; b = x; break;
    }
    return { static_cast<GLubyte>(r * 255), static_cast<GLubyte>(g * 255), static_cast<GLubyte>(b * 255) };
}

// -------------------------------------------------------------- speed --

void setSpeed(bool fast) {
    float speed = fast ? 1.1f : 1.f;
    CCDirector::get()->getScheduler()->setTimeScale(speed);
    if (auto engine = FMODAudioEngine::sharedEngine(); engine && engine->m_backgroundMusicChannel) {
        engine->m_backgroundMusicChannel->setPitch(speed);
    }
}

// -------------------------------------------------------- random icon --

// Icons picked for this attempt. Swapped in when GD draws the player, so
// your real icon (in your profile) never changes.
struct RandomIcons {
    bool valid = false;
    int cube = 1, ship = 1, ball = 1, ufo = 1, wave = 1, swing = 1, jetpack = 1;
};
RandomIcons g_icons;
int g_iconRequests[2] = { -1, -1 }; // alternate so the old set unloads after the new one is in
int g_iconSlot = 0;

bool isPlayLayerPlayer(PlayerObject* player) {
    auto pl = PlayLayer::get();
    return pl && player && (player == pl->m_player1 || player == pl->m_player2);
}

void rollIcons() {
    auto gm = GameManager::get();
    if (g_iconRequests[0] < 0) {
        g_iconRequests[0] = gm->getIconRequestID();
        g_iconRequests[1] = gm->getIconRequestID();
    }
    int request = g_iconRequests[g_iconSlot];
    auto pick = [&](IconType type) {
        int id = randInt(1, std::max(1, gm->countForType(type)));
        gm->loadIcon(id, static_cast<int>(type), request);
        return id;
    };
    g_icons.cube = pick(IconType::Cube);
    g_icons.ship = pick(IconType::Ship);
    g_icons.ball = pick(IconType::Ball);
    g_icons.ufo = pick(IconType::Ufo);
    g_icons.wave = pick(IconType::Wave);
    g_icons.swing = pick(IconType::Swing);
    g_icons.jetpack = pick(IconType::Jetpack);
    g_icons.valid = true;
}

void releaseOldIcons() {
    // The set we just stopped using.
    int old = g_iconRequests[1 - g_iconSlot];
    if (old >= 0) GameManager::get()->unloadIcons(old);
    g_iconSlot = 1 - g_iconSlot;
}

void releaseAllIcons() {
    for (int request : g_iconRequests) {
        if (request >= 0) GameManager::get()->unloadIcons(request);
    }
    g_icons.valid = false;
}

// ------------------------------------------------- gamemode switching --

// Gamemodes in the order the randomizer uses them.
enum Mode { Cube, Ship, Ball, Ufo, Wave, Robot, Spider, Swing, ModeCount };

int const PORTAL_KEYS[ModeCount] = { 12, 13, 47, 111, 660, 745, 1331, 1933 };
GameObjectType const PORTAL_TYPES[ModeCount] = {
    GameObjectType::CubePortal, GameObjectType::ShipPortal, GameObjectType::BallPortal, GameObjectType::UfoPortal,
    GameObjectType::WavePortal, GameObjectType::RobotPortal, GameObjectType::SpiderPortal, GameObjectType::SwingPortal,
};

int currentMode(PlayerObject* p) {
    if (p->m_isShip) return Ship;
    if (p->m_isBall) return Ball;
    if (p->m_isBird) return Ufo;
    if (p->m_isDart) return Wave;
    if (p->m_isRobot) return Robot;
    if (p->m_isSpider) return Spider;
    if (p->m_isSwing) return Swing;
    return Cube;
}

IconType iconTypeFor(int mode) {
    switch (mode) {
        case Ship: return IconType::Ship;
        case Ball: return IconType::Ball;
        case Ufo: return IconType::Ufo;
        case Wave: return IconType::Wave;
        case Robot: return IconType::Robot;
        case Spider: return IconType::Spider;
        case Swing: return IconType::Swing;
        default: return IconType::Cube;
    }
}

int iconIdFor(int mode) {
    auto gm = GameManager::get();
    switch (mode) {
        case Ship: return gm->getPlayerShip();
        case Ball: return gm->getPlayerBall();
        case Ufo: return gm->getPlayerBird();
        case Wave: return gm->getPlayerDart();
        case Robot: return gm->getPlayerRobot();
        case Spider: return gm->getPlayerSpider();
        case Swing: return gm->getPlayerSwing();
        default: return gm->getPlayerFrame();
    }
}

// Portals made for switching, kept alive while the level uses them.
Ref<CCArray> g_portals;

// Switch the player exactly like touching a portal would, so the floor and
// ceiling for flying modes get set up properly.
void switchMode(GJBaseGameLayer* layer, PlayerObject* p, int mode) {
    if (!layer || !p || mode < 0 || mode >= ModeCount) return;
    auto portal = GameObject::createWithKey(PORTAL_KEYS[mode]);
    if (!portal) return;
    portal->setPosition(p->getPosition());
    portal->m_startPosition = p->getPosition();
    if (!g_portals) g_portals = CCArray::create();
    g_portals->addObject(portal);

    layer->playerWillSwitchMode(p, portal);
    switch (mode) {
        case Cube: {
            p->switchedToMode(GameObjectType::CubePortal);
            layer->processCameraObject(portal, p);
            if (p->m_isShip) p->toggleFlyMode(false, false);
            if (p->m_isBall) p->toggleRollMode(false, false);
            if (p->m_isBird) p->toggleBirdMode(false, false);
            if (p->m_isDart) p->toggleDartMode(false, false);
            if (p->m_isRobot) p->toggleRobotMode(false, false);
            if (p->m_isSpider) p->toggleSpiderMode(false, false);
            if (p->m_isSwing) p->toggleSwingMode(false, false);
            break;
        }
        case Ship: layer->switchToFlyMode(p, portal, false, static_cast<int>(GameObjectType::ShipPortal)); break;
        case Ufo: layer->switchToFlyMode(p, portal, false, static_cast<int>(GameObjectType::UfoPortal)); break;
        case Wave: layer->switchToFlyMode(p, portal, false, static_cast<int>(GameObjectType::WavePortal)); break;
        case Swing: layer->switchToFlyMode(p, portal, false, static_cast<int>(GameObjectType::SwingPortal)); break;
        case Ball: layer->switchToRollMode(p, portal, false); break;
        case Robot: layer->switchToRobotMode(p, portal, false); break;
        case Spider: layer->switchToSpiderMode(p, portal, false); break;
    }
    int type = static_cast<int>(PORTAL_TYPES[mode]);
    layer->m_gameState.m_dualRelated = type;
    layer->updateDualGround(p, type, false, 0.5f);
}

constexpr float RANDOMIZE_EVERY = 10.f;

// Position of a player in another node's space.
CCPoint posIn(CCNode* node, PlayerObject* p) {
    auto parent = p ? p->getParent() : nullptr;
    if (!node || !parent) return p ? p->getPosition() : CCPoint {};
    return node->convertToNodeSpace(parent->convertToWorldSpace(p->getPosition()));
}

// The second player exists even outside dual mode, but isn't in the level.
bool inLevel(PlayerObject* p) {
    return p && p->getParent() && p->isVisible();
}

// A quick solid burst (scale up, then vanish). Solid dots only: thin
// CCDrawNode shapes render badly.
void burst(CCNode* parent, CCPoint pos, ccColor4F color, float radius) {
    auto dot = CCDrawNode::create();
    dot->drawDot({ 0.f, 0.f }, radius, color);
    dot->setPosition(pos);
    dot->setScale(0.2f);
    parent->addChild(dot, 20);
    dot->runAction(CCSequence::create(
        CCEaseOut::create(CCScaleTo::create(0.12f, 1.25f), 2.f),
        CCScaleTo::create(0.15f, 0.f),
        CCRemoveSelf::create(),
        nullptr
    ));
}

// ---------------------------------------------------------- abilities --

// Shield and Double Jump: ready at the start of every attempt, then a 30s
// cooldown after each use. The name fills with green left to right as it
// recharges.
float const ABILITY_COOLDOWN = 30.f;

struct AbilityHud {
    CCLabelBMFont* name = nullptr;  // grey while recharging, green when ready
    CCLabelBMFont* fill = nullptr;  // green copy, revealed left to right
    CCNode* stencil = nullptr;
    CCClippingNode* clip = nullptr;
    float cooldown = 0.f; // seconds left; 0 = ready

    bool exists() const { return name != nullptr; }
    bool ready() const { return cooldown <= 0.f; }

    static CCLabelBMFont* label(char const* text, float top) {
        auto l = CCLabelBMFont::create(text, "bigFont.fnt");
        l->setScale(0.4f);
        l->setAnchorPoint({ 0.f, 1.f });
        l->setPosition({ 8.f, top });
        return l;
    }

    void create(CCNode* parent, char const* text, float top) {
        name = label(text, top);
        parent->addChild(name, 100);

        auto size = name->getScaledContentSize();
        auto rect = CCDrawNode::create();
        CCPoint verts[4] = { { 0.f, top - size.height - 2.f }, { size.width, top - size.height - 2.f }, { size.width, top + 2.f }, { 0.f, top + 2.f } };
        rect->drawPolygon(verts, 4, { 1.f, 1.f, 1.f, 1.f }, 0.f, { 0.f, 0.f, 0.f, 0.f });
        rect->setPosition({ 8.f, 0.f }); // scales from the left edge
        stencil = rect;

        clip = CCClippingNode::create(stencil);
        fill = label(text, top);
        fill->setColor({ 120, 255, 140 });
        clip->addChild(fill);
        parent->addChild(clip, 101);
        this->refresh();
    }

    void refresh() {
        if (!name) return;
        if (ready()) {
            name->setColor({ 120, 255, 140 });
            clip->setVisible(false);
        }
        else {
            name->setColor({ 90, 90, 90 });
            clip->setVisible(true);
            stencil->setScaleX(std::clamp(1.f - cooldown / ABILITY_COOLDOWN, 0.f, 1.f));
        }
    }

    void use() {
        cooldown = ABILITY_COOLDOWN;
        this->refresh();
    }

    void reset() {
        cooldown = 0.f;
        this->refresh();
    }

    void tick(float dt) {
        if (ready()) return;
        cooldown -= dt;
        if (cooldown <= 0.f) {
            cooldown = 0.f;
            // fully charged: pop
            name->stopActionByTag(5);
            name->setScale(0.4f);
            auto pop = CCSequence::create(CCScaleTo::create(0.08f, 0.5f), CCEaseBackOut::create(CCScaleTo::create(0.25f, 0.4f)), nullptr);
            pop->setTag(5);
            name->runAction(pop);
        }
        this->refresh();
    }
};

// ------------------------------------------------------- double jump --

struct DoubleJump {
    PlayerObject* pending = nullptr;     // pressed in mid-air, apply after physics
    PlayerObject* groundPress = nullptr; // pressed on the ground: learn the jump strength
    double jumpVel = 0.0;                // GD's own cube jump, measured
};
DoubleJump g_dj;

// -------------------------------------------------------- googly eyes --

class GooglyEyes : public CCNode {
    PlayerObject* m_player = nullptr;
    CCNode* m_pupils[2] {};
    CCPoint m_base[2] = { { -5.f, 3.5f }, { 6.5f, 4.5f } };
    float m_radius[2] = { 5.4f, 6.6f };
    CCPoint m_off[2] {}, m_vel[2] {};

public:
    static GooglyEyes* create(PlayerObject* player) {
        auto ret = new GooglyEyes();
        if (ret->init(player)) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    bool init(PlayerObject* player) {
        if (!CCNode::init()) return false;
        m_player = player;
        for (int i = 0; i < 2; i++) {
            auto white = CCDrawNode::create();
            white->drawDot({ 0.f, 0.f }, m_radius[i] + 1.1f, { 0.f, 0.f, 0.f, 1.f });
            white->drawDot({ 0.f, 0.f }, m_radius[i], { 1.f, 1.f, 1.f, 1.f });
            white->setPosition(m_base[i]);
            this->addChild(white);
            auto pupil = CCDrawNode::create();
            pupil->drawDot({ 0.f, 0.f }, m_radius[i] * 0.46f, { 0.f, 0.f, 0.f, 1.f });
            pupil->setPosition(m_base[i]);
            this->addChild(pupil, 1);
            m_pupils[i] = pupil;
        }
        this->scheduleUpdate();
        return true;
    }

    void update(float dt) override {
        auto icon = m_player->m_iconSprite;
        if (!icon) return;
        this->setPosition(icon->getPosition());
        this->setScale(icon->getScale());
        this->setVisible(icon->isVisible());
        dt = std::min(dt, 1.f / 30.f);

        // Which way is "down" on screen, in the eyes' own (rotating) space.
        auto origin = this->convertToWorldSpace({ 0.f, 0.f });
        auto down = this->convertToNodeSpace(origin + CCPoint { 0.f, -10.f }) - this->convertToNodeSpace(origin);
        float len = std::sqrt(down.x * down.x + down.y * down.y);
        if (len > 0.001f) down = down * (1.f / len);

        // Pupils hang on a wobbly spring.
        for (int i = 0; i < 2; i++) {
            float reach = m_radius[i] * 0.5f;
            auto target = down * reach;
            auto acc = (target - m_off[i]) * 170.f - m_vel[i] * 6.f;
            m_vel[i] = m_vel[i] + acc * dt;
            m_off[i] = m_off[i] + m_vel[i] * dt;
            float d = std::sqrt(m_off[i].x * m_off[i].x + m_off[i].y * m_off[i].y);
            if (d > reach) {
                m_off[i] = m_off[i] * (reach / d);
                m_vel[i] = m_vel[i] * -0.4f; // bonk off the edge
            }
            m_pupils[i]->setPosition(m_base[i] + m_off[i]);
        }
    }
};

// ----------------------------------------------------------- narrator --

std::string narratorLine(int percent, int deaths, int lastPercent) {
    auto pick = [](std::vector<char const*> const& lines) { return std::string(lines[randInt(0, static_cast<int>(lines.size()) - 1)]); };
    if (deaths > 1 && std::abs(percent - lastPercent) <= 1) {
        return pick({ "Same spot. Again. Love the consistency.", "Ah yes, this part. Again.", "You and that spot, huh?" });
    }
    if (deaths > 0 && deaths % 25 == 0) return fmt::format("Death number {}. Still going. Respect.", deaths);
    if (percent < 8) {
        return pick({ "Didn't even warm up.", "Speedrunning the respawn, I see.", "Bold of you to die there.", "The level hadn't even started yet." });
    }
    if (percent >= 85) {
        return pick({ "So close. That's the worst part.", "Chat definitely saw that.", "Remember that jump. Forever.", "Oh no. Oh no no no." });
    }
    return pick({
        "Bold strategy.",
        "That spike was there the whole time, you know.",
        "Have you tried not dying?",
        "I believe in you. Mostly.",
        "Incredible. Do it again.",
        "The level goes to the right, by the way.",
        "That one's going in the highlight reel.",
        "Skill issue? Skill issue.",
        "You blinked, didn't you.",
    });
}

std::vector<char const*> const ROBTOP_LINES = {
    "Hi!", "Nice jump.", "Don't mind me.", "Update soon.", "I'm just watching.",
    "Wow.", "Keep going!", "Is that a new icon?", "Try the editor sometime.", "Rate the level!",
};

} // namespace

// ---------------------------------------------------------------- level --

class $modify(WYRPlayLayer, PlayLayer) {
    struct Fields {
        bool begun = false;

        // Gamemode randomizer
        float randTimer = 0.f;
        int nextMode = Ship;
        CCNode* randHud = nullptr;
        CCLabelBMFont* randLabel = nullptr;
        SimplePlayer* randIcon = nullptr;

        // Shield
        AbilityHud shield;
        float invulnerable = 0.f;

        // Lying progress bar
        float lieTimer = 0.f;
        int lieOffset = 0;

        // RGB
        float hue = 0.f;

        // World-space effects (meteors, bouncing icons); cleared every attempt
        CCNode* fx = nullptr;

        // Meteor shower
        float meteorTimer = 2.5f;
        float lastX = -1.f;
        float vx = 0.f;

        // Double jump
        AbilityHud jump;

        // What meteors "hit" you with (GD needs a real object to kill you)
        Ref<GameObject> meteorObject;

        // Narrator
        int deaths = 0;
        int lastDeathPercent = -100;
        CCLabelBMFont* narratorLabel = nullptr;

        // RobTop
        float robTimer = 8.f;
    };

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        setSpeed(false);
        g_portals = nullptr;
        if (!PlayLayer::init(level, dontCreateObjects)) return false;

        if (freestyle()) {
            // Safe mode: GD treats the run like start-pos testing, so no
            // progress, completions, coins or stars get saved.
            m_isTestMode = true;
            auto label = CCLabelBMFont::create("Freestyle - Safe Mode", "goldFont.fnt");
            label->setScale(0.45f);
            label->setAnchorPoint({ 0.f, 0.f });
            label->setPosition({ 6.f, 4.f });
            label->setOpacity(170);
            m_uiLayer->addChild(label, 100);
        }
        return true;
    }

    std::string levelKey() {
        return fmt::format("{}:{}:{}", static_cast<int>(m_level->m_levelType), m_level->m_levelID.value(), std::string(m_level->m_levelName));
    }

    // The level waits here until you've made your choice.
    void startGame() {
        if (m_fields->begun || !m_level) {
            PlayLayer::startGame();
            return;
        }
        auto key = this->levelKey();
        if (key == run().lastLevel) {
            this->wyrBegin();
            return;
        }
        run().lastLevel = key;
        saveRun();
        this->promptWhenReady();
    }

    // Show the choice once the screen transition into the level is over, so
    // the popup isn't attached to the fading scene.
    void promptWhenReady() {
        Ref<PlayLayer> self = this;
        if (typeinfo_cast<CCTransitionScene*>(CCDirector::get()->getRunningScene())) {
            this->runAction(CCSequence::create(
                CCDelayTime::create(0.1f),
                CallFuncExt::create([self] { static_cast<WYRPlayLayer*>(self.data())->promptWhenReady(); }),
                nullptr
            ));
            return;
        }
        showChoice(std::string(m_level->m_levelName), [self] {
            static_cast<WYRPlayLayer*>(self.data())->wyrBegin();
        });
    }

    void wyrBegin() {
        auto fields = m_fields.self();
        if (fields->begun) return;
        fields->begun = true;

        // Ships Become Waves: retag every ship portal, so it still looks
        // like a ship portal but works like a wave portal.
        if (isActive("ship-wave") && m_objects) {
            for (auto obj : CCArrayExt<GameObject*>(m_objects)) {
                if (obj && obj->m_objectType == GameObjectType::ShipPortal) obj->m_objectType = GameObjectType::WavePortal;
            }
        }

        setSpeed(isActive("speed"));
        this->setupHud();
        this->newAttempt();
        PlayLayer::startGame();

        // Start As Wave for the very first attempt (later attempts get it
        // from the level start hook below).
        if (isActive("start-wave") && m_player1 && currentMode(m_player1) != Wave) switchMode(this, m_player1, Wave);
    }

    void setupHud() {
        auto fields = m_fields.self();
        auto win = CCDirector::get()->getWinSize();

        if (isActive("randomizer") && !fields->randHud) {
            // Grouped panel: NEXT / big icon preview / countdown.
            auto hud = CCNode::create();
            hud->setPosition({ win.width - 44.f, win.height - 62.f });
            m_uiLayer->addChild(hud, 100);
            auto icon = SimplePlayer::create(1);
            icon->setScale(0.95f);
            icon->setPosition({ 14.f, 0.f });
            hud->addChild(icon);
            auto label = CCLabelBMFont::create("10", "bigFont.fnt");
            label->setScale(0.5f);
            label->setPosition({ -26.f, 0.f });
            hud->addChild(label);
            fields->randHud = hud;
            fields->randLabel = label;
            fields->randIcon = icon;
        }

        if (!fields->fx && m_objectLayer) {
            fields->fx = CCNode::create();
            m_objectLayer->addChild(fields->fx, 1000);
        }

        if (isActive("googly-eyes")) {
            for (auto p : { m_player1, m_player2 }) {
                if (!p || !p->m_iconSprite || !p->m_iconSprite->getParent()) continue;
                auto parent = p->m_iconSprite->getParent();
                if (parent->getChildByID("googly-eyes"_spr)) continue;
                auto eyes = GooglyEyes::create(p);
                eyes->setID("googly-eyes"_spr);
                parent->addChild(eyes, p->m_iconSprite->getZOrder() + 5);
            }
        }

        if (isActive("shield") && !fields->shield.exists()) {
            fields->shield.create(m_uiLayer, "SHIELD", win.height - 8.f);
        }
        if (isActive("double-jump") && !fields->jump.exists()) {
            fields->jump.create(m_uiLayer, "DOUBLE JUMP", win.height - (isActive("shield") ? 24.f : 8.f));
        }
    }

    void pickNextMode() {
        auto fields = m_fields.self();
        int now = m_player1 ? currentMode(m_player1) : Cube;
        int next = now;
        while (next == now) next = randInt(0, ModeCount - 1);
        fields->nextMode = next;
        if (fields->randIcon) {
            auto gm = GameManager::get();
            fields->randIcon->updatePlayerFrame(iconIdFor(next), iconTypeFor(next));
            fields->randIcon->setColor(gm->colorForIdx(gm->getPlayerColor()));
            fields->randIcon->setSecondColor(gm->colorForIdx(gm->getPlayerColor2()));
        }
    }

    // Everything that resets at the start of each attempt.
    void newAttempt() {
        auto fields = m_fields.self();
        fields->randTimer = 0.f;
        fields->shield.reset();
        fields->invulnerable = 0.f;
        if (isActive("randomizer")) this->pickNextMode();
        g_dj.pending = nullptr;
        g_dj.groundPress = nullptr;
        fields->jump.reset();
        fields->meteorTimer = 2.5f;
        fields->lastX = -1.f;
        fields->vx = 0.f;

        if (isActive("random-icon")) {
            rollIcons();
            for (auto p : { m_player1, m_player2 }) {
                if (!p) continue;
                // Ball, wave and swing draw on the same sprite as the cube, so
                // only redraw the current mode (GD redraws on every portal).
                p->updatePlayerFrame(g_icons.cube);
                switch (currentMode(p)) {
                    case Ship: p->updatePlayerShipFrame(g_icons.ship); break;
                    case Ball: p->updatePlayerRollFrame(g_icons.ball); break;
                    case Ufo: p->updatePlayerBirdFrame(g_icons.ufo); break;
                    case Wave: p->updatePlayerDartFrame(g_icons.wave); break;
                    case Swing: p->updatePlayerSwingFrame(g_icons.swing); break;
                    default: break;
                }
            }
            releaseOldIcons();
        }
    }

    void resetLevel() {
        if (m_fields->fx) m_fields->fx->removeAllChildren();
        PlayLayer::resetLevel();
        if (m_fields->begun) this->newAttempt();
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        auto fields = m_fields.self();
        if (!fields->begun) return;

        if (isActive("hitboxes")) {
            m_isDebugDrawEnabled = true;
            if (m_debugDrawNode) m_debugDrawNode->setVisible(true);
        }

        if (isActive("rgb")) {
            // Gamer RGB: only your secondary colour cycles, smoothly; your
            // main colour stays as it is.
            fields->hue = std::fmod(fields->hue + dt * 0.25f, 1.f);
            for (auto p : { m_player1, m_player2 }) {
                if (!p) continue;
                p->setSecondColor(hsv(fields->hue));
            }
        }

        if (isActive("speed")) setSpeed(true); // keeps the music pitched up after restarts

        if (fields->invulnerable > 0.f) fields->invulnerable -= dt;

        if (isActive("lying-progress")) {
            fields->lieTimer -= dt;
            if (fields->lieTimer <= 0.f) {
                fields->lieTimer = randf(0.8f, 2.f);
                fields->lieOffset = randInt(-15, 15);
            }
        }

        if (!m_player1 || m_player1->m_isDead || m_hasCompletedLevel) return;

        fields->shield.tick(dt);
        fields->jump.tick(dt);
        if (isActive("double-jump")) this->updateDoubleJump();

        if (isActive("meteors") && dt > 0.f) {
            float x = m_player1->getPositionX();
            if (fields->lastX >= 0.f) fields->vx = fields->vx * 0.9f + ((x - fields->lastX) / dt) * 0.1f;
            fields->lastX = x;
            fields->meteorTimer -= dt;
            if (fields->meteorTimer <= 0.f) {
                fields->meteorTimer = randf(3.5f, 6.f);
                this->spawnMeteor();
            }
        }

        if (isActive("robtop")) {
            fields->robTimer -= dt;
            if (fields->robTimer <= 0.f) {
                fields->robTimer = randf(14.f, 22.f);
                this->showRobTop();
            }
        }

        if (isActive("randomizer")) {
            fields->randTimer += dt;
            if (fields->randTimer >= RANDOMIZE_EVERY) {
                fields->randTimer = 0.f;
                switchMode(this, m_player1, fields->nextMode);
                this->pickNextMode();
                if (fields->randHud) {
                    fields->randHud->stopActionByTag(77);
                    fields->randHud->setScale(1.f);
                    auto pop = CCSequence::create(CCScaleTo::create(0.08f, 1.2f), CCEaseBackOut::create(CCScaleTo::create(0.25f, 1.f)), nullptr);
                    pop->setTag(77);
                    fields->randHud->runAction(pop);
                }
            }
            if (fields->randLabel) {
                int left = static_cast<int>(std::ceil(RANDOMIZE_EVERY - fields->randTimer));
                fields->randLabel->setString(fmt::format("{}", left).c_str());
                // last 3 seconds: red and pulsing
                bool urgent = left <= 3;
                fields->randLabel->setColor(urgent ? ccColor3B { 255, 80, 80 } : ccColor3B { 255, 255, 255 });
                float frac = (RANDOMIZE_EVERY - fields->randTimer) - (left - 1); // 1 -> 0 within each second
                fields->randLabel->setScale(urgent ? 0.5f + 0.18f * frac * frac : 0.5f);
            }
        }
    }

    void updateProgressbar() {
        PlayLayer::updateProgressbar();
        if (!m_fields->begun || !isActive("lying-progress") || !m_percentageLabel) return;
        int real = static_cast<int>(this->getCurrentPercent());
        int shown = std::clamp(real + m_fields->lieOffset, 0, 99);
        m_percentageLabel->setString(fmt::format("{}%", shown).c_str());
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        auto fields = m_fields.self();
        bool realHit = fields->begun && player && !player->m_isDead && object && object != m_anticheatSpike;
        if (realHit && isActive("shield")) {
            if (fields->invulnerable > 0.f) return; // still inside the thing that broke the shield
            if (fields->shield.ready()) {
                fields->shield.use();
                fields->invulnerable = 0.8f;
                this->shieldFlash();
                return;
            }
        }
        bool wasAlive = player && !player->m_isDead;
        PlayLayer::destroyPlayer(player, object);
        if (fields->begun && wasAlive && player->m_isDead) this->onDeath(player);
    }

    void onDeath(PlayerObject* player) {
        auto fields = m_fields.self();
        if (isActive("bouncy-death")) this->spawnBounce(player);
        if (isActive("narrator")) {
            int percent = static_cast<int>(this->getCurrentPercent());
            fields->deaths++;
            this->narrate(narratorLine(percent, fields->deaths, fields->lastDeathPercent));
            fields->lastDeathPercent = percent;
        }
    }

    // ------------------------------------------------- double jump --

    void updateDoubleJump() {
        // Learn how strong GD's own jump is from your last ground jump, so the
        // air jump matches it (mini, gravity, speed all included).
        if (auto p = g_dj.groundPress) {
            if (!p->m_isOnGround && std::abs(p->m_yVelocity) > 1.0) g_dj.jumpVel = std::abs(p->m_yVelocity);
            g_dj.groundPress = nullptr;
        }
        auto p = g_dj.pending;
        g_dj.pending = nullptr;
        if (!p || !m_fields->jump.ready() || g_dj.jumpVel <= 0.0) return;
        // an orb took the press, you landed, or you're no longer a cube
        if (p->m_isDead || p->m_isOnGround || p->m_ringJumpedSincePress || currentMode(p) != Cube) return;
        p->m_yVelocity = g_dj.jumpVel * (p->m_isUpsideDown ? -1.0 : 1.0);
        m_fields->jump.use();
        if (auto fx = m_fields->fx) burst(fx, posIn(fx, p), { 1.f, 1.f, 1.f, 0.85f }, 16.f);
    }

    // ---------------------------------------------- meteor shower --

    void spawnMeteor() {
        auto fields = m_fields.self();
        auto fx = fields->fx;
        if (!fx) return;
        float const lead = 1.4f;
        auto p = posIn(fx, m_player1);
        CCPoint target = { p.x + std::max(0.f, fields->vx) * lead, p.y };
        if (fields->vx < 30.f) target.x += randf(-110.f, 110.f); // standing still / platformer
        target.x += randf(-20.f, 20.f);

        // Shadow grows where it will land.
        auto shadow = CCDrawNode::create();
        shadow->drawDot({ 0.f, 0.f }, 18.f, { 0.f, 0.f, 0.f, 0.45f });
        shadow->drawDot({ 0.f, 0.f }, 9.f, { 0.6f, 0.f, 0.f, 0.5f });
        shadow->setPosition(target);
        shadow->setScale(0.15f);
        shadow->setScaleY(0.06f);
        fx->addChild(shadow, 1);
        shadow->runAction(CCSpawn::create(CCScaleTo::create(lead, 1.f, 0.45f), nullptr));

        // The meteor: layered solid dots with a short tail.
        auto rock = CCNode::create();
        auto body = CCDrawNode::create();
        for (int i = 3; i >= 1; i--) {
            float t = i / 3.f;
            body->drawDot({ 9.f * i, 12.f * i }, 9.f - 2.f * i, { 1.f, 0.45f + 0.15f * t, 0.1f, 0.55f - 0.15f * i });
        }
        body->drawDot({ 0.f, 0.f }, 13.f, { 0.55f, 0.15f, 0.05f, 1.f });
        body->drawDot({ 0.f, 0.f }, 10.f, { 1.f, 0.5f, 0.1f, 1.f });
        body->drawDot({ -2.f, -2.f }, 5.5f, { 1.f, 0.9f, 0.5f, 1.f });
        rock->addChild(body);
        rock->setPosition(target + CCPoint { 170.f, 430.f });
        fx->addChild(rock, 5);

        auto self = this;
        rock->runAction(CCSequence::create(
            CCEaseIn::create(CCMoveTo::create(lead, target), 1.6f),
            CallFuncExt::create([self, target, shadow, fx] {
                burst(fx, target, { 1.f, 0.55f, 0.1f, 0.9f }, 30.f);
                shadow->removeFromParent();
                for (auto pl : { self->m_player1, self->m_player2 }) {
                    if (!inLevel(pl) || pl->m_isDead || self->m_hasCompletedLevel) continue;
                    if (ccpDistance(posIn(fx, pl), target) < 26.f) self->meteorHit(pl);
                }
            }),
            CCRemoveSelf::create(),
            nullptr
        ));
    }

    void meteorHit(PlayerObject* player) {
        auto fields = m_fields.self();
        // GD crashes if you die to "nothing", so meteors count as a spike.
        if (!fields->meteorObject) fields->meteorObject = GameObject::createWithKey(8);
        if (!fields->meteorObject) return;
        this->destroyPlayer(player, fields->meteorObject);
    }

    // ----------------------------------------------- bouncy death --

    void spawnBounce(PlayerObject* player) {
        auto fx = m_fields->fx;
        if (!fx) return;
        auto gm = GameManager::get();
        bool random = g_icons.valid && isActive("random-icon");
        auto icon = SimplePlayer::create(random ? g_icons.cube : gm->getPlayerFrame());
        icon->setColor(gm->colorForIdx(gm->getPlayerColor()));
        icon->setSecondColor(gm->colorForIdx(gm->getPlayerColor2()));
        icon->setScale(player->m_vehicleSize);
        icon->setPosition(posIn(fx, player));
        fx->addChild(icon, 10);
        float dir = player->m_isGoingLeft ? -1.f : 1.f;
        icon->runAction(CCSequence::create(
            CCSpawn::create(
                CCJumpBy::create(1.1f, { 120.f * dir, 0.f }, 55.f, 3),
                CCRotateBy::create(1.1f, 720.f * dir),
                nullptr
            ),
            CCScaleTo::create(0.15f, 0.f),
            CCRemoveSelf::create(),
            nullptr
        ));
    }

    // --------------------------------------------------- narrator --

    void narrate(std::string const& line) {
        auto fields = m_fields.self();
        if (fields->narratorLabel) fields->narratorLabel->removeFromParent();
        auto win = CCDirector::get()->getWinSize();
        auto label = CCLabelBMFont::create(line.c_str(), "bigFont.fnt");
        float w = label->getContentSize().width;
        label->setScale(std::min(0.5f, (win.width - 60.f) / std::max(1.f, w)));
        label->setPosition({ win.width / 2.f, win.height - 62.f });
        label->setOpacity(0);
        m_uiLayer->addChild(label, 95);
        fields->narratorLabel = label;
        label->runAction(CCSequence::create(
            CCDelayTime::create(0.15f),
            CCFadeIn::create(0.15f),
            CCDelayTime::create(1.8f),
            CCFadeOut::create(0.3f),
            nullptr
        ));
    }

    // ----------------------------------------------------- robtop --

    void showRobTop() {
        auto spr = CCSprite::create("robtop.png"_spr);
        if (!spr) return;
        auto win = CCDirector::get()->getWinSize();
        bool left = randInt(0, 1) == 0;

        auto node = CCNode::create();
        spr->setScale(105.f / spr->getContentSize().height);
        spr->setAnchorPoint({ 0.5f, 0.f });
        node->addChild(spr);

        // Speech bubble, toward the middle of the screen.
        auto text = CCLabelBMFont::create(ROBTOP_LINES[randInt(0, static_cast<int>(ROBTOP_LINES.size()) - 1)], "bigFont.fnt");
        text->setScale(0.38f);
        auto ts = text->getScaledContentSize();
        auto bubble = CCNode::create();
        if (auto bg = NineSlice::create("square02b_001.png", { 0, 0, 80, 80 })) {
            bg->setContentSize({ ts.width + 18.f, ts.height + 12.f });
            bg->setColor({ 0, 0, 0 });
            bg->setOpacity(190);
            bg->setAnchorPoint({ 0.5f, 0.5f });
            bubble->addChild(bg);
        }
        bubble->addChild(text);
        float bx = (left ? 1.f : -1.f) * (40.f + ts.width / 2.f);
        bubble->setPosition({ bx, 100.f });
        bubble->setScale(0.f);
        node->addChild(bubble, 1);

        float x = left ? 62.f : win.width - 62.f;
        node->setPosition({ x, -110.f });
        m_uiLayer->addChild(node, 80);
        node->runAction(CCSequence::create(
            CCEaseBackOut::create(CCMoveTo::create(0.35f, { x, -6.f })),
            CCDelayTime::create(2.4f),
            CCEaseIn::create(CCMoveTo::create(0.3f, { x, -115.f }), 2.f),
            CCRemoveSelf::create(),
            nullptr
        ));
        bubble->runAction(CCSequence::create(CCDelayTime::create(0.3f), CCEaseBackOut::create(CCScaleTo::create(0.2f, 1.f)), nullptr));
        playSound("chest07.ogg");
    }

    void shieldFlash() {
        auto win = CCDirector::get()->getWinSize();
        auto flash = CCLayerColor::create({ 120, 255, 255, 140 }, win.width, win.height);
        m_uiLayer->addChild(flash, 90);
        flash->runAction(CCSequence::create(CCFadeOut::create(0.4f), CCRemoveSelf::create(), nullptr));
        playSound("counter003.ogg");
    }

    void levelComplete() {
        PlayLayer::levelComplete();
        if (m_fields->begun && isActive("crowd")) this->spawnCrowd();
    }

    void spawnCrowd() {
        auto scene = this->getParent();
        if (!scene) return;
        auto win = CCDirector::get()->getWinSize();
        auto gm = GameManager::get();
        int request = gm->getIconRequestID();

        auto crowd = CCNode::create();
        scene->addChild(crowd, 200);
        int const count = 12;
        for (int i = 0; i < count; i++) {
            int id = randInt(1, std::max(1, gm->countForType(IconType::Cube)));
            gm->loadIcon(id, static_cast<int>(IconType::Cube), request);
            auto fan = SimplePlayer::create(id);
            fan->setColor(gm->colorForIdx(randInt(0, 106)));
            fan->setSecondColor(gm->colorForIdx(randInt(0, 106)));
            fan->setScale(0.8f);
            fan->setPosition({ (i + 0.5f) * win.width / count, -30.f });
            crowd->addChild(fan);
            fan->runAction(CCSequence::create(
                CCEaseBackOut::create(CCMoveTo::create(0.4f, { fan->getPositionX(), 22.f })),
                CCRepeat::create(CCJumpBy::create(0.5f, { 0.f, 0.f }, randf(18.f, 34.f), 1), 7),
                CCMoveTo::create(0.35f, { fan->getPositionX(), -40.f }),
                nullptr
            ));
        }
        playSound("highscoreGet02.ogg");
        // Remove the fans before their icons get unloaded.
        crowd->runAction(CCSequence::create(
            CCDelayTime::create(4.6f),
            CallFuncExt::create([crowd, request] {
                crowd->removeAllChildren();
                GameManager::get()->unloadIcons(request);
            }),
            CCRemoveSelf::create(),
            nullptr
        ));
    }

    void onQuit() {
        setSpeed(false);
        releaseAllIcons();
        g_portals = nullptr;
        PlayLayer::onQuit();
    }
};

// --------------------------------------------- base game layer bits --

class $modify(WYRBaseGameLayer, GJBaseGameLayer) {
    // Start As Wave: every attempt begins in wave.
    void setupLevelStart(LevelSettingsObject* settings) {
        if (settings && isActive("start-wave") && typeinfo_cast<PlayLayer*>(this)) settings->m_startMode = 4;
        GJBaseGameLayer::setupLevelStart(settings);
    }

    void updateDebugDraw() {
        if (isActive("hitboxes") && typeinfo_cast<PlayLayer*>(this)) m_isDebugDrawEnabled = true;
        GJBaseGameLayer::updateDebugDraw();
    }
};

// ------------------------------------------------------- random icon --

class $modify(WYRPlayerObject, PlayerObject) {
    bool pushButton(PlayerButton button) {
        if (button == PlayerButton::Jump && isActive("double-jump") && isPlayLayerPlayer(this) && !m_isDead && currentMode(this) == Cube) {
            if (m_isOnGround) g_dj.groundPress = this;
            else g_dj.pending = this;
        }
        return PlayerObject::pushButton(button);
    }

    bool swapIcons() {
        return g_icons.valid && isActive("random-icon") && isPlayLayerPlayer(this);
    }
    void updatePlayerFrame(int frame) { PlayerObject::updatePlayerFrame(this->swapIcons() ? g_icons.cube : frame); }
    void updatePlayerShipFrame(int frame) { PlayerObject::updatePlayerShipFrame(this->swapIcons() ? g_icons.ship : frame); }
    void updatePlayerRollFrame(int frame) { PlayerObject::updatePlayerRollFrame(this->swapIcons() ? g_icons.ball : frame); }
    void updatePlayerBirdFrame(int frame) { PlayerObject::updatePlayerBirdFrame(this->swapIcons() ? g_icons.ufo : frame); }
    void updatePlayerDartFrame(int frame) { PlayerObject::updatePlayerDartFrame(this->swapIcons() ? g_icons.wave : frame); }
    void updatePlayerSwingFrame(int frame) { PlayerObject::updatePlayerSwingFrame(this->swapIcons() ? g_icons.swing : frame); }
    void updatePlayerJetpackFrame(int frame) { PlayerObject::updatePlayerJetpackFrame(this->swapIcons() ? g_icons.jetpack : frame); }
};

// --------------------------------------------------------- pause menu --

class $modify(WYRPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        auto win = CCDirector::get()->getWinSize();
        auto spr = ButtonSprite::create("Run Log", "goldFont.fnt", "GJ_button_02.png", 0.7f);
        spr->setScale(0.6f);
        auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(WYRPauseLayer::onRunLog));
        btn->setID("run-log-button"_spr);
        auto menu = CCMenu::create();
        menu->setID("wyr-menu"_spr);
        menu->addChild(btn);
        menu->setPosition({ win.width - 50.f, 25.f });
        this->addChild(menu, 10);
    }

    void onRunLog(CCObject*) {
        showRunLog();
    }
};
