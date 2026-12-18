#include <Geode/Geode.hpp>
#include <Geode/modify/BoomScrollLayer.hpp>
#include <Geode/modify/LevelPage.hpp>

using namespace geode::prelude;

namespace {
constexpr int kExplorersOnlineID = 104138684;

// A native level download delegate that hands the downloaded online level
// directly to PlayLayer. No LevelInfoLayer is shown.
class ExplorersLoader : public CCObject, public LevelDownloadDelegate {
public:
    static void loadAndEnter() {
        auto* manager = GameLevelManager::sharedState();
        if (!manager) {
            log::error("GameLevelManager is unavailable.");
            return;
        }

        // Do not replace another mod's active download delegate.
        if (manager->m_levelDownloadDelegate) {
            log::warn("Cannot start Explorers download: another level download is active.");
            return;
        }

        auto* loader = new ExplorersLoader();
        manager->m_levelDownloadDelegate = loader;
        manager->downloadLevel(kExplorersOnlineID, false, -1);
    }

    void levelDownloadFinished(GJGameLevel* level) override {
        auto* manager = GameLevelManager::sharedState();
        if (manager && manager->m_levelDownloadDelegate == this) {
            manager->m_levelDownloadDelegate = nullptr;
        }

        if (!level || level->m_levelID != kExplorersOnlineID) {
            log::error("Explorers download returned an unexpected level.");
            this->release();
            return;
        }

        auto* scene = PlayLayer::scene(level, false, false);
        if (!scene) {
            log::error("Could not create the Explorers gameplay scene.");
            this->release();
            return;
        }

        CCDirector::sharedDirector()->replaceScene(
            CCTransitionFade::create(0.35f, scene)
        );
        this->release();
    }

    void levelDownloadFailed(int response) override {
        auto* manager = GameLevelManager::sharedState();
        if (manager && manager->m_levelDownloadDelegate == this) {
            manager->m_levelDownloadDelegate = nullptr;
        }

        log::error("Failed to download Explorers (response {}).", response);
        this->release();
    }
};

GJGameLevel* createExplorersCardLevel() {
    auto* level = GJGameLevel::create();
    if (!level) return nullptr;

    // This object is only the selector's card data. The actual gameplay level
    // is fetched from Geometry Dash's online service when the card is played.
    level->m_levelID = kExplorersOnlineID;
    level->m_levelName = "Explorers";
    level->m_levelType = GJLevelType::Main;
    return level;
}
} // namespace

// Append Explorers to the same dynamic level list used by RobTop's cards.
// Copy entries individually rather than CCArray::createWithArray: some GD
// builds can expose null slots in this array, which must not be retained.
class $modify(Explorers_BoomScrollLayer, BoomScrollLayer) {
    static BoomScrollLayer* create(
        CCArray* pages,
        int offset,
        bool looped,
        CCArray* dynamicObjects,
        DynamicScrollDelegate* delegate
    ) {
        if (dynamicObjects && typeinfo_cast<LevelSelectLayer*>(delegate)) {
            auto* levels = CCArray::create();
            bool alreadyAdded = false;

            for (unsigned int i = 0; i < dynamicObjects->count(); ++i) {
                auto* object = dynamicObjects->objectAtIndex(i);
                if (!object) continue;

                if (auto* level = typeinfo_cast<GJGameLevel*>(object)) {
                    if (level->m_levelID == kExplorersOnlineID) {
                        alreadyAdded = true;
                    }
                }

                levels->addObject(object);
            }

            if (!alreadyAdded) {
                if (auto* explorers = createExplorersCardLevel()) {
                    levels->addObject(explorers);
                } else {
                    log::error("Could not create the Explorers selector card.");
                }
            }

            return BoomScrollLayer::create(pages, offset, looped, levels, delegate);
        }

        return BoomScrollLayer::create(pages, offset, looped, dynamicObjects, delegate);
    }
};

// The RobTop-style card's play action is the hyperlink: download the online
// level and enter gameplay directly, without opening its online info page.
class $modify(Explorers_LevelPage, LevelPage) {
    void onPlay(CCObject* sender) {
        if (m_level && m_level->m_levelID == kExplorersOnlineID) {
            ExplorersLoader::loadAndEnter();
            return;
        }

        LevelPage::onPlay(sender);
    }
};
