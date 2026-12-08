// ==========================================
// 5. MULTI-TRAJECTORY BRAIN & PLAYLAYER HOOK
// ==========================================
enum class PlanType {
    ReleaseCoast,
    SingleClick,
    HoldContinuous,
    DelayedTiming
};

struct SimResult {
    std::vector<CCPoint> points;
    bool crashed = false;
    int surviveTicks = 0;
};

static float g_knownFloorY = 105.0f;

static SimResult simulatePlan(
    PlayerObject* player,
    const std::vector<CCRect>& nearbyHazards,
    const std::vector<CCRect>& nearbySolids,
    PlanType plan,
    int maxTicks = 130,
    int delayTicks = 0,
    int holdDurationTicks = 8
) {
    SimResult res;
    res.points.reserve(maxTicks);

    const float dt = 1.0f / 240.0f;
    CCPoint pos = player->getPosition();
    CCRect baseRect = player->getObjectRect();
    float halfW = baseRect.size.width * 0.5f;
    float halfH = baseRect.size.height * 0.5f;

    // Update true floor height whenever player is grounded on the main floor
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

    // Calibrated GD 2.2 Cube physics (2.15 blocks high, 4.5 blocks wide at 1x speed)
    const double gravity = 3340.0 * player->m_gravityMod;
    const double jumpImpulse = 668.0;

    bool consumedSingleJump = false;

    for (int t = 0; t < maxTicks; ++t) {
        bool activeInput = false;

        if (plan == PlanType::ReleaseCoast) {
            activeInput = false;
        } else if (plan == PlanType::SingleClick) {
            activeInput = (t >= delayTicks && t < delayTicks + holdDurationTicks);
        } else if (plan == PlanType::HoldContinuous) {
            activeInput = (t >= delayTicks);
        } else if (plan == PlanType::DelayedTiming) {
            activeInput = (t >= delayTicks && t < delayTicks + holdDurationTicks);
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
            yVel -= gravity * gravDir * dt;
        }

        pos.x += xVel * dt;
        pos.y += (float)(yVel * dt);

        // True GD Ground Floor clamp (stops phasing through floor!)
        if (gravDir > 0 && pos.y - halfH <= g_knownFloorY) {
            pos.y = g_knownFloorY + halfH;
            yVel = 0.0;
            onGround = true;
        }

        CCRect simRect(pos.x - halfW, pos.y - halfH, halfW * 2.f, halfH * 2.f);

        for (const auto& solid : nearbySolids) {
            if (simRect.intersectsRect(solid)) {
                float solidTop = solid.getMaxY();
                float solidBottom = solid.getMinY();
                if (gravDir > 0 && yVel <= 0 && (pos.y - halfH) >= solidTop - 10.0f) {
                    pos.y = solidTop + halfH;
                    yVel = 0.0;
                    onGround = true;
                } else if (player->m_isShip && yVel >= 0 && (pos.y + halfH) <= solidBottom + 10.0f) {
                    pos.y = solidBottom - halfH;
                    yVel = 0.0;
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
        m_fields->brainConsole->setZOrder(9999);
        if (m_uiLayer) {
            m_uiLayer->addChild(m_fields->brainConsole);
        } else {
            this->addChild(m_fields->brainConsole);
        }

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
        float scanMaxX = playerX + 550.0f;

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

        // 130-tick horizon (~0.54s): decisive & avoids over-perfectionism
        SimResult relSim   = simulatePlan(m_player1, nearbyHazards, nearbySolids, PlanType::ReleaseCoast, 130, 0, 0);
        SimResult clickSim = simulatePlan(m_player1, nearbyHazards, nearbySolids, PlanType::SingleClick, 130, 0, 6);
        SimResult holdSim  = simulatePlan(m_player1, nearbyHazards, nearbySolids, PlanType::HoldContinuous, 130, 0, 130);

        int bestDelayTick = -1;
        SimResult bestDelayedSim;
        for (int d = 3; d <= 15; d += 3) {
            SimResult candidate = simulatePlan(m_player1, nearbyHazards, nearbySolids, PlanType::DelayedTiming, 130, d, 6);
            if (!candidate.crashed) {
                bestDelayTick = d;
                bestDelayedSim = candidate;
                break;
            }
        }

        g_bot.releaseSurviveTicks = relSim.surviveTicks;
        g_bot.holdSurviveTicks = std::max(clickSim.surviveTicks, holdSim.surviveTicks);

        bool isShipOrWave = (m_player1->m_isShip || m_player1->m_isDart);

        if (g_bot.botEnabled) {
            bool shouldHold = false;

            if (isShipOrWave) {
                if (!relSim.crashed && holdSim.crashed) {
                    shouldHold = false;
                    g_bot.currentAction = "RELEASE (SHIP)";
                    g_bot.reason = "Holding hits ceiling/hazard! Releasing!";
                } else if (relSim.crashed && !holdSim.crashed) {
                    shouldHold = true;
                    g_bot.currentAction = "HOLD (SHIP)";
                    g_bot.reason = "Trajectory says hold to steer ship safely!";
                } else if (!relSim.crashed && !holdSim.crashed) {
                    shouldHold = (m_player1->getPositionY() < g_knownFloorY + 135.0f);
                    g_bot.currentAction = shouldHold ? "HOLD (CENTER)" : "RELEASE (CENTER)";
                    g_bot.reason = "Guiding ship along middle trajectory";
                } else {
                    shouldHold = (holdSim.surviveTicks > relSim.surviveTicks);
                    g_bot.currentAction = shouldHold ? "HOLD (EVADE)" : "RELEASE (EVADE)";
                    g_bot.reason = "Following longest surviving trajectory!";
                }
            } else {
                if (!relSim.crashed) {
                    shouldHold = false;
                    g_bot.currentAction = "RUN & WAIT";
                    g_bot.reason = "Ground path clear!";
                } else {
                    if (!clickSim.crashed && holdSim.crashed) {
                        shouldHold = true;
                        g_bot.currentAction = "SINGLE CLICK";
                        g_bot.reason = "Spikes ahead! Clicking once!";
                    } else if (bestDelayTick > 0 && relSim.surviveTicks > 14) {
                        shouldHold = false;
                        g_bot.currentAction = "WAIT -> TIMED";
                        g_bot.reason = fmt::format("Waiting {}t for clean takeoff!", bestDelayTick);
                    } else if (!holdSim.crashed && clickSim.crashed) {
                        shouldHold = true;
                        g_bot.currentAction = "HOLD PILLARS";
                        g_bot.reason = "Pillars ahead! Holding!";
                    } else if (!clickSim.crashed) {
                        shouldHold = true;
                        g_bot.currentAction = "JUMP / CLICK";
                        g_bot.reason = "Following single-jump trajectory!";
                    } else {
                        shouldHold = (holdSim.surviveTicks > relSim.surviveTicks + 3);
                        g_bot.currentAction = shouldHold ? "JUMP (EVADE)" : "IMPOSSIBLE";
                        g_bot.reason = "Picking longest surviving path";
                    }
                }

                if (!m_player1->m_isOnGround && g_bot.currentAction != "HOLD PILLARS") {
                    shouldHold = false;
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
                ccColor4F relColor = relSim.crashed ? ccColor4F{1.f, 0.2f, 0.2f, 0.85f} : ccColor4F{0.2f, 0.9f, 1.f, 0.85f};
                for (size_t i = 1; i != relSim.points.size(); ++i) {
                    m_fields->trajectoryDraw->drawSegment(relSim.points[i - 1], relSim.points[i], 1.2f, relColor);
                }

                ccColor4F clickColor = clickSim.crashed ? ccColor4F{1.f, 0.55f, 0.1f, 0.85f} : ccColor4F{0.2f, 1.f, 0.3f, 0.85f};
                for (size_t i = 1; i != clickSim.points.size(); ++i) {
                    m_fields->trajectoryDraw->drawSegment(clickSim.points[i - 1], clickSim.points[i], 1.2f, clickColor);
                }

                if (!bestDelayedSim.points.empty() && bestDelayTick > 0) {
                    ccColor4F fpColor = ccColor4F{1.f, 0.95f, 0.2f, 0.9f};
                    for (size_t i = 1; i != bestDelayedSim.points.size(); ++i) {
                        m_fields->trajectoryDraw->drawSegment(bestDelayedSim.points[i - 1], bestDelayedSim.points[i], 1.3f, fpColor);
                    }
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

