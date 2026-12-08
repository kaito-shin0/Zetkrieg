#include "ZetkriegPopup.hpp"

#include <Geode/binding/PauseLayer.hpp>
#include <Geode/binding/PlayLayer.hpp>
#include <Geode/ui/ColorPickPopup.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/ui/Notification.hpp>

#include <zetkrieg/ui/HudLayout.hpp>

#include <zetkrieg/core/Recap.hpp>

#include "../hooks/ZetGameplay.hpp"
#include "../net/DiscordRecap.hpp"
#include "../utils/LevelKey.hpp"
#include "DragLogoMenu.hpp"

using namespace geode::prelude;

namespace zetkrieg::ui {

namespace {

char const* tabName(int tab) {
    switch (tab) {
        case 0: return "Run";
        case 1: return "Sessions";
        case 2: return "Auto Jump";
        case 3: return "Discord";
        case 4: return "Display";
        default: return "Profile";
    }
}

// GD bitmap fonts only contain ASCII: never use unicode arrows in labels.
std::string rangeText(float from, float to) { return core::formatPercent(from) + " - " + core::formatPercent(to); }

std::string authorText() {
    std::string devs;
    for (auto const& d : Mod::get()->getDevelopers()) {
        if (!devs.empty()) devs += ", ";
        devs += d;
    }
    if (devs.empty()) devs = "KaitoShin0";
    return "By: " + devs;
}

} // namespace

ZetkriegPopup* ZetkriegPopup::create(GJGameLevel* level) {
    auto* ret = new ZetkriegPopup();
    if (ret->init(level)) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool ZetkriegPopup::init(GJGameLevel* level) {
    auto const win = CCDirector::sharedDirector()->getWinSize();
    m_frame = layout::computeFrame(win.width, win.height);
    if (!Popup::init(m_frame.width, m_frame.height)) return false;

    m_level = level;
    m_levelKey = LevelKey::forLevel(level);
    this->setID("zetkrieg-popup"_spr);
    // Title centered in its slot, clear of the tab bar.
    this->setTitle("Zetkrieg", "goldFont.fnt", .6f, m_frame.height - m_frame.title.midY());

    m_content = CCNode::create();
    m_content->setID("content"_spr);
    m_content->setContentSize(m_size);
    m_content->setPosition({0.f, 0.f});
    m_mainLayer->addChild(m_content, 1);

    m_tabMenu = CCMenu::create();
    m_tabMenu->setID("tab-menu"_spr);
    m_tabMenu->setContentSize(m_size);
    m_tabMenu->setPosition({0.f, 0.f});
    m_mainLayer->addChild(m_tabMenu, 2);

    m_status = CCLabelBMFont::create("", "chatFont.fnt");
    m_status->setID("status-label"_spr);
    m_mainLayer->addChild(m_status, 3);
    fitLabel(m_status, m_frame.status, .6f, Align::Center);

    if (!profile()) m_tab = Tab::Profile;
    buildTabs();
    rebuild();
    return true;
}

Profile* ZetkriegPopup::profile() { return ZetStore::get()->profileForKey(m_levelKey); }

// ---------------------------------------------------------------------------
// helpers
// ---------------------------------------------------------------------------
CCMenu* ZetkriegPopup::contentMenu() {
    auto* menu = CCMenu::create();
    menu->setContentSize(m_size);
    menu->setPosition({0.f, 0.f});
    m_content->addChild(menu, 2);
    return menu;
}

CCLabelBMFont* ZetkriegPopup::addLabel(std::string const& text, layout::Rect const& r, char const* font, float maxScale, Align align) {
    auto* label = makeLabel(text, font, r, maxScale, align);
    m_content->addChild(label, 1);
    return label;
}

CCMenuItemSpriteExtra* ZetkriegPopup::addButton(CCMenu* menu, std::string const& text, layout::Rect const& r, char const* texture,
                                                SEL_MenuHandler selector, int tag) {
    auto* btn = makeButton(text, r, texture, this, selector);
    btn->setTag(tag);
    menu->addChild(btn);
    return btn;
}

CCMenuItemToggler* ZetkriegPopup::addToggleRow(CCMenu* menu, layout::ToggleRow const& row, bool isOn, SEL_MenuHandler selector,
                                               std::string const& title, std::string const& description) {
    auto* toggler = makeToggle(row.toggle, isOn, this, selector);
    menu->addChild(toggler);
    addLabel(title, row.title, "bigFont.fnt", .45f, Align::Left);
    if (!description.empty() && row.description.h > 0.f) {
        addLabel(description, row.description, "chatFont.fnt", .6f, Align::Left)->setOpacity(200);
    }
    return toggler;
}

void ZetkriegPopup::addSessionBar(core::Run const& run, int currentIndex, layout::Rect const& r) {
    m_content->addChild(makePanel(r, {0, 0, 0}, 90), 1);
    if (run.sessions.empty()) return;
    float const segW = r.w / static_cast<float>(run.sessions.size());
    for (std::size_t i = 0; i < run.sessions.size(); ++i) {
        auto const& s = run.sessions[i];
        ccColor4B color = s.checked ? ccColor4B{255, 0, 82, 255} : ccColor4B{255, 200, 207, 60};
        if (!s.consider) color = {120, 120, 120, 110};
        float const w = std::max(1.f, segW - 2.f);
        auto* seg = CCLayerColor::create(color, w, r.h - 4.f);
        seg->setPosition({r.x + segW * static_cast<float>(i) + 1.f, r.y + 2.f});
        m_content->addChild(seg, 2);
        if (static_cast<int>(i) == currentIndex) {
            auto* marker = CCLayerColor::create({255, 255, 255, 255}, w, 2.f);
            marker->setPosition({r.x + segW * static_cast<float>(i) + 1.f, r.y});
            m_content->addChild(marker, 3);
        }
    }
}

void ZetkriegPopup::setStatus(std::string const& text, bool error) {
    if (!m_status) return;
    m_status->setString(text.c_str());
    m_status->setColor(error ? ccColor3B{255, 120, 120} : ccColor3B{170, 255, 170});
    fitLabel(m_status, m_frame.status, .6f, Align::Center);
}

bool ZetkriegPopup::isInsideSessionList(CCNode* node) const {
    if (!m_sessionScroll || !node || !node->getParent()) return true;
    auto const world = node->getParent()->convertToWorldSpace(node->getPosition());
    auto const local = m_sessionScroll->convertToNodeSpace(world);
    auto const size = m_sessionScroll->getContentSize();
    return local.x >= 0.f && local.y >= 0.f && local.x <= size.width && local.y <= size.height;
}

void ZetkriegPopup::afterCursorChange(std::string const& message) {
    if (ZetStore::get()->autoJumpEnabled()) gameplay::queueJumpToCurrentSession(nullptr);
    setStatus(message, false);
    rebuild();
}

// ---------------------------------------------------------------------------
// tabs
// ---------------------------------------------------------------------------
void ZetkriegPopup::buildTabs() {
    m_tabMenu->removeAllChildren();
    for (int i = 0; i < layout::TAB_COUNT; ++i) {
        bool const active = static_cast<int>(m_tab) == i;
        auto* btn = makeButton(tabName(i), m_frame.tabs[static_cast<std::size_t>(i)], active ? tex::ACCENT : tex::NEUTRAL, this,
                               menu_selector(ZetkriegPopup::onTab), .45f);
        btn->setTag(i);
        btn->setEnabled(!active);
        m_tabMenu->addChild(btn);
    }
}

void ZetkriegPopup::onTab(CCObject* sender) {
    keepAliveThisFrame(sender);
    m_tab = static_cast<Tab>(static_cast<CCNode*>(sender)->getTag());
    buildTabs();
    rebuild();
}

void ZetkriegPopup::rebuild() {
    m_content->removeAllChildren();
    m_webhookInput = nullptr;
    m_goalLabelInput = nullptr;
    m_sessionScroll = nullptr;
    switch (m_tab) {
        case Tab::Run: buildRunTab(); break;
        case Tab::Sessions: buildSessionsTab(); break;
        case Tab::AutoJump: buildAutoJumpTab(); break;
        case Tab::Discord: buildDiscordTab(); break;
        case Tab::Display: buildDisplayTab(); break;
        case Tab::Profile: buildProfileTab(); break;
    }
}

// ---------------------------------------------------------------------------
// Run tab
// ---------------------------------------------------------------------------
void ZetkriegPopup::buildRunTab() {
    auto* store = ZetStore::get();
    auto* p = profile();
    auto* menu = contentMenu();
    auto const& c = m_frame.content;

    if (!p) {
        auto const e = layout::emptyState(c);
        addLabel("No Zetkrieg profile for this level", e.message, "bigFont.fnt", .5f);
        addLabel("Create one in the Profile tab while the level is paused.", e.hint, "chatFont.fnt", .65f);
        addButton(menu, "Open Profile", e.button, tex::PRIMARY, menu_selector(ZetkriegPopup::onTab), static_cast<int>(Tab::Profile));
        return;
    }

    auto const meta = core::computeMeta(p->runs);
    auto const cursor = store->cursorOf(*p);
    auto const* run = store->currentRun(*p);
    auto const* session = store->currentSession(*p);
    if (!run || !session) {
        auto const e = layout::emptyState(c);
        addLabel("This profile has no sessions", e.message, "bigFont.fnt", .5f);
        addLabel("Regenerate it from the Profile tab.", e.hint, "chatFont.fnt", .65f);
        return;
    }

    auto const L = layout::runTab(c);
    addLabel(meta.allCompleted ? fmt::format("All {} runs completed!", meta.totalRuns) : fmt::format("Run {} / {}", run->number, meta.totalRuns),
             L.runTitle, "goldFont.fnt", .6f, Align::Left);
    addLabel(fmt::format("Session {} / {}", cursor.sessionIndex + 1, run->sessions.size()), L.sessionCounter, "goldFont.fnt", .5f,
             Align::Right);

    addLabel(rangeText(session->from, session->to), L.range, "bigFont.fnt", .6f, Align::Left);
    addLabel(session->checked ? "PASSED" : fmt::format("Best {}", core::formatPercent(core::sessionBestPercent(*session))), L.best,
             "bigFont.fnt", .45f, Align::Right)
        ->setColor(session->checked ? ccColor3B{120, 255, 120} : ccColor3B{255, 200, 80});

    addSessionBar(*run, cursor.sessionIndex, L.bar);

    auto const runTotals = core::runTotals(*run);
    auto const all = core::profileTotals(p->runs);
    std::string const autoJump = store->autoJumpEnabled()
                                     ? (store->direction() == core::Direction::Forward ? "Auto Jump: forward" : "Auto Jump: reverse")
                                     : "Auto Jump: off";
    addLabel(fmt::format("Completed {}/{}  |  Run attempts {}  |  Run time {}  |  {}", meta.currentRunCompleted, meta.currentRunSessions,
                         runTotals.attempts, core::formatDuration(runTotals.timePlayed), autoJump),
             L.stats1, "chatFont.fnt", .65f, Align::Left);
    addLabel(fmt::format("Session: {} att, {}  |  Total: {} att, {}  |  Best run: {}", session->attempts,
                         core::formatDuration(session->timePlayed), all.attempts, core::formatDuration(all.timePlayed),
                         core::formatBestRun(p->bestRun)),
             L.stats2, "chatFont.fnt", .65f, Align::Left)
        ->setOpacity(210);

    bool const inLevel = PlayLayer::get() != nullptr;
    addButton(menu, "< Prev", L.prev, tex::INFO, menu_selector(ZetkriegPopup::onPrevSession));
    addButton(menu, "Next >", L.next, tex::INFO, menu_selector(ZetkriegPopup::onNextSession));
    addButton(menu, inLevel ? "Jump Now" : "Jump (in level)", L.jump, inLevel ? tex::PRIMARY : tex::NEUTRAL,
              menu_selector(ZetkriegPopup::onJump));
    addButton(menu, "Restart Session", L.restartSession, tex::DANGER, menu_selector(ZetkriegPopup::onRestartSession));
    addButton(menu, "Restart Run", L.restartRun, tex::DANGER, menu_selector(ZetkriegPopup::onRestartRun));
}

void ZetkriegPopup::onPrevSession(CCObject* sender) {
    keepAliveThisFrame(sender);
    auto* p = profile();
    if (!p) return;
    if (!ZetStore::get()->stepCursor(*p, false)) {
        setStatus("Already at the first session of this order", true);
        return;
    }
    afterCursorChange("Session selected");
}

void ZetkriegPopup::onNextSession(CCObject* sender) {
    keepAliveThisFrame(sender);
    auto* p = profile();
    if (!p) return;
    if (!ZetStore::get()->stepCursor(*p, true)) {
        setStatus("Already at the last session of this order", true);
        return;
    }
    afterCursorChange("Session selected");
}

void ZetkriegPopup::onJump(CCObject* sender) {
    keepAliveThisFrame(sender);
    std::string error;
    if (!gameplay::canJumpNow(&error)) {
        setStatus(error, true);
        return;
    }
    // Close first: the jump resumes the game through the vanilla pause layer.
    Ref<ZetkriegPopup> keepAlive = this;
    this->onClose(nullptr);
    auto const result = gameplay::jumpNow(&error);
    if (result == gameplay::JumpResult::Failed) {
        Notification::create(error, NotificationIcon::Error)->show();
    } else if (result == gameplay::JumpResult::Queued) {
        Notification::create("Zetkrieg: jump queued for the next attempt", NotificationIcon::Info)->show();
    }
}

void ZetkriegPopup::onRestartSession(CCObject*) {
    if (!profile()) return;
    Ref<ZetkriegPopup> self = this;
    createQuickPopup("Restart Session", "Reset the progress and statistics of the <cy>current session</c>?", "Cancel", "Restart",
                     [self](FLAlertLayer*, bool btn2) {
                         if (!btn2) return;
                         if (auto* pp = self->profile()) ZetStore::get()->restartSession(*pp);
                         self->afterCursorChange("Session restarted");
                     });
}

void ZetkriegPopup::onRestartRun(CCObject*) {
    if (!profile()) return;
    Ref<ZetkriegPopup> self = this;
    createQuickPopup("Restart Run", "Reset the progress and statistics of <cy>every session</c> of the current run?", "Cancel", "Restart",
                     [self](FLAlertLayer*, bool btn2) {
                         if (!btn2) return;
                         if (auto* pp = self->profile()) ZetStore::get()->restartRun(*pp);
                         self->afterCursorChange("Run restarted");
                     });
}

// ---------------------------------------------------------------------------
// Sessions tab (scrollable list of the current run)
// ---------------------------------------------------------------------------
void ZetkriegPopup::buildSessionsTab() {
    auto* store = ZetStore::get();
    auto* p = profile();
    auto const& c = m_frame.content;
    if (!p) {
        auto const e = layout::emptyState(c);
        addLabel("No profile for this level", e.message, "bigFont.fnt", .5f);
        return;
    }
    auto const cursor = store->cursorOf(*p);
    auto const* run = store->currentRun(*p);
    if (!run) return;

    auto const L = layout::sessionsTab(c);
    addLabel(fmt::format("Run {}  -  {} sessions  -  Select or Mark manually", run->number, run->sessions.size()), L.header,
             "goldFont.fnt", .45f);

    auto* scroll = ScrollLayer::create(CCSize{L.list.w, L.list.h});
    scroll->setID("session-list"_spr);
    // Geode's ScrollLayer positions itself by its center (anchor .5/.5 with
    // ignoreAnchorPointForPosition(false)). Anchor it at its bottom-left corner
    // so the rectangle from the layout is exactly where the list appears.
    scroll->ignoreAnchorPointForPosition(false);
    scroll->setAnchorPoint({0.f, 0.f});
    scroll->setPosition({L.list.x, L.list.y});
    scroll->enableTouchClipping(true);
    m_content->addChild(scroll, 1);
    m_sessionScroll = scroll;

    std::size_t const n = run->sessions.size();
    float const cellH = L.cellHeight;
    float const gap = L.cellGap;
    float const listH = static_cast<float>(n) * cellH + (n > 0 ? static_cast<float>(n - 1) * gap : 0.f);
    float const totalH = std::max(L.list.h, listH);
    scroll->m_contentLayer->setContentSize({L.list.w, totalH});
    auto const cell = layout::sessionCell(L.list.w, cellH);

    for (std::size_t i = 0; i < n; ++i) {
        auto const& s = run->sessions[i];
        bool const isCurrent = static_cast<int>(i) == cursor.sessionIndex;
        float const y = totalH - static_cast<float>(i + 1) * cellH - static_cast<float>(i) * gap;

        auto* node = CCNode::create();
        node->setID(fmt::format("session-cell-{}", i));
        node->setContentSize({L.list.w, cellH});
        node->setPosition({0.f, y});

        ccColor3B const bgColor = isCurrent ? ccColor3B{255, 0, 82} : (s.consider ? ccColor3B{0, 0, 0} : ccColor3B{90, 90, 90});
        node->addChild(makePanel({0.f, 0.f, L.list.w, cellH}, bgColor, isCurrent ? 110 : 80));

        node->addChild(makeLabel(fmt::format("#{}", i + 1), "bigFont.fnt", cell.index, .45f, Align::Center));
        node->addChild(makeLabel(rangeText(s.from, s.to), "bigFont.fnt", cell.range, .45f, Align::Left));
        std::string const stats = s.checked
                                      ? fmt::format("{}  |  {} att  |  {}", s.completedManually ? "MANUAL" : "AUTO", s.attempts,
                                                    core::formatDuration(s.timePlayed))
                                      : fmt::format("Best {}  |  {} att  |  {}", core::formatPercent(core::sessionBestPercent(s)),
                                                    s.attempts, core::formatDuration(s.timePlayed));
        auto* statLabel = makeLabel(s.consider ? stats : "Disabled (skipped by progression)", "chatFont.fnt", cell.stats, .6f, Align::Left);
        statLabel->setColor(s.checked ? ccColor3B{120, 255, 120} : ccColor3B{255, 255, 255});
        node->addChild(statLabel);

        auto* menu = CCMenu::create();
        menu->setContentSize(node->getContentSize());
        menu->setPosition({0.f, 0.f});
        node->addChild(menu, 2);

        auto* selectBtn = makeButton(isCurrent ? "Current" : "Select", cell.select, isCurrent ? tex::NEUTRAL : tex::PRIMARY, this,
                                     menu_selector(ZetkriegPopup::onSelectSession), .45f);
        selectBtn->setTag(static_cast<int>(i));
        selectBtn->setEnabled(!isCurrent && s.consider);
        menu->addChild(selectBtn);

        std::string const completionText = s.checked ? (s.completedManually ? "Manual" : "Auto") : "Mark";
        auto* completionBtn = makeButton(completionText, cell.complete, s.checked ? tex::NEUTRAL : tex::ACCENT, this,
                                         menu_selector(ZetkriegPopup::onCompleteSession), .35f);
        completionBtn->setTag(static_cast<int>(i));
        completionBtn->setEnabled(!s.checked);
        menu->addChild(completionBtn);

        auto* consider = makeToggle(cell.toggle, s.consider, this, menu_selector(ZetkriegPopup::onToggleConsider));
        consider->setTag(static_cast<int>(i));
        menu->addChild(consider);

        scroll->m_contentLayer->addChild(node);
    }

    // Show the current session without manual scrolling.
    float const offset = static_cast<float>(std::max(0, cursor.sessionIndex - 1)) * (cellH + gap);
    scroll->scrollToFromTop(offset);
}

void ZetkriegPopup::onSelectSession(CCObject* sender) {
    keepAliveThisFrame(sender);
    auto* p = profile();
    if (!p) return;
    if (!isInsideSessionList(static_cast<CCNode*>(sender))) return; // scrolled out of view
    auto const cursor = ZetStore::get()->cursorOf(*p);
    ZetStore::get()->setCursor(*p, core::Cursor{cursor.runIndex, static_cast<CCNode*>(sender)->getTag()});
    afterCursorChange("Session selected");
}

void ZetkriegPopup::onCompleteSession(CCObject* sender) {
    keepAliveThisFrame(sender);
    auto* p = profile();
    if (!p) return;
    auto* button = static_cast<CCNode*>(sender);
    if (!isInsideSessionList(button)) return;

    auto* store = ZetStore::get();
    auto const current = store->cursorOf(*p);
    core::Cursor const target{current.runIndex, button->getTag()};
    auto const completion = store->completeSession(*p, target, core::CompletionSource::Manual, std::time(nullptr));
    if (!completion.completedNow) {
        setStatus("Session is already completed", true);
        rebuild();
        return;
    }

    if (store->showNotifications()) {
        Notification::create(fmt::format("Session {} Completed!", target.sessionIndex + 1), NotificationIcon::Success, 2.5f)->show();
        if (completion.runCompleted && target.runIndex >= 0 && static_cast<std::size_t>(target.runIndex) < p->runs.size()) {
            Notification::create(fmt::format("Run {} completed!", p->runs[static_cast<std::size_t>(target.runIndex)].number),
                                 NotificationIcon::Success, 2.5f)
                ->show();
        }
    }
    if (completion.runCompleted) DiscordRecap::get()->onRunCompleted(*p, target.runIndex, target.sessionIndex);
    afterCursorChange("Session manually completed");
}

void ZetkriegPopup::onToggleConsider(CCObject* sender) {
    keepAliveThisFrame(sender);
    auto* p = profile();
    if (!p) return;
    auto* toggler = static_cast<CCMenuItemToggler*>(sender);
    if (!isInsideSessionList(toggler)) {
        rebuild(); // restore the visual state of the ignored tap
        return;
    }
    bool const newState = !toggler->isToggled();
    auto const cursor = ZetStore::get()->cursorOf(*p);
    ZetStore::get()->setSessionConsidered(*p, core::Cursor{cursor.runIndex, toggler->getTag()}, newState);
    afterCursorChange(newState ? "Session enabled" : "Session disabled (skipped by progression)");
}

// ---------------------------------------------------------------------------
// Auto Jump tab
// ---------------------------------------------------------------------------
void ZetkriegPopup::buildAutoJumpTab() {
    auto* store = ZetStore::get();
    auto* menu = contentMenu();
    auto const L = layout::autoJumpTab(m_frame.content);

    addToggleRow(menu, L.rows[0], store->autoJumpEnabled(), menu_selector(ZetkriegPopup::onToggleAutoJump), "Enable Auto Jump",
                 "Use the start position of the current session for the next attempt.");
    addToggleRow(menu, L.rows[1], store->direction() == core::Direction::Reverse, menu_selector(ZetkriegPopup::onToggleDirection),
                 "Reverse order (newest to oldest)", "Off: forward order, from the first session to the last.");
    addToggleRow(menu, L.rows[2], store->autoProgression(), menu_selector(ZetkriegPopup::onToggleProgression), "Automatic progression",
                 "Move on to the next session after the current one is passed.");

    auto const top = layout::Rect{L.footnote.x, L.footnote.midY(), L.footnote.w, L.footnote.h * .5f};
    auto const bottom = layout::Rect{L.footnote.x, L.footnote.y, L.footnote.w, L.footnote.h * .5f};
    addLabel("Jumps are applied on the next reset, a running attempt is never interrupted.", top, "chatFont.fnt", .55f)->setOpacity(170);
    addLabel("The level music restarts at the new start position like a normal restart.", bottom, "chatFont.fnt", .55f)->setOpacity(170);
}

void ZetkriegPopup::onToggleAutoJump(CCObject* sender) {
    bool const on = !static_cast<CCMenuItemToggler*>(sender)->isToggled();
    ZetStore::get()->setAutoJumpEnabled(on);
    if (on) gameplay::queueJumpToCurrentSession(nullptr);
    setStatus(on ? "Auto Jump enabled" : "Auto Jump disabled", false);
}

void ZetkriegPopup::onToggleDirection(CCObject* sender) {
    bool const reverse = !static_cast<CCMenuItemToggler*>(sender)->isToggled();
    ZetStore::get()->setDirection(reverse ? core::Direction::Reverse : core::Direction::Forward);
    if (ZetStore::get()->autoJumpEnabled()) gameplay::queueJumpToCurrentSession(nullptr);
    setStatus(reverse ? "Navigation: newest to oldest" : "Navigation: oldest to newest", false);
}

void ZetkriegPopup::onToggleProgression(CCObject* sender) {
    bool const on = !static_cast<CCMenuItemToggler*>(sender)->isToggled();
    ZetStore::get()->setAutoProgression(on);
    setStatus(on ? "Automatic progression enabled" : "Automatic progression disabled", false);
}

// ---------------------------------------------------------------------------
// Discord tab
// ---------------------------------------------------------------------------
void ZetkriegPopup::buildDiscordTab() {
    auto* store = ZetStore::get();
    auto* menu = contentMenu();
    auto const L = layout::discordTab(m_frame.content);

    addToggleRow(menu, L.enable, store->discordEnabled(), menu_selector(ZetkriegPopup::onToggleDiscord), "Enable Discord integration", "");
    addToggleRow(menu, L.autoRecap, store->discordAutoRecap(), menu_selector(ZetkriegPopup::onToggleAutoRecap), "Automatically send recap",
                 "Send once when the progression tracker marks a run complete; session passes do not send.");
    addLabel("Webhook URL (stored locally, never written to logs)", L.webhookLabel, "chatFont.fnt", .6f, Align::Left)->setOpacity(210);

    m_webhookInput = TextInput::create(L.input.w, "https://discord.com/api/webhooks/...", "chatFont.fnt");
    m_webhookInput->setCommonFilter(CommonFilter::Any);
    m_webhookInput->setMaxCharCount(400);
    m_webhookInput->setString(store->discordWebhook());
    m_webhookInput->setPosition({L.input.midX(), L.input.midY()});
    Ref<ZetkriegPopup> self = this;
    m_webhookInput->setCallback([self](std::string const& value) {
        ZetStore::get()->setDiscordWebhook(value);
        auto const trimmed = utils::string::trim(value);
        if (trimmed.empty()) self->setStatus("Webhook cleared", false);
        else if (!core::isValidDiscordWebhookUrl(trimmed)) self->setStatus("This does not look like a Discord webhook URL", true);
        else self->setStatus("Webhook saved", false);
    });
    m_content->addChild(m_webhookInput, 2);

    addButton(menu, "Paste", L.paste, tex::INFO, menu_selector(ZetkriegPopup::onPasteWebhook));
    addButton(menu, "Send Recap Now", L.send, tex::ACCENT, menu_selector(ZetkriegPopup::onSendRecap));
    addButton(menu, "Test Webhook", L.test, tex::PRIMARY, menu_selector(ZetkriegPopup::onTestWebhook));
}

void ZetkriegPopup::onToggleDiscord(CCObject* sender) {
    bool const on = !static_cast<CCMenuItemToggler*>(sender)->isToggled();
    ZetStore::get()->setDiscordEnabled(on);
    setStatus(on ? "Discord integration enabled" : "Discord integration disabled", false);
}

void ZetkriegPopup::onToggleAutoRecap(CCObject* sender) {
    bool const on = !static_cast<CCMenuItemToggler*>(sender)->isToggled();
    ZetStore::get()->setDiscordAutoRecap(on);
    setStatus(on ? "Automatic recaps enabled" : "Automatic recaps disabled", false);
}

void ZetkriegPopup::onPasteWebhook(CCObject*) {
    // Typing a 120 character URL on a phone keyboard is painful: paste it.
    auto const text = utils::string::trim(utils::clipboard::read());
    if (text.empty()) {
        setStatus("The clipboard is empty", true);
        return;
    }
    if (m_webhookInput) m_webhookInput->setString(text, true); // runs the validation callback
}

void ZetkriegPopup::onSendRecap(CCObject*) {
    auto* p = profile();
    if (!p) {
        setStatus("No profile for this level", true);
        return;
    }
    setStatus("Sending recap...", false);
    Ref<ZetkriegPopup> self = this;
    DiscordRecap::get()->sendRecap(*p, "manual", [self](bool ok, std::string msg) {
        if (self->getParent()) self->setStatus(msg, !ok);
        Notification::create(msg, ok ? NotificationIcon::Success : NotificationIcon::Error)->show();
    });
}

void ZetkriegPopup::onTestWebhook(CCObject*) {
    setStatus("Sending test message...", false);
    Ref<ZetkriegPopup> self = this;
    DiscordRecap::get()->sendTest([self](bool ok, std::string msg) {
        if (self->getParent()) self->setStatus(ok ? "Test message delivered" : msg, !ok);
        Notification::create(ok ? "Webhook works!" : msg, ok ? NotificationIcon::Success : NotificationIcon::Error)->show();
    });
}

// ---------------------------------------------------------------------------
// Display tab (in-game HUD, progress bar markers, pause button)
// ---------------------------------------------------------------------------
void ZetkriegPopup::buildDisplayTab() {
    auto* store = ZetStore::get();
    auto* menu = contentMenu();
    auto const L = layout::displayTab(m_frame.content);

    addToggleRow(menu, L.hud, store->showHud(), menu_selector(ZetkriegPopup::onToggleHud), "Session info in game", "");
    addButton(menu, "<", L.positionPrev, tex::INFO, menu_selector(ZetkriegPopup::onHudPositionPrev));
    addLabel(store->hudPositionName(), L.positionLabel, "bigFont.fnt", .4f);
    addButton(menu, ">", L.positionNext, tex::INFO, menu_selector(ZetkriegPopup::onHudPositionNext));

    addToggleRow(menu, L.markers, store->showIndicators(), menu_selector(ZetkriegPopup::onToggleIndicators),
                 "Active session goal marker", "");

    addLabel("Goal", L.goalLabelTitle, "bigFont.fnt", .45f, Align::Left);
    m_goalLabelInput = TextInput::create(L.goalLabelInput.w, "Goal!", "chatFont.fnt");
    m_goalLabelInput->setCommonFilter(CommonFilter::Any);
    m_goalLabelInput->setMaxCharCount(40);
    m_goalLabelInput->setString(store->goalLabel());
    m_goalLabelInput->setPosition({L.goalLabelInput.midX(), L.goalLabelInput.midY()});
    Ref<ZetkriegPopup> self = this;
    m_goalLabelInput->setCallback([self](std::string const& value) {
        ZetStore::get()->setGoalLabel(value);
        if (self->getParent()) self->setStatus(value.empty() ? "Goal label cleared" : "Goal label saved", false);
    });
    m_content->addChild(m_goalLabelInput, 2);
    addButton(menu, "Reset", L.resetGoalLabel, tex::NEUTRAL, menu_selector(ZetkriegPopup::onResetGoalLabel));

    addToggleRow(menu, L.logo, store->showPauseButton(), menu_selector(ZetkriegPopup::onToggleLogo), "Pause button (drag to move)", "");
    addButton(menu, "Reset Position", L.resetLogo, tex::NEUTRAL, menu_selector(ZetkriegPopup::onResetLogo));

    addButton(menu, "Info Color", L.hudColor, tex::PRIMARY, menu_selector(ZetkriegPopup::onHudColor));
    addButton(menu, "Marker Color", L.markerColor, tex::PRIMARY, menu_selector(ZetkriegPopup::onIndicatorColor));
    addButton(menu, "All Settings", L.settings, tex::INFO, menu_selector(ZetkriegPopup::onOpenSettings));
}

void ZetkriegPopup::onToggleHud(CCObject* sender) {
    bool const on = !static_cast<CCMenuItemToggler*>(sender)->isToggled();
    ZetStore::get()->setShowHud(on);
    gameplay::applyDisplaySettings();
    setStatus(on ? "Session info shown during gameplay" : "Session info hidden", false);
}

void ZetkriegPopup::cycleHudPosition(int delta) {
    auto const next = layout::nextHudPosition(layout::hudPositionFromName(ZetStore::get()->hudPositionName()), delta);
    ZetStore::get()->setHudPositionName(layout::hudPositionName(next));
    gameplay::applyDisplaySettings();
    setStatus(fmt::format("Session info position: {}", layout::hudPositionName(next)), false);
    rebuild();
}

void ZetkriegPopup::onHudPositionPrev(CCObject* sender) {
    keepAliveThisFrame(sender);
    cycleHudPosition(-1);
}

void ZetkriegPopup::onHudPositionNext(CCObject* sender) {
    keepAliveThisFrame(sender);
    cycleHudPosition(1);
}

void ZetkriegPopup::onToggleIndicators(CCObject* sender) {
    bool const on = !static_cast<CCMenuItemToggler*>(sender)->isToggled();
    ZetStore::get()->setShowIndicators(on);
    gameplay::applyDisplaySettings();
    setStatus(on ? "Active session goal marker shown" : "Session goal marker hidden", false);
}

void ZetkriegPopup::onResetGoalLabel(CCObject* sender) {
    keepAliveThisFrame(sender);
    auto* store = ZetStore::get();
    store->resetGoalLabel();
    if (m_goalLabelInput) m_goalLabelInput->setString(store->goalLabel());
    gameplay::applyDisplaySettings();
    setStatus("Goal label reset to Goal!", false);
}

void ZetkriegPopup::onToggleLogo(CCObject* sender) {
    bool const on = !static_cast<CCMenuItemToggler*>(sender)->isToggled();
    ZetStore::get()->setShowPauseButton(on);
    // Apply to the pause menu behind this popup right away.
    if (auto* scene = CCScene::get()) {
        if (auto* pause = scene->getChildByType<PauseLayer>(0)) {
            if (auto* logo = pause->getChildByID("zetkrieg-logo-menu"_spr)) logo->setVisible(on);
        }
    }
    setStatus(on ? "Pause menu button shown" : "Pause menu button hidden (open Zetkrieg from the level complete screen)", !on);
}

void ZetkriegPopup::onResetLogo(CCObject*) {
    bool applied = false;
    if (auto* scene = CCScene::get()) {
        if (auto* pause = scene->getChildByType<PauseLayer>(0)) {
            if (auto* logo = typeinfo_cast<DragLogoMenu*>(pause->getChildByID("zetkrieg-logo-menu"_spr))) {
                logo->resetPosition();
                applied = true;
            }
        }
    }
    if (!applied) ZetStore::get()->resetLogoPosition();
    setStatus("Pause menu button moved back to its default spot", false);
}

void ZetkriegPopup::onHudColor(CCObject*) {
    auto* picker = ColorPickPopup::create(ZetStore::get()->hudColor());
    picker->setCallback([](ccColor4B const& c) {
        ZetStore::get()->setHudColor({c.r, c.g, c.b});
        gameplay::applyDisplaySettings();
    });
    picker->show();
}

void ZetkriegPopup::onIndicatorColor(CCObject*) {
    auto* picker = ColorPickPopup::create(ZetStore::get()->indicatorColor());
    picker->setCallback([](ccColor4B const& c) {
        ZetStore::get()->setIndicatorColor({c.r, c.g, c.b});
        gameplay::applyDisplaySettings();
    });
    picker->show();
}

void ZetkriegPopup::onOpenSettings(CCObject*) { openSettingsPopup(Mod::get()); }

// ---------------------------------------------------------------------------
// Profile tab
// ---------------------------------------------------------------------------
void ZetkriegPopup::buildProfileTab() {
    auto* p = profile();
    auto* menu = contentMenu();
    auto const L = layout::profileTab(m_frame.content, p != nullptr);
    bool const inLevel = PlayLayer::get() != nullptr;

    addLabel(LevelKey::displayName(m_level), L.name, "goldFont.fnt", .55f);

    if (p) {
        auto const meta = core::computeMeta(p->runs);
        auto const totals = core::profileTotals(p->runs);
        int const startPositions = std::max(0, static_cast<int>(p->startPositions.size()) - 2);
        addLabel(fmt::format("{} start positions  |  {} runs  |  {} completed", startPositions, meta.totalRuns, meta.completedRuns), L.info1,
                 "chatFont.fnt", .65f);
        addLabel(fmt::format("Total attempts {}  |  Total playtime {}  |  Overall best run: {}", totals.attempts,
                             core::formatDuration(totals.timePlayed), core::formatBestRun(p->bestRun)),
                 L.info2, "chatFont.fnt", .65f);
        addLabel(p->timeBased ? "Percentages: time based (levels saved in 2.2)" : "Percentages: position based (2.1 levels)", L.info3,
                 "chatFont.fnt", .6f)
            ->setOpacity(170);
    } else {
        addLabel("No profile yet.", L.info1, "bigFont.fnt", .4f);
        addLabel("Zetkrieg generates the runs from the start positions of this level.", L.info2, "chatFont.fnt", .65f);
    }

    if (inLevel) {
        auto const detected = gameplay::startPositionsOfCurrentLevel();
        addLabel(fmt::format("{} start position(s) detected in the current level", detected.size()), L.detection, "chatFont.fnt", .65f)
            ->setColor({170, 255, 170});
    } else {
        addLabel("Open this menu from the pause menu to detect start positions.", L.detection, "chatFont.fnt", .65f)
            ->setColor({255, 200, 80});
    }

    addButton(menu, p ? "Regenerate" : "Create Profile", L.primary, inLevel ? tex::PRIMARY : tex::NEUTRAL,
              menu_selector(ZetkriegPopup::onCreateProfile));
    if (L.hasSecondary) addButton(menu, "Delete Profile", L.secondary, tex::DANGER, menu_selector(ZetkriegPopup::onDeleteProfile));
    addButton(menu, "How it works", L.help, tex::INFO, menu_selector(ZetkriegPopup::onInfo));

    addLabel(fmt::format("Zetkrieg {}  -  {}", Mod::get()->getVersion().toVString(), authorText()), L.author, "chatFont.fnt", .6f)
        ->setOpacity(180);
}

void ZetkriegPopup::onCreateProfile(CCObject* sender) {
    keepAliveThisFrame(sender);
    if (!PlayLayer::get()) {
        setStatus("Start positions can only be detected inside the level (pause menu)", true);
        return;
    }
    auto const detected = gameplay::startPositionsOfCurrentLevel();
    std::vector<float> sps;
    sps.reserve(detected.size());
    for (auto const& info : detected) sps.push_back(info.percent);

    Ref<ZetkriegPopup> self = this;
    auto doCreate = [self, sps]() {
        auto& created = ZetStore::get()->createProfile(self->m_levelKey, LevelKey::displayName(self->m_level), sps,
                                                        gameplay::currentLevelUsesTimeBasedPercent());
        if (ZetStore::get()->autoJumpEnabled()) gameplay::queueJumpToCurrentSession(nullptr);
        self->m_tab = Tab::Run;
        self->buildTabs();
        self->rebuild();
        self->setStatus(fmt::format("Profile created: {} runs", created.runs.size()), false);
    };

    if (detected.empty()) {
        createQuickPopup("No start positions",
                         "This level has <cy>no start positions</c>. The profile would contain a single 0% - 100% session.\nCreate it anyway?",
                         "Cancel", "Create", [doCreate](FLAlertLayer*, bool btn2) {
                             if (btn2) doCreate();
                         });
        return;
    }
    if (profile()) {
        createQuickPopup("Regenerate Profile",
                         "This <cr>deletes all progress</c> of this level and generates new runs from the current start positions.\nContinue?",
                         "Cancel", "Regenerate", [doCreate](FLAlertLayer*, bool btn2) {
                             if (btn2) doCreate();
                         });
        return;
    }
    doCreate();
}

void ZetkriegPopup::onDeleteProfile(CCObject* sender) {
    keepAliveThisFrame(sender);
    Ref<ZetkriegPopup> self = this;
    createQuickPopup("Delete Profile", "Delete the Zetkrieg profile of this level including <cr>all statistics</c>?", "Cancel", "Delete",
                     [self](FLAlertLayer*, bool btn2) {
                         if (!btn2) return;
                         ZetStore::get()->removeProfile(self->m_levelKey);
                         self->buildTabs();
                         self->rebuild();
                         self->setStatus("Profile deleted", false);
                     });
}

void ZetkriegPopup::onInfo(CCObject*) {
    FLAlertLayer::create(
        "Zetkrieg",
        fmt::format("<cy>Run k</c> contains every window of <cy>k consecutive start-position segments</c>.\n"
                    "Each attempt counts for exactly one session of the first open run; pass every session to close the run.\n"
                    "<cg>Auto Jump</c> keeps the start position on the current session, <cg>Discord</c> posts recaps.\n\n"
                    "Zetkrieg {}  -  <cp>{}</c>",
                    Mod::get()->getVersion().toVString(), authorText()),
        "OK")
        ->show();
}

} // namespace zetkrieg::ui
