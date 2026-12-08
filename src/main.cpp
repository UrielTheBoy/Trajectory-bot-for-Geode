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
