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

std::vector<int> parseListingIDs(const std::string& value) {
    std::vector<int> ids;
    std::stringstream stream(value);
    std::string token;
    while (std::getline(stream, token, ',')) {
        auto colon = token.find(':');
        try {
            if (colon == std::string::npos) {
                if (!token.empty()) ids.push_back(std::stoi(token));
            }
            else {
                int first = std::stoi(token.substr(0, colon));
                int last = std::stoi(token.substr(colon + 1));
                int step = first <= last ? 1 : -1;
                for (int id = first; ; id += step) {
                    ids.push_back(id);
                    if (id == last) break;
                }
            }
        }
        catch (...) {
            log::warn("Ignoring invalid main-level list entry '{}'.", token);
        }
    }
    return ids;
}

std::string createListingIDs(const std::vector<int>& ids) {
    std::string result;
    for (size_t i = 0; i < ids.size(); ++i) {
        if (i) result += ",";
        result += std::to_string(ids[i]);
    }
    return result;
}

void ensureResourcePaths() {
    CCFileUtils::get()->addPriorityPath(Mod::get()->getConfigDir().string().c_str());
    CCFileUtils::get()->addPriorityPath(Mod::get()->getSaveDir().string().c_str());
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
            auto listPath = Mod::get()->getConfigDir() / "levels" / "_list.txt";
            (void)file::createDirectoryAll(listPath.parent_path());

            auto current = file::readString(listPath).unwrapOr("");
            auto ids = parseListingIDs(current);
            if (ids.empty()) {
                for (int i = 0; i < levels->count(); ++i) {
                    if (auto* level = typeinfo_cast<GJGameLevel*>(levels->objectAtIndex(i))) {
                        ids.push_back(level->m_levelID);
                    }
                }
            }
            if (std::find(ids.begin(), ids.end(), kExplorersID) == ids.end()) {
                ids.push_back(kExplorersID);
            }

            auto updated = createListingIDs(ids);
            if (updated != current) {
                if (auto err = file::writeString(listPath, updated).err()) {
                    log::error("Could not update main-level list: {}", err->message);
                }
            }

            levels->removeAllObjects();
            for (auto id : ids) {
                levels->addObject(GameLevelManager::get()->getMainLevel(id, 0));
            }
        }
        return BoomScrollLayer::create(pages, unknown1, unknown2, levels, delegate);
    }
};

$on_mod(Loaded) {
    ensureResourcePaths();

    auto* manager = GameLevelManager::get();
    if (!manager) return;

    if (!readCachedLevel().empty()) {
        log::info("Explorers cache found; skipping network download.");
        return;
    }

    if (manager->hasDownloadedLevel(kExplorersID)) {
        if (auto* level = typeinfo_cast<GJGameLevel*>(manager->m_onlineLevels->objectForKey(kExplorersID))) {
            cacheLevel(level);
            return;
        }
    }

    manager->m_levelDownloadDelegate = &g_downloadDelegate;
    manager->downloadLevel(kExplorersID, false, 0);
    log::info("Requested online Explorers level {}.", kExplorersID);
}
