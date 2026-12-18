#include <Geode/Geode.hpp>
#include <Geode/modify/BoomScrollLayer.hpp>
#include <Geode/modify/LevelPage.hpp>
#include <Geode/modify/LevelTools.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>

using namespace geode::prelude;

namespace {
constexpr int kExplorersOnlineID = 104138684;
// Keep the synthetic main-level slot away from RobTop's reserved IDs (1-22,
// Tower 5001-5004, Challenge 3001, and the next main-level slot 23).
constexpr int kExplorersMainID = 6001;
constexpr char kExplorersName[] = "Explorers";

Ref<GJGameLevel> g_explorersMetadata;
Ref<LevelInfoLayer> g_explorersDownloader;
Ref<LevelPage> g_explorersPage;

void copyExplorersProgress(GJGameLevel* destination, GJGameLevel* source);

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

    // The server download supplies current level metadata, but local play
    // records are held in the already-cached online-level object. Merge those
    // records before changing the level's identity to our synthetic main slot.
    auto* manager = GameLevelManager::get();
    if (manager && manager->m_onlineLevels) {
        auto* cached = typeinfo_cast<GJGameLevel*>(
            manager->m_onlineLevels->objectForKey(manager->getLevelKey(kExplorersOnlineID))
        );
        if (cached && cached != downloaded) {
            copyExplorersProgress(downloaded, cached);
            log::info("Migrated existing Explorers progress from online level {}.", kExplorersOnlineID);
        } else {
            log::info("No cached online progress found for Explorers; retaining downloaded stats.");
        }
    }

    // Keep server metadata plus migrated local progress.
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

void copyExplorersProgress(GJGameLevel* destination, GJGameLevel* source) {
    if (!destination || !source) return;

    // copyLevelInfo intentionally isn't relied on for player-local progress.
    // These fields back the normal/practice progress labels and local records.
    destination->m_attempts = source->m_attempts;
    destination->m_jumps = source->m_jumps;
    destination->m_clicks = source->m_clicks;
    destination->m_attemptTime = source->m_attemptTime;
    destination->m_chk = source->m_chk;
    destination->m_isChkValid = source->m_isChkValid;
    destination->m_isCompletionLegitimate = source->m_isCompletionLegitimate;
    destination->m_normalPercent = source->m_normalPercent;
    destination->m_orbCompletion = source->m_orbCompletion;
    destination->m_newNormalPercent2 = source->m_newNormalPercent2;
    destination->m_practicePercent = source->m_practicePercent;
    destination->m_personalBests = source->m_personalBests;
    destination->m_localBestTimes = source->m_localBestTimes;
    destination->m_localBestPoints = source->m_localBestPoints;
    destination->m_bestTime = source->m_bestTime;
    destination->m_ticksTime = source->m_ticksTime;
    destination->m_clicksTime = source->m_clicksTime;
    destination->m_coinsTime = source->m_coinsTime;
    destination->m_inputsTime = source->m_inputsTime;
    destination->m_bestPoints = source->m_bestPoints;
    destination->m_ticksPoints = source->m_ticksPoints;
    destination->m_clicksPoints = source->m_clicksPoints;
    destination->m_coinsPoints = source->m_coinsPoints;
    destination->m_inputsPoints = source->m_inputsPoints;
    destination->m_platformerSeed = source->m_platformerSeed;
    destination->m_savedTime = source->m_savedTime;
    destination->m_savedPoints = source->m_savedPoints;
}

GJGameLevel* makeExplorersMainLevel(int id, bool noString) {
    auto* level = GJGameLevel::create();
    if (!level) return nullptr;

    GJGameLevel* metadata = g_explorersMetadata;
    if (!metadata) {
        // Rehydrate the original online record after an app restart. GD keeps
        // downloaded online levels in this dictionary under getLevelKey(id).
        auto* manager = GameLevelManager::get();
        if (manager && manager->m_onlineLevels) {
            metadata = typeinfo_cast<GJGameLevel*>(
                manager->m_onlineLevels->objectForKey(manager->getLevelKey(kExplorersOnlineID))
            );
        }
    }

    if (metadata) {
        level->copyLevelInfo(metadata);
        copyExplorersProgress(level, metadata);
    } else {
        // Do not invent server metadata before the native download completes.
        level->m_levelName = kExplorersName;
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
                // The vanilla classic main levels are ordered 1..22. Insert
                // immediately after Dash (22), before any Tower/other pages.
                // Never use a fallback anchor: that made placement depend on
                // unrelated entries in the dynamic list.
                unsigned int insertAt = dynamicObjects->count();
                bool foundDash = false;
                for (unsigned int i = 0; i < dynamicObjects->count(); ++i) {
                    auto* level = typeinfo_cast<GJGameLevel*>(dynamicObjects->objectAtIndex(i));
                    if (level && level->m_levelID == 22) {
                        insertAt = i + 1;
                        foundDash = true;
                        break;
                    }
                }

                if (foundDash) {
                    if (auto* explorers = GameLevelManager::get()->getMainLevel(kExplorersMainID, false)) {
                        dynamicObjects->insertObject(explorers, insertAt);
                        log::info("Inserted Explorers after Dash at index {}.", insertAt);
                    } else {
                        log::error("GD could not create Explorers main-level slot.");
                    }
                } else {
                    log::error("Could not find vanilla Dash (ID 22); refusing unstable insertion.");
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
