#include <Geode/Geode.hpp>
#include <Geode/modify/LevelSelectLayer.hpp>

using namespace geode::prelude;

namespace {
constexpr int kExplorersOnlineID = 104138684;

GJGameLevel* getCachedExplorers() {
    auto* manager = GameLevelManager::get();
    if (!manager || !manager->m_onlineLevels) return nullptr;

    return typeinfo_cast<GJGameLevel*>(
        manager->m_onlineLevels->objectForKey(manager->getLevelKey(kExplorersOnlineID))
    );
}

void openExplorers(CCObject*) {
    auto* level = getCachedExplorers();

    // A minimal online-level reference is enough for GD's native LevelInfoLayer
    // to perform its normal online-level workflow. No fake main-level ID,
    // local main-level serialization, or custom play/download implementation.
    if (!level) {
        level = GJGameLevel::create();
        if (!level) {
            log::error("Could not create an online reference for Explorers.");
            return;
        }

        level->m_levelID = kExplorersOnlineID;
        level->m_levelName = "Explorers";
    }

    auto* info = LevelInfoLayer::create(level, false);
    auto* scene = CCScene::create();
    if (!info || !scene) {
        log::error("Could not create the native online page for Explorers.");
        return;
    }

    scene->addChild(info);
    CCDirector::sharedDirector()->pushScene(
        CCTransitionFade::create(0.35f, scene)
    );

    // Let the native page fetch the real online level and populate its own
    // metadata/progress UI. From here onward, GD owns the level workflow.
    info->downloadLevel();
}
} // namespace

// Add a small, independent link to the main-level selector. It is deliberately
// not inserted into BoomScrollLayer's GJGameLevel array: the entry is a UI
// control, not a RobTop/main-level record.
class $modify(Explorers_LevelSelectLayer, LevelSelectLayer) {
    bool init(int page) {
        if (!LevelSelectLayer::init(page)) return false;

        auto winSize = CCDirector::sharedDirector()->getWinSize();
        auto* menu = CCMenu::create();
        if (!menu) return true;

        menu->setPosition({0.f, 0.f});

        std::string caption = "EXPLORERS";
        if (auto* cached = getCachedExplorers()) {
            if (cached->m_stars > 0) {
                caption += fmt::format("  -  {} STARS", cached->m_stars);
            }
            if (!cached->m_creatorName.empty()) {
                caption += fmt::format("  BY {}", cached->m_creatorName);
            }
        }

        auto* sprite = ButtonSprite::create(caption.c_str());
        if (!sprite) return true;

        auto* item = CCMenuItemSpriteExtra::create(
            sprite, this, menu_selector(Explorers_LevelSelectLayer::onExplorers)
        );
        if (!item) return true;

        item->setPosition({winSize.width / 2.f, winSize.height - 38.f});
        menu->addChild(item);
        this->addChild(menu, 100);
        return true;
    }

    void onExplorers(CCObject* sender) {
        openExplorers(sender);
    }
};
