#include "WYR.hpp"

#include <Geode/ui/NineSlice.hpp>

using namespace geode::prelude;

namespace wyr {

namespace {

ccColor3B const RED = { 225, 55, 55 };
ccColor3B const BLUE = { 55, 115, 240 };
ccColor3B const GOLD = { 255, 214, 64 };

ccColor3B kindColor(Kind kind) {
    switch (kind) {
        case Kind::Curse: return { 255, 120, 120 };
        case Kind::Blessing: return { 120, 255, 140 };
        case Kind::Chaos: return { 215, 150, 255 };
    }
    return { 255, 255, 255 };
}

char const* kindName(Kind kind) {
    switch (kind) {
        case Kind::Curse: return "CURSE";
        case Kind::Blessing: return "BLESSING";
        case Kind::Chaos: return "CHAOS";
    }
    return "";
}

CCLabelBMFont* fitted(char const* text, char const* font, float maxW, float maxScale) {
    auto label = CCLabelBMFont::create(text, font);
    float w = label->getContentSize().width;
    label->setScale(w > 0 ? std::min(maxScale, maxW / w) : maxScale);
    return label;
}

// Wrapped text, scaled to fit a box.
CCLabelBMFont* wrapped(char const* text, char const* font, float width, float scale) {
    auto label = CCLabelBMFont::create(text, font, width / scale, kCCTextAlignmentCenter);
    label->setScale(scale);
    return label;
}

// Word-wraps `text` into lines no wider than `width` (unscaled units).
std::string wrapLines(std::string const& text, char const* font, float width) {
    auto probe = CCLabelBMFont::create("", font);
    auto measure = [&](std::string const& str) {
        probe->setString(str.c_str());
        return probe->getContentSize().width;
    };
    std::string out, line, word;
    std::vector<std::string> words;
    for (char c : text) {
        if (c == ' ') { if (!word.empty()) words.push_back(word); word.clear(); }
        else word += c;
    }
    if (!word.empty()) words.push_back(word);
    for (auto const& w : words) {
        auto candidate = line.empty() ? w : line + " " + w;
        if (!line.empty() && measure(candidate) > width) {
            out += (out.empty() ? "" : "\n") + line;
            line = w;
        }
        else line = candidate;
    }
    if (!line.empty()) out += (out.empty() ? "" : "\n") + line;
    return out;
}

// Centered multi-line text, as large as possible (up to maxScale) inside a box.
CCLabelBMFont* boxed(std::string const& text, char const* font, CCSize box, float maxScale) {
    for (float scale = maxScale; scale > 0.15f; scale -= 0.02f) {
        auto label = CCLabelBMFont::create(wrapLines(text, font, box.width / scale).c_str(), font);
        label->setAlignment(kCCTextAlignmentCenter);
        auto size = label->getContentSize();
        if (size.width * scale <= box.width && size.height * scale <= box.height) {
            label->setScale(scale);
            return label;
        }
    }
    auto label = CCLabelBMFont::create(text.c_str(), font);
    label->setScale(0.15f);
    return label;
}

// GD hides the cursor while playing; show it while a choice is on screen.
void showCursor(bool show) {
#if defined(GEODE_IS_WINDOWS) || defined(GEODE_IS_MACOS)
    if (!show && GameManager::get()->getGameVariable("0024")) return; // "show cursor in-game" is on
    CCEGLView::get()->showCursor(show);
#endif
}

// A coloured rounded panel (falls back to a plain rectangle).
CCNode* panel(ccColor3B color, CCSize size) {
    if (auto nine = NineSlice::create("square02b_001.png", { 0, 0, 80, 80 })) {
        nine->setContentSize(size);
        nine->setColor(color);
        nine->setAnchorPoint({ 0.f, 0.f });
        return nine;
    }
    return CCLayerColor::create({ color.r, color.g, color.b, 255 }, size.width, size.height);
}

// ------------------------------------------------------------ choice --

class ChoicePopup : public Popup {
protected:
    std::string m_level;
    std::function<void()> m_onDone;
    std::vector<Option const*> m_pair;
    std::vector<CCNode*> m_cards;
    CCMenu* m_menu = nullptr;
    bool m_picked = false;
    static constexpr float CARD_Y = 280.f / 2.f - 12.f;

    static constexpr float W = 460.f;
    static constexpr float H = 280.f;
    static constexpr float CARD_W = 192.f;
    static constexpr float CARD_H = 172.f;

    bool init(std::string level, std::vector<Option const*> pair, std::function<void()> onDone) {
        if (!Popup::init(W, H)) return false;
        m_level = std::move(level);
        m_pair = std::move(pair);
        m_onDone = std::move(onDone);
        m_closeBtn->setVisible(false); // you have to choose
        showCursor(true);

        auto title = CCLabelBMFont::create("WOULD YOU RATHER...", "bigFont.fnt");
        title->setColor(GOLD);
        title->setScale(0.f);
        title->setPosition({ W / 2.f, H - 30.f });
        m_mainLayer->addChild(title, 5);
        title->runAction(CCEaseBackOut::create(CCScaleTo::create(0.35f, 0.85f)));

        m_menu = CCMenu::create();
        m_menu->setPosition({ 0.f, 0.f });
        m_menu->setContentSize({ W, H });
        m_mainLayer->addChild(m_menu, 2);

        this->buildCards(0.15f);

        auto orBadge = CCNode::create();
        orBadge->setPosition({ W / 2.f, CARD_Y });
        m_mainLayer->addChild(orBadge, 4);
        auto orBg = panel({ 40, 24, 12 }, { 30.f, 30.f });
        orBg->setPosition({ -15.f, -15.f });
        orBadge->addChild(orBg);
        auto orLabel = CCLabelBMFont::create("OR", "bigFont.fnt");
        orLabel->setScale(0.42f);
        orBadge->addChild(orLabel);
        orBadge->setID("or-badge");
        orBadge->runAction(CCRepeatForever::create(CCSequence::create(
            CCEaseSineInOut::create(CCScaleTo::create(0.6f, 1.06f)), CCEaseSineInOut::create(CCScaleTo::create(0.6f, 1.f)), nullptr)));

        if (run().rerolls > 0) {
            auto spr = ButtonSprite::create(fmt::format("Reroll ({})", run().rerolls).c_str(), "goldFont.fnt", "GJ_button_04.png", 0.7f);
            spr->setScale(0.7f);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(ChoicePopup::onReroll));
            btn->setID("reroll");
            btn->setPosition({ W / 2.f, 22.f });
            m_menu->addChild(btn);
        }

        playSound("playSound_01.ogg");
        this->scheduleUpdate();
        return true;
    }

    // Gentle idle bob, out of phase between the two cards. A continuous sine
    // so it never hitches at a loop point.
    float m_time = 0.f;
    void update(float dt) override {
        Popup::update(dt);
        if (m_picked) return;
        m_time += dt;
        for (size_t i = 0; i < m_cards.size(); i++) {
            m_cards[i]->setPositionY(CARD_Y + 3.f * std::sin(m_time * 2.6f + i * 3.14159f));
        }
    }

    void buildCards(float delay) {
        for (auto card : m_cards) card->removeFromParent();
        m_cards.clear();

        for (int i = 0; i < 2; i++) {
            auto opt = m_pair[i];
            auto card = CCNode::create();
            card->setContentSize({ CARD_W, CARD_H });

            // GD popup style frame: thin white rim, thin black line, then the card.
            card->addChild(panel({ 255, 255, 255 }, { CARD_W, CARD_H }));
            auto rim = panel({ 0, 0, 0 }, { CARD_W - 4.f, CARD_H - 4.f });
            rim->setPosition({ 2.f, 2.f });
            card->addChild(rim);
            auto face = panel(i == 0 ? RED : BLUE, { CARD_W - 8.f, CARD_H - 8.f });
            face->setPosition({ 4.f, 4.f });
            card->addChild(face);

            auto shade = i == 0 ? ccColor3B { 120, 22, 22 } : ccColor3B { 22, 50, 130 };

            // Letter badge in the corner.
            auto badge = panel(shade, { 30.f, 30.f });
            badge->setPosition({ 12.f, CARD_H - 42.f });
            card->addChild(badge);
            auto letter = CCLabelBMFont::create(i == 0 ? "A" : "B", "bigFont.fnt");
            letter->setScale(0.55f);
            letter->setPosition({ 27.f, CARD_H - 27.f });
            card->addChild(letter);

            // Name: big Pusab, up to a few lines.
            auto name = boxed(opt->name, "bigFont.fnt", { CARD_W - 56.f, 46.f }, 0.6f);
            name->setPosition({ CARD_W / 2.f + 12.f, CARD_H - 30.f });
            card->addChild(name);

            // Description: smaller Pusab on a darker inset.
            auto inset = panel(shade, { CARD_W - 24.f, CARD_H - 74.f });
            inset->setPosition({ 12.f, 12.f });
            card->addChild(inset);
            auto desc = boxed(opt->description, "bigFont.fnt", { CARD_W - 38.f, CARD_H - 90.f }, 0.42f);
            desc->setPosition({ CARD_W / 2.f, 12.f + (CARD_H - 74.f) / 2.f });
            card->addChild(desc);

            auto btn = CCMenuItemSpriteExtra::create(card, this, menu_selector(ChoicePopup::onPick));
            btn->setTag(i);
            btn->setSizeMult(1.03f);
            float x = i == 0 ? W / 2.f - CARD_W / 2.f - 18.f : W / 2.f + CARD_W / 2.f + 18.f;
            btn->setPosition({ x, CARD_Y });
            m_menu->addChild(btn);
            m_cards.push_back(btn);

            // Cards slam in from their side.
            btn->setScale(0.f);
            btn->setRotation(i == 0 ? -12.f : 12.f);
            btn->runAction(CCSequence::create(
                CCDelayTime::create(delay + i * 0.15f),
                CCSpawn::create(
                    CCEaseBackOut::create(CCScaleTo::create(0.3f, 1.f)),
                    CCEaseBackOut::create(CCRotateTo::create(0.3f, i == 0 ? -2.f : 2.f)),
                    nullptr
                ),
                nullptr
            ));
        }
    }

    void onReroll(CCObject* sender) {
        if (m_picked || run().rerolls <= 0) return;
        auto pair = drawPair();
        if (pair.empty()) return;
        run().rerolls--;
        saveRun();
        m_pair = pair;
        this->buildCards(0.f);
        if (auto btn = typeinfo_cast<CCNode*>(sender)) btn->removeFromParent();
        playSound("playSound_01.ogg");
    }

    void onPick(CCObject* sender) {
        if (m_picked) return;
        m_picked = true;
        int picked = sender->getTag();
        if (auto badge = m_mainLayer->getChildByID("or-badge")) {
            badge->stopAllActions();
            badge->runAction(CCEaseIn::create(CCScaleTo::create(0.15f, 0.f), 2.f));
        }
        playSound("highscoreGet02.ogg");

        for (int i = 0; i < 2; i++) {
            auto card = m_cards[i];
            card->stopAllActions();
            card->setPositionY(CARD_Y);
            if (i == picked) {
                card->runAction(CCSequence::create(
                    CCEaseBackOut::create(CCScaleTo::create(0.2f, 1.15f)),
                    CCRepeat::create(CCSequence::create(CCRotateTo::create(0.06f, -4.f), CCRotateTo::create(0.06f, 4.f), nullptr), 3),
                    CCRotateTo::create(0.06f, 0.f),
                    nullptr
                ));
            }
            else {
                card->runAction(CCSpawn::create(
                    CCScaleTo::create(0.3f, 0.7f),
                    CCMoveBy::create(0.3f, { 0.f, -30.f }),
                    nullptr
                ));
                auto dim = panel({ 0, 0, 0 }, { CARD_W, CARD_H });
                if (auto rgba = typeinfo_cast<CCRGBAProtocol*>(dim)) rgba->setOpacity(0);
                static_cast<CCMenuItemSpriteExtra*>(card)->getNormalImage()->addChild(dim, 50);
                dim->runAction(CCFadeTo::create(0.3f, 170));
            }
        }

        Ref<ChoicePopup> self = this;
        this->runAction(CCSequence::create(
            CCDelayTime::create(1.0f),
            CallFuncExt::create([self, picked] { self->finish(picked); }),
            nullptr
        ));
    }

    void finish(int picked) {
        auto& r = run();
        auto chosen = m_pair[picked];
        r.log.push_back({ m_level, m_pair[0]->id, m_pair[1]->id, picked });
        activate(chosen->id);
        if (std::string_view(chosen->id) == "reroll") r.rerolls++;
        saveRun();

        auto onDone = m_onDone;
        bool cleanse = std::string_view(chosen->id) == "cleanse";
        this->onClose(nullptr);
        if (cleanse) showCleanse(onDone);
        else {
            showCursor(false);
            if (onDone) onDone();
        }
    }

public:
    static ChoicePopup* create(std::string level, std::vector<Option const*> pair, std::function<void()> onDone) {
        auto ret = new ChoicePopup();
        if (ret->init(std::move(level), std::move(pair), std::move(onDone))) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    void keyBackClicked() override {} // no escaping the choice

    static void showCleanse(std::function<void()> onDone);
};

// ----------------------------------------------------------- cleanse --

class CleansePopup : public Popup {
protected:
    std::function<void()> m_onDone;

    bool init(std::function<void()> onDone) {
        std::vector<std::string> curses;
        for (auto const& id : run().active) {
            if (auto opt = findOption(id); opt && opt->kind == Kind::Curse) curses.push_back(id);
        }
        float const h = 90.f + curses.size() * 34.f;
        if (!Popup::init(300.f, h)) return false;
        m_onDone = std::move(onDone);
        m_closeBtn->setVisible(false);
        this->setTitle("Cleanse: remove a curse", "goldFont.fnt", 0.8f, 20.f);

        auto menu = CCMenu::create();
        menu->setPosition({ 0.f, 0.f });
        menu->setContentSize({ 300.f, h });
        m_mainLayer->addChild(menu);
        for (size_t i = 0; i < curses.size(); i++) {
            auto opt = findOption(curses[i]);
            auto spr = ButtonSprite::create(opt->name, "bigFont.fnt", "GJ_button_06.png", 0.6f);
            spr->setScale(0.7f);
            auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(CleansePopup::onPick));
            btn->setUserObject(CCString::create(curses[i]));
            btn->setPosition({ 150.f, h - 60.f - i * 34.f });
            menu->addChild(btn);
        }
        return true;
    }

    void onPick(CCObject* sender) {
        if (auto id = typeinfo_cast<CCString*>(static_cast<CCNode*>(sender)->getUserObject())) {
            deactivate(id->getCString());
            saveRun();
            playSound("highscoreGet02.ogg");
        }
        auto onDone = m_onDone;
        this->onClose(nullptr);
        showCursor(false);
        if (onDone) onDone();
    }

public:
    static CleansePopup* create(std::function<void()> onDone) {
        auto ret = new CleansePopup();
        if (ret->init(std::move(onDone))) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    void keyBackClicked() override {}
};

void ChoicePopup::showCleanse(std::function<void()> onDone) {
    CleansePopup::create(std::move(onDone))->show();
}

// ----------------------------------------------------------- run log --

class RunLogPopup : public Popup {
protected:
    static constexpr float W = 400.f;
    static constexpr float H = 280.f;

    bool init() {
        if (!Popup::init(W, H)) return false;
        this->setTitle("Run Log", "goldFont.fnt", 0.9f, 20.f);
        this->build();
        return true;
    }

    void build() {
        if (auto old = m_mainLayer->getChildByID("log-content")) old->removeFromParent();
        auto content = CCNode::create();
        content->setID("log-content");
        m_mainLayer->addChild(content);

        auto const& r = run();
        auto mode = CCLabelBMFont::create(
            freestyle() ? "Freestyle (safe mode: nothing saves)" : fmt::format("Run  -  {} picks  -  {} rerolls", r.log.size(), r.rerolls).c_str(),
            "bigFont.fnt");
        mode->setScale(0.35f);
        mode->setPosition({ W / 2.f, H - 44.f });
        content->addChild(mode);

        float const listW = W - 40.f, listH = H - 100.f;
        auto scroll = ScrollLayer::create({ listW, listH });
        scroll->setAnchorPoint({ 0.f, 0.f }); // Geode 6 centers it by default
        scroll->setPosition({ 20.f, 42.f });
        content->addChild(scroll);
        auto bg = CCLayerColor::create({ 0, 0, 0, 70 }, listW, listH);
        bg->setPosition({ 20.f, 42.f });
        content->addChild(bg, -1);

        // Rows, top to bottom: active effects, then every choice (newest first).
        std::vector<CCNode*> rows;
        auto header = [&](char const* text) {
            auto l = CCLabelBMFont::create(text, "goldFont.fnt");
            l->setScale(0.6f);
            l->setAnchorPoint({ 0.f, 0.5f });
            auto row = CCNode::create();
            row->setContentSize({ listW, 22.f });
            l->setPosition({ 8.f, 11.f });
            row->addChild(l);
            rows.push_back(row);
        };
        auto line = [&](std::string const& text, ccColor3B color, float scale = 0.42f) {
            auto row = CCNode::create();
            row->setContentSize({ listW, 16.f });
            auto l = fitted(text.c_str(), "bigFont.fnt", listW - 24.f, scale);
            l->setAnchorPoint({ 0.f, 0.5f });
            l->setColor(color);
            l->setPosition({ 16.f, 8.f });
            row->addChild(l);
            rows.push_back(row);
        };

        header("Active");
        if (r.active.empty()) line("Nothing yet", { 180, 180, 180 });
        for (auto const& id : r.active) {
            if (auto opt = findOption(id)) line(fmt::format("{}  ({})", opt->name, kindName(opt->kind)), kindColor(opt->kind));
        }

        header("Choices");
        if (r.log.empty()) line("No choices yet", { 180, 180, 180 });
        for (auto it = r.log.rbegin(); it != r.log.rend(); ++it) {
            auto a = findOption(it->optionA), b = findOption(it->optionB);
            line(it->level, GOLD, 0.45f);
            auto show = [&](Option const* opt, bool picked) {
                if (!opt) return;
                line(fmt::format("{} {}", picked ? ">" : "  ", opt->name), picked ? ccColor3B { 120, 255, 140 } : ccColor3B { 140, 140, 140 }, 0.38f);
            };
            show(a, it->picked == 0);
            show(b, it->picked == 1);
        }

        float total = 0.f;
        for (auto row : rows) total += row->getContentSize().height;
        total = std::max(total, listH);
        scroll->m_contentLayer->setContentSize({ listW, total });
        float y = total;
        for (auto row : rows) {
            y -= row->getContentSize().height;
            row->setPosition({ 0.f, y });
            scroll->m_contentLayer->addChild(row);
        }
        scroll->scrollToTop();

        auto menu = CCMenu::create();
        menu->setPosition({ 0.f, 0.f });
        menu->setContentSize({ W, H });
        content->addChild(menu);
        auto resetSpr = ButtonSprite::create("Reset Run", "goldFont.fnt", "GJ_button_06.png", 0.7f);
        resetSpr->setScale(0.65f);
        auto resetBtn = CCMenuItemSpriteExtra::create(resetSpr, this, menu_selector(RunLogPopup::onReset));
        resetBtn->setPosition({ W / 2.f, 22.f });
        menu->addChild(resetBtn);
    }

    void onReset(CCObject*) {
        Ref<RunLogPopup> self = this;
        createQuickPopup("Reset Run", "Clear every active effect and the whole log?", "Cancel", "Reset",
            [self](auto, bool yes) {
                if (!yes) return;
                resetRun();
                self->build();
            });
    }

public:
    static RunLogPopup* create() {
        auto ret = new RunLogPopup();
        if (ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

// ------------------------------------------------------------- debug --

// Turn any choice on or off directly (setting: Debug mode).
class DebugPopup : public Popup {
protected:
    static constexpr float W = 400.f;
    static constexpr float H = 290.f;
    std::function<void()> m_onClose;
    CCLabelBMFont* m_rerollLabel = nullptr;

    bool init(std::function<void()> onClose) {
        if (!Popup::init(W, H)) return false;
        m_onClose = std::move(onClose);
        this->setTitle("Debug: Choices", "goldFont.fnt", 0.85f, 18.f);

        auto note = CCLabelBMFont::create("Changes apply when you close this (the attempt restarts).", "chatFont.fnt");
        note->setScale(0.6f);
        note->setPosition({ W / 2.f, H - 38.f });
        m_mainLayer->addChild(note);

        float const listW = W - 40.f, listH = H - 100.f;
        auto scroll = ScrollLayer::create({ listW, listH });
        scroll->setAnchorPoint({ 0.f, 0.f });
        scroll->setPosition({ 20.f, 46.f });
        m_mainLayer->addChild(scroll);
        auto bg = CCLayerColor::create({ 0, 0, 0, 70 }, listW, listH);
        bg->setPosition({ 20.f, 46.f });
        m_mainLayer->addChild(bg, -1);

        auto const& options = allOptions();
        float const rowH = 26.f;
        std::vector<CCNode*> rows;
        for (size_t i = 0; i < options.size(); i++) {
            auto const& opt = options[i];
            auto row = CCNode::create();
            row->setContentSize({ listW, rowH });
            auto name = fitted(opt.name, "bigFont.fnt", listW - 140.f, 0.42f);
            name->setAnchorPoint({ 0.f, 0.5f });
            name->setColor(kindColor(opt.kind));
            name->setPosition({ 12.f, rowH / 2.f });
            row->addChild(name);
            auto kind = CCLabelBMFont::create(kindName(opt.kind), "bigFont.fnt");
            kind->setScale(0.25f);
            kind->setOpacity(150);
            kind->setAnchorPoint({ 1.f, 0.5f });
            kind->setPosition({ listW - 46.f, rowH / 2.f });
            row->addChild(kind);

            auto menu = CCMenu::create();
            menu->setPosition({ 0.f, 0.f });
            menu->setContentSize({ listW, rowH });
            row->addChild(menu);
            if (std::string_view(opt.id) == "reroll") {
                auto spr = ButtonSprite::create("+1", "goldFont.fnt", "GJ_button_01.png", 0.7f);
                spr->setScale(0.5f);
                auto btn = CCMenuItemSpriteExtra::create(spr, this, menu_selector(DebugPopup::onReroll));
                btn->setPosition({ listW - 22.f, rowH / 2.f });
                menu->addChild(btn);
                m_rerollLabel = kind;
                this->updateReroll();
            }
            else if (!opt.oneShot) {
                auto toggle = CCMenuItemToggler::createWithStandardSprites(this, menu_selector(DebugPopup::onToggle), 0.55f);
                toggle->setTag(static_cast<int>(i));
                toggle->toggle(isActive(opt.id));
                toggle->setPosition({ listW - 22.f, rowH / 2.f });
                menu->addChild(toggle);
            }
            else {
                kind->setString("toggle a curse off instead");
            }
            rows.push_back(row);
        }

        float total = std::max(rows.size() * rowH, listH);
        scroll->m_contentLayer->setContentSize({ listW, total });
        float y = total;
        for (auto row : rows) {
            y -= rowH;
            row->setPosition({ 0.f, y });
            scroll->m_contentLayer->addChild(row);
        }
        scroll->scrollToTop();

        auto menu = CCMenu::create();
        menu->setPosition({ 0.f, 0.f });
        menu->setContentSize({ W, H });
        m_mainLayer->addChild(menu);
        auto clearSpr = ButtonSprite::create("Clear All", "goldFont.fnt", "GJ_button_06.png", 0.7f);
        clearSpr->setScale(0.6f);
        auto clearBtn = CCMenuItemSpriteExtra::create(clearSpr, this, menu_selector(DebugPopup::onClear));
        clearBtn->setPosition({ W / 2.f, 24.f });
        menu->addChild(clearBtn);
        m_scroll = scroll;
        return true;
    }

    ScrollLayer* m_scroll = nullptr;

    void updateReroll() {
        if (m_rerollLabel) m_rerollLabel->setString(fmt::format("{} REROLLS", run().rerolls).c_str());
    }

    void onToggle(CCObject* sender) {
        auto toggle = static_cast<CCMenuItemToggler*>(sender);
        auto const& options = allOptions();
        int i = toggle->getTag();
        if (i < 0 || i >= static_cast<int>(options.size())) return;
        auto id = options[i].id;
        bool on = !toggle->isToggled(); // GD calls this before flipping it
        auto& active = run().active;
        if (on) {
            if (!isActive(id)) active.emplace_back(id);
            // keep clashing options apart, like the real pool does
            if (auto other = options[i].conflictsWith; other && isActive(other)) {
                deactivate(other);
                this->setToggle(other, false);
            }
        }
        else {
            deactivate(id);
        }
        saveRun();
    }

    void setToggle(std::string_view id, bool on) {
        if (!m_scroll) return;
        auto const& options = allOptions();
        for (auto row : CCArrayExt<CCNode*>(m_scroll->m_contentLayer->getChildren())) {
            for (auto child : CCArrayExt<CCNode*>(row->getChildren())) {
                auto menu = typeinfo_cast<CCMenu*>(child);
                if (!menu) continue;
                for (auto item : CCArrayExt<CCNode*>(menu->getChildren())) {
                    auto t = typeinfo_cast<CCMenuItemToggler*>(item);
                    if (t && t->getTag() >= 0 && t->getTag() < static_cast<int>(options.size()) && id == options[t->getTag()].id) t->toggle(on);
                }
            }
        }
    }

    void onReroll(CCObject*) {
        run().rerolls++;
        saveRun();
        this->updateReroll();
    }

    void onClear(CCObject*) {
        run().active.clear();
        saveRun();
        for (auto const& opt : allOptions()) this->setToggle(opt.id, false);
    }

public:
    static DebugPopup* create(std::function<void()> onClose) {
        auto ret = new DebugPopup();
        if (ret->init(std::move(onClose))) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }

    void onClose(CCObject* sender) override {
        auto cb = m_onClose;
        Popup::onClose(sender);
        if (cb) cb();
    }
};

} // namespace

void showChoice(std::string levelName, std::function<void()> onDone) {
    auto pair = drawPair();
    if (pair.empty()) {
        if (onDone) onDone();
        return;
    }
    ChoicePopup::create(std::move(levelName), std::move(pair), std::move(onDone))->show();
}

void showRunLog() {
    RunLogPopup::create()->show();
}

void showDebug(std::function<void()> onClose) {
    DebugPopup::create(std::move(onClose))->show();
}

bool debugMode() {
    return Mod::get()->getSettingValue<bool>("debug-mode");
}

} // namespace wyr
