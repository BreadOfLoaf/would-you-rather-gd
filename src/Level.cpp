#include "WYR.hpp"

#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/EditorUI.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GameStatsManager.hpp>
#include <Geode/modify/GJGameLevel.hpp>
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

void setSpeedScale(float speed) {
    CCDirector::get()->getScheduler()->setTimeScale(speed);
    if (auto engine = FMODAudioEngine::sharedEngine(); engine && engine->m_backgroundMusicChannel) {
        engine->m_backgroundMusicChannel->setPitch(speed);
    }
}

void setSpeed(bool fast) {
    setSpeedScale(fast ? 1.1f : 1.f);
}

// Jump presses (player 1), counted for Pop-up Ads.
int g_jumpPresses = 0;

struct FakeAd { char const* title; char const* body; };
FakeAd const FAKE_ADS[] = {
    { "DOWNLOAD MORE FPS", "Free 360 FPS! 100% real, trust me." },
    { "CONGRATULATIONS!", "You are the 1,000,000th cube! Claim your free orb now!" },
    { "TRY GRIEF!", "Guaranteed joy!" },
    { "SHOCKING!", "Top players scratch their head at this impossible challenge!" },
    { "1 WEIRD TRICK", "Extreme Demon creators HATE this one simple cube!" },
    { "LIMITED OFFER", "Buy 2 spikes, get 1 free! Offer ends never." },
    { "ARE YOU STILL THERE?", "Your attempt will continue after this short ad." },
    { "RATE THIS LEVEL", "Please rate 10 stars. It's for a friend." },
};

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

// GD's portal particles (plist, start colour, end colour) per gamemode.
struct PortalFx { char const* plist; ccColor4F start; ccColor4F end; bool recolor; };
PortalFx const PORTAL_FX[ModeCount] = {
    { "portalEffect03.plist", {}, {}, false },                                                  // cube
    { "portalEffect04.plist", {}, {}, false },                                                  // ship
    { "portalEffect02.plist", { 1.f, 0.392f, 0.f, 1.f }, { 1.f, 0.392f, 0.f, 1.f }, true },     // ball
    { "portalEffect02.plist", { 1.f, 0.784f, 0.f, 1.f }, { 1.f, 0.392f, 0.f, 1.f }, true },     // ufo
    { "portalEffect02.plist", { 0.f, 0.784f, 1.f, 1.f }, { 0.f, 0.392f, 1.f, 1.f }, true },     // wave
    { "portalEffect02.plist", { 0.588f, 0.588f, 0.588f, 1.f }, { 0.196f, 0.196f, 0.294f, 1.f }, true }, // robot
    { "portalEffect02.plist", { 0.784f, 0.f, 1.f, 1.f }, { 0.784f, 0.f, 1.f, 1.f }, true },     // spider
    { "portalEffect02.plist", { 1.f, 1.f, 0.f, 1.f }, { 1.f, 0.784f, 0.f, 1.f }, true },        // swing
};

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
// GD's own pulse effect (the one orbs and portals use).
CCCircleWave* wave(CCNode* parent, CCPoint pos, ccColor3B color, float from, float to, float duration, bool outline, int lineWidth = 4) {
    if (!parent || typeinfo_cast<CCSpriteBatchNode*>(parent)) return nullptr; // batch nodes only take sprites
    auto w = CCCircleWave::create(from, to, duration, false, true);
    if (!w) return nullptr;
    w->m_color = color;
    if (outline) {
        w->m_circleMode = CircleMode::Outline;
        w->m_lineWidth = lineWidth;
    }
    w->setPosition(pos);
    parent->addChild(w, 20);
    return w;
}

// A flash plus an expanding ring, in GD's style.
void burst(CCNode* parent, CCPoint pos, ccColor4F color, float radius) {
    ccColor3B c { static_cast<GLubyte>(color.r * 255), static_cast<GLubyte>(color.g * 255), static_cast<GLubyte>(color.b * 255) };
    wave(parent, pos, c, radius * 0.3f, radius * 1.1f, 0.25f, false);
    wave(parent, pos, c, radius * 0.5f, radius * 2.f, 0.4f, true);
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

// Random Orbs: a press waiting to be checked against the fake orbs.
PlayerObject* g_orbPress = nullptr;

// GD's cube jump if we haven't measured one yet.
double jumpVelocity(PlayerObject* p) {
    if (g_dj.jumpVel > 0.0) return g_dj.jumpVel;
    return 11.180032 * (p && p->m_vehicleSize < 1.f ? 0.8 : 1.0);
}

struct FakeOrb { CCNode* node; CCPoint pos; int type; bool used; };
struct FakePortal { CCNode* node; CCPoint pos; int mode; bool passed; bool isReturn; };
struct Hop { Ref<GameObject> obj; CCPoint base; float t; };

// Orb kinds Random Orbs uses: GD object, and what it does.
enum OrbType { YellowOrb, PinkOrb, BlueOrb, OrbTypeCount };
int const ORB_KEYS[OrbTypeCount] = { 36, 141, 84 };
// GD's particle colours for each orb (start, end).
ccColor4F const ORB_PARTICLES[OrbTypeCount][2] = {
    { { 1.f, 0.784f, 0.196f, 1.f }, { 1.f, 0.392f, 0.098f, 1.f } },
    { { 1.f, 0.392f, 1.f, 1.f }, { 1.f, 0.f, 0.686f, 1.f } },
    { { 0.f, 1.f, 1.f, 1.f }, { 0.f, 0.49f, 1.f, 1.f } },
};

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

// ------------------------------------------------------- shadow clone --

struct GhostFrame {
    float t;
    CCPoint pos;
    float rotation;
    int mode;
    float scale;
};

// ------------------------------------------------------------- snacks --

struct Snack {
    CCNode* node;
    CCPoint pos;
};

// GD's pixel item food collectibles, from the end of the collectibles tab:
// meat 4534 (cheese, apple and carrot still to look up). Main colour + detail
// colour (leaves, bone, ...).
struct SnackItem { int key; ccColor3B main; ccColor3B detail; };
SnackItem const SNACK_ITEMS[] = {
    { 4529, { 255, 205, 40 }, { 200, 140, 10 } },   // cheese
    { 4530, { 225, 40, 40 }, { 70, 180, 60 } },     // apple
    { 4531, { 255, 130, 30 }, { 70, 180, 60 } },    // carrot
    // meat: 4534 turned out to be the wrong object, ID to confirm
};

CCNode* makeSnack() {
    auto const& item = SNACK_ITEMS[randInt(0, static_cast<int>(std::size(SNACK_ITEMS)) - 1)];
    if (auto obj = GameObject::createWithKey(item.key)) {
        // main colour on the body, secondary on the details (leaf, top, holes)
        obj->setObjectColor(item.main);
        obj->updateMainColor(item.main);
        obj->setChildColor(item.detail);
        obj->updateSecondaryColor(item.detail);
        if (obj->m_colorSprite) obj->m_colorSprite->setColor(item.detail);
        auto root = CCNode::create();
        root->addChild(obj);
        return root;
    }
    // fallback: drawn cookie / candy
    auto node = CCDrawNode::create();
    if (randInt(0, 1) == 0) {
        // cookie
        node->drawDot({ 0.f, 0.f }, 10.5f, { 0.35f, 0.2f, 0.08f, 1.f });
        node->drawDot({ 0.f, 0.f }, 9.f, { 0.85f, 0.6f, 0.3f, 1.f });
        for (auto p : { CCPoint { -3.5f, 3.f }, CCPoint { 3.5f, 1.5f }, CCPoint { -1.f, -4.f }, CCPoint { 4.f, -3.5f } })
            node->drawDot(p, 1.6f, { 0.3f, 0.15f, 0.05f, 1.f });
    }
    else {
        // candy
        node->drawDot({ -11.f, 0.f }, 4.f, { 1.f, 0.85f, 0.2f, 1.f });
        node->drawDot({ 11.f, 0.f }, 4.f, { 1.f, 0.85f, 0.2f, 1.f });
        node->drawDot({ 0.f, 0.f }, 9.5f, { 0.4f, 0.05f, 0.1f, 1.f });
        node->drawDot({ 0.f, 0.f }, 8.f, { 1.f, 0.25f, 0.35f, 1.f });
        node->drawDot({ -2.5f, 2.5f }, 2.5f, { 1.f, 1.f, 1.f, 0.85f });
    }
    return node;
}

// ------------------------------------------------------------- chaser --

// An original monster: a dark lumpy blob with glowing eyes and a toothy jaw.
CCNode* makeChaser(CCNode*& jaw) {
    auto root = CCNode::create();
    auto body = CCDrawNode::create();
    ccColor4F const dark { 0.12f, 0.04f, 0.18f, 1.f };
    ccColor4F const rim { 0.45f, 0.1f, 0.6f, 1.f };
    for (auto [p, r] : std::initializer_list<std::pair<CCPoint, float>> {
             { { 0.f, 0.f }, 78.f }, { { 30.f, 55.f }, 40.f }, { { -20.f, 70.f }, 38.f }, { { 45.f, -45.f }, 36.f } })
        body->drawDot(p, r + 4.f, rim);
    for (auto [p, r] : std::initializer_list<std::pair<CCPoint, float>> {
             { { 0.f, 0.f }, 78.f }, { { 30.f, 55.f }, 40.f }, { { -20.f, 70.f }, 38.f }, { { 45.f, -45.f }, 36.f } })
        body->drawDot(p, r, dark);
    // eyes
    for (auto p : { CCPoint { 38.f, 32.f }, CCPoint { 62.f, 18.f } }) {
        body->drawDot(p, 11.f, { 1.f, 0.85f, 0.1f, 1.f });
        body->drawDot(p + CCPoint { 3.f, -1.f }, 4.5f, { 0.f, 0.f, 0.f, 1.f });
    }
    // upper teeth
    for (int i = 0; i < 4; i++) {
        float x = 30.f + i * 12.f;
        CCPoint tri[3] = { { x, -4.f }, { x + 10.f, -4.f }, { x + 5.f, -16.f } };
        body->drawPolygon(tri, 3, { 1.f, 1.f, 1.f, 1.f }, 0.f, { 0.f, 0.f, 0.f, 0.f });
    }
    root->addChild(body);

    // lower jaw, opens and closes
    auto lower = CCDrawNode::create();
    lower->drawDot({ 40.f, -10.f }, 30.f, dark);
    for (int i = 0; i < 4; i++) {
        float x = 26.f + i * 12.f;
        CCPoint tri[3] = { { x, 4.f }, { x + 10.f, 4.f }, { x + 5.f, 16.f } };
        lower->drawPolygon(tri, 3, { 1.f, 1.f, 1.f, 1.f }, 0.f, { 0.f, 0.f, 0.f, 0.f });
    }
    lower->setPosition({ 0.f, -22.f });
    root->addChild(lower, -1);
    jaw = lower;
    return root;
}

// GD's own monster decoration objects (from the game's sheets), coloured
// like they are by default in the editor: black body, white details.
// 918 = big jaw monster, 2012 = round spiky smiley.
CCNode* gdMonster(int key, float height) {
    auto obj = GameObject::createWithKey(key);
    if (!obj) return nullptr;
    obj->setObjectColor({ 0, 0, 0 });
    obj->setChildColor({ 255, 255, 255 });
    float h = obj->getContentSize().height;
    if (height > 0.f && h > 1.f) obj->setScale(height / h); // height <= 0: GD's normal size
    auto root = CCNode::create();
    root->addChild(obj);
    root->setContentSize({ obj->getContentSize().width * obj->getScale(), h * obj->getScale() });
    return root;
}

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
        int savedAttempts = 0; // the level's real attempt count, put back after every restart

        // Gamemode randomizer
        float randTimer = 0.f;
        int nextMode = Ship;
        CCNode* randHud = nullptr;
        CCLabelBMFont* randLabel = nullptr;
        SimplePlayer* randIcon = nullptr;

        // Shield
        AbilityHud shield;
        float invulnerable = 0.f;
        float shieldPulse = 0.f;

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
        float robTimer = 16.f;

        // Effects that survive restarts (ghost, spike buddy)
        CCNode* persist = nullptr;

        // Hazards removed by Laser Eyes / Spikey Friend; restored every attempt
        std::vector<Ref<GameObject>> removed;

        // Shadow clone
        float attemptTime = 0.f;
        std::vector<GhostFrame> recording;
        std::vector<GhostFrame> lastAttempt;
        size_t ghostIndex = 0;
        int ghostMode = -1;
        SimplePlayer* ghost = nullptr;

        // Laser eyes
        AbilityHud laser;
        float laserScan = 0.f;

        // Spikey friend
        CCNode* buddy = nullptr;
        bool buddyBusy = false;
        float buddyTimer = 10.f;

        // Snack run
        std::vector<Snack> snacks;
        float snackTimer = 2.f;
        int snacksMissed = 0;
        int snacksEaten = 0;
        CCLabelBMFont* snackLabel = nullptr;

        // Chaser
        CCNode* chaser = nullptr;
        CCNode* chaserJaw = nullptr;
        float chaserW = 160.f;
        GameObject* chaserObj = nullptr;

        // Random orbs
        std::vector<FakeOrb> orbs;
        float orbTimer = 3.f;

        // Second wind: quiet checkpoints (attempt time, checkpoint), newest last
        std::vector<std::pair<float, Ref<CheckpointObject>>> windCps;
        float windCpTimer = 0.f;
        bool windUsed = false;            // once per attempt
        float windT = -1.f;               // cinematic clock; -1 = not playing
        bool windRewound = false;
        bool rewinding = false;           // resetLevel is our rewind, not a death
        Ref<CheckpointObject> windTarget;
        CCNode* windOverlay = nullptr;
        struct Shard { CCNode* node; CCPoint vel; float spin; CCPoint from; };
        std::vector<Shard> shards;
        CCPoint windTo;
        float musicVolume = 1.f;
        float windFade = -1.f;            // music fade-in after the cinematic

        // Speed surges
        float surgeTimer = 18.f;
        float surgeWarn = -1.f;
        float surgeT = -1.f;
        CCLabelBMFont* surgeLabel = nullptr;

        // Shaky icon
        bool shaking = false;

        // Pop-up ads
        CCNode* ad = nullptr;
        CCLabelBMFont* adCount = nullptr;
        int adHits = 0;
        float adTimer = 10.f;

        // Earthquake
        float quakeTimer = 30.f;
        float quakeWarn = -1.f; // counting down the rumble before the big one

        // Where the next ability name goes (top left)
        float abilityTop = -1.f;

        // Surprise portals
        std::vector<FakePortal> portals;
        float portalTimer = 6.f;

        // Jumping spikes
        std::vector<Hop> hops;
        float hopTimer = 2.f;
    };

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        setSpeed(false);
        g_portals = nullptr;
        if (!PlayLayer::init(level, dontCreateObjects)) return false;

        // Always safe mode (the same way Click Between Frames does it): no
        // percentages, new bests, completions or rewards get saved. Attempts
        // and stats are kept out too (see resetLevel and the stats hook).
        m_fields->savedAttempts = m_level ? m_level->m_attempts.value() : 0;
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

        // Ability names stack down the top left (in the order they were added).
        float& abilityTop = fields->abilityTop;
        if (abilityTop < 0.f) abilityTop = win.height - 8.f;
        if (isActive("shield") && !fields->shield.exists()) {
            fields->shield.create(m_uiLayer, "SHIELD", abilityTop);
            abilityTop -= 16.f;
        }
        if (isActive("double-jump") && !fields->jump.exists()) {
            fields->jump.create(m_uiLayer, "DOUBLE JUMP", abilityTop);
            abilityTop -= 16.f;
        }
        if (isActive("laser-eyes") && !fields->laser.exists()) {
            fields->laser.create(m_uiLayer, "LASER EYES", abilityTop);
            abilityTop -= 16.f;
        }

        if (!fields->persist && m_objectLayer) {
            fields->persist = CCNode::create();
            m_objectLayer->addChild(fields->persist, 999);
        }

        if (isActive("shadow-clone") && !fields->ghost && fields->persist) {
            fields->ghost = SimplePlayer::create(1);
            fields->ghost->setColor({ 255, 255, 255 });
            fields->ghost->setSecondColor({ 160, 160, 160 });
            fields->ghost->setOpacity(110);
            fields->ghost->setVisible(false);
            fields->persist->addChild(fields->ghost, 1);
        }

        if (isActive("spikey-friend") && !fields->buddy && fields->persist) {
            if (auto friendly = gdMonster(2012, 0.f)) {
                friendly->setPosition(posIn(fields->persist, m_player1) + CCPoint { -30.f, 40.f });
                fields->persist->addChild(friendly, 2);
                fields->buddy = friendly;
            }
        }
        if (isActive("spikey-friend") && !fields->buddy && fields->persist) {
            auto buddy = CCDrawNode::create();
            CCPoint outer[3] = { { -11.f, -9.f }, { 11.f, -9.f }, { 0.f, 13.f } };
            buddy->drawPolygon(outer, 3, { 0.f, 0.f, 0.f, 1.f }, 0.f, { 0.f, 0.f, 0.f, 0.f });
            CCPoint inner[3] = { { -8.5f, -7.5f }, { 8.5f, -7.5f }, { 0.f, 9.f } };
            buddy->drawPolygon(inner, 3, { 1.f, 1.f, 1.f, 1.f }, 0.f, { 0.f, 0.f, 0.f, 0.f });
            buddy->drawDot({ -2.5f, -2.f }, 1.6f, { 0.f, 0.f, 0.f, 1.f });
            buddy->drawDot({ 2.5f, -2.f }, 1.6f, { 0.f, 0.f, 0.f, 1.f });
            buddy->setPosition(posIn(fields->persist, m_player1) + CCPoint { -30.f, 40.f });
            fields->persist->addChild(buddy, 2);
            fields->buddy = buddy;
        }

        if (isActive("snacks") && !fields->snackLabel) {
            auto label = CCLabelBMFont::create("", "bigFont.fnt");
            label->setScale(0.4f);
            label->setAnchorPoint({ 0.f, 0.f });
            label->setPosition({ 8.f, 8.f });
            m_uiLayer->addChild(label, 100);
            fields->snackLabel = label;
        }

        // The Monster lives in the level itself, at GD's normal object size.
        if (isActive("chaser") && !fields->chaser && fields->persist) {
            if (auto monster = gdMonster(918, 0.f)) {
                fields->chaser = monster;
                fields->chaserObj = typeinfo_cast<GameObject*>(monster->getChildren()->objectAtIndex(0));
                fields->chaserW = std::max(40.f, monster->getContentSize().width);
            }
            else {
                fields->chaser = makeChaser(fields->chaserJaw); // fallback
                fields->chaser->setScale(0.6f);
                fields->chaserW = 100.f;
            }
            fields->chaser->setPosition(posIn(fields->persist, m_player1) - CCPoint { 400.f, 0.f });
            fields->persist->addChild(fields->chaser, 3);
        }
    }

    // Debug mode: choices changed from the pause menu. Build anything new,
    // hide what's off, and restart the attempt so it all takes effect.
    void debugApply() {
        auto fields = m_fields.self();
        if (!fields->begun) return;
        if (isActive("ship-wave") && m_objects) {
            for (auto obj : CCArrayExt<GameObject*>(m_objects)) {
                if (obj && obj->m_objectType == GameObjectType::ShipPortal) obj->m_objectType = GameObjectType::WavePortal;
            }
        }
        setSpeed(isActive("speed"));
        this->setupHud();
        auto show = [](CCNode* node, char const* id) { if (node) node->setVisible(isActive(id)); };
        show(fields->randHud, "randomizer");
        show(fields->shield.name, "shield");
        show(fields->jump.name, "double-jump");
        show(fields->laser.name, "laser-eyes");
        show(fields->snackLabel, "snacks");
        if (fields->buddy && !fields->buddyBusy) fields->buddy->setVisible(false);
        if (!isActive("shaky-icon") && fields->shaking) {
            fields->shaking = false;
            for (auto p : { m_player1, m_player2 }) {
                if (p && p->m_mainLayer) p->m_mainLayer->setPosition({ 0.f, 0.f });
            }
        }
        if (!isActive("shadow-clone") && fields->ghost) fields->ghost->setVisible(false);
        if (!isActive("chaser") && fields->chaser) fields->chaser->setVisible(false);
        if (!isActive("googly-eyes")) {
            for (auto p : { m_player1, m_player2 }) {
                if (!p || !p->m_iconSprite || !p->m_iconSprite->getParent()) continue;
                if (auto eyes = p->m_iconSprite->getParent()->getChildByID("googly-eyes"_spr)) eyes->removeFromParent();
            }
        }
        this->resetLevel();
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
        fields->shieldPulse = 0.f; // pulse once when the attempt starts
        if (isActive("randomizer")) this->pickNextMode();
        g_dj.pending = nullptr;
        g_dj.groundPress = nullptr;
        fields->jump.reset();
        fields->meteorTimer = 5.f;
        fields->lastX = -1.f;
        fields->vx = 0.f;

        // Shadow clone: the attempt that just ended becomes the ghost.
        if (fields->recording.size() > 30) fields->lastAttempt = std::move(fields->recording);
        fields->recording.clear();
        fields->attemptTime = 0.f;
        fields->ghostIndex = 0;
        fields->ghostMode = -1;

        fields->laser.reset();
        fields->laserScan = 0.f;

        if (fields->buddy) {
            fields->buddy->stopAllActions();
            fields->buddy->setScale(1.f);
            fields->buddy->setVisible(false); // only shows up to munch
            fields->buddyBusy = false;
        }
        fields->buddyTimer = randf(8.f, 14.f);

        fields->orbs.clear();    // these nodes live in fx too
        g_orbPress = nullptr;
        fields->orbTimer = randf(2.f, 4.f);
        fields->portals.clear();
        fields->portalTimer = randf(5.f, 8.f);
        fields->windCps.clear();
        fields->windCpTimer = 0.f;
        fields->windUsed = false;
        fields->quakeTimer = randf(20.f, 35.f);
        fields->surgeTimer = randf(15.f, 25.f);
        fields->surgeWarn = -1.f;
        fields->surgeT = -1.f;
        if (fields->surgeLabel) fields->surgeLabel->setVisible(false);
        setSpeed(isActive("speed"));
        if (fields->ad) {
            fields->ad->removeFromParent();
            fields->ad = nullptr;
        }
        fields->adTimer = randf(8.f, 14.f);
        g_jumpPresses = 0;
        fields->quakeWarn = -1.f;
        fields->hops.clear();    // positions were put back in resetLevel
        fields->hopTimer = 2.f;

        fields->snacks.clear(); // their nodes live in fx, cleared on reset
        fields->snackTimer = 4.f;
        fields->snacksMissed = 0;
        fields->snacksEaten = 0;
        this->updateSnackLabel();

        if (fields->chaser) {
            fields->chaser->stopAllActions();
            fields->chaser->setScaleX(fields->chaserJaw ? 0.6f : 1.f);
            fields->chaser->setScaleY(fields->chaserJaw ? 0.6f : 1.f);
            fields->chaser->setRotation(0.f);
            if (fields->persist) fields->chaser->setPosition(posIn(fields->persist, m_player1) - CCPoint { 400.f, 0.f });
            fields->chaser->setVisible(false); // only shows up when you die
        }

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
        auto fields = m_fields.self();
        if (fields->rewinding) {
            // Second Wind: GD loads our checkpoint like practice mode does.
            if (fields->fx) fields->fx->removeAllChildren();
            this->restoreHazards();
            this->landHops();
            m_checkpointArray->addObject(fields->windTarget);
            PlayLayer::resetLevel();
            m_checkpointArray->removeObject(fields->windTarget);
            if (m_level) m_level->m_attempts = fields->savedAttempts;
            fields->snacks.clear();
            fields->snacksMissed = 0;
            this->updateSnackLabel();
            fields->orbs.clear();
            fields->portals.clear();
            fields->meteorTimer = 5.f;
            fields->lastX = -1.f;
            return;
        }
        if (fields->windT >= 0.f) this->endWind(true); // restarted mid-cinematic
        if (fields->fx) fields->fx->removeAllChildren();
        this->restoreHazards();
        this->landHops();
        PlayLayer::resetLevel();
        if (m_level) m_level->m_attempts = fields->savedAttempts; // don't count attempts
        if (fields->begun) this->newAttempt();
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        auto fields = m_fields.self();
        if (!fields->begun) return;

        if (isActive("rgb")) {
            // Gamer RGB: only your secondary colour cycles, smoothly; your
            // main colour stays as it is.
            fields->hue = std::fmod(fields->hue + dt * 0.25f, 1.f);
            for (auto p : { m_player1, m_player2 }) {
                if (!p) continue;
                p->setSecondColor(hsv(fields->hue));
                if (p->m_hasGlow) {
                    p->m_hasCustomGlowColor = true;
                    p->m_glowColor = hsv(fields->hue);
                    p->updateGlowColor();
                }
            }
        }

        // Game speed (x1.1 curse, x1.25 surges); reapplied every frame so the
        // music stays pitched after restarts.
        if (isActive("speed") || isActive("speed-surges")) {
            setSpeedScale((isActive("speed") ? 1.1f : 1.f) * (fields->surgeT > 0.f ? 1.25f : 1.f));
        }

        if (fields->invulnerable > 0.f) fields->invulnerable -= dt;

        if (isActive("lying-progress")) {
            fields->lieTimer -= dt;
            if (fields->lieTimer <= 0.f) {
                fields->lieTimer = randf(0.8f, 2.f);
                fields->lieOffset = randInt(-15, 15);
            }
        }

        if (!m_player1 || m_player1->m_isDead || m_hasCompletedLevel) return;

        if (fields->windFade >= 0.f) {
            fields->windFade += dt;
            float k = std::min(1.f, fields->windFade / 1.2f);
            this->setMusicVolume(fields->musicVolume * k);
            if (k >= 1.f) fields->windFade = -1.f;
        }
        if (isActive("second-wind") && !fields->windUsed && !m_isPracticeMode && !m_gameState.m_isDualMode) {
            fields->windCpTimer -= dt;
            if (fields->windCpTimer <= 0.f) {
                fields->windCpTimer = 0.5f;
                if (auto cp = this->createCheckpoint()) {
                    fields->windCps.emplace_back(fields->attemptTime, cp);
                    if (fields->windCps.size() > 8) fields->windCps.erase(fields->windCps.begin());
                }
            }
        }

        bool shieldWasReady = fields->shield.ready();
        fields->shield.tick(dt);
        // One pulse when the shield is up: at the start of the attempt and
        // when it finishes recharging.
        bool pulse = isActive("shield") && fields->shield.ready() && (!shieldWasReady || fields->shieldPulse == 0.f);
        if (pulse && m_player1->getParent()) {
            fields->shieldPulse = 1.f;
            if (auto w = wave(m_player1->getParent(), m_player1->getPosition(), { 120, 255, 255 }, 16.f, 30.f, 0.8f, true, 3)) {
                w->followObject(m_player1, false);
            }
        }
        fields->jump.tick(dt);
        if (isActive("double-jump") || isActive("random-orbs")) this->updateDoubleJump();

        if (isActive("meteors") && dt > 0.f) {
            float x = m_player1->getPositionX();
            if (fields->lastX >= 0.f) fields->vx = fields->vx * 0.9f + ((x - fields->lastX) / dt) * 0.1f;
            fields->lastX = x;
            fields->meteorTimer -= dt;
            if (fields->meteorTimer <= 0.f) {
                fields->meteorTimer = randf(7.f, 11.f);
                this->spawnMeteor();
            }
        }

        fields->laser.tick(dt);
        fields->attemptTime += dt;
        if (isActive("shadow-clone")) this->updateShadowClone();
        if (isActive("laser-eyes")) this->updateLaser(dt);
        if (isActive("spikey-friend")) this->updateBuddy(dt);
        if (isActive("snacks")) this->updateSnacks(dt);
        if (isActive("chaser")) this->updateChaser(dt);
        if (isActive("random-orbs")) this->updateOrbs(dt);
        if (isActive("earthquake")) this->updateQuake(dt);
        if (isActive("speed-surges")) this->updateSurges(dt);
        if (isActive("shaky-icon")) this->updateShake();
        if (isActive("popup-ads")) this->updateAds(dt);
        if (isActive("random-portals")) this->updatePortals(dt);
        if (isActive("jumping-spikes")) this->updateHops(dt);

        if (isActive("robtop")) {
            fields->robTimer -= dt;
            if (fields->robTimer <= 0.f) {
                fields->robTimer = randf(28.f, 44.f);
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
        // Some deaths (like bonking a block) may come without an object, so
        // only GD's anti-cheat check is ignored here.
        bool realHit = fields->begun && player && !player->m_isDead && !(object && object == m_anticheatSpike);
        if (realHit && isActive("shield")) {
            if (fields->invulnerable > 0.f) return; // still inside the thing that broke the shield
            if (fields->shield.ready()) {
                fields->shield.use();
                fields->invulnerable = 0.8f;
                this->shieldFlash();
                return;
            }
        }
        if (fields->windT >= 0.f) return; // mid-cinematic
        if (realHit && player == m_player1 && this->trySecondWind()) return;
        bool wasAlive = player && !player->m_isDead;
        PlayLayer::destroyPlayer(player, object);
        if (fields->begun && wasAlive && player->m_isDead) this->onDeath(player);
    }

    void onDeath(PlayerObject* player) {
        auto fields = m_fields.self();
        if (fields->chaser && fields->persist) {
            // Fades in just behind you, opens wide, lunges, and bites down
            // using GD's own monster animations.
            auto chaser = fields->chaser;
            float sx = chaser->getScaleX();
            auto at = posIn(fields->persist, player);
            // GD's monster faces left, so it comes in from the right, mouth first.
            auto bite = at + CCPoint { fields->chaserW * sx * 0.25f, 0.f };
            chaser->stopAllActions();
            chaser->setRotation(0.f);
            chaser->setPosition(bite + CCPoint { 70.f, 0.f });
            chaser->setVisible(true);
            auto obj = fields->chaserObj;
            auto animated = obj ? typeinfo_cast<AnimatedGameObject*>(obj) : nullptr;
            if (obj) {
                obj->setOpacity(0);
                obj->runAction(CCFadeIn::create(0.2f));
            }
            if (animated) animated->playAnimation(1); // attack: mouth open
            chaser->runAction(CCSequence::create(
                CCDelayTime::create(0.2f),
                CCEaseIn::create(CCMoveTo::create(0.18f, bite), 2.2f),
                CallFuncExt::create([animated] { if (animated) animated->playAnimation(0); }), // bite
                nullptr
            ));
            if (fields->chaserJaw) fields->chaserJaw->runAction(CCSequence::create(CCMoveTo::create(0.1f, { 0.f, -40.f }), CCMoveTo::create(0.1f, { 0.f, -14.f }), nullptr));
        }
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

        // The meteor: GD's own fireball object, pointed along its fall.
        auto rock = CCNode::create();
        CCPoint const start = target + CCPoint { 170.f, 430.f };
        if (auto fireball = GameObject::createWithKey(1582)) {
            fireball->setObjectColor({ 255, 110, 20 });
            fireball->setChildColor({ 255, 220, 80 });
            fireball->setScale(1.3f);
            auto travel = target - start;
            fireball->setRotation(-std::atan2(travel.y, travel.x) * 180.f / 3.14159f);
            rock->addChild(fireball);
        }
        auto body = CCDrawNode::create();
        if (!rock->getChildrenCount()) {
        for (int i = 3; i >= 1; i--) {
            float t = i / 3.f;
            body->drawDot({ 9.f * i, 12.f * i }, 9.f - 2.f * i, { 1.f, 0.45f + 0.15f * t, 0.1f, 0.55f - 0.15f * i });
        }
        body->drawDot({ 0.f, 0.f }, 13.f, { 0.55f, 0.15f, 0.05f, 1.f });
        body->drawDot({ 0.f, 0.f }, 10.f, { 1.f, 0.5f, 0.1f, 1.f });
        body->drawDot({ -2.f, -2.f }, 5.5f, { 1.f, 0.9f, 0.5f, 1.f });
        rock->addChild(body);
        } // fallback rock if GD couldn't make the fireball
        rock->setPosition(start);
        fx->addChild(rock, 5);

        auto self = this;
        rock->runAction(CCSequence::create(
            CCEaseIn::create(CCMoveTo::create(lead, target), 1.6f),
            CallFuncExt::create([self, target, shadow, fx] {
                burst(fx, target, { 1.f, 0.55f, 0.1f, 0.9f }, 30.f);
                wave(fx, target, { 255, 230, 120 }, 5.f, 70.f, 0.5f, true, 6);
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

    // ------------------------------------------- removing hazards --

    // The nearest spike/saw in front of the player, between min and max units ahead.
    GameObject* hazardAhead(float minAhead, float maxAhead, float maxDy) {
        if (!m_objects || !m_player1) return nullptr;
        float px = m_player1->getPositionX(), py = m_player1->getPositionY();
        float dir = m_player1->m_isGoingLeft ? -1.f : 1.f;
        GameObject* best = nullptr;
        float bestDx = maxAhead;
        for (auto obj : CCArrayExt<GameObject*>(m_objects)) {
            if (!obj || obj->m_objectType != GameObjectType::Hazard || !obj->isVisible()) continue;
            float dx = (static_cast<float>(obj->m_positionX) - px) * dir;
            if (dx < minAhead || dx > bestDx) continue;
            if (std::abs(static_cast<float>(obj->m_positionY) - py) > maxDy) continue;
            best = obj;
            bestDx = dx;
        }
        return best;
    }

    // Takes a hazard out of the level until the next attempt.
    void removeHazard(GameObject* obj) {
        if (!obj) return;
        m_fields->removed.push_back(obj);
        this->removeObjectFromSection(obj);
        obj->setVisible(false);
    }

    void restoreHazards() {
        auto& removed = m_fields->removed;
        for (auto& obj : removed) {
            obj->setVisible(true);
            this->addToSection(obj);
        }
        removed.clear();
    }

    CCPoint objectPosIn(CCNode* node, GameObject* obj) {
        CCPoint p { static_cast<float>(obj->m_positionX), static_cast<float>(obj->m_positionY) };
        auto parent = m_player1 ? m_player1->getParent() : nullptr;
        if (!parent || !node) return p;
        return node->convertToNodeSpace(parent->convertToWorldSpace(p));
    }

    // ----------------------------------------------- shadow clone --

    void updateShadowClone() {
        auto fields = m_fields.self();
        auto layer = fields->persist;
        if (!layer) return;
        if (fields->recording.size() < 30000) {
            fields->recording.push_back({ fields->attemptTime, posIn(layer, m_player1), m_player1->getRotation(), currentMode(m_player1), m_player1->m_vehicleSize });
        }

        auto ghost = fields->ghost;
        auto const& frames = fields->lastAttempt;
        if (!ghost) return;
        float const lead = 0.3f; // the ghost runs slightly ahead of you
        float showTime = fields->attemptTime + lead;
        if (frames.empty() || showTime > frames.back().t) {
            ghost->setVisible(false);
            return;
        }
        auto& i = fields->ghostIndex;
        while (i + 1 < frames.size() && frames[i + 1].t <= showTime) i++;
        auto const& f = frames[i];
        if (f.mode != fields->ghostMode) {
            fields->ghostMode = f.mode;
            ghost->updatePlayerFrame(iconIdFor(f.mode), iconTypeFor(f.mode));
            ghost->setOpacity(110);
        }
        ghost->setVisible(true);
        ghost->setPosition(f.pos);
        ghost->setRotation(f.rotation);
        ghost->setScale(f.scale);
    }

    // ------------------------------------------------- laser eyes --

    void updateLaser(float dt) {
        auto fields = m_fields.self();
        if (!fields->laser.ready()) return;
        fields->laserScan -= dt;
        if (fields->laserScan > 0.f) return;
        fields->laserScan = 0.12f;
        auto target = this->hazardAhead(50.f, 170.f, 45.f);
        if (!target || !fields->fx) return;

        auto from = posIn(fields->fx, m_player1);
        auto to = objectPosIn(fields->fx, target);
        auto diff = to - from;
        float len = std::sqrt(diff.x * diff.x + diff.y * diff.y);
        float angle = std::atan2(diff.y, diff.x) * 180.f / 3.14159f;

        // Beam: a red bar with a hot core, from your eyes to the spike.
        for (auto [h, color] : { std::pair { 7.f, ccColor4B { 255, 40, 40, 200 } }, std::pair { 3.f, ccColor4B { 255, 230, 220, 255 } } }) {
            auto beam = CCLayerColor::create(color, len, h);
            beam->ignoreAnchorPointForPosition(false);
            beam->setAnchorPoint({ 0.f, 0.5f });
            beam->setPosition(from);
            beam->setRotation(-angle);
            fields->fx->addChild(beam, 15);
            beam->runAction(CCSequence::create(CCDelayTime::create(0.08f), CCFadeOut::create(0.2f), CCRemoveSelf::create(), nullptr));
        }
        burst(fields->fx, to, { 1.f, 0.3f, 0.2f, 0.9f }, 22.f);
        this->removeHazard(target);
        fields->laser.use();
        playSound("explode_11.ogg");
    }

    // ---------------------------------------------- spikey friend --

    void updateBuddy(float dt) {
        auto fields = m_fields.self();
        auto buddy = fields->buddy;
        if (!buddy || !fields->persist) return;
        if (!fields->buddyBusy) {
            // follow just behind and above you, with a bit of bob
            auto home = posIn(fields->persist, m_player1)
                + CCPoint { m_player1->m_isGoingLeft ? 30.f : -30.f, 38.f + 4.f * std::sin(fields->attemptTime * 4.f) };
            auto pos = buddy->getPosition();
            float k = std::min(1.f, dt * 8.f);
            buddy->setPosition(pos + (home - pos) * k);
        }
        fields->buddyTimer -= dt;
        if (fields->buddyTimer > 0.f || fields->buddyBusy) return;
        auto target = this->hazardAhead(120.f, 380.f, 90.f);
        if (!target) {
            fields->buddyTimer = 0.5f; // look again soon
            return;
        }
        fields->buddyTimer = randf(15.f, 22.f);
        fields->buddyBusy = true;
        auto to = objectPosIn(fields->persist, target);
        Ref<GameObject> obj = target;
        auto self = this;
        // He only shows up for the munch: pops in next to you, eats, pops out.
        buddy->stopAllActions();
        buddy->setScale(0.f);
        buddy->setVisible(true);
        burst(fields->persist, buddy->getPosition(), { 1.f, 1.f, 1.f, 0.7f }, 12.f);
        buddy->runAction(CCSequence::create(
            CCEaseBackOut::create(CCScaleTo::create(0.2f, 1.f)),
            CCEaseInOut::create(CCMoveTo::create(0.45f, to + CCPoint { 0.f, 10.f }), 2.f),
            CallFuncExt::create([self, obj, to] {
                auto f = static_cast<WYRPlayLayer*>(self)->m_fields.self();
                if (f->fx) burst(f->fx, static_cast<WYRPlayLayer*>(self)->objectPosIn(f->fx, obj), { 1.f, 1.f, 1.f, 0.9f }, 18.f);
                static_cast<WYRPlayLayer*>(self)->removeHazard(obj);
                playSound("chest07.ogg");
            }),
            CCScaleTo::create(0.08f, 1.4f),
            CCScaleTo::create(0.12f, 1.f),
            CCDelayTime::create(0.15f),
            CCEaseBackIn::create(CCScaleTo::create(0.2f, 0.f)),
            CallFuncExt::create([self] {
                auto f = static_cast<WYRPlayLayer*>(self)->m_fields.self();
                f->buddyBusy = false;
                if (f->buddy) f->buddy->setVisible(false);
            }),
            nullptr
        ));
    }

    // -------------------------------------------------- snack run --

    void updateSnackLabel() {
        auto fields = m_fields.self();
        if (!fields->snackLabel) return;
        fields->snackLabel->setString(fmt::format("SNACKS {}   MISSED {}/3", fields->snacksEaten, fields->snacksMissed).c_str());
        fields->snackLabel->setColor(fields->snacksMissed >= 2 ? ccColor3B { 255, 90, 90 } : ccColor3B { 255, 255, 255 });
    }

    void updateSnacks(float dt) {
        auto fields = m_fields.self();
        auto fx = fields->fx;
        if (!fx) return;
        auto p = posIn(fx, m_player1);
        float dir = m_player1->m_isGoingLeft ? -1.f : 1.f;

        fields->snackTimer -= dt;
        if (fields->snackTimer <= 0.f) {
            fields->snackTimer = randf(10.f, 14.f); // rare, so fewer chances to miss
            auto node = makeSnack();
            CCPoint pos { p.x + dir * 260.f, p.y + randf(-10.f, 10.f) };
            node->setPosition(pos);
            node->setScale(0.f);
            fx->addChild(node, 8);
            node->runAction(CCEaseBackOut::create(CCScaleTo::create(0.25f, 1.f)));
            node->runAction(CCRepeatForever::create(CCSequence::create(CCRotateTo::create(0.5f, 12.f), CCRotateTo::create(0.5f, -12.f), nullptr)));
            fields->snacks.push_back({ node, pos });
        }

        auto& snacks = fields->snacks;
        for (size_t i = 0; i < snacks.size();) {
            auto& s = snacks[i];
            bool eaten = ccpDistance(p, s.pos) < 28.f;
            bool missed = !eaten && (p.x - s.pos.x) * dir > 30.f;
            if (!eaten && !missed) {
                i++;
                continue;
            }
            if (eaten) {
                fields->snacksEaten++;
                burst(fx, s.pos, { 1.f, 0.9f, 0.5f, 0.9f }, 16.f);
                s.node->removeFromParent();
                playSound("counter003.ogg");
            }
            else {
                fields->snacksMissed++;
                s.node->stopAllActions();
                s.node->runAction(CCSequence::create(
                    CCSpawn::create(CCMoveBy::create(0.5f, { 0.f, -60.f }), CCScaleTo::create(0.5f, 0.f), nullptr),
                    CCRemoveSelf::create(),
                    nullptr
                ));
            }
            snacks.erase(snacks.begin() + i);
            this->updateSnackLabel();
            if (fields->snacksMissed >= 3) {
                this->meteorHit(m_player1); // went hungry
                return;
            }
        }
    }

    // ----------------------------------------------------- chaser --

    void updateChaser(float dt) {
        // The Monster only appears when you die (see onDeath).
    }

    // ------------------------------------------------ speed surges --

    // Every 15-25 seconds: a warning, then 3 seconds at x1.25.
    void updateSurges(float dt) {
        auto fields = m_fields.self();
        if (!fields->surgeLabel) {
            auto win = CCDirector::get()->getWinSize();
            fields->surgeLabel = CCLabelBMFont::create("SPEED SURGE!", "bigFont.fnt");
            fields->surgeLabel->setPosition({ win.width / 2.f, win.height - 40.f });
            fields->surgeLabel->setColor({ 255, 140, 40 });
            fields->surgeLabel->setVisible(false);
            m_uiLayer->addChild(fields->surgeLabel, 100);
        }
        auto label = fields->surgeLabel;
        if (fields->surgeT > 0.f) {
            fields->surgeT -= dt;
            label->setScale(0.55f + 0.05f * std::sin(fields->surgeT * 20.f));
            if (fields->surgeT <= 0.f) {
                fields->surgeT = -1.f;
                fields->surgeTimer = randf(15.f, 25.f);
                label->setVisible(false);
            }
            return;
        }
        if (fields->surgeWarn >= 0.f) {
            fields->surgeWarn -= dt;
            label->setVisible(std::fmod(fields->surgeWarn, 0.3f) > 0.12f); // flashing
            if (fields->surgeWarn < 0.f) {
                fields->surgeT = 3.f;
                label->setVisible(true);
                label->setString("x1.25");
                playSound("counter003.ogg");
            }
            return;
        }
        fields->surgeTimer -= dt;
        if (fields->surgeTimer <= 0.f) {
            fields->surgeWarn = 1.2f;
            label->setString("SPEED SURGE!");
            label->setScale(0.55f);
        }
    }

    // ------------------------------------------------- shaky icon --

    // Only the drawing shakes, never the hitbox.
    void updateShake() {
        m_fields->shaking = true;
        for (auto p : { m_player1, m_player2 }) {
            if (p && p->m_mainLayer) p->m_mainLayer->setPosition({ randf(-1.6f, 1.6f), randf(-1.6f, 1.6f) });
        }
    }

    // ---------------------------------------------------- pop-up ads --

    // A fake ad pops up every so often. Press jump 3 times to close it
    // (you still jump, of course).
    void updateAds(float dt) {
        auto fields = m_fields.self();
        int presses = g_jumpPresses;
        g_jumpPresses = 0;
        if (auto ad = fields->ad) {
            if (presses <= 0) return;
            fields->adHits += presses;
            ad->stopActionByTag(9);
            ad->setRotation(0.f);
            auto wiggle = CCSequence::create(CCRotateTo::create(0.04f, 4.f), CCRotateTo::create(0.04f, -4.f), CCRotateTo::create(0.04f, 0.f), nullptr);
            wiggle->setTag(9);
            ad->runAction(wiggle);
            int left = std::max(0, 3 - fields->adHits);
            if (fields->adCount) fields->adCount->setString(fmt::format("Press JUMP {}x to close", left).c_str());
            if (left == 0) {
                ad->stopAllActions();
                ad->runAction(CCSequence::create(CCEaseBackIn::create(CCScaleTo::create(0.18f, 0.f)), CCRemoveSelf::create(), nullptr));
                fields->ad = nullptr;
                fields->adCount = nullptr;
                fields->adTimer = randf(10.f, 18.f);
            }
            return;
        }
        fields->adTimer -= dt;
        if (fields->adTimer > 0.f) return;
        this->showAd();
    }

    void showAd() {
        auto fields = m_fields.self();
        auto win = CCDirector::get()->getWinSize();
        auto const& text = FAKE_ADS[randInt(0, static_cast<int>(std::size(FAKE_ADS)) - 1)];
        CCSize const size { 210.f, 118.f };

        auto ad = CCNode::create();
        ad->setContentSize(size);
        ad->setAnchorPoint({ 0.5f, 0.5f });
        ad->ignoreAnchorPointForPosition(false);
        if (auto panel = NineSlice::create("GJ_square01.png", { 0, 0, 80, 80 })) {
            panel->setContentSize(size);
            panel->setAnchorPoint({ 0.f, 0.f });
            ad->addChild(panel);
        }
        else {
            ad->addChild(CCLayerColor::create({ 120, 60, 20, 240 }, size.width, size.height));
        }
        auto title = CCLabelBMFont::create(text.title, "goldFont.fnt");
        title->setScale(std::min(0.6f, (size.width - 40.f) / std::max(1.f, title->getContentSize().width)));
        title->setPosition({ size.width / 2.f, size.height - 20.f });
        ad->addChild(title);
        // Word-wrap the message ourselves so it always stays inside the box.
        float const maxW = size.width - 30.f, scale = 0.7f;
        std::string wrapped, line;
        for (auto word : utils::string::split(std::string(text.body), " ")) {
            std::string test = line.empty() ? std::string(word) : line + " " + std::string(word);
            auto probe = CCLabelBMFont::create(test.c_str(), "chatFont.fnt");
            if (!line.empty() && probe->getContentSize().width * scale > maxW) {
                wrapped += line + "\n";
                line = std::string(word);
            }
            else line = test;
        }
        wrapped += line;
        auto body = CCLabelBMFont::create(wrapped.c_str(), "chatFont.fnt");
        body->setAlignment(kCCTextAlignmentCenter);
        float fit = std::min(scale, maxW / std::max(1.f, body->getContentSize().width));
        fit = std::min(fit, 54.f / std::max(1.f, body->getContentSize().height));
        body->setScale(fit);
        body->setPosition({ size.width / 2.f, size.height / 2.f + 2.f });
        ad->addChild(body);
        auto count = CCLabelBMFont::create("Press JUMP 3x to close", "bigFont.fnt");
        count->setScale(0.3f);
        count->setColor({ 255, 220, 120 });
        count->setPosition({ size.width / 2.f, 14.f });
        ad->addChild(count);
        if (auto x = CCSprite::createWithSpriteFrameName("GJ_closeBtn_001.png")) {
            x->setScale(0.5f);
            x->setPosition({ 6.f, size.height - 6.f });
            ad->addChild(x);
        }

        ad->setPosition({ randf(win.width * 0.3f, win.width * 0.72f), randf(win.height * 0.32f, win.height * 0.7f) });
        ad->setScale(0.f);
        m_uiLayer->addChild(ad, 60);
        ad->runAction(CCEaseBackOut::create(CCScaleTo::create(0.25f, 1.f)));
        playSound("chest07.ogg");
        fields->ad = ad;
        fields->adCount = count;
        fields->adHits = 0;
        g_jumpPresses = 0;
    }

    // ------------------------------------------------- earthquake --

    // About every 30 seconds: a light rumble, then a big shake (GD's own
    // camera shake, like the shake trigger).
    void updateQuake(float dt) {
        auto fields = m_fields.self();
        if (fields->quakeWarn >= 0.f) {
            fields->quakeWarn -= dt;
            if (fields->quakeWarn < 0.f) {
                this->shakeCamera(1.8f, 7.f, 0.02f);
                playSound("explode_11.ogg");
                fields->quakeTimer = randf(25.f, 35.f);
            }
            return;
        }
        fields->quakeTimer -= dt;
        if (fields->quakeTimer <= 0.f) {
            fields->quakeWarn = 1.f;
            this->shakeCamera(1.f, 1.5f, 0.02f); // the warning rumble
        }
    }

    // ------------------------------------------------ random orbs --

    // GD orbs drawn in the effects layer. They aren't real level objects
    // (adding those mid-level isn't safe), so the press is handled here.
    void updateOrbs(float dt) {
        auto fields = m_fields.self();
        auto fx = fields->fx;
        if (!fx) return;
        auto p = posIn(fx, m_player1);
        float dir = m_player1->m_isGoingLeft ? -1.f : 1.f;

        fields->orbTimer -= dt;
        if (fields->orbTimer <= 0.f) {
            fields->orbTimer = randf(2.5f, 4.5f);
            int type = randInt(0, OrbTypeCount - 1);
            if (auto obj = GameObject::createWithKey(ORB_KEYS[type])) {
                auto node = CCNode::create();
                // GD's own orb particles, in the orb's colours
                if (auto parts = CCParticleSystemQuad::create("ringEffect.plist", false)) {
                    auto const& c = ORB_PARTICLES[type];
                    parts->setPositionType(kCCPositionTypeGrouped);
                    parts->setStartColor(c[0]);
                    parts->setEndColor(c[1]);
                    node->addChild(parts, -1);
                }
                obj->setTag(1);
                node->addChild(obj);
                float up = m_player1->m_isUpsideDown ? -1.f : 1.f;
                CCPoint pos { p.x + dir * randf(240.f, 320.f), p.y + up * randf(25.f, 55.f) };
                node->setPosition(pos);
                node->setScale(0.f);
                fx->addChild(node, 8);
                node->runAction(CCEaseBackOut::create(CCScaleTo::create(0.25f, 1.f)));
                wave(fx, pos, { 255, 255, 255 }, 4.f, 26.f, 0.35f, true, 3);
                fields->orbs.push_back({ node, pos, type, false });
            }
        }

        // Real orbs pulse to the music.
        float beat = std::clamp(m_player1->m_audioScale, 0.f, 1.f);
        for (auto& o : fields->orbs) {
            if (o.used) continue;
            if (auto obj = o.node->getChildByTag(1)) obj->setScale(0.8f + 0.35f * beat);
        }

        // A press this frame: use the first orb you're touching, like GD does.
        auto press = g_orbPress;
        g_orbPress = nullptr;
        auto& orbs = fields->orbs;
        for (size_t i = 0; i < orbs.size();) {
            auto& o = orbs[i];
            if (press == m_player1 && !o.used && ccpDistance(p, o.pos) < 30.f) {
                o.used = true;
                press = nullptr;
                this->useOrb(m_player1, o);
            }
            if ((p.x - o.pos.x) * dir > 200.f) { // long behind you
                o.node->removeFromParent();
                orbs.erase(orbs.begin() + i);
                continue;
            }
            i++;
        }
    }

    void useOrb(PlayerObject* pl, FakeOrb& o) {
        double v = jumpVelocity(pl);
        switch (o.type) {
            case YellowOrb:
                pl->m_yVelocity = v * (pl->m_isUpsideDown ? -1.0 : 1.0);
                break;
            case PinkOrb:
                pl->m_yVelocity = v * 0.72 * (pl->m_isUpsideDown ? -1.0 : 1.0);
                break;
            case BlueOrb:
                pl->flipGravity(!pl->m_isUpsideDown, true);
                pl->m_yVelocity = v * 0.4 * (pl->m_isUpsideDown ? -1.0 : 1.0);
                break;
            default: break;
        }
        pl->m_ringJumpedSincePress = true; // so double jump doesn't fire too
        ccColor3B colors[OrbTypeCount] = { { 255, 255, 0 }, { 255, 0, 255 }, { 0, 255, 255 } };
        if (auto fx = m_fields->fx) wave(fx, o.pos, colors[o.type], 10.f, 40.f, 0.35f, true, 4);
        o.node->stopAllActions();
        o.node->runAction(CCSequence::create(CCScaleTo::create(0.08f, 1.3f), CCScaleTo::create(0.15f, 0.f), nullptr));
    }

    // ------------------------------------------- surprise portals --

    void updatePortals(float dt) {
        auto fields = m_fields.self();
        auto fx = fields->fx;
        if (!fx) return;
        auto p = posIn(fx, m_player1);
        float dir = m_player1->m_isGoingLeft ? -1.f : 1.f;

        // One surprise at a time: wait until the last one (and its way back) is done.
        fields->portalTimer -= dt;
        if (fields->portalTimer <= 0.f && fields->portals.empty()) {
            fields->portalTimer = randf(9.f, 14.f);
            int now = currentMode(m_player1);
            int mode = randInt(0, ModeCount - 2);
            if (mode >= now) mode++;
            // Dodgeable: either on your path (jump over it) or floating
            // above it (just don't jump).
            float up = m_player1->m_isUpsideDown ? -1.f : 1.f;
            float lift = randInt(0, 1) ? 0.f : 65.f * up;
            this->addFakePortal({ p.x + dir * 320.f, p.y + lift }, mode, false);
        }

        auto& portals = fields->portals;
        for (size_t i = 0; i < portals.size();) {
            auto& fp = portals[i];
            if (!fp.passed && (p.x - fp.pos.x) * dir >= 0.f) {
                fp.passed = true;
                int from = currentMode(m_player1);
                bool touched = std::abs(p.y - fp.pos.y) < 40.f; // over or under it = dodged
                if (touched && from != fp.mode) {
                    switchMode(this, m_player1, fp.mode);
                    wave(fx, p, { 255, 255, 255 }, 10.f, 60.f, 0.4f, true, 4);
                    playSound("portal01.ogg");
                }
                // and a way back to what you were, a bit later
                if (touched && !fp.isReturn && from != fp.mode) this->addFakePortal({ p.x + dir * randf(300.f, 420.f), p.y }, from, true);
            }
            if (fp.passed && (p.x - fp.pos.x) * dir > 150.f) {
                fp.node->removeFromParent();
                portals.erase(portals.begin() + i);
                continue;
            }
            i++;
        }
    }

    void addFakePortal(CCPoint pos, int mode, bool isReturn) {
        auto fx = m_fields->fx;
        auto obj = fx ? GameObject::createWithKey(PORTAL_KEYS[mode]) : nullptr;
        if (!obj) return;
        auto node = CCNode::create();
        // GD's swirling portal particles
        auto const& pfx = PORTAL_FX[mode];
        if (auto parts = CCParticleSystemQuad::create(pfx.plist, false)) {
            parts->setPositionType(kCCPositionTypeGrouped);
            if (pfx.recolor) {
                parts->setStartColor(pfx.start);
                parts->setEndColor(pfx.end);
            }
            parts->setPosition({ -5.f, 0.f });
            node->addChild(parts, -1);
        }
        node->addChild(obj);
        // and a gentle pulse so it looks alive
        obj->runAction(CCRepeatForever::create(CCSequence::create(
            CCEaseSineInOut::create(CCScaleTo::create(0.45f, 1.06f)),
            CCEaseSineInOut::create(CCScaleTo::create(0.45f, 1.f)),
            nullptr)));
        if (m_player1->m_isGoingLeft) node->setScaleX(-1.f);
        node->setPosition(pos);
        obj->setOpacity(0);
        obj->runAction(CCFadeIn::create(0.3f));
        fx->addChild(node, 8);
        wave(fx, pos, { 255, 255, 255 }, 6.f, 50.f, 0.4f, true, 3);
        m_fields->portals.push_back({ node, pos, mode, false, isReturn });
    }

    // -------------------------------------------- jumping spikes --

    // Real hazards ahead shake, then hop up and land again. Their hitbox
    // moves with them. Everything goes back in place on restart.
    void updateHops(float dt) {
        auto fields = m_fields.self();
        float const shake = 0.45f, air = 0.6f;

        fields->hopTimer -= dt;
        if (fields->hopTimer <= 0.f) {
            fields->hopTimer = randf(1.2f, 2.2f);
            if (auto obj = this->hazardAhead(160.f, 360.f, 120.f)) {
                bool busy = std::any_of(fields->hops.begin(), fields->hops.end(), [obj](Hop const& h) { return h.obj == obj; });
                bool gone = std::any_of(fields->removed.begin(), fields->removed.end(), [obj](Ref<GameObject> const& r) { return r == obj; });
                if (!busy && !gone) {
                    fields->hops.push_back({ obj, { static_cast<float>(obj->m_positionX), static_cast<float>(obj->m_positionY) }, 0.f });
                }
            }
        }

        auto& hops = fields->hops;
        for (size_t i = 0; i < hops.size();) {
            auto& h = hops[i];
            h.t += dt;
            CCPoint at = h.base;
            if (h.t < shake) {
                at.x += std::sin(h.t * 90.f) * 1.5f; // telegraph
            }
            else if (h.t < shake + air) {
                float u = (h.t - shake) / air;
                at.y += 45.f * std::sin(u * 3.14159f);
            }
            this->moveObject(h.obj, at);
            if (h.t >= shake + air) {
                hops.erase(hops.begin() + i);
                continue;
            }
            i++;
        }
    }

    void moveObject(GameObject* obj, CCPoint at) {
        if (!obj) return;
        obj->setPosition(at);
        obj->m_positionX = at.x;
        obj->m_positionY = at.y;
        obj->m_isObjectRectDirty = true;
        obj->m_isOrientedBoxDirty = true;
        if (obj->m_glowSprite) obj->m_glowSprite->setPosition(at);
    }

    // Put every hopping hazard back on the ground.
    void landHops() {
        for (auto& h : m_fields->hops) this->moveObject(h.obj, h.base);
        m_fields->hops.clear();
    }

    // ------------------------------------------------- second wind --

    void setMusicVolume(float v) {
        auto engine = FMODAudioEngine::sharedEngine();
        if (engine && engine->m_backgroundMusicChannel) engine->m_backgroundMusicChannel->setVolume(v);
    }

    CCPoint screenPos(PlayerObject* p) {
        auto parent = p ? p->getParent() : nullptr;
        if (!parent) return CCDirector::get()->getWinSize() / 2.f;
        auto world = parent->convertToWorldSpace(p->getPosition());
        return m_uiLayer ? m_uiLayer->convertToNodeSpace(world) : world;
    }

    // Once per attempt: instead of dying, a short cinematic, then you're
    // back about 2 seconds earlier (GD's practice checkpoint system).
    bool trySecondWind() {
        auto fields = m_fields.self();
        if (!isActive("second-wind") || fields->windUsed || m_isPracticeMode || m_gameState.m_isDualMode) return false;
        Ref<CheckpointObject> target;
        for (auto it = fields->windCps.rbegin(); it != fields->windCps.rend(); ++it) {
            if (fields->attemptTime - it->first >= 1.8f) {
                target = it->second;
                break;
            }
        }
        if (!target) {
            // under 2 seconds in: take the oldest one that's at least a bit back
            for (auto& [t, cp] : fields->windCps) {
                if (fields->attemptTime - t >= 0.8f) {
                    target = cp;
                    break;
                }
            }
        }
        if (!target) return false; // right at the start of the attempt
        fields->windUsed = true;
        fields->windTarget = target;
        fields->windT = 0.f;
        fields->windRewound = false;
        fields->windFade = -1.f;
        if (auto engine = FMODAudioEngine::sharedEngine(); engine && engine->m_backgroundMusicChannel) {
            float v = 1.f;
            engine->m_backgroundMusicChannel->getVolume(&v);
            if (v > 0.01f) fields->musicVolume = v;
        }

        auto win = CCDirector::get()->getWinSize();
        auto overlay = CCNode::create();
        m_uiLayer->addChild(overlay, 50);
        fields->windOverlay = overlay;

        // dim + cinematic bars
        auto dim = CCLayerColor::create({ 0, 0, 0, 0 }, win.width, win.height);
        overlay->addChild(dim, 0);
        dim->runAction(CCFadeTo::create(0.3f, 120));
        float barH = win.height * 0.1f;
        auto top = CCLayerColor::create({ 0, 0, 0, 255 }, win.width, barH);
        top->setPosition({ 0.f, win.height });
        overlay->addChild(top, 2);
        top->runAction(CCEaseOut::create(CCMoveTo::create(0.25f, { 0.f, win.height - barH }), 2.f));
        auto bottom = CCLayerColor::create({ 0, 0, 0, 255 }, win.width, barH);
        bottom->setPosition({ 0.f, -barH });
        overlay->addChild(bottom, 2);
        bottom->runAction(CCEaseOut::create(CCMoveTo::create(0.25f, { 0.f, 0.f }), 2.f));

        // the cube shatters into pieces in your colours
        auto at = this->screenPos(m_player1);
        auto gm = GameManager::get();
        ccColor3B c1 = gm->colorForIdx(gm->getPlayerColor());
        ccColor3B c2 = gm->colorForIdx(gm->getPlayerColor2());
        fields->shards.clear();
        for (int i = 0; i < 16; i++) {
            auto shard = CCDrawNode::create();
            float sz = randf(3.f, 7.f);
            CCPoint tri[3] = { { -sz, -sz * 0.8f }, { sz, -sz * randf(0.3f, 1.f) }, { randf(-sz, sz), sz } };
            auto c = (i % 3 == 0) ? c2 : c1;
            shard->drawPolygon(tri, 3, { c.r / 255.f, c.g / 255.f, c.b / 255.f, 1.f }, 0.6f, { 0.f, 0.f, 0.f, 1.f });
            shard->setPosition(at);
            overlay->addChild(shard, 1);
            float ang = randf(0.f, 6.2832f), speed = randf(60.f, 160.f);
            fields->shards.push_back({ shard, { std::cos(ang) * speed, std::sin(ang) * speed }, randf(-400.f, 400.f), at });
        }
        wave(overlay, at, { 255, 255, 255 }, 5.f, 60.f, 0.4f, true, 3);
        m_player1->setVisible(false);
        playSound("explode_11.ogg");
        return true;
    }

    // Runs instead of GD's update while the cinematic plays (the level is frozen).
    void windTick(float dt) {
        auto fields = m_fields.self();
        fields->windT += dt;
        float t = fields->windT;
        float const rewindAt = 0.9f, landAt = 1.3f, endAt = 1.9f;

        // music fades out
        this->setMusicVolume(fields->musicVolume * std::max(0.f, 1.f - t / 0.6f));

        if (t < rewindAt) {
            // pieces drift and slow down, like slow motion
            float drag = std::max(0.f, 1.f - t / rewindAt);
            for (auto& s : fields->shards) {
                s.node->setPosition(s.node->getPosition() + s.vel * dt * drag);
                s.node->setRotation(s.node->getRotation() + s.spin * dt * drag);
            }
            return;
        }
        if (!fields->windRewound) {
            // back in time: GD loads the checkpoint
            fields->windRewound = true;
            fields->rewinding = true;
            this->resetLevel();
            fields->rewinding = false;
            m_player1->setVisible(false);
            fields->windTo = this->screenPos(m_player1);
            for (auto& s : fields->shards) s.from = s.node->getPosition();
            playSound("playSound_01.ogg");
        }
        if (t < landAt) {
            // the pieces rush back together
            float u = std::clamp((t - rewindAt) / (landAt - rewindAt), 0.f, 1.f);
            float e = u * u * u;
            for (auto& s : fields->shards) {
                s.node->setPosition(s.from + (fields->windTo - s.from) * e);
                s.node->setRotation(s.node->getRotation() + s.spin * dt * 2.f);
            }
            return;
        }
        if (!fields->shards.empty()) {
            // whole again
            for (auto& s : fields->shards) s.node->removeFromParent();
            fields->shards.clear();
            m_player1->setVisible(true);
            auto overlay = fields->windOverlay;
            burst(overlay, fields->windTo, { 1.f, 1.f, 1.f, 0.9f }, 30.f);
            wave(overlay, fields->windTo, { 255, 220, 120 }, 10.f, 140.f, 0.6f, true, 6);
            auto win = CCDirector::get()->getWinSize();
            auto flash = CCLayerColor::create({ 255, 255, 255, 160 }, win.width, win.height);
            overlay->addChild(flash, 3);
            flash->runAction(CCFadeOut::create(0.3f));
            auto text = CCLabelBMFont::create("SECOND WIND", "goldFont.fnt");
            text->setPosition({ win.width / 2.f, win.height * 0.68f });
            text->setScale(3.f);
            overlay->addChild(text, 4);
            text->runAction(CCEaseBackOut::create(CCScaleTo::create(0.25f, 1.1f)));
            playSound("achievement_01.ogg");
        }
        if (t >= endAt) this->endWind(false);
    }

    void endWind(bool aborted) {
        auto fields = m_fields.self();
        fields->windT = -1.f;
        fields->shards.clear();
        if (auto overlay = fields->windOverlay) {
            fields->windOverlay = nullptr;
            if (aborted) overlay->removeFromParent();
            else {
                for (auto child : CCArrayExt<CCNode*>(overlay->getChildren())) {
                    if (typeinfo_cast<CCRGBAProtocol*>(child)) child->runAction(CCFadeOut::create(0.3f));
                }
                overlay->runAction(CCSequence::create(CCDelayTime::create(0.35f), CCRemoveSelf::create(), nullptr));
            }
        }
        if (m_player1) m_player1->setVisible(true);
        fields->windTarget = nullptr;
        if (aborted) {
            this->setMusicVolume(fields->musicVolume);
            fields->windFade = -1.f;
        }
        else {
            fields->windFade = 0.f; // music fades back in
            fields->invulnerable = 0.4f;
        }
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
        if (auto parent = m_player1 ? m_player1->getParent() : nullptr) {
            for (auto [from, to, dur, outline] : { std::tuple { 10.f, 45.f, 0.3f, false }, std::tuple { 20.f, 90.f, 0.5f, true } }) {
                if (auto w = wave(parent, m_player1->getPosition(), { 120, 255, 255 }, from, to, dur, outline, 6)) w->followObject(m_player1, false);
            }
        }
        auto win = CCDirector::get()->getWinSize();
        auto flash = CCLayerColor::create({ 120, 255, 255, 140 }, win.width, win.height);
        m_uiLayer->addChild(flash, 90);
        flash->runAction(CCSequence::create(CCFadeOut::create(0.4f), CCRemoveSelf::create(), nullptr));
        playSound("counter003.ogg");
    }

    void levelComplete() {
        // Test mode only for the completion itself, so no stars, orbs,
        // coins or completion get saved.
        bool testMode = m_isTestMode;
        m_isTestMode = true;
        PlayLayer::levelComplete();
        m_isTestMode = testMode;
        if (m_fields->begun && isActive("crowd")) this->spawnCrowd();
    }

    void showNewBest(bool newReward, int orbs, int diamonds, bool demonKey, bool noRetry, bool noTitle) {
        // safe mode: no "new best" popup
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
        if (m_fields->windT >= 0.f || m_fields->windFade >= 0.f) this->setMusicVolume(m_fields->musicVolume);
        setSpeed(false);
        releaseAllIcons();
        g_portals = nullptr;
        PlayLayer::onQuit();
    }
};

// --------------------------------------------- base game layer bits --

class $modify(WYRBaseGameLayer, GJBaseGameLayer) {
    // Second Wind freezes the level while its cinematic plays.
    void update(float dt) {
        if (auto pl = typeinfo_cast<PlayLayer*>(this)) {
            auto wyr = static_cast<WYRPlayLayer*>(pl);
            if (wyr->m_fields->windT >= 0.f) {
                wyr->windTick(dt);
                return;
            }
        }
        GJBaseGameLayer::update(dt);
    }

    // Start As Wave: every attempt begins in wave.
    void setupLevelStart(LevelSettingsObject* settings) {
        if (settings && isActive("start-wave") && typeinfo_cast<PlayLayer*>(this)) settings->m_startMode = 4;
        GJBaseGameLayer::setupLevelStart(settings);
    }
};

// ------------------------------------------------------- random icon --

class $modify(WYRPlayerObject, PlayerObject) {
    bool pushButton(PlayerButton button) {
        if (button == PlayerButton::Jump && isActive("popup-ads") && PlayLayer::get() && this == PlayLayer::get()->m_player1) g_jumpPresses++;
        bool cube = button == PlayerButton::Jump && isPlayLayerPlayer(this) && !m_isDead && currentMode(this) == Cube;
        if (cube && (isActive("double-jump") || isActive("random-orbs"))) {
            if (m_isOnGround) g_dj.groundPress = this;
            else if (isActive("double-jump")) g_dj.pending = this;
        }
        if (button == PlayerButton::Jump && isActive("random-orbs") && isPlayLayerPlayer(this) && !m_isDead) g_orbPress = this;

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

        if (debugMode() && PlayLayer::get()) {
            auto dspr = ButtonSprite::create("Debug", "goldFont.fnt", "GJ_button_04.png", 0.7f);
            dspr->setScale(0.6f);
            auto dbtn = CCMenuItemSpriteExtra::create(dspr, this, menu_selector(WYRPauseLayer::onDebug));
            dbtn->setID("debug-button"_spr);
            dbtn->setPosition({ 0.f, 30.f });
            menu->addChild(dbtn);
        }
    }

    void onRunLog(CCObject*) {
        showRunLog();
    }

    void onDebug(CCObject*) {
        showDebug([] {
            if (auto pl = PlayLayer::get()) static_cast<WYRPlayLayer*>(pl)->debugApply();
        });
    }
};

// ------------------------------------------------------- safe mode --

class $modify(WYRLevel, GJGameLevel) {
    void savePercentage(int percent, bool isPracticeMode, int clicks, int attempts, bool isChkValid) {
        // never saves progress
    }
};

// The mod never counts anything: no attempts, jumps or other stats while
// you're in a level.
class $modify(WYRStats, GameStatsManager) {
    void incrementStat(char const* key, int amount) {
        if (PlayLayer::get()) return;
        GameStatsManager::incrementStat(key, amount);
    }
};

// ------------------------------------------------------ editor helper --

// With the "Show object IDs" setting on, selecting an object in the editor
// shows its ID, handy for picking objects for new options.
class $modify(WYREditorUI, EditorUI) {
    void selectObject(GameObject* object, bool ignoreFilter) {
        EditorUI::selectObject(object, ignoreFilter);
        if (object && Mod::get()->getSettingValue<bool>("show-object-ids")) {
            Notification::create(fmt::format("Object ID: {}", object->m_objectID), NotificationIcon::Info, 1.5f)->show();
        }
    }
};
