#include <Geode/Geode.hpp>
#include <Geode/modify/BoomScrollLayer.hpp>
#include <Geode/modify/LevelPage.hpp>
#include <Geode/modify/LevelTools.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>

using namespace geode::prelude;

namespace {
constexpr int kExplorersOnlineID = 104138684;
constexpr int kExplorersMainID = 23;
constexpr char kExplorersName[] = "Explorers";

Ref<GJGameLevel> g_explorersMetadata;
Ref<LevelInfoLayer> g_explorersDownloader;
Ref<LevelPage> g_explorersPage;

void finishNativeDownload(LevelInfoLayer* layer) {
    if (g_explorersDownloader != layer) return;
    g_explorersDownloader = nullptr;
    layer->removeFromParentAndCleanup(true);
}

void saveDownloadedMainLevel(GJGameLevel* downloaded) {
    if (!downloaded || downloaded->m_levelString.empty()) {
        log::error("Native Explorers download returned no level string.");
        return;
    }

    // Keep the server's actual metadata; only the main-level slot ID differs.
    g_explorersMetadata = downloaded;

    // GD's LocalLevelManager serializes this map to CCLocalLevels.dat.
    auto* local = LocalLevelManager::sharedState();
    local->m_mainLevels[kExplorersMainID] = downloaded->m_levelString;
    local->save();
    log::info("Saved Explorers data under main-level slot {}.", kExplorersMainID);
}

void startNativeDownload(LevelPage* page) {
    if (g_explorersDownloader) return;

    // This must be the ONLINE ID. The selector/main-level ID is a separate
    // local slot and must never be sent to the server.
    auto* onlineLevel = GJGameLevel::create();
    if (!onlineLevel) return;
    onlineLevel->m_levelID = kExplorersOnlineID;
    onlineLevel->m_levelName = kExplorersName;

    auto* info = LevelInfoLayer::create(onlineLevel, false);
    auto* scene = CCDirector::sharedDirector()->getRunningScene();
    if (!info || !scene) {
        log::error("Could not create native Explorers download layer.");
        return;
    }

    g_explorersPage = page;
    g_explorersDownloader = info;
    info->setVisible(false);
    scene->addChild(info, 10000);
    info->downloadLevel();
}

GJGameLevel* makeExplorersMainLevel(int id, bool noString) {
    auto* level = GJGameLevel::create();
    if (!level) return nullptr;

    if (g_explorersMetadata) {
        level->copyLevelInfo(g_explorersMetadata);
    } else {
        // Server metadata for online level 104138684 (MathisCreator).
        // XL is 4; 5 is the Platformer length category.
        level->m_levelName = kExplorersName;
        level->m_creatorName = "MathisCreator";
        level->m_difficulty = GJDifficulty::Demon;
        level->m_demon = 1;
        level->m_stars = 10;
        level->m_coins = 3;
        level->m_levelLength = 4;
        level->m_twoPlayerMode = true;
        level->m_songID = 1183462;
    }

    level->m_levelID = id;
    level->m_levelType = GJLevelType::Main;
    level->m_levelName = kExplorersName;

    if (!noString) {
        level->m_levelString =
            LocalLevelManager::sharedState()->getMainLevelString(kExplorersMainID);
    } else {
        level->m_levelString.clear();
    }
    level->m_levelNotDownloaded =
        LocalLevelManager::sharedState()->getMainLevelString(kExplorersMainID).empty();
    return level;
}
} // namespace

// GD's main-level list is assembled inside BoomScrollLayer::create. Insert the
// new object before the page nodes are constructed, rather than mutating the
// already-live page array after LevelSelectLayer::init.
class $modify(Explorers_BoomScrollLayer, BoomScrollLayer) {
    static BoomScrollLayer* create(
        CCArray* pages, int offset, bool looped,
        CCArray* dynamicObjects, DynamicScrollDelegate* delegate
    ) {
        if (dynamicObjects && typeinfo_cast<LevelSelectLayer*>(delegate)) {
            bool alreadyPresent = false;
            for (auto* object : CCArrayExt<GJGameLevel*>(dynamicObjects)) {
                if (object && object->m_levelID == kExplorersMainID) {
                    alreadyPresent = true;
                    break;
                }
            }

            if (!alreadyPresent) {
                unsigned int insertAt = dynamicObjects->count();
                bool foundAnchor = false;

                for (unsigned int i = 0; i < dynamicObjects->count(); ++i) {
                    auto* level = typeinfo_cast<GJGameLevel*>(dynamicObjects->objectAtIndex(i));
                    if (level && level->m_levelID == -2) {
                        insertAt = i + 1;
                        foundAnchor = true;
                        break;
                    }
                }

                if (!foundAnchor) {
                    for (unsigned int i = 0; i < dynamicObjects->count(); ++i) {
                        auto* level = typeinfo_cast<GJGameLevel*>(dynamicObjects->objectAtIndex(i));
                        if (level && level->m_levelID == 21) {
                            insertAt = i + 1;
                            foundAnchor = true;
                            break;
                        }
                    }
                }

                if (foundAnchor) {
                    if (auto* explorers = GameLevelManager::get()->getMainLevel(kExplorersMainID, false)) {
                        dynamicObjects->insertObject(explorers, insertAt);
                        log::info("Inserted Explorers as main-level slot {} at index {}.",
                            kExplorersMainID, insertAt);
                    } else {
                        log::error("GD could not create Explorers main-level slot.");
                    }
                } else {
                    log::error("Could not find a main-level insertion point for Explorers.");
                }
            }
        }

        return BoomScrollLayer::create(pages, offset, looped, dynamicObjects, delegate);
    }
};

class $modify(Explorers_LevelTools, LevelTools) {
    static GJGameLevel* getLevel(int id, bool noString) {
        if (id == kExplorersMainID) return makeExplorersMainLevel(id, noString);
        return LevelTools::getLevel(id, noString);
    }

    static bool verifyLevelIntegrity(gd::string data, int id) {
        if (id == kExplorersMainID) return true;
        return LevelTools::verifyLevelIntegrity(data, id);
    }
};

class $modify(Explorers_LevelPage, LevelPage) {
    void onPlay(CCObject* sender) {
        if (!m_level || m_level->m_levelID != kExplorersMainID) {
            LevelPage::onPlay(sender);
            return;
        }

        if (LocalLevelManager::sharedState()->getMainLevelString(kExplorersMainID).empty()) {
            startNativeDownload(this);
            return;
        }

        // Preserve GD's normal loading transition, PlayLayer setup, and return
        // destination. Do not construct/replace the scene ourselves.
        LevelPage::onPlay(sender);
    }
};

class $modify(Explorers_LevelInfoLayer, LevelInfoLayer) {
    void levelDownloadFinished(GJGameLevel* level) {
        LevelInfoLayer::levelDownloadFinished(level);
        if (g_explorersDownloader != this) return;

        saveDownloadedMainLevel(level);
        finishNativeDownload(this);

        if (!g_explorersPage || !level || level->m_levelString.empty()) {
            g_explorersPage = nullptr;
            return;
        }

        auto* mainLevel = GameLevelManager::get()->getMainLevel(kExplorersMainID, false);
        if (!mainLevel || mainLevel->m_levelString.empty()) {
            log::error("Downloaded Explorers, but GD could not rebuild its main-level object.");
            g_explorersPage = nullptr;
            return;
        }

        auto page = g_explorersPage;
        g_explorersPage = nullptr;
        page->updateDynamicPage(mainLevel);
        page->onPlay(nullptr);
    }

    void levelDownloadFailed(int response) {
        LevelInfoLayer::levelDownloadFailed(response);
        if (g_explorersDownloader != this) return;

        log::error("Native Explorers download failed with response {}.", response);
        finishNativeDownload(this);
        g_explorersPage = nullptr;
    }
};
