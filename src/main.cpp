#include <Geode/Geode.hpp>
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
        log::debug("No cached Explorers level yet: {}", err->message);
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
        log::error("Could not persist Explorers level: {}", err->message);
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

void ensureExplorersListed() {
    auto configDir = Mod::get()->getConfigDir();
    auto levelsDir = configDir / "levels";
    (void)file::createDirectoryAll(levelsDir);

    auto listPath = levelsDir / "_list.txt";
    auto current = file::readString(listPath).unwrapOr("");
    auto idText = std::to_string(kExplorersID);
    if (current.find(idText) == std::string::npos) {
        if (!current.empty() && current.back() != ',') current += ',';
        current += idText;
        if (auto err = file::writeString(listPath, current).err()) {
            log::error("Could not write main-level list: {}", err->message);
        }
    }

    CCFileUtils::get()->addPriorityPath(configDir.string().c_str());
}
} // namespace

class $modify(Explorers_LevelTools, LevelTools) {
    static GJGameLevel* getLevel(int id, bool noString) {
        auto* level = LevelTools::getLevel(id, noString);
        if (id != kExplorersID || !level) return level;

        level->m_levelID = kExplorersID;
        level->m_levelName = kExplorersName;
        level->m_creatorName = "MathisCreator";
        level->m_levelType = GJLevelType::Main;
        level->m_difficulty = GJDifficulty::Demon;
        level->m_demon = 3;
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

$on_mod(Loaded) {
    ensureExplorersListed();

    auto* manager = GameLevelManager::get();
    if (!manager) return;

    if (!readCachedLevel().empty()) {
        log::info("Explorers cache found; skipping network download.");
        return;
    }

    if (manager->hasDownloadedLevel(kExplorersID)) {
        if (auto* level = static_cast<GJGameLevel*>(manager->m_onlineLevels->objectForKey(kExplorersID))) {
            cacheLevel(level);
            return;
        }
    }

    manager->m_levelDownloadDelegate = &g_downloadDelegate;
    manager->downloadLevel(kExplorersID, false, 0);
    log::info("Requested online Explorers level {}.", kExplorersID);
}
