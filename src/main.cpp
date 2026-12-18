#include <Geode/Geode.hpp>
#include <algorithm>
#include <sstream>
#include <Geode/modify/BoomScrollLayer.hpp>
#include <Geode/modify/LevelSelectLayer.hpp>
#include <Geode/modify/LevelPage.hpp>

using namespace geode::prelude;

namespace {
constexpr int kExplorersID = 104138684;
constexpr char kExplorersName[] = "Explorers";

std::filesystem::path cachedLevelPath() {
    return Mod::get()->getSaveDir() / "explorers-level.txt";
}

std::string readCachedLevel() {
    auto result = file::readString(cachedLevelPath());
    if (auto err = result.err()) {
        log::debug("No cached Explorers level yet: {}", *err);
        return {};
    }
    return result.unwrapOr("");
}

void cacheLevel(GJGameLevel* level) {
    if (!level || level->m_levelString.empty()) {
        log::warn("Explorers download completed without level data.");
        return;
    }
    if (auto err = file::writeString(cachedLevelPath(), level->m_levelString).err()) {
        log::error("Could not persist Explorers level: {}", *err);
        return;
    }
    log::info("Cached online Explorers level {} in mod save storage.", kExplorersID);
}

bool g_downloadInProgress = false;
CCLayer* g_downloadOverlay = nullptr;

void showDownloadBar() {
    if (g_downloadOverlay) return;
    auto* scene = CCDirector::sharedDirector()->getRunningScene();
    if (!scene) return;

    auto size = CCDirector::sharedDirector()->getWinSize();
    auto* overlay = CCLayer::create();
    auto* panel = CCLayerColor::create(ccc4(0, 0, 0, 220), 300.f, 92.f);
    panel->setPosition({(size.width - 300.f) / 2.f, (size.height - 92.f) / 2.f});
    overlay->addChild(panel);

    auto* title = CCLabelBMFont::create("Downloading Explorers...", "bigFont.fnt");
    title->setScale(0.55f);
    title->setPosition({size.width / 2.f, size.height / 2.f + 18.f});
    overlay->addChild(title);

    auto* track = CCLayerColor::create(ccc4(55, 55, 70, 255), 250.f, 12.f);
    track->setPosition({(size.width - 250.f) / 2.f, size.height / 2.f - 20.f});
    overlay->addChild(track);

    // Indeterminate activity segment: GD's download delegate exposes completion
    // and failure callbacks, but no byte/percentage progress.
    auto* segment = CCLayerColor::create(ccc4(65, 190, 255, 255), 62.f, 12.f);
    segment->setAnchorPoint({0.f, 0.5f});
    segment->setPosition({0.f, 6.f});
    track->addChild(segment);
    auto* sweep = CCSequence::create(
        CCMoveTo::create(0.85f, {188.f, 6.f}),
        CCMoveTo::create(0.85f, {0.f, 6.f}),
        nullptr
    );
    segment->runAction(CCRepeatForever::create(sweep));

    scene->addChild(overlay, 9999);
    g_downloadOverlay = overlay;
}

void hideDownloadBar() {
    if (g_downloadOverlay) {
        g_downloadOverlay->removeFromParentAndCleanup(true);
        g_downloadOverlay = nullptr;
    }
}

class ExplorersDownloadDelegate final : public LevelDownloadDelegate {
public:
    void levelDownloadFinished(GJGameLevel* level) override {
        if (level && level->m_levelID == kExplorersID) {
            cacheLevel(level);
            g_downloadInProgress = false;
            hideDownloadBar();
            GameLevelManager::get()->m_levelDownloadDelegate = nullptr;
            log::info("Explorers download finished successfully.");
            FLAlertLayer::create("Explorers downloaded", "The level data has been received.", "OK")->show();
        }
    }

    void levelDownloadFailed(int response) override {
        g_downloadInProgress = false;
        hideDownloadBar();
        log::error("Explorers download failed (response {}).", response);
        GameLevelManager::get()->m_levelDownloadDelegate = nullptr;
        FLAlertLayer::create("Download failed", "Geometry Dash couldn't download Explorers. Check your connection and try again.", "OK")->show();
    }
};

ExplorersDownloadDelegate g_downloadDelegate;

void requestExplorersDownload() {
    auto* manager = GameLevelManager::get();
    if (!manager) {
        log::error("Cannot request Explorers: GameLevelManager is unavailable.");
        return;
    }

    if (manager->m_onlineLevels) {
        if (auto* existing = typeinfo_cast<GJGameLevel*>(
            manager->m_onlineLevels->objectForKey(kExplorersID)
        ); existing && !existing->m_levelString.empty()) {
            cacheLevel(existing);
            log::info("Manual download skipped: Explorers is already loaded.");
            return;
        }
    }

    if (g_downloadInProgress) {
        log::info("Explorers download request is already in progress.");
        return;
    }

    g_downloadInProgress = true;
    showDownloadBar();
    manager->m_levelDownloadDelegate = &g_downloadDelegate;
    manager->downloadLevel(kExplorersID, false, 0);
    log::info("Started manual download for online level {}.", kExplorersID);
}

class ExplorersDownloadPrompt final : public FLAlertLayerProtocol {
public:
    void FLAlert_Clicked(FLAlertLayer*, bool btn2) override {
        if (btn2) {
            requestExplorersDownload();
        }
    }
};

ExplorersDownloadPrompt g_downloadPrompt;

void ensureResourcePaths() {
    CCFileUtils::get()->addPriorityPath(Mod::get()->getConfigDir().string().c_str());
    CCFileUtils::get()->addPriorityPath(Mod::get()->getSaveDir().string().c_str());
}
} // namespace

class $modify(Explorers_BoomScrollLayer, BoomScrollLayer) {
    static BoomScrollLayer* create(
        CCArray* pages, int unknown1, bool unknown2, CCArray* levels,
        DynamicScrollDelegate* delegate
    ) {
        if (delegate && levels && exact_cast<LevelSelectLayer*>(delegate)) {
            // LevelSelectLayer's pages are visual/background layers, not a one-to-one
            // list of level cards. The dynamicObjects array is the level-card list.
            // Copy it (so returning from gameplay cannot accumulate duplicates), then
            // insert Explorers there only, as Main-Levels-Config does.
            auto* levelCopy = CCArray::create();
            bool alreadyPresent = false;
            for (unsigned int i = 0; i < levels->count(); ++i) {
                auto* level = typeinfo_cast<GJGameLevel*>(levels->objectAtIndex(i));
                if (level && level->m_levelID == kExplorersID) {
                    if (!alreadyPresent) {
                        levelCopy->addObject(level);
                        alreadyPresent = true;
                    }
                }
                else {
                    levelCopy->addObject(levels->objectAtIndex(i));
                }
            }

            if (!alreadyPresent) {
                unsigned int insertAt = levelCopy->count();
                bool foundAnchor = false;

                // Preferred position: immediately before The Tower (-2).
                for (unsigned int i = 0; i < levelCopy->count(); ++i) {
                    auto* existing = typeinfo_cast<GJGameLevel*>(levelCopy->objectAtIndex(i));
                    if (existing && existing->m_levelID == -2) {
                        insertAt = i;
                        foundAnchor = true;
                        break;
                    }
                }

                // Some GD builds omit the Tower entry from dynamicObjects. In that
                // case, place Explorers directly after Dash (main level ID 21)
                // instead of silently omitting it from the menu.
                if (!foundAnchor) {
                    for (unsigned int i = 0; i < levelCopy->count(); ++i) {
                        auto* existing = typeinfo_cast<GJGameLevel*>(levelCopy->objectAtIndex(i));
                        if (existing && existing->m_levelID == 21) {
                            insertAt = i + 1;
                            foundAnchor = true;
                            break;
                        }
                    }
                }

                if (foundAnchor) {
                    // Menu-only placeholder. It is never launched: onPlay swaps it
                    // for the canonical online object once the download is available.
                    auto* explorers = GJGameLevel::create();
                    if (explorers) {
                        explorers->m_levelID = kExplorersID;
                        explorers->m_levelName = kExplorersName;
                        explorers->m_creatorName = "MathisCreator";
                        explorers->m_levelType = GJLevelType::Main;
                        explorers->m_difficulty = GJDifficulty::Demon;
                        explorers->m_demon = 1;
                        explorers->m_stars = 10;
                        explorers->m_coins = 3;
                        explorers->m_levelLength = 5;
                        levelCopy->insertObject(explorers, insertAt);
                        log::info("Inserted menu placeholder for Explorers at index {}.", insertAt);
                    }
                }
                else {
                    log::error("Could not find Tower (-2) or Dash (21) in dynamicObjects; Explorers was not inserted.");
                }
            }

            return BoomScrollLayer::create(pages, unknown1, unknown2, levelCopy, delegate);
        }
        return BoomScrollLayer::create(pages, unknown1, unknown2, levels, delegate);
    }
};
class $modify(Explorers_LevelSelectLayer, LevelSelectLayer) {
    void updatePageWithObject(CCObject* pageObject, CCObject* levelObject) {
        auto* level = typeinfo_cast<GJGameLevel*>(levelObject);
        if (level && level->m_levelID == kExplorersID) {
            auto* manager = GameLevelManager::get();
            auto* online = manager && manager->m_onlineLevels
                ? typeinfo_cast<GJGameLevel*>(manager->m_onlineLevels->objectForKey(kExplorersID))
                : nullptr;
            if (online && !online->m_levelString.empty()) {
                log::debug("Rendering Explorers page from canonical online level object.");
                LevelSelectLayer::updatePageWithObject(pageObject, online);
                return;
            }
        }
        LevelSelectLayer::updatePageWithObject(pageObject, levelObject);
    }
};

class $modify(Explorers_LevelPage, LevelPage) {
    void onPlay(CCObject* sender) {
        if (m_level && m_level->m_levelID == kExplorersID) {
            auto* manager = GameLevelManager::get();
            auto* online = manager && manager->m_onlineLevels
                ? typeinfo_cast<GJGameLevel*>(manager->m_onlineLevels->objectForKey(kExplorersID))
                : nullptr;
            if (!online || online->m_levelString.empty()) {
                FLAlertLayer::create(
                    &g_downloadPrompt,
                    "Explorers isn't loaded",
                    "The online level data is missing. Would you like to request a fresh download from Geometry Dash?",
                    "Cancel",
                    "Download"
                )->show();
                log::warn("Blocked Explorers launch: canonical online object/data unavailable; offered manual download.");
                return;
            }
            // LevelPage owns the selected card's actual level pointer. Replace it
            // here, where the native Play button is handled, not on LevelSelectLayer.
            if (m_level != online) {
                this->updateDynamicPage(online);
                m_level = online;
            }
        }
        LevelPage::onPlay(sender);
    }

    void onInfo(CCObject* sender) {
        if (m_level && m_level->m_levelID == kExplorersID) {
            auto* manager = GameLevelManager::get();
            auto* online = manager && manager->m_onlineLevels
                ? typeinfo_cast<GJGameLevel*>(manager->m_onlineLevels->objectForKey(kExplorersID))
                : nullptr;
            if (online && !online->m_levelString.empty() && m_level != online) {
                this->updateDynamicPage(online);
                m_level = online;
            }
        }
        LevelPage::onInfo(sender);
    }
};

$on_mod(Loaded) {
    ensureResourcePaths();

    auto* manager = GameLevelManager::get();
    if (!manager) return;

    // The mod's persistent cache only protects the level string from ordinary
    // downloaded-level cleanup. It must NOT suppress the native online download:
    // GD needs its canonical online object for verified coins and saved progress.
    if (manager->m_onlineLevels) {
        if (auto* level = typeinfo_cast<GJGameLevel*>(
            manager->m_onlineLevels->objectForKey(kExplorersID)
        )) {
            cacheLevel(level);
            log::info("Canonical online Explorers object is already loaded.");
            return;
        }
    }

    manager->m_levelDownloadDelegate = &g_downloadDelegate;
    manager->downloadLevel(kExplorersID, false, 0);
    log::info("Requested online Explorers level {}.", kExplorersID);
}
