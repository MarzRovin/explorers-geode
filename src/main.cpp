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
CCLayer* g_downloadLayer = nullptr;
geode::ProgressBar* g_downloadProgress = nullptr;
CCLabelBMFont* g_downloadStatus = nullptr;

// Geometry Dash's slider-style progress bar, animated as an indeterminate
// activity bar because LevelDownloadDelegate does not expose byte percentages.
class ExplorersDownloadStatusLayer final : public CCLayer {
    geode::ProgressBar* m_progress = nullptr;
    float m_value = 12.f;
    bool m_forward = true;

    bool init() {
        if (!CCLayer::init()) return false;

        auto size = CCDirector::sharedDirector()->getWinSize();
        auto* label = CCLabelBMFont::create("Downloading Explorers...", "bigFont.fnt");
        if (label) {
            label->setScale(0.5f);
            label->setPosition({size.width / 2.f, size.height / 2.f + 8.f});
            this->addChild(label);
        }

        m_progress = geode::ProgressBar::create(geode::ProgressBarStyle::Slider);
        if (m_progress) {
            m_progress->setScale(1.25f);
            m_progress->setPosition({size.width / 2.f, size.height / 2.f - 18.f});
            m_progress->updateProgress(m_value);
            this->addChild(m_progress);
        }

        this->scheduleUpdate();
        return true;
    }

    void update(float dt) override {
        if (!m_progress) return;

        m_value += (m_forward ? 42.f : -42.f) * dt;
        if (m_value >= 88.f) {
            m_value = 88.f;
            m_forward = false;
        }
        else if (m_value <= 12.f) {
            m_value = 12.f;
            m_forward = true;
        }
        m_progress->updateProgress(m_value);
    }

public:
    static ExplorersDownloadStatusLayer* create() {
        auto* ret = new ExplorersDownloadStatusLayer();
        if (ret->init()) {
            ret->autorelease();
            return ret;
        }
        delete ret;
        return nullptr;
    }
};

void showDownloadStatus() {
    if (g_downloadLayer) return;
    auto* scene = CCDirector::sharedDirector()->getRunningScene();
    if (!scene) return;

    g_downloadLayer = ExplorersDownloadStatusLayer::create();
    if (g_downloadLayer) {
        scene->addChild(g_downloadLayer, 10000);
    }
}

void hideDownloadStatus() {
    if (g_downloadLayer) {
        g_downloadLayer->removeFromParentAndCleanup(true);
        g_downloadLayer = nullptr;
    }
}

bool registerDownloadedLevel(GJGameLevel* level) {
    if (!level || level->m_levelID != kExplorersID || level->m_levelString.empty()) {
        log::error("Cannot register Explorers: download callback returned no usable level data.");
        return false;
    }

    auto* manager = GameLevelManager::get();
    if (!manager) {
        log::error("Cannot register Explorers: GameLevelManager is unavailable.");
        return false;
    }

    if (!manager->m_onlineLevels) {
        log::error("Cannot register Explorers: online-level dictionary could not be created.");
        return false;
    }

    level->m_levelNotDownloaded = false;
    manager->m_onlineLevels->setObject(level, kExplorersID);
    cacheLevel(level);

    auto* registered = typeinfo_cast<GJGameLevel*>(
        manager->m_onlineLevels->objectForKey(kExplorersID)
    );
    const bool success = registered == level && !registered->m_levelString.empty();
    if (success) {
        log::info("Registered canonical Explorers object with GD ({} bytes of level data).",
            registered->m_levelString.size());
    }
    return success;
}

class ExplorersDownloadDelegate final : public LevelDownloadDelegate {
public:
    void levelDownloadFinished(GJGameLevel* level) override {
        if (level && level->m_levelID == kExplorersID) {
            const bool registered = registerDownloadedLevel(level);
            g_downloadInProgress = false;
            hideDownloadStatus();
            GameLevelManager::get()->m_levelDownloadDelegate = nullptr;
            if (registered) {
                log::info("Explorers download finished and the canonical level object is ready.");
                FLAlertLayer::create("Explorers ready", "Downloaded and registered with Geometry Dash.", "OK")->show();
            }
            else {
                FLAlertLayer::create("Download incomplete", "Geometry Dash returned data, but it could not be registered as a playable level. Please try again.", "OK")->show();
            }
        }
    }

    void levelDownloadFailed(int response) override {
        g_downloadInProgress = false;
        hideDownloadStatus();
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
            if (registerDownloadedLevel(existing)) {
                log::info("Manual download skipped: canonical Explorers object is already registered.");
            }
            return;
        }
    }

    if (g_downloadInProgress) {
        log::info("Explorers download request is already in progress.");
        return;
    }

    g_downloadInProgress = true;
    showDownloadStatus();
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
            if (online && !online->m_levelString.empty() && !online->m_levelNotDownloaded) {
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
            if (!online || online->m_levelString.empty() || online->m_levelNotDownloaded) {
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
            if (online && !online->m_levelString.empty() && !online->m_levelNotDownloaded && m_level != online) {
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
            if (registerDownloadedLevel(level)) {
                log::info("Canonical online Explorers object is already loaded.");
            }
            return;
        }
    }

    manager->m_levelDownloadDelegate = &g_downloadDelegate;
    manager->downloadLevel(kExplorersID, false, 0);
    log::info("Requested online Explorers level {}.", kExplorersID);
}
