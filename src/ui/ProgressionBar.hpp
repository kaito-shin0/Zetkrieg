#pragma once

// Replaces GD's practice progress bar with the Zetkrieg progression bar
// (port of Blitzkrieg's replacePracticeBarWithProgression):
//   - run fill (completed runs / total runs)
//   - session fill (completed sessions of the current run)
//   - dividers between runs
//   - label "Run X/Y Sessions A/B"

#include <Geode/Geode.hpp>
#include <zetkrieg/core/Progression.hpp>

#include "../store/ZetStore.hpp"

namespace zetkrieg::ui {

inline void replacePracticeBar(cocos2d::CCNode* bar, cocos2d::CCNode* labelNode, cocos2d::CCNode* percentNode,
                               Profile* profile) {
    using namespace geode::prelude;
    if (!profile || !bar) return;
    if (!ZetStore::get()->replacePracticeBar()) return;

    auto const meta = core::computeMeta(profile->runs);
    if (meta.totalRuns <= 0) return;

    ccColor3B const runColor = Mod::get()->getSettingValue<ccColor3B>("bar-run-color");
    ccColor3B const sessionColor = Mod::get()->getSettingValue<ccColor3B>("bar-session-color");

    auto* label = typeinfo_cast<CCLabelBMFont*>(labelNode);
    auto* percent = typeinfo_cast<CCLabelBMFont*>(percentNode);
    if (label) label->setString("Zetkrieg progression");
    if (percent) {
        std::string text;
        if (meta.allCompleted) text = fmt::format("Run {}/{}", meta.totalRuns, meta.totalRuns);
        else text = fmt::format("Run {}/{} Sessions {}/{}", meta.currentRunNumber, meta.totalRuns, meta.currentRunCompleted,
                                meta.currentRunSessions);
        percent->setString(text.c_str());
        percent->setScale(percent->getScale() * .75f);
    }

    auto* fill = typeinfo_cast<CCSprite*>(bar->getChildByIndex(0));
    if (!fill) return;

    float const barWidth = bar->getContentWidth();
    float const barHeight = bar->getContentHeight();
    float const runsRatio = static_cast<float>(meta.completedRuns) / static_cast<float>(meta.totalRuns);
    float const runWidth = barWidth * runsRatio;

    fill->setContentWidth(runWidth);
    fill->setTextureRect({0.f, 0.f, runWidth, barHeight});
    fill->setColor(runColor);
    fill->setZOrder(1);

    float sessionsRatio = 0.f;
    if (!meta.allCompleted && meta.currentRunSessions > 0)
        sessionsRatio = static_cast<float>(meta.currentRunCompleted) / static_cast<float>(meta.currentRunSessions);
    float const sessionWidth = runWidth + barWidth / static_cast<float>(meta.totalRuns) * sessionsRatio;

    auto* sessionFill = CCSprite::create("GJ_progressBar_001.png");
    if (sessionFill) {
        sessionFill->setAnchorPoint({0.f, .5f});
        sessionFill->setPosition(fill->getPosition());
        sessionFill->setContentSize(fill->getContentSize());
        sessionFill->setScaleX(fill->getScaleX());
        sessionFill->setScaleY(fill->getScaleY());
        sessionFill->setTextureRect({0.f, 0.f, sessionWidth, barHeight});
        sessionFill->setColor(sessionColor);
        sessionFill->setZOrder(0);
        sessionFill->setID("session-fill"_spr);
        bar->addChild(sessionFill);
    }

    for (int i = 0; i < meta.totalRuns - 1; ++i) {
        auto* line = CCLayerColor::create({255, 255, 255, 102}, 2.f, barHeight);
        line->setScaleY(fill->getScaleY());
        line->setPositionX(barWidth / static_cast<float>(meta.totalRuns) * static_cast<float>(i + 1));
        line->setZOrder(2);
        bar->addChild(line);
    }
}

} // namespace zetkrieg::ui
