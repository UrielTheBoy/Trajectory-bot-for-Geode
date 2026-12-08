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

        if (g_bot.currentAction == "JUMP / HOLD") {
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

// ==========================================
// 5. TRAJECTORY SIMULATOR & PLAYLAYER HOOK
// ==========================================
struct SimResult {
    std::vector<CCPoint> points;
    bool crashed = false;
    int surviveTicks = 0;
};

static SimResult simulatePath(
    PlayerObject* player,
    const std::vector<CCRect>& nearbyHazards,
    const std::vector<CCRect>& nearbySolids,
    bool holdJump,
    int maxTicks = 95,
    int delayJumpTicks = 0
) {
    SimResult res;
    res.points.reserve(maxTicks);

    const float dt = 1.0f / 240.0f;
    CCPoint pos = player->getPosition();
    CCRect baseRect = player->getObjectRect();
    float halfW = baseRect.size.width * 0.5f;
    float halfH = baseRect.size.height * 0.5f;

    // Exact GD horizontal speed multipliers
    float speedMult = 1.0f;
    if (player->m_playerSpeed < 0.8f) speedMult = 0.807f;       // 0.5x
    else if (player->m_playerSpeed < 1.05f) speedMult = 1.0f;   // 1x
    else if (player->m_playerSpeed < 1.25f) speedMult = 1.243f; // 2x
    else if (player->m_playerSpeed < 1.5f) speedMult = 1.502f;  // 3x
    else speedMult = 1.849f;                                    // 4x

    float xVel = 311.58f * speedMult;
    double yVel = player->m_yVelocity;
    bool onGround = player->m_isOnGround;
    float gravDir = player->m_isUpsideDown ? -1.0f : 1.0f;
    const double gravity = 2794.1 * player->m_gravityMod;
    const double jumpImpulse = 573.48;

    bool jumpedOnce = false;

    for (int t = 0; t < maxTicks; ++t) {
        bool activeHold = holdJump && (t >= delayJumpTicks);

        if (player->m_isDart) {
            yVel = (activeHold ? 1.0 : -1.0) * xVel * gravDir;
        } else if (player->m_isShip || player->m_isBird) {
            if (activeHold && !jumpedOnce && player->m_isBird) {
                yVel = jumpImpulse * 0.8 * gravDir;
                jumpedOnce = true;
            } else {
                double accel = activeHold ? (gravity * 1.15) : (-gravity * 0.85);
                yVel += accel * gravDir * dt;
            }
        } else {
            if (activeHold && onGround) {
                yVel = jumpImpulse * gravDir;
                onGround = false;
            }
            yVel -= gravity * gravDir * dt;
        }

        pos.x += xVel * dt;
        pos.y += (float)(yVel * dt);

        if (pos.y <= halfH) {
            pos.y = halfH;
            yVel = 0.0;
            onGround = true;
        }

        CCRect simRect(pos.x - halfW, pos.y - halfH, halfW * 2.f, halfH * 2.f);

        for (const auto& solid : nearbySolids) {
            if (simRect.intersectsRect(solid)) {
                float solidTop = solid.getMaxY();
                if (gravDir > 0 && yVel <= 0 && (pos.y - halfH) >= solidTop - 6.0f) {
                    pos.y = solidTop + halfH;
                    yVel = 0.0;
                    onGround = true;
                } else {
                    res.crashed = true;
                    res.points.push_back(pos);
                    return res;
                }
            }
        }

        for (const auto& haz : nearbyHazards) {
            if (simRect.intersectsRect(haz)) {
                res.crashed = true;
                res.points.push_back(pos);
                return res;
            }
        }

        res.points.push_back(pos);
        res.surviveTicks++;
    }

    return res;
}

class $modify(BotPlayLayer, PlayLayer) {
    struct Fields {
        CCDrawNode* trajectoryDraw = nullptr;
        BrainConsoleNode* brainConsole = nullptr;
    };

    bool init(GJGameLevel* level, bool dontCreateObjects) {
        if (!PlayLayer::init(level, dontCreateObjects))
            return false;

        m_fields->trajectoryDraw = CCDrawNode::create();
        m_fields->trajectoryDraw->setZOrder(999);
        if (m_objectLayer) {
            m_objectLayer->addChild(m_fields->trajectoryDraw);
        }

        m_fields->brainConsole = BrainConsoleNode::create();
        m_fields->brainConsole->setZOrder(1000);
        this->addChild(m_fields->brainConsole);

        return true;
    }

    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);

        if (!m_player1 || m_player1->m_isDead) return;

        if (!g_bot.botEnabled && !g_bot.showTrajectory && !g_bot.showBrainConsole) {
            if (m_fields->trajectoryDraw) m_fields->trajectoryDraw->clear();
            return;
        }

        float playerX = m_player1->getPositionX();
        float scanMaxX = playerX + 450.0f;

        std::vector<CCRect> nearbyHazards;
        std::vector<CCRect> nearbySolids;

        if (m_objects) {
            for (auto* obj : CCArrayExt<GameObject*>(m_objects)) {
                if (!obj || obj->m_isDisabled) continue;
                float ox = obj->getPositionX();
                if (ox < playerX - 30.0f || ox > scanMaxX) continue;

                auto type = obj->getType();
                if (type == GameObjectType::Hazard) {
                    CCRect r = obj->getObjectRect();
                    // Shrink slightly to match GD's true inner spike hitbox
                    float padX = r.size.width * 0.25f;
                    float padY = r.size.height * 0.25f;
                    nearbyHazards.push_back(CCRect(
                        r.origin.x + padX, r.origin.y + padY,
                        r.size.width - padX * 2.f, r.size.height - padY * 2.f
                    ));
                } else if (type == GameObjectType::Solid) {
                    nearbySolids.push_back(obj->getObjectRect());
                }
            }
        }

        g_bot.hazardsScanned = (int)nearbyHazards.size();

        SimResult relSim = simulatePath(m_player1, nearbyHazards, nearbySolids, false, 95, 0);
        SimResult holdSim = simulatePath(m_player1, nearbyHazards, nearbySolids, true, 95, 0);

        g_bot.releaseSurviveTicks = relSim.surviveTicks;
        g_bot.holdSurviveTicks = holdSim.surviveTicks;

        if (g_bot.botEnabled) {
            bool shouldHold = false;

            if (relSim.crashed && !holdSim.crashed) {
                // Check if waiting 4 ticks and jumping later ALSO survives!
                // If waiting still survives, keep waiting so we don't jump too early onto the spike!
                SimResult delayedJump = simulatePath(m_player1, nearbyHazards, nearbySolids, true, 95, 4);
                if (!delayedJump.crashed && relSim.surviveTicks > 14) {
                    shouldHold = false;
                    g_bot.currentAction = "WAIT (TIMING)";
                    g_bot.reason = fmt::format("Spike in {}t; delaying jump for clean arc", relSim.surviveTicks);
                } else {
                    shouldHold = true;
                    g_bot.currentAction = "JUMP / HOLD";
                    g_bot.reason = fmt::format("Optimal jump window! (Rel crash: {}t)", relSim.surviveTicks);
                }
            } else if (relSim.crashed && holdSim.crashed) {
                shouldHold = (holdSim.surviveTicks > relSim.surviveTicks);
                g_bot.currentAction = shouldHold ? "JUMP / HOLD" : "IMPOSSIBLE";
                g_bot.reason = "Both paths hit hazard; picking longest survival";
            } else {
                shouldHold = false;
                g_bot.currentAction = "RELEASE / WAIT";
                g_bot.reason = "Release trajectory clear";
            }

            if (shouldHold && !g_bot.isHolding) {
                m_player1->pushButton(PlayerButton::Jump);
                g_bot.isHolding = true;
            } else if (!shouldHold && g_bot.isHolding) {
                m_player1->releaseButton(PlayerButton::Jump);
                g_bot.isHolding = false;
            }
        } else {
            g_bot.currentAction = "PASSIVE SCAN";
            g_bot.reason = "Bot disabled (rendering trajectory only)";
            if (g_bot.isHolding) {
                m_player1->releaseButton(PlayerButton::Jump);
                g_bot.isHolding = false;
            }
        }

        if (m_fields->trajectoryDraw) {
            m_fields->trajectoryDraw->clear();
            if (g_bot.showTrajectory) {
                ccColor4F relColor = relSim.crashed ? ccColor4F{1.f, 0.2f, 0.2f, 0.85f} : ccColor4F{0.2f, 0.9f, 1.f, 0.85f};
                for (size_t i = 1; i < relSim.points.size(); ++i) {
                    m_fields->trajectoryDraw->drawSegment(relSim.points[i - 1], relSim.points[i], 1.2f, relColor);
                }

                ccColor4F holdColor = holdSim.crashed ? ccColor4F{1.f, 0.55f, 0.1f, 0.85f} : ccColor4F{0.2f, 1.f, 0.3f, 0.85f};
                for (size_t i = 1; i < holdSim.points.size(); ++i) {
                    m_fields->trajectoryDraw->drawSegment(holdSim.points[i - 1], holdSim.points[i], 1.2f, holdColor);
                }
            }
        }
    }

    void resetLevel() {
        PlayLayer::resetLevel();
        if (g_bot.isHolding && m_player1) {
            m_player1->releaseButton(PlayerButton::Jump);
            g_bot.isHolding = false;
        }
    }
};

};
