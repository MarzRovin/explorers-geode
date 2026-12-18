#include <Geode/Geode.hpp>
#include <Geode/modify/BoomScrollLayer.hpp>
#include <Geode/modify/LevelSelectLayer.hpp>
#include <Geode/modify/LevelPage.hpp>
#include <Geode/modify/LevelTools.hpp>
#include <Geode/modify/LevelInfoLayer.hpp>

using namespace geode::prelude;

namespace {
constexpr int kExplorersID = 104138684;
constexpr char kExplorersName[] = "Explorers";

// A hidden vanilla LevelInfoLayer is used as the download delegate. This keeps
// the request, response parsing, and online-level cache entirely in GD's code.
LevelInfoLayer* g_explorersDownloader = nullptr;

void startNativeDownload(LevelPage* page) {
    if (g_explorersDownloader) {
        log::info("Explorers download is already in progress.");
        return;
    }

    auto* info = LevelInfoLayer::create(page->m_level, false);
    auto* scene = CCDirector::sharedDirector()->getRunningScene();
    if (!info || !scene) {
        log::error("Could not create the native Explorers download layer.");
        return;
    }

    // Keep the native layer alive and out of the player's way. Its own
    // downloadLevel() method installs it as GD's LevelDownloadDelegate.
    g_explorersDownloader = info;
    info->setVisible(false);
    scene->addChild(info, 10000);
    info->downloadLevel();
}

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

    // LocalLevelManager serializes m_mainLevels into CCLocalLevels.dat.
    // This is GD's own main-level persistence, not a mod-save cache or a
    // manually-written save file.
    auto* local = LocalLevelManager::sharedState();
    local->m_mainLevels[kExplorersID] = downloaded->m_levelString;
    local->save();
    log::info("Saved native Explorers level data in CCLocalLevels.dat.");
}
} // namespace

// Main levels are loaded through LevelTools + LocalLevelManager, not through
// the online-level launch path. Give Explorers proper main-level metadata and
// retrieve its playable string from GD's native local-level save.
class $modify(Explorers_LevelTools, LevelTools) {
    static GJGameLevel* getLevel(int id, bool noString) {
        if (id != kExplorersID) return LevelTools::getLevel(id, noString);

        auto* level = GJGameLevel::create();
        if (!level) return nullptr;

        level->m_levelID = kExplorersID;
        level->m_levelName = kExplorersName;
        level->m_creatorName = "MathisCreator";
        level->m_levelType = GJLevelType::Main;
        level->m_difficulty = GJDifficulty::Demon;
        level->m_demon = 1;
        level->m_stars = 10;
        level->m_coins = 3;
        level->m_levelLength = 5;

        if (!noString) {
            level->m_levelString = LocalLevelManager::sharedState()->getMainLevelString(kExplorersID);
        }
        level->m_levelNotDownloaded = level->m_levelString.empty();
        return level;
    }

    static bool verifyLevelIntegrity(gd::string data, int id) {
        if (id == kExplorersID) return true;
        return LevelTools::verifyLevelIntegrity(data, id);
    }
};

// Use GD's own main-level object factory. It calls the LevelTools hook above.
class $modify(Explorers_LevelSelectLayer, LevelSelectLayer) {
    bool init(int page) {
        if (!LevelSelectLayer::init(page)) return false;

        auto* scroll = m_scrollLayer;
        auto* levels = scroll ? scroll->m_dynamicObjects : nullptr;
        if (!scroll || !levels) return true;

        for (unsigned int i = 0; i < levels->count(); ++i) {
            auto* existing = typeinfo_cast<GJGameLevel*>(levels->objectAtIndex(i));
            if (existing && existing->m_levelID == kExplorersID) return true;
        }

        unsigned int insertAt = levels->count();
        bool foundAnchor = false;
        for (unsigned int i = 0; i < levels->count(); ++i) {
            auto* existing = typeinfo_cast<GJGameLevel*>(levels->objectAtIndex(i));
            if (existing && existing->m_levelID == -2) {
                insertAt = i;
                foundAnchor = true;
                break;
            }
        }

        if (!foundAnchor) {
            for (unsigned int i = 0; i < levels->count(); ++i) {
                auto* existing = typeinfo_cast<GJGameLevel*>(levels->objectAtIndex(i));
                if (existing && existing->m_levelID == 21) {
                    insertAt = i + 1;
                    foundAnchor = true;
                    break;
                }
            }
        }

        if (!foundAnchor) {
            log::error("Could not find Tower (-2) or Dash (21); Explorers was not inserted.");
            return true;
        }

        auto* explorers = GameLevelManager::get()->getMainLevel(kExplorersID, false);
        if (!explorers) {
            log::error("GD could not create the Explorers main-level object.");
            return true;
        }

        const int oldIndex = scroll->getRelativePageForNum(scroll->m_page);
        levels->insertObject(explorers, insertAt);

        if (oldIndex >= 0 && static_cast<unsigned int>(oldIndex) >= insertAt) {
            scroll->m_page += 1;
        }
        scroll->updatePages();
        scroll->instantMoveToPage(scroll->m_page);
        scroll->updateDots(0.f);

        log::info("Inserted Explorers using GD's native main-level factory at index {}.", insertAt);
        return true;
    }
};

class $modify(Explorers_LevelPage, LevelPage) {
    void onPlay(CCObject* sender) {
        if (!m_level || m_level->m_levelID != kExplorersID) {
            LevelPage::onPlay(sender);
            return;
        }

        auto data = LocalLevelManager::sharedState()->getMainLevelString(kExplorersID);
        if (data.empty()) {
            // Do not open the visible stats page. Ask a vanilla LevelInfoLayer
            // to perform the standard online download in the background.
            startNativeDownload(this);
            return;
        }

        auto* playable = LevelTools::getLevel(kExplorersID, false);
        if (!playable || playable->m_levelString.empty()) {
            log::error("Explorers exists in the local-level list but its main-level string is empty.");
            return;
        }

        CCDirector::sharedDirector()->replaceScene(PlayLayer::scene(playable, false, false));
    }
};

// The vanilla LevelInfoLayer remains the download delegate and processes the
// network response first. We only copy its successful result into GD's native
// main-level save, then launch the main-level representation.
class $modify(Explorers_LevelInfoLayer, LevelInfoLayer) {
    void levelDownloadFinished(GJGameLevel* level) {
        LevelInfoLayer::levelDownloadFinished(level);
        if (g_explorersDownloader != this) return;

        saveDownloadedMainLevel(level);
        if (!level || level->m_levelString.empty()) {
            finishNativeDownload(this);
            return;
        }

        finishNativeDownload(this);
        auto* playable = LevelTools::getLevel(kExplorersID, false);
        if (!playable || playable->m_levelString.empty()) {
            log::error("Downloaded Explorers, but GD could not rebuild its main-level object.");
            return;
        }

        CCDirector::sharedDirector()->replaceScene(PlayLayer::scene(playable, false, false));
    }

    void levelDownloadFailed(int response) {
        LevelInfoLayer::levelDownloadFailed(response);
        if (g_explorersDownloader != this) return;

        log::error("Native Explorers download failed with response {}.", response);
        finishNativeDownload(this);
    }
};
