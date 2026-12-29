#include <Geode/Geode.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <random>

using namespace geode::prelude;

// Each decision lasts 6 physics ticks
constexpr int STEP = 6;

namespace bot {
    std::vector<bool> best;
    std::vector<bool> cur;
    int bestTick = 0;
    int stale = 0;
    bool held = false;
    bool dead = false;
    bool solved = false;
    std::mt19937 rng{std::random_device{}()};

    bool active() {
        auto pl = PlayLayer::get();
        return pl && !pl->m_isPracticeMode
            && Mod::get()->getSettingValue<bool>("enabled");
    }

    void clear() {
        best.clear(); cur.clear();
        bestTick = stale = 0;
        held = dead = solved = false;
    }

    bool input(int step) {
        while (step >= (int)cur.size()) {
            bool prev = !cur.empty() && cur.back();
            auto p = PlayLayer::get()->m_player1;
            bool flying = p->m_isShip || p->m_isDart || p->m_isSwing;
            double chance = flying ? 0.25 : (prev ? 0.4 : 0.12);
            std::bernoulli_distribution flip(chance);
            cur.push_back(flip(rng) ? !prev : prev);
        }
        return cur[step];
    }

    // Keep the best path, cut its end and retry
    void onDeath(int tick) {
        if (solved) return;
        if (tick > bestTick) {
            bestTick = tick;
            best = cur;
            best.resize(std::min<size_t>(best.size(), tick / STEP + 1));
            stale = 0;
        } else {
            stale++;
        }
        int window = 2 + (stale / 8 % 30) * 3;
        cur = best;
        cur.resize(std::max(0, (int)cur.size() - window));
    }
}

class $modify(GJBaseGameLayer) {
    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        if (bot::active() && !bot::dead
            && static_cast<GJBaseGameLayer*>(PlayLayer::get()) == this) {
            int tick = m_gameState.m_currentProgress;
            bool want = bot::input(tick / STEP);
            if (want != bot::held) {
                bot::held = want;
                this->handleButton(want, 1, true);
            }
        }
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
    }
};

class $modify(PlayLayer) {
    bool init(GJGameLevel* level, bool dontCreateObjects) {
        bot::clear();
        return PlayLayer::init(level, dontCreateObjects);
    }

    void resetLevel() {
        // Test mode: progress is not saved
        if (Mod::get()->getSettingValue<bool>("enabled")) m_isTestMode = true;
        PlayLayer::resetLevel();
        bot::held = false;
        bot::dead = false;
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        if (object != m_anticheatSpike && bot::active() && !bot::dead) {
            bot::dead = true;
            int before = bot::bestTick;
            bot::onDeath(m_gameState.m_currentProgress);
            if (bot::bestTick > before) {
                Notification::create(fmt::format(
                    "New best: {}%", this->getCurrentPercentInt()))->show();
            }
        }
        PlayLayer::destroyPlayer(player, object);
    }

    void levelComplete() {
        if (bot::active()) {
            bot::solved = true;
            Notification::create("Bot completed the level!")->show();
        }
        PlayLayer::levelComplete();
    }
};

// ON/OFF button, only visible in the pause menu
class $modify(BotPause, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        bool on = Mod::get()->getSettingValue<bool>("enabled");
        auto sprite = ButtonSprite::create(on ? "Bot: ON" : "Bot: OFF");
        sprite->setScale(0.6f);
        auto button = CCMenuItemSpriteExtra::create(
            sprite, this, menu_selector(BotPause::onToggleBot));
        auto menu = CCMenu::create();
        menu->addChild(button);
        auto size = CCDirector::get()->getWinSize();
        menu->setPosition({60.f, size.height - 30.f});
        this->addChild(menu, 10);
    }

    void onToggleBot(CCObject* sender) {
        bool on = Mod::get()->getSettingValue<bool>("enabled");
        Mod::get()->setSettingValue<bool>("enabled", !on);
        this->onRestart(sender);
    }
};
