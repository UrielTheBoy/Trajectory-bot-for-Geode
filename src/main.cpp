#include <Geode/Geode.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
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
static float g_knownFloorY = 105.0f;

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

        if (g_bot.currentAction == "SINGLE CLICK" || g_bot.currentAction == "HOLD (PERSIST)" || g_bot.currentAction == "HOLD (SHIP)") {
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
// 5. MULTI-TRAJECTORY SIMULATOR (ECLIPSE-MATCHED)
// ==========================================
enum class PlanType {
    ReleaseCoast,
    SingleClick,
    DelayedClick,
    HoldContinuous
};

struct SimResult {
    std::vector<CCPoint> points;
    bool crashed = false;
    int surviveTicks = 0;
};

static SimResult simulatePlan(
    PlayerObject* player,
    const std::vector<CCRect>& nearbyHazards,
    const std::vector<CCRect>& nearbySolids,
    PlanType plan,
    int maxTicks = 130,
    int delayTicks = 0,
    int holdDurationTicks = 6
) {
    SimResult res;
    res.points.reserve(maxTicks);

    const float dt = 1.0f / 240.0f;
    CCPoint pos = player->getPosition();

    // Always use exact 15.0f half-size (scaled by player scale) so getObjectRect() quirks never shrink the player
    float pScale = player->m_vehicleSize;
    float halfW = 15.0f * pScale;
    float halfH = 15.0f * pScale;

    if (player->m_isOnGround && pos.y - halfH < 120.0f) {
        g_knownFloorY = pos.y - halfH;
    }

    float speedMult = 1.0f;
    if (player->m_playerSpeed < 0.8f) speedMult = 0.807f;
    else if (player->m_playerSpeed < 1.05f) speedMult = 1.0f;
    else if (player->m_playerSpeed < 1.25f) speedMult = 1.243f;
    else if (player->m_playerSpeed < 1.5f) speedMult = 1.502f;
    else speedMult = 1.849f;

    float xVel = 311.58f * speedMult;
    double yVel = player->m_yVelocity;
    bool onGround = player->m_isOnGround;
    float gravDir = player->m_isUpsideDown ? -1.0f : 1.0f;

    const double gravity = 2794.0 * player->m_gravityMod;
    const double jumpImpulse = 588.0;
    const double terminalVel = 810.0;

    bool consumedSingleJump = false;

    for (int t = 0; t < maxTicks; ++t) {
        bool activeInput = false;

        if (plan == PlanType::ReleaseCoast) {
            activeInput = false;
        } else if (plan == PlanType::SingleClick || plan == PlanType::DelayedClick) {
            activeInput = (t >= delayTicks && t < delayTicks + holdDurationTicks);
        } else if (plan == PlanType::HoldContinuous) {
            activeInput = (t >= delayTicks);
        }

        if (player->m_isDart) {
            yVel = (activeInput ? 1.0 : -1.0) * xVel * gravDir;
        } else if (player->m_isShip) {
            double accel = activeInput ? (gravity * 1.15) : (-gravity * 0.85);
            yVel += accel * gravDir * dt;
            if (pos.y >= g_knownFloorY + 300.0f - halfH && yVel > 0) yVel = 0.0;
        } else if (player->m_isBird) {
            if (activeInput && !consumedSingleJump) {
                yVel = jumpImpulse * 0.78 * gravDir;
                consumedSingleJump = true;
            }
            yVel -= gravity * gravDir * dt;
        } else {
            if (activeInput && onGround) {
                if (plan == PlanType::HoldContinuous || !consumedSingleJump) {
                    yVel = jumpImpulse * gravDir;
                    onGround = false;
                    consumedSingleJump = true;
                }
            }
            if (!onGround) {
                yVel -= gravity * gravDir * dt;
                if (gravDir > 0 && yVel < -terminalVel) yVel = -terminalVel;
                if (gravDir < 0 && yVel > terminalVel) yVel = terminalVel;
            }
        }

        float prevBottom = pos.y - halfH;
        float prevTop = pos.y + halfH;

        pos.x += xVel * dt;
        pos.y += static_cast<float>(yVel * dt);

        bool supportedThisTick = false;

        // Ground floor is ALWAYS safe walkable ground
        if (gravDir > 0 && pos.y - halfH <= g_knownFloorY + 0.5f) {
            pos.y = g_knownFloorY + halfH;
            yVel = 0.0;
            onGround = true;
            supportedThisTick = true;
        }

        CCRect solidBox(pos.x - halfW, pos.y - halfH, halfW * 2.f, halfH * 2.f);
        float hazHalfW = halfW * 0.35f;
        float hazHalfH = halfH * 0.35f;
        CCRect hazardBox(pos.x - hazHalfW, pos.y - hazHalfH, hazHalfW * 2.f, hazHalfH * 2.f);

        for (const auto& solid : nearbySolids) {
            if (solidBox.intersectsRect(solid)) {
                float solidTop = solid.getMaxY();
                float solidBottom = solid.getMinY();

                // Land cleanly on top of pillar
                if (gravDir > 0 && yVel <= 0.0 && prevBottom >= solidTop - 6.0f) {
                    pos.y = solidTop + halfH;
                    yVel = 0.0;
                    onGround = true;
                    supportedThisTick = true;
                } else if (player->m_isShip && yVel >= 0.0 && prevTop <= solidBottom + 6.0f) {
                    pos.y = solidBottom - halfH;
                    yVel = 0.0;
                } else {
                    res.crashed = true;
                    res.points.push_back(pos);
                    return res;
                }
            }
        }

        if (!supportedThisTick) {
            onGround = false;
        }

        for (const auto& haz : nearbyHazards) {
            if (hazardBox.intersectsRect(haz)) {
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
// ==========================================
// 6. PLAYLAYER HOOK & DECISION ENGINE (240Hz)
// ==========================================
class $modify(BotGameLayer, GJBaseGameLayer) {
    struct Fields {
        CCDrawNode* trajectoryDraw = nullptr;
        BrainConsoleNode* brainConsole = nullptr;
        int clickHoldCounter = 0;
    };

    void processCommands(float dt, bool isHalfTick, bool isLastTick) {
        GJBaseGameLayer::processCommands(dt, isHalfTick, isLastTick);
        if (isHalfTick) return;

        if (!m_player1 || m_player1->m_isDead) return;

        if (!m_fields->trajectoryDraw && m_player1->getParent()) {
            m_fields->trajectoryDraw = CCDrawNode::create();
            m_fields->trajectoryDraw->setZOrder(9999);
            m_player1->getParent()->addChild(m_fields->trajectoryDraw);
        }

        if (!m_fields->brainConsole) {
            if (auto scene = CCDirector::sharedDirector()->getRunningScene()) {
                m_fields->brainConsole = BrainConsoleNode::create();
                m_fields->brainConsole->setZOrder(99999);
                scene->addChild(m_fields->brainConsole);
            }
        }

        if (!g_bot.botEnabled && !g_bot.showTrajectory && !g_bot.showBrainConsole) {
            if (m_fields->trajectoryDraw) m_fields->trajectoryDraw->clear();
            return;
        }

        float playerX = m_player1->getPositionX();
        float scanMaxX = playerX + 480.0f;

        std::vector<CCRect> nearbyHazards;
        std::vector<CCRect> nearbySolids;

        if (m_objects) {
            for (auto* obj : CCArrayExt<GameObject*>(m_objects)) {
                if (!obj || obj->m_isDisabled || obj->m_isGroupDisabled) continue;
                float ox = obj->getPositionX();
                float oy = obj->getPositionY();
                if (ox < playerX - 40.0f || ox > scanMaxX) continue;

                auto type = obj->getType();
                CCRect r = obj->getObjectRect();
                // Fallback to explicit 30x30 bounds if getObjectRect() is uncached
                if (r.size.width <= 0.1f || r.size.height <= 0.1f) {
                    float sx = 30.0f * std::abs(obj->getScaleX());
                    float sy = 30.0f * std::abs(obj->getScaleY());
                    r = CCRect(ox - sx * 0.5f, oy - sy * 0.5f, sx, sy);
                }

                if (type == GameObjectType::Hazard || type == GameObjectType::AnimatedHazard) {
                    // Use exact object rect (no double shrinking) so spike timing never fires late
                    nearbyHazards.push_back(r);
                } else if (type == GameObjectType::Solid) {
                    // Only register solid blocks that sit above ground level
                    if (r.getMaxY() > g_knownFloorY + 2.0f) {
                        nearbySolids.push_back(r);
                    }
                }
            }
        }

        g_bot.hazardsScanned = static_cast<int>(nearbyHazards.size() + nearbySolids.size());

        SimResult relSim   = simulatePlan(m_player1, nearbyHazards, nearbySolids, PlanType::ReleaseCoast, 130, 0, 0);
        SimResult clickSim = simulatePlan(m_player1, nearbyHazards, nearbySolids, PlanType::SingleClick, 130, 0, 4);
        SimResult delaySim = simulatePlan(m_player1, nearbyHazards, nearbySolids, PlanType::DelayedClick, 130, 1, 4);
        SimResult holdSim  = simulatePlan(m_player1, nearbyHazards, nearbySolids, PlanType::HoldContinuous, 130, 0, 130);

        g_bot.releaseSurviveTicks = relSim.surviveTicks;
        g_bot.holdSurviveTicks = std::max(clickSim.surviveTicks, holdSim.surviveTicks);

        bool isShipOrWave = (m_player1->m_isShip || m_player1->m_isDart);

        if (g_bot.botEnabled) {
            bool shouldHold = false;

            if (isShipOrWave) {
                if (relSim.crashed && !holdSim.crashed) {
                    shouldHold = true;
                    g_bot.currentAction = "HOLD (SHIP)";
                    g_bot.reason = "Red ahead! Holding to steer safely";
                } else if (holdSim.crashed && !relSim.crashed) {
                    shouldHold = false;
                    g_bot.currentAction = "RELEASE (SHIP)";
                    g_bot.reason = "Orange warning! Releasing input";
                } else if (!relSim.crashed && !holdSim.crashed) {
                    shouldHold = (m_player1->getPositionY() < g_knownFloorY + 135.0f);
                    g_bot.currentAction = shouldHold ? "HOLD (CENTER)" : "RELEASE (CENTER)";
                    g_bot.reason = "Path clear; centering altitude";
                } else {
                    shouldHold = (holdSim.surviveTicks > relSim.surviveTicks);
                    g_bot.currentAction = shouldHold ? "HOLD (EVADE)" : "RELEASE (EVADE)";
                    g_bot.reason = "Picking longest surviving line";
                }
            } else {
                if (m_fields->clickHoldCounter > 0) {
                    m_fields->clickHoldCounter--;
                    shouldHold = true;
                } else if (!relSim.crashed) {
                    shouldHold = false;
                    g_bot.currentAction = "RUN & WAIT";
                    g_bot.reason = "Cyan clear; running!";
                } else {
                    bool clickSafe = !clickSim.crashed;
                    bool delaySafe = !delaySim.crashed;
                    bool holdSafe  = !holdSim.crashed;

                    if (holdSafe && !clickSafe) {
                        shouldHold = true;
                        g_bot.currentAction = "HOLD (PERSIST)";
                        g_bot.reason = "Red persists across pillars -> Holding!";
                    } else if (clickSafe && !delaySafe) {
                        shouldHold = true;
                        m_fields->clickHoldCounter = 2;
                        g_bot.currentAction = "SINGLE CLICK";
                        g_bot.reason = "Last safe tick -> Jumping onto pillar/over spike!";
                    } else if (clickSafe && delaySafe) {
                        shouldHold = false;
                        g_bot.currentAction = "WAIT (TIMING)";
                        g_bot.reason = fmt::format("Red in {}t; waiting for optimal jump tick", relSim.surviveTicks);
                    } else if (holdSafe) {
                        shouldHold = true;
                        g_bot.currentAction = "HOLD (PERSIST)";
                        g_bot.reason = "Holding to clear obstacle!";
                    } else {
                        shouldHold = (clickSim.surviveTicks > relSim.surviveTicks + 2) && m_player1->m_isOnGround;
                        g_bot.currentAction = shouldHold ? "CLICK (EVADE)" : "IMPOSSIBLE";
                        g_bot.reason = "Picking longest surviving path";
                    }
                }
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
            g_bot.reason = "Bot disabled (rendering trajectories only)";
            if (g_bot.isHolding) {
                m_player1->releaseButton(PlayerButton::Jump);
                g_bot.isHolding = false;
            }
        }

        if (m_fields->trajectoryDraw) {
            m_fields->trajectoryDraw->clear();
            if (g_bot.showTrajectory) {
                ccColor4F relColor = relSim.crashed ? ccColor4F{1.f, 0.15f, 0.15f, 0.9f} : ccColor4F{0.2f, 0.9f, 1.f, 0.85f};
                for (size_t i = 1; i < relSim.points.size(); ++i) {
                    m_fields->trajectoryDraw->drawSegment(relSim.points[i - 1], relSim.points[i], 1.3f, relColor);
                }

                ccColor4F clickColor = clickSim.crashed ? ccColor4F{1.f, 0.55f, 0.1f, 0.85f} : ccColor4F{0.2f, 1.f, 0.3f, 0.9f};
                for (size_t i = 1; i < clickSim.points.size(); ++i) {
                    m_fields->trajectoryDraw->drawSegment(clickSim.points[i - 1], clickSim.points[i], 1.3f, clickColor);
                }
            }
        }
    }
};

class $modify(BotPlayLayerReset, PlayLayer) {
    void resetLevel() {
        PlayLayer::resetLevel();
        if (g_bot.isHolding && m_player1) {
            m_player1->releaseButton(PlayerButton::Jump);
            g_bot.isHolding = false;
        }
    }
};
