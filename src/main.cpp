#include <Geode/Geode.hpp>
#include <algorithm>
#include <sstream>
#include <Geode/modify/BoomScrollLayer.hpp>
#include <Geode/modify/LevelTools.hpp>
#include <Geode/modify/LocalLevelManager.hpp>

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
            bool alreadyPresent = false;
            for (int i = 0; i < levels->count(); ++i) {
                auto* level = typeinfo_cast<GJGameLevel*>(levels->objectAtIndex(i));
                if (level && level->m_levelID == kExplorersID) {
                    alreadyPresent = true;
                    break;
                }
            }

            // Keep the stock list intact, but place Explorers between Dash and Tower.
            // Appending it shifts the level/page correspondence at the end of the list.
            if (!alreadyPresent) {
                if (auto* explorers = LevelTools::getLevel(kExplorersID, true)) {
                    explorers->m_levelID = kExplorersID;
                    explorers->m_levelName = kExplorersName;
                    explorers->m_creatorName = "MathisCreator";
                    explorers->m_levelType = GJLevelType::Main;
                    explorers->m_difficulty = GJDifficulty::Demon;
                    explorers->m_demon = 1;
                    explorers->m_stars = 10;
                    explorers->m_coins = 3;
                    explorers->m_levelLength = 5;

                    unsigned int insertAt = levels->count();
                    bool foundTower = false;
                    for (unsigned int i = 0; i < levels->count(); ++i) {
                        auto* existing = typeinfo_cast<GJGameLevel*>(levels->objectAtIndex(i));
                        if (existing && existing->m_levelID == -2) {
                            insertAt = i;
                            foundTower = true;
                            break;
                        }
                    }

                    if (foundTower) {
                        levels->insertObject(explorers, insertAt);
                        log::info("Inserted Explorers immediately before The Tower at index {}.", insertAt);
                    }
                    else {
                        log::warn("Could not locate The Tower entry; leaving the stock level order unchanged.");
                    }
                }
                else {
                    log::error("Could not create Explorers main-level entry.");
                }
            }
        }
        return BoomScrollLayer::create(pages, unknown1, unknown2, levels, delegate);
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
