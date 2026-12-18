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

bool g_downloadInProgress = false;

void ensureResourcePaths() {
    CCFileUtils::get()->addPriorityPath(Mod::get()->getConfigDir().string().c_str());
    CCFileUtils::get()->addPriorityPath(Mod::get()->getSaveDir().string().c_str());
}
} // namespace

class $modify(Explorers_LevelSelectLayer, LevelSelectLayer) {
    bool init(int p0) {
        if (!LevelSelectLayer::init(p0)) return false;

        // Insert only after vanilla has initialized the scroll layer and its
        // recycled pages. Replacing the array during BoomScrollLayer::create
        // can leave the page nodes and their source list out of sync.
        auto* scroll = m_scrollLayer;
        auto* levels = scroll ? scroll->m_dynamicObjects : nullptr;
        if (!scroll || !levels) return true;

        bool alreadyPresent = false;
        for (unsigned int i = 0; i < levels->count(); ++i) {
            auto* existing = typeinfo_cast<GJGameLevel*>(levels->objectAtIndex(i));
            if (existing && existing->m_levelID == kExplorersID) {
                alreadyPresent = true;
                break;
            }
        }

        if (!alreadyPresent) {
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

            if (foundAnchor) {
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

                    const unsigned int oldIndex =
                        static_cast<unsigned int>(scroll->getRelativePageForNum(scroll->m_page));
                    levels->insertObject(explorers, insertAt);

                    if (oldIndex >= insertAt) {
                        scroll->m_page += 1;
                        scroll->instantMoveToPage(scroll->m_page);
                    }

                    scroll->updateDots(0.f);

                    // BoomScrollLayer recycles its page nodes. Repaint the
                    // visible neighbourhood against the updated object list.
                    for (int pageIndex = scroll->m_page - 1;
                         pageIndex <= scroll->m_page + 1; ++pageIndex) {
                        auto* page = scroll->getPage(pageIndex);
                        const int objectIndex = scroll->getRelativePageForNum(pageIndex);
                        if (page && objectIndex >= 0 &&
                            static_cast<unsigned int>(objectIndex) < levels->count()) {
                            this->updatePageWithObject(page, levels->objectAtIndex(objectIndex));
                        }
                    }

                    log::info("Inserted Explorers into initialized main-level list at index {}.", insertAt);
                }
            }
            else {
                log::error("Could not find Tower (-2) or Dash (21); Explorers was not inserted.");
            }
        }

        return true;
    }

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
                // Hand off to Geometry Dash's own level-info screen. Its native
                // Play/Download flow owns the request, delegate, cache and save.
                log::info("Explorers is not downloaded; opening the native level-info page.");
                LevelPage::onInfo(sender);
                return;
            }

            if (m_level != online) {
                this->updateDynamicPage(online);
                m_level = online;
            }
        }
        LevelPage::onPlay(sender);
    }

    void onInfo(CCObject* sender) {
        // Let Geometry Dash build and manage its normal LevelInfoLayer for this
        // online ID, including its native download action.
        LevelPage::onInfo(sender);
    }
};

$on_mod(Loaded) {
    // No custom level-data persistence or download delegate: Geometry Dash's
    // native LevelInfoLayer handles the normal online-level download lifecycle.
    ensureResourcePaths();
}
