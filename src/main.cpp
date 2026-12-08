#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/CCKeyboardDispatcher.hpp>
#include <vector>
#include <string>
#include <cmath>
#include <algorithm>

using namespace geode::prelude;

// ==========================================
// 1. GLOBAL BOT STATE & TELEMETRY
// ==========================================
struct BotState {
    bool botEnabled = false;
    bool showTrajectory = true;
    bool showBrainConsole = false;

    std::string currentAction = "IDLE";
    std::string reason = "Waiting in menu";
    int hazardsScanned = 0;
    int releaseSurviveTicks = 0;
    int holdSurviveTicks = 0;
    bool isHolding = false;
};

static BotState g_bot;

// ==========================================
// 2. FLOATING "BRAIN CONSOLE" DEBUG OVERLAY
// ==========================================
class BrainConsoleNode : public CCLayerColor {
protected:
    CCLabelBMFont* m_headerLabel = nullptr;
    CCLabelBMFont* m_statusLabel = nullptr;
    CCLabelBMFont* m_metricsLabel = nullptr;
    CCLabelBMFont* m_reasonLabel = nullptr;

    bool init() override {
        if (!CCLayerColor::initWithColor({12, 14, 20, 215}, 235.f, 115.f))
            return false;

        this->setPosition({12.f, CCDirector::sharedDirector()->getWinSize().height - 130.f});

        m_headerLabel = CCLabelBMFont::create("[ BOT BRAIN CONSOLE ]", "goldFont.fnt");
        m_headerLabel->setScale(0.45f);
        m_headerLabel->setAnchorPoint({0.f, 1.f});
        m_headerLabel->setPosition({8.f, 108.f});
        this->addChild(m_headerLabel);

        m_statusLabel = CCLabelBMFont::create("Action: IDLE", "chatFont.fnt");
        m_statusLabel->setScale(0.65f);
        m_statusLabel->setAnchorPoint({0.f, 1.f});
        m_statusLabel->setPosition({8.f, 88.f});
        this->addChild(m_statusLabel);

        m_metricsLabel = CCLabelBMFont::create("Hazards: 0 | Rel: 0t | Hold: 0t", "chatFont.fnt");
        m_metricsLabel->setScale(0.6f);
        m_metricsLabel->setAnchorPoint({0.f, 1.f});
        m_metricsLabel->setPosition({8.f, 68.f});
        this->addChild(m_metricsLabel);

        m_reasonLabel = CCLabelBMFont::create("Reason: Initializing...", "chatFont.fnt");
        m_reasonLabel->setScale(0.58f);
        m_reasonLabel->setAnchorPoint({0.f, 1.f});
        m_reasonLabel->setPosition({8.f, 48.f});
        m_reasonLabel->setWidth(218.f);
        this->addChild(m_reasonLabel);

        this->scheduleUpdate();
        return true;
    }

    void update(float dt) override {
        this->setVisible(g_bot.showBrainConsole);
        if (!g_bot.showBrainConsole) return;

        std::string statusStr = fmt::format("Action: {} (Bot: {})",
            g_bot.currentAction, g_bot.botEnabled ? "ON" : "OFF");
        m_statusLabel->setString(statusStr.c_str());

        if (g_bot.currentAction == "SINGLE CLICK" || g_bot.currentAction == "HOLD PILLARS" || g_bot.currentAction == "HOLD (SHIP)") {
            m_statusLabel->setColor({100, 255, 120});
        } else if (g_bot.currentAction == "IMPOSSIBLE") {
            m_statusLabel->setColor({255, 80, 80});
        } else {
            m_statusLabel->setColor({200, 220, 255});
        }

        std::string metricsStr = fmt::format("Hazards: {} | Rel: {}t | Hold: {}t",
            g_bot.hazardsScanned, g_bot.releaseSurviveTicks, g_bot.holdSurviveTicks);
        m_metricsLabel->setString(metricsStr.c_str());

        std::string reasonStr = fmt::format("Logic: {}", g_bot.reason);
        m_reasonLabel->setString(reasonStr.c_str());
    }

public:
    static BrainConsoleNode* create() {
        auto ret = new BrainConsoleNode();
        if (ret && ret->init()) {
            ret->autorelease();
            return ret;
        }
        CC_SAFE_DELETE(ret);
        return nullptr;
    }
};
// ==========================================
// 3. BOT MENU POPUP (CTRL+B / CMD+B)
// ==========================================
class TrajectoryBotPopup : public geode::Popup {
protected:
    bool init() override {
        if (!Popup::init(310.f, 200.f))
            return false;

        this->setTitle("Trajectory Bot Menu");

        auto winSize = m_mainLayer->getContentSize();

        auto botToggle = CCMenuItemToggler::createWithStandardSprites(
            this, menu_selector(TrajectoryBotPopup::onToggleBot), 0.8f
        );
        botToggle->toggle(g_bot.botEnabled);
        botToggle->setPosition({60.f, winSize.height - 65.f});

        auto botLabel = CCLabelBMFont::create("Enable Trajectory Bot", "bigFont.fnt");
        botLabel->setScale(0.45f);
        botLabel->setAnchorPoint({0.f, 0.5f});
        botLabel->setPosition({85.f, winSize.height - 65.f});

        auto trajToggle = CCMenuItemToggler::createWithStandardSprites(
            this, menu_selector(TrajectoryBotPopup::onToggleTrajectory), 0.8f
        );
        trajToggle->toggle(g_bot.showTrajectory);
        trajToggle->setPosition({60.f, winSize.height - 105.f});

        auto trajLabel = CCLabelBMFont::create("Show Trajectory", "bigFont.fnt");
        trajLabel->setScale(0.45f);
        trajLabel->setAnchorPoint({0.f, 0.5f});
        trajLabel->setPosition({85.f, winSize.height - 105.f});

        auto consoleToggle = CCMenuItemToggler::createWithStandardSprites(
            this, menu_selector(TrajectoryBotPopup::onToggleConsole), 0.8f
        );
        consoleToggle->toggle(g_bot.showBrainConsole);
        consoleToggle->setPosition({60.f, winSize.height - 145.f});

        auto consoleLabel = CCLabelBMFont::create("Open Brain Console", "bigFont.fnt");
        consoleLabel->setScale(0.45f);
        consoleLabel->setAnchorPoint({0.f, 0.5f});
        consoleLabel->setPosition({85.f, winSize.height - 145.f});

        auto hintLabel = CCLabelBMFont::create("Shortcut: Ctrl+B (Win) / Cmd+B (Mac)", "chatFont.fnt");
        hintLabel->setScale(0.6f);
        hintLabel->setColor({180, 180, 180});
        hintLabel->setPosition({winSize.width / 2.f, 22.f});

        m_buttonMenu->addChild(botToggle);
        m_buttonMenu->addChild(trajToggle);
        m_buttonMenu->addChild(consoleToggle);

        m_mainLayer->addChild(botLabel);
        m_mainLayer->addChild(trajLabel);
        m_mainLayer->addChild(consoleLabel);
        m_mainLayer->addChild(hintLabel);

        return true;
    }

    void onToggleBot(CCObject* sender) {
        g_bot.botEnabled = !static_cast<CCMenuItemToggler*>(sender)->isToggled();
    }

    void onToggleTrajectory(CCObject* sender) {
        g_bot.showTrajectory = !static_cast<CCMenuItemToggler*>(sender)->isToggled();
    }

    void onToggleConsole(CCObject* sender) {
        g_bot.showBrainConsole = !static_cast<CCMenuItemToggler*>(sender)->isToggled();
    }

public:
    static TrajectoryBotPopup* create() {
        auto ret = new TrajectoryBotPopup();
        if (ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

// ==========================================
// 4. KEYBOARD SHORTCUT HOOK (CTRL+B / CMD+B)
// ==========================================
class $modify(BotKeyDispatcher, CCKeyboardDispatcher) {
    bool dispatchKeyboardMSG(enumKeyCodes key, bool down, bool repeat, double timestamp) {
        if (down && !repeat && key == KEY_B) {
            bool ctrlOrCmd = this->getControlKeyPressed() || this->getCommandKeyPressed();
            if (ctrlOrCmd) {
                if (auto scene = CCDirector::sharedDirector()->getRunningScene()) {
                    if (!scene->getChildByID("trajectory-bot-popup")) {
                        auto popup = TrajectoryBotPopup::create();
                        popup->setID("trajectory-bot-popup");
                        popup->show();
                        return true;
                    }
                }
            }
        }
        return CCKeyboardDispatcher::dispatchKeyboardMSG(key, down, repeat, timestamp);
    }
};
