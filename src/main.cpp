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
    bool doJump,
    int maxTicks = 240,
    int delayJumpTicks = 0
) {
    SimResult res;
    res.points.reserve(maxTicks);

    const float dt = 1.0f / 240.0f;
    CCPoint pos = player->getPosition();
    CCRect baseRect = player->getObjectRect();
    float halfW = baseRect.size.width * 0.5f;
    float halfH = baseRect.size.height * 0.5f;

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
    const double gravity = 2794.1 * player->m_gravityMod;
    const double jumpImpulse = 573.48;

    bool consumedJump = false;

    for (int t = 0; t < maxTicks; ++t) {
        bool activeInput = doJump && (t >= delayJumpTicks);

        if (player->m_isDart) {
            yVel = (activeInput ? 1.0 : -1.0) * xVel * gravDir;
        } else if (player->m_isShip) {
            double accel = activeInput ? (gravity * 1.15) : (-gravity * 0.85);
            yVel += accel * gravDir * dt;
        } else if (player->m_isBird) {
            if (activeInput && !consumedJump) {
                yVel = jumpImpulse * 0.8 * gravDir;
                consumedJump = true;
            }
            yVel -= gravity * gravDir * dt;
        } else {
            if (activeInput && onGround && !consumedJump) {
                yVel = jumpImpulse * gravDir;
                onGround = false;
                consumedJump = true;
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
                if (gravDir > 0 && yVel <= 0 && (pos.y - halfH) >= solidTop - 10.0f) {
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
        float scanMaxX = playerX + 850.0f;

        std::vector<CCRect> nearbyHazards;
        std::vector<CCRect> nearbySolids;

        if (m_objects) {
            for (auto* obj : CCArrayExt<GameObject*>(m_objects)) {
                if (!obj || obj->m_isDisabled) continue;
                float ox = obj->getPositionX();
                if (ox < playerX - 40.0f || ox > scanMaxX) continue;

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

        SimResult relSim = simulatePath(m_player1, nearbyHazards, nearbySolids, false, 240, 0);
        SimResult holdSim = simulatePath(m_player1, nearbyHazards, nearbySolids, true, 240, 0);

        g_bot.releaseSurviveTicks = relSim.surviveTicks;
        g_bot.holdSurviveTicks = holdSim.surviveTicks;

        if (g_bot.botEnabled) {
            bool shouldHold = false;
            bool isHoldMode = (m_player1->m_isDart || m_player1->m_isShip);

            if (relSim.crashed && !holdSim.crashed) {
                bool laterJumpSurvives = false;
                for (int delay = 2; delay <= 12; delay += 2) {
                    SimResult delayedJump = simulatePath(m_player1, nearbyHazards, nearbySolids, true, 240, delay);
                    if (!delayedJump.crashed) {
                        laterJumpSurvives = true;
                        break;
                    }
                }

                if (laterJumpSurvives && relSim.surviveTicks > 12) {
                    shouldHold = false;
                    g_bot.currentAction = "WAIT (EDGE)";
                    g_bot.reason = fmt::format("Reaching platform edge (Rel: {}t)", relSim.surviveTicks);
                } else {
                    shouldHold = true;
                    g_bot.currentAction = "JUMP / CLICK";
                    g_bot.reason = fmt::format("Optimal takeoff! (Rel: {}t)", relSim.surviveTicks);
                }
            } else if (relSim.crashed && holdSim.crashed) {
                int bestDelayedTicks = 0;
                for (int delay = 2; delay <= 12; delay += 2) {
                    SimResult delayedJump = simulatePath(m_player1, nearbyHazards, nearbySolids, true, 240, delay);
                    if (delayedJump.surviveTicks > bestDelayedTicks) {
                        bestDelayedTicks = delayedJump.surviveTicks;
                    }
                }

                if (bestDelayedTicks > holdSim.surviveTicks + 4 && relSim.surviveTicks > 8) {
                    shouldHold = false;
                    g_bot.currentAction = "WAIT (REACH)";
                    g_bot.reason = "Waiting to reach closer to next pillar";
                } else {
                    shouldHold = (holdSim.surviveTicks > relSim.surviveTicks + 3);
                    g_bot.currentAction = shouldHold ? "JUMP / CLICK" : "IMPOSSIBLE";
                    g_bot.reason = "Picking longest survival path";
                }
            } else {
                shouldHold = false;
                g_bot.currentAction = "RUN / WAIT";
                g_bot.reason = "Path clear";
            }

            if (!isHoldMode && !m_player1->m_isOnGround) {
                shouldHold = false;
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
                for (size_t i = 1; i != relSim.points.size(); ++i) {
                    m_fields->trajectoryDraw->drawSegment(relSim.points[i - 1], relSim.points[i], 1.2f, relColor);
                }

                ccColor4F holdColor = holdSim.crashed ? ccColor4F{1.f, 0.55f, 0.1f, 0.85f} : ccColor4F{0.2f, 1.f, 0.3f, 0.85f};
                for (size_t i = 1; i != holdSim.points.size(); ++i) {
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
