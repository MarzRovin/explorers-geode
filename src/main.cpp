#include <Geode/Geode.hpp>
#include <Geode/modify/LevelPage.hpp>
#include <Geode/modify/LevelSelectLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>

using namespace geode::prelude;

namespace {
constexpr int kExplorersOnlineID = 104138684;
constexpr int kDashLevelID = 22;

// The selector's dynamic list contains the official level cards. Dash is the
// last entry in that list; The Tower is the following, non-dynamic page.
int s_returnPage = 0;
bool s_metadataRequested = false;

LevelSelectLayer* findLevelSelect(CCNode* node) {
    if (!node) return nullptr;
    if (auto* select = typeinfo_cast<LevelSelectLayer*>(node)) return select;

    auto* children = node->getChildren();
    if (!children) return nullptr;

    for (auto* child : CCArrayExt<CCNode*>(children)) {
        if (auto* found = findLevelSelect(child)) return found;
    }
    return nullptr;
}

GJGameLevel* cachedExplorersLevel() {
    auto* manager = GameLevelManager::sharedState();
    if (!manager || !manager->m_onlineLevels) return nullptr;

    auto* object = manager->m_onlineLevels->objectForKey(
        manager->getLevelKey(kExplorersOnlineID)
    );
    auto* level = typeinfo_cast<GJGameLevel*>(object);
    // Keep the server's original level type. Marking an online level as Main
    // makes PlayLayer treat it like a built-in RobTop level and can cause
    // "Load Failed!" even when the downloaded level string is cached.
    if (level && level->m_levelID == kExplorersOnlineID) return level;
    return nullptr;
}

GJGameLevel* makePlaceholderLevel() {
    auto* level = GJGameLevel::create();
    if (!level) return nullptr;

    level->m_levelID = kExplorersOnlineID;
    level->m_levelName = "Explorers";
    return level;
}

// Refresh the recycled native page nodes after replacing the placeholder with
// the real online GJGameLevel. The selector only keeps three page nodes alive.
void refreshVisiblePages(LevelSelectLayer* select) {
    if (!select || !select->m_scrollLayer) return;

    auto* scroll = select->m_scrollLayer;
    auto* objects = scroll->m_dynamicObjects;
    if (!objects || objects->count() == 0) return;

    for (int pageNumber = scroll->m_page - 1;
         pageNumber <= scroll->m_page + 1; ++pageNumber) {
        auto* page = scroll->getPage(pageNumber);
        int relative = scroll->getRelativePageForNum(pageNumber);
        if (!page || relative < 0 ||
            relative >= static_cast<int>(objects->count())) {
            continue;
        }
        select->updatePageWithObject(
            page, objects->objectAtIndex(static_cast<unsigned int>(relative))
        );
    }
}

void replaceCardWithDownloadedLevel(GJGameLevel* downloaded) {
    if (!downloaded || downloaded->m_levelID != kExplorersOnlineID) return;

    // Keep the RobTop main-level card presentation while retaining all the
    // server-provided name, creator, difficulty, stars, coins, song and stats.
    auto* scene = CCDirector::sharedDirector()->getRunningScene();
    auto* select = findLevelSelect(scene);
    if (!select || !select->m_scrollLayer ||
        !select->m_scrollLayer->m_dynamicObjects) {
        return;
    }

    auto* objects = select->m_scrollLayer->m_dynamicObjects;
    auto* updated = CCArray::create();
    bool replaced = false;

    for (auto* object : CCArrayExt<CCObject*>(objects)) {
        auto* level = typeinfo_cast<GJGameLevel*>(object);
        if (level && level->m_levelID == kExplorersOnlineID) {
            updated->addObject(downloaded);
            replaced = true;
        } else if (object) {
            updated->addObject(object);
        }
    }

    if (!replaced) return;

    objects->removeAllObjects();
    objects->addObjectsFromArray(updated);
    refreshVisiblePages(select);
}

class ExplorersLoader : public CCObject, public LevelDownloadDelegate {
    bool m_launchAfterDownload = false;

public:
    explicit ExplorersLoader(bool launch) : m_launchAfterDownload(launch) {}

    static void start(bool launch) {
        auto* manager = GameLevelManager::sharedState();
        if (!manager) {
            log::error("GameLevelManager is unavailable.");
            return;
        }

        if (auto* cached = cachedExplorersLevel()) {
            if (launch) {
                auto* scene = PlayLayer::scene(cached, false, false);
                if (scene) {
                    CCDirector::sharedDirector()->replaceScene(
                        CCTransitionFade::create(0.35f, scene)
                    );
                }
            } else {
                replaceCardWithDownloadedLevel(cached);
            }
            return;
        }

        if (manager->m_levelDownloadDelegate) {
            log::warn("Cannot download Explorers: another level download is active.");
            if (!launch) s_metadataRequested = false;
            return;
        }

        auto* loader = new ExplorersLoader(launch);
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
            s_metadataRequested = false;
            this->release();
            return;
        }

        s_metadataRequested = true;
        replaceCardWithDownloadedLevel(level);

        if (m_launchAfterDownload) {
            auto* scene = PlayLayer::scene(level, false, false);
            if (!scene) {
                log::error("Could not create the Explorers gameplay scene.");
            } else {
                CCDirector::sharedDirector()->replaceScene(
                    CCTransitionFade::create(0.35f, scene)
                );
            }
        }
        this->release();
    }

    void levelDownloadFailed(int response) override {
        auto* manager = GameLevelManager::sharedState();
        if (manager && manager->m_levelDownloadDelegate == this) {
            manager->m_levelDownloadDelegate = nullptr;
        }

        log::error("Failed to download Explorers (response {}).", response);
        s_metadataRequested = false;
        this->release();
    }
};

void addExplorersCard(LevelSelectLayer* select) {
    if (!select || !select->m_scrollLayer) return;

    auto* objects = select->m_scrollLayer->m_dynamicObjects;
    if (!objects) return;

    auto* levels = CCArray::create();
    bool alreadyPresent = false;
    bool inserted = false;

    for (auto* object : CCArrayExt<CCObject*>(objects)) {
        auto* level = typeinfo_cast<GJGameLevel*>(object);
        if (level && level->m_levelID == kExplorersOnlineID) {
            alreadyPresent = true;
        }

        if (object) levels->addObject(object);

        if (level && level->m_levelID == kDashLevelID && !alreadyPresent) {
            auto* explorers = cachedExplorersLevel();
            if (!explorers) explorers = makePlaceholderLevel();
            if (explorers) {
                levels->addObject(explorers);
                inserted = true;
            }
        }
    }

    if (alreadyPresent) return;

    if (!inserted) {
        log::error("Could not find the Dash entry in the selector list; Explorers was not inserted.");
        return;
    }

    objects->removeAllObjects();
    objects->addObjectsFromArray(levels);
    refreshVisiblePages(select);

    if (!cachedExplorersLevel() && !s_metadataRequested) {
        s_metadataRequested = true;
        ExplorersLoader::start(false);
    }
}
} // namespace

class $modify(Explorers_LevelSelectLayer, LevelSelectLayer) {
    bool init(int page) {
        if (!LevelSelectLayer::init(page)) return false;
        addExplorersCard(this);
        return true;
    }
};

class $modify(Explorers_LevelPage, LevelPage) {
    void onPlay(CCObject* sender) {
        if (m_level && m_level->m_levelID == kExplorersOnlineID) {
            // Remember the actual selector page, not the online level ID.
            auto* node = getParent();
            while (node) {
                if (auto* scroll = typeinfo_cast<BoomScrollLayer*>(node)) {
                    s_returnPage = scroll->m_page;
                    break;
                }
                node = node->getParent();
            }

            ExplorersLoader::start(true);
            return;
        }

        LevelPage::onPlay(sender);
    }
};

class $modify(Explorers_PauseLayer, PauseLayer) {
    void onQuit(CCObject* sender) {
        auto* playLayer = PlayLayer::get();
        if (playLayer && playLayer->m_level &&
            playLayer->m_level->m_levelID == kExplorersOnlineID) {
            auto* scene = LevelSelectLayer::scene(s_returnPage);
            if (!scene) {
                log::error("Could not restore the level selector after Explorers.");
                return;
            }
            CCDirector::sharedDirector()->replaceScene(
                CCTransitionFade::create(0.35f, scene)
            );
            return;
        }

        PauseLayer::onQuit(sender);
    }
};
