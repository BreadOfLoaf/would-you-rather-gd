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
    ccColor3B color1 {}, color2 {};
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
    g_icons.color1 = gm->colorForIdx(randInt(0, 106));
    g_icons.color2 = gm->colorForIdx(randInt(0, 106));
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
        bool shieldReady = true;
        float invulnerable = 0.f;
        CCLabelBMFont* shieldLabel = nullptr;

        // Lying progress bar
        float lieTimer = 0.f;
        int lieOffset = 0;

        // RGB
        float hue = 0.f;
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
            if (auto bg = NineSlice::create("square02b_001.png", { 0, 0, 80, 80 })) {
                bg->setContentSize({ 66.f, 86.f });
                bg->setColor({ 0, 0, 0 });
                bg->setOpacity(140);
                bg->setPosition({ 0.f, 0.f });
                bg->setAnchorPoint({ 0.5f, 0.5f });
                hud->addChild(bg, -1);
            }
            auto title = CCLabelBMFont::create("NEXT", "goldFont.fnt");
            title->setScale(0.5f);
            title->setPosition({ 0.f, 31.f });
            hud->addChild(title);
            auto icon = SimplePlayer::create(1);
            icon->setScale(0.95f);
            icon->setPosition({ 0.f, 3.f });
            hud->addChild(icon);
            auto label = CCLabelBMFont::create("10", "bigFont.fnt");
            label->setScale(0.5f);
            label->setPosition({ 0.f, -28.f });
            hud->addChild(label);
            fields->randHud = hud;
            fields->randLabel = label;
            fields->randIcon = icon;
        }

        if (isActive("shield") && !fields->shieldLabel) {
            auto label = CCLabelBMFont::create("SHIELD", "bigFont.fnt");
            label->setScale(0.4f);
            label->setAnchorPoint({ 0.f, 1.f });
            label->setPosition({ 8.f, win.height - 8.f });
            m_uiLayer->addChild(label, 100);
            fields->shieldLabel = label;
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
        fields->shieldReady = true;
        fields->invulnerable = 0.f;
        if (fields->shieldLabel) fields->shieldLabel->setColor({ 120, 255, 140 });
        if (isActive("randomizer")) this->pickNextMode();

        if (isActive("random-icon")) {
            rollIcons();
            for (auto p : { m_player1, m_player2 }) {
                if (!p) continue;
                p->updatePlayerFrame(g_icons.cube);
                p->updatePlayerShipFrame(g_icons.ship);
                p->updatePlayerRollFrame(g_icons.ball);
                p->updatePlayerBirdFrame(g_icons.ufo);
                p->updatePlayerDartFrame(g_icons.wave);
                p->updatePlayerSwingFrame(g_icons.swing);
                p->setColor(g_icons.color1);
                p->setSecondColor(g_icons.color2);
            }
            releaseOldIcons();
        }
    }

    void resetLevel() {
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
            fields->hue += dt * 0.5f;
            for (auto p : { m_player1, m_player2 }) {
                if (!p) continue;
                p->setColor(hsv(fields->hue));
                p->setSecondColor(hsv(fields->hue + 0.5f));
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
            if (fields->shieldReady) {
                fields->shieldReady = false;
                fields->invulnerable = 0.8f;
                if (fields->shieldLabel) fields->shieldLabel->setColor({ 110, 110, 110 });
                this->shieldFlash();
                return;
            }
        }
        PlayLayer::destroyPlayer(player, object);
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
