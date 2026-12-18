#include <Geode/Geode.hpp>
#include <algorithm>
#include <sstream>
#include <Geode/modify/BoomScrollLayer.hpp>
#include <Geode/modify/LevelTools.hpp>
#include <Geode/modify/LocalLevelManager.hpp>
#include <Geode/modify/LevelSelectLayer.hpp>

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

class ExplorersDownloadDelegate final : public LevelDownloadDelegate {
public:
    void levelDownloadFinished(GJGameLevel* level) override {
        if (level && level->m_levelID == kExplorersID) {
            cacheLevel(level);
            GameLevelManager::get()->m_levelDownloadDelegate = nullptr;
        }
    }

    void levelDownloadFailed(int response) override {
        log::warn("Explorers download failed (response {}).", response);
        GameLevelManager::get()->m_levelDownloadDelegate = nullptr;
    }
};

ExplorersDownloadDelegate g_downloadDelegate;

void ensureResourcePaths() {
    CCFileUtils::get()->addPriorityPath(Mod::get()->getConfigDir().string().c_str());
    CCFileUtils::get()->addPriorityPath(Mod::get()->getSaveDir().string().c_str());
}
} // namespace

class $modify(Explorers_LevelTools, LevelTools) {
    static GJGameLevel* getLevel(int id, bool noString) {
        if (id == kExplorersID) {
            // Prefer the real downloaded online-level object. Keeping this exact object
            // preserves GD's online save identity, coin-verification state, and Globed
            // compatibility instead of manufacturing a separate Main-level record.
            if (auto* manager = GameLevelManager::get(); manager && manager->m_onlineLevels) {
                if (auto* online = typeinfo_cast<GJGameLevel*>(
                    manager->m_onlineLevels->objectForKey(kExplorersID)
                )) {
                    if (online->m_levelString.empty()) {
                        auto cached = readCachedLevel();
                        if (!cached.empty()) online->m_levelString = cached;
                    }
                    log::debug("Using the canonical online Explorers object (level type preserved).");
                    return online;
                }
            }
        }

        auto* level = LevelTools::getLevel(id, noString);
        if (id != kExplorersID || !level) return level;

        level->m_levelID = kExplorersID;
        level->m_levelName = kExplorersName;
        level->m_creatorName = "MathisCreator";
        level->m_levelType = GJLevelType::Main;
        level->m_difficulty = GJDifficulty::Demon;
        level->m_demon = 1;
        level->m_stars = 10;
        level->m_coins = 3;
        level->m_levelLength = 5;
        return level;
    }
};

class $modify(Explorers_LocalLevelManager, LocalLevelManager) {
    gd::string getMainLevelString(int id) {
        if (id == kExplorersID) {
            auto cached = readCachedLevel();
            if (!cached.empty()) return cached;
        }
        return LocalLevelManager::getMainLevelString(id);
    }
};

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
                    auto* explorers = LevelTools::getLevel(kExplorersID, true);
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
                        log::info("Inserted Explorers at dynamic level index {}.", insertAt);
                    }
                    else {
                        log::error("LevelTools::getLevel returned null for Explorers.");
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
    void onPlay(CCObject* sender) {
        if (m_scrollLayer && m_scrollLayer->m_dynamicObjects &&
            m_scrollLayer->m_page >= 0 &&
            m_scrollLayer->m_page < static_cast<int>(m_scrollLayer->m_dynamicObjects->count())) {
            auto* level = typeinfo_cast<GJGameLevel*>(
                m_scrollLayer->m_dynamicObjects->objectAtIndex(m_scrollLayer->m_page)
            );
            if (level && level->m_levelID == kExplorersID) {
                if (level->m_levelString.empty()) {
                    auto cached = readCachedLevel();
                    if (!cached.empty()) level->m_levelString = cached;
                }
                if (level->m_levelString.empty()) {
                    FLAlertLayer::create(
                        "Explorers isn't loaded",
                        "The level data hasn't downloaded yet. Check your connection and try again.",
                        "OK"
                    )->show();
                    log::warn("Blocked launch: Explorers has no loaded or cached level data.");
                    return;
                }
            }
        }
        LevelSelectLayer::onPlay(sender);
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
