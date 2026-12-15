#include "screens/WorkspaceScreen.h"

#include "app/Version.h"

#include "platform/Platform.h"
#include "scan/ScanSession.h"
#include "scan/AppSession.h"
#include "screens/AppsPage.h"
#include "screens/BackgroundPage.h"
#include "screens/CleanupPage.h"
#include "report/Exporter.h"
#include "screens/NukePage.h"
#include "screens/SwapPage.h"
#include "screens/ReportsPage.h"
#include "screens/BackupPage.h"
#include "transfer/Puller.h"
#include "screens/FilesPage.h"
#include "screens/OverviewPage.h"
#include "ui/Icons.h"
#include "util/JobSystem.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"
#include "util/Strings.h"

#include <imgui.h>
#include <imgui_internal.h>

#include <cmath>
#include <format>

namespace ps {

using namespace ps::theme;

namespace {

constexpr const char* kContentWindow = "###Content";

struct NavItem {
    Page page;
    const char* icon;
    const char* label;      // full name (tooltip)
    const char* shortLabel; // fits under the icon on the rail
    const char* blurb;      // one-line page subtitle
};

constexpr NavItem kNav[] = {
    { Page::Overview, ICON_GAUGE, "Overview", "Overview", "" },
    { Page::Files, ICON_FILES, "Files", "Files", "Browse everything on the phone, mark what to keep." },
    { Page::Cleanup, ICON_BROOM, "Cleanup", "Cleanup", "Duplicates, junk and big files you can safely drop." },
    { Page::Apps, ICON_CUBES, "Apps", "Apps", "What is installed, what it can access, what to remove." },
    { Page::Background, ICON_POWER, "Background & Startup", "Startup", "Apps that start at boot or keep running in the background." },
    { Page::SaveQueue, ICON_DOWNLOAD, "Backup", "Backup", "Save to the PC, verified before anything is deleted." },
    { Page::Nuke, ICON_FIRE, "Nuke", "Nuke", "Free the phone in one go. Only verified saves are deleted." },
    { Page::Reports, ICON_FILE_EXPORT, "Reports", "Reports", "Export lists and reports to share with an AI assistant." },
    { Page::Swap, ICON_ROTATE, "Swap", "Swap", "Flip through photos, videos, music, documents and apps: left keeps it on the phone, right moves it to the PC." },
};

// Stand-in for screens that arrive in later milestones.
class PlaceholderPage final : public IScreen {
public:
    PlaceholderPage(const char* icon, const char* title, const char* when)
        : m_icon(icon), m_title(title), m_when(when) {}
    void Draw(AppContext&) override { ui::EmptyState(m_icon, m_title, m_when); }

private:
    const char* m_icon;
    const char* m_title;
    const char* m_when;
};

} // namespace

WorkspaceScreen::WorkspaceScreen()
{
    auto set = [&](Page p, const char* icon, const char* title, const char* when) {
        m_pages[static_cast<size_t>(p)] = std::make_unique<PlaceholderPage>(icon, title, when);
    };
    m_pages[static_cast<size_t>(Page::Overview)] = std::make_unique<OverviewPage>();
    m_pages[static_cast<size_t>(Page::Files)] = std::make_unique<FilesPage>();
    m_pages[static_cast<size_t>(Page::Cleanup)] = std::make_unique<CleanupPage>();
    m_pages[static_cast<size_t>(Page::Apps)] = std::make_unique<AppsPage>();
    m_pages[static_cast<size_t>(Page::Background)] = std::make_unique<BackgroundPage>();
    m_pages[static_cast<size_t>(Page::SaveQueue)] = std::make_unique<BackupPage>();
    m_pages[static_cast<size_t>(Page::Nuke)] = std::make_unique<NukePage>();
    m_pages[static_cast<size_t>(Page::Reports)] = std::make_unique<ReportsPage>();
    m_pages[static_cast<size_t>(Page::Swap)] = std::make_unique<SwapPage>();
}

WorkspaceScreen::~WorkspaceScreen() = default;

void WorkspaceScreen::Draw(AppContext& ctx)
{
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_L))
        ctx.showLog = !ctx.showLog;

    // Keep the latest device info while connected; keep the stale copy otherwise.
    if (const DeviceInfo* info = ctx.devices.FindInfo(ctx.activeSerial))
        ctx.activeInfo = *info;

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(vp->WorkPos);
    ImGui::SetNextWindowSize(vp->WorkSize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
    ImGui::Begin("##Workspace", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings
            | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoDocking);
    ImGui::PopStyleVar(4);
    // App chrome (top bar, sidebar, status bar) is edge-to-edge: no rounded child corners.
    ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 0.0f);

    // Full-height icon rail on the left; everything else stacks in the right column.
    DrawSidebar(ctx, ImGui::GetContentRegionAvail().y);
    ImGui::SameLine(0, 0);
    ImGui::BeginGroup();
    DrawTopBar(ctx);
    if (!ctx.ActiveConnected())
        DrawDisconnectBanner(ctx);
    if (ctx.scan.Running())
        DrawScanStrip(ctx);

    const float midH = ImGui::GetContentRegionAvail().y - S(StatusBarHeight);
    const bool showActivity = vp->WorkSize.x >= S(ActivityHideBelow);
    const float actW = showActivity ? S(ActivityWidth) : 0.0f;
    DrawDockArea(ctx, ImGui::GetContentRegionAvail().x - actW, midH);
    if (showActivity) {
        ImGui::SameLine(0, 0);
        DrawActivity(ctx, midH);
    }
    DrawStatusBar(ctx);
    ImGui::EndGroup();

    ImGui::PopStyleVar(2);
    ImGui::End();

    // Docked windows are submitted outside the host window.
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(S(20), S(16)));
    ImGui::Begin(kContentWindow, nullptr, ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove);
    ImGui::PopStyleVar();
    DrawPage(ctx);
    ImGui::End();

    if (ctx.showLog)
        m_log.Draw(ctx);
}

void WorkspaceScreen::DrawTopBar(AppContext& ctx)
{
    const float h = S(TopBarHeight);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Background);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(S(10), 0));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(S(10), S(8)));
    ImGui::BeginChild("##topbar", ImVec2(0, h), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);

    const float midY = h * 0.5f;
    auto centerFrame = [&] { ImGui::SetCursorPosY(midY - ImGui::GetFrameHeight() * 0.5f); };
    // Everything after the first button shares its line, and ImGui already adds
    // the frame-padding baseline offset to text there, so text aligns like a frame.
    auto centerText = centerFrame;
    auto divider = [&] {
        ImGui::SameLine(0, S(12));
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float wy = ImGui::GetWindowPos().y;
        ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x, wy + h * 0.28f), ImVec2(p.x, wy + h * 0.72f), U32(Border));
        ImGui::Dummy(ImVec2(1, 1));
        ImGui::SameLine(0, S(12));
    };

    centerFrame();
    if (ui::GhostButton(ICON_ARROW_LEFT "  Devices"))
        ctx.Navigate(Route::Home);
    divider();

    const DeviceInfo& d = ctx.activeInfo;
    centerText();
    ui::ColoredText(ctx.ActiveConnected() ? Accent : TextDim, ICON_PHONE);
    ImGui::SameLine(0, S(8));
    centerText();
    {
        Font f(GetFonts().uiStrong, FontBase);
        ImGui::TextUnformatted(d.displayName.c_str());
    }
    ImGui::SameLine(0, S(6));
    centerText();
    ui::DimText(std::format("\xC2\xB7  Android {}", d.android));
    ImGui::SameLine(0, S(8));
    centerText();
    ui::DimText(d.wireless ? ICON_WIFI : ICON_PLUG);
    ImGui::SetItemTooltip(d.wireless ? "Connected over Wi-Fi" : "Connected over USB");

    if (d.storage && d.storage->total) {
        divider();
        const double f = d.storage->UsedFraction();
        ImGui::SetCursorPosY(midY - S(4));
        ui::StorageBar(f, S(90), S(8));
        if (ImGui::IsItemHovered())
            ImGui::SetTooltip("%s used of %s, %s free", FormatBytes(d.storage->used).c_str(),
                FormatBytes(d.storage->total).c_str(), FormatBytes(d.storage->free).c_str());
        ImGui::SameLine(0, S(8));
        centerText();
        ui::ColoredText(f >= 0.75 ? ui::StorageColor(f) : Text, std::format("{:.0f}%", f * 100.0));
    }
    if (d.batteryLevel) {
        divider();
        centerText();
        ui::ColoredText(*d.batteryLevel <= 15 ? Danger : Text,
            std::format("{}{} {}%", d.charging ? ICON_BOLT " " : "", ICON_BATTERY_3Q, *d.batteryLevel));
    }

    // Right side: settings + log toggle.
    const char* logLabel = ICON_BARS "  Log";
    const float logW = ui::TextWidth(logLabel) + ImGui::GetStyle().FramePadding.x * 2;
    const float gearW = ui::TextWidth(ICON_GEAR) + ImGui::GetStyle().FramePadding.x * 2;
    const float wifiW = ui::TextWidth(ICON_WIFI) + ImGui::GetStyle().FramePadding.x * 2 + S(6);
    const char* exportLabel = ICON_FILE_EXPORT "  Export";
    const float exportW = ui::TextWidth(exportLabel) + ImGui::GetStyle().FramePadding.x * 2;
    ImGui::SameLine(ImGui::GetContentRegionMax().x - logW - gearW - wifiW - exportW - S(12));
    centerFrame();
    // Export menu (build spec M6).
    if (ui::GhostButton(exportLabel))
        ImGui::OpenPopup("##exportmenu");
    if (ImGui::BeginPopup("##exportmenu")) {
        if (ImGui::MenuItem(ICON_FILE_EXPORT "  Export report"))
            ctx.requestExport = Export_All;
        if (ImGui::MenuItem(ICON_FILE_LINES "  Export scan report only"))
            ctx.requestExport = Export_ScanReport;
        if (ImGui::MenuItem(ICON_COPY "  Copy app list to clipboard"))
            ctx.requestCopyAppList = true;
        ImGui::Separator();
        if (ImGui::MenuItem(ICON_FOLDER_OPEN "  Reports\xE2\x80\xA6"))
            ctx.page = Page::Reports;
        ImGui::EndPopup();
    }
    ImGui::SameLine(0, S(6));
    centerFrame();
    if (ui::GhostButton(ICON_WIFI "##wireless"))
        ctx.showWireless = true;
    ImGui::SetItemTooltip("Connect over Wi-Fi");
    ImGui::SameLine(0, S(6));
    centerFrame();
    if (ui::GhostButton(ICON_GEAR "##settings")) {
        ctx.showSettings = true;
        if (ctx.updateAvailable)
            ctx.settingsTab = 7; // Updates
    }
    if (ctx.updateAvailable)
        ui::UpdateDot(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    ImGui::SetItemTooltip(ctx.updateAvailable ? "Settings (update available)" : "Settings");
    ImGui::SameLine(0, S(6));
    centerFrame();
    if (ctx.showLog)
        ImGui::PushStyleColor(ImGuiCol_Button, AccentA(0.14f));
    if (ui::GhostButton(logLabel))
        ctx.showLog = !ctx.showLog;
    if (ctx.showLog)
        ImGui::PopStyleColor();
    ImGui::SetItemTooltip("Toggle log (Ctrl+L)");

    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

void WorkspaceScreen::DrawDisconnectBanner(AppContext&)
{
    const float h = S(34);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), U32(Warning, 0.14f));
    dl->AddLine(ImVec2(p.x, p.y + h - 1), ImVec2(p.x + w, p.y + h - 1), U32(Warning, 0.4f));
    const char* msg = ICON_LINK_SLASH "  Phone disconnected: jobs paused. Reconnect to continue.";
    const ImVec2 ts = ImGui::CalcTextSize(msg);
    dl->AddText(ImVec2(p.x + S(16), p.y + (h - ts.y) * 0.5f), U32(Warning), msg);
    ImGui::Dummy(ImVec2(w, h));
}

void WorkspaceScreen::DrawScanStrip(AppContext& ctx)
{
    // Thin progress line under the top bar: "Scanning… 18,402 files".
    const float h = S(24);
    const ImVec2 p = ImGui::GetCursorScreenPos();
    const float w = ImGui::GetContentRegionAvail().x;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), U32(Panel));

    // Indeterminate bar: a short accent segment sweeping across the bottom edge.
    const float t = static_cast<float>(std::fmod(ImGui::GetTime() * 0.6, 1.0));
    const float segW = w * 0.22f;
    const float x0 = p.x - segW + (w + segW) * t;
    dl->AddRectFilled(ImVec2(p.x, p.y + h - S(2)), ImVec2(p.x + w, p.y + h), U32(Border));
    dl->AddRectFilled(ImVec2(std::max(p.x, x0), p.y + h - S(2)), ImVec2(std::min(p.x + w, x0 + segW), p.y + h), U32(Accent));

    Font f(GetFonts().ui, FontSmall);
    const std::string text = std::format("Scanning\xE2\x80\xA6 {} files  \xC2\xB7  {}", ui::Count(ctx.scan.FilesFound()), ctx.scan.Phase());
    dl->AddText(ImVec2(p.x + S(16), p.y + (h - S(2) - ImGui::GetTextLineHeight()) * 0.5f), U32(TextDim), text.c_str());
    ImGui::Dummy(ImVec2(w, h));
}

void WorkspaceScreen::DrawSidebar(AppContext& ctx, float height)
{
    const float w = S(SidebarWidth);

    ImGui::PushStyleColor(ImGuiCol_ChildBg, Panel);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(S(8), S(14)));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, S(4)));
    ImGui::BeginChild("##sidebar", ImVec2(w, height), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);

    ImDrawList* dl = ImGui::GetWindowDrawList();

    // Right edge hairline separates the rail from the page.
    {
        const ImVec2 wp = ImGui::GetWindowPos();
        dl->AddLine(ImVec2(wp.x + w - 1, wp.y), ImVec2(wp.x + w - 1, wp.y + height), U32(Border));
    }

    // Brand mark: rounded teal tile with the app glyph.
    {
        const float tile = S(40);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float iw = ImGui::GetContentRegionAvail().x;
        const ImVec2 a(p.x + (iw - tile) * 0.5f, p.y);
        dl->AddRectFilled(a, ImVec2(a.x + tile, a.y + tile), U32(AccentDeep), S(12));
        Font f(GetFonts().uiStrong, FontBase + 3);
        const ImVec2 ts = ImGui::CalcTextSize(ICON_BROOM);
        dl->AddText(ImVec2(a.x + (tile - ts.x) * 0.5f, a.y + (tile - ts.y) * 0.5f), IM_COL32(255, 255, 255, 255), ICON_BROOM);
        ImGui::Dummy(ImVec2(iw, tile + S(18)));
    }

    const float itemH = S(60);
    for (const auto& item : kNav) {
        const bool active = ctx.page == item.page;
        const bool danger = item.page == Page::Nuke;

        ImGui::PushID(static_cast<int>(item.page));
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float iw = ImGui::GetContentRegionAvail().x;
        const bool clicked = ImGui::InvisibleButton("##nav", ImVec2(iw, itemH));
        const bool hovered = ImGui::IsItemHovered();
        if (hovered)
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        if (clicked)
            ctx.page = item.page;

        const ImVec4 tint = danger ? Danger : Accent;
        if (active)
            dl->AddRectFilled(p, ImVec2(p.x + iw, p.y + itemH), U32(tint, 0.14f), S(12));
        else if (hovered)
            dl->AddRectFilled(p, ImVec2(p.x + iw, p.y + itemH), U32(PanelHover, 0.8f), S(12));

        const ImVec4 col = danger ? Danger : active ? Accent : TextDim;
        {
            Font f(GetFonts().ui, FontBase + 3);
            const ImVec2 ts = ImGui::CalcTextSize(item.icon);
            dl->AddText(ImVec2(p.x + (iw - ts.x) * 0.5f, p.y + S(10)), U32(col), item.icon);
        }
        {
            Font f(active ? GetFonts().uiStrong : GetFonts().ui, FontSmall - 1);
            const ImVec2 ts = ImGui::CalcTextSize(item.shortLabel);
            dl->AddText(ImVec2(p.x + (iw - ts.x) * 0.5f, p.y + itemH - ts.y - S(8)), U32(col), item.shortLabel);
        }
        // Badge: high-risk apps on Apps (UI spec: "Apps 3⚠").
        if (item.page == Page::Apps) {
            if (const size_t high = ctx.apps.HighRiskCount(); high) {
                Font f(GetFonts().uiStrong, FontSmall - 2);
                const std::string badge = std::format("{}", high);
                const ImVec2 ts = ImGui::CalcTextSize(badge.c_str());
                const float r = std::max(ts.x, ts.y) * 0.5f + S(3);
                const ImVec2 c(p.x + iw - S(14), p.y + S(12));
                dl->AddCircleFilled(c, r, U32(Warning));
                dl->AddText(ImVec2(c.x - ts.x * 0.5f, c.y - ts.y * 0.5f), IM_COL32(255, 255, 255, 255), badge.c_str());
            }
        }
        if (hovered)
            ImGui::SetTooltip("%s", item.label);
        ImGui::PopID();
    }

    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

void WorkspaceScreen::DrawActivity(AppContext& ctx, float height)
{
    // Pull new log lines; keep user-facing ones only (adb command echoes stay in the Log panel).
    {
        std::vector<LogEntry> fresh;
        m_activityNext = Log::Get().Snapshot(m_activityNext, fresh);
        for (auto& e : fresh)
            if (e.level != LogLevel::AdbCmd)
                m_activity.push_back(std::move(e));
        constexpr size_t kKeep = 200;
        if (m_activity.size() > kKeep)
            m_activity.erase(m_activity.begin(), m_activity.end() - static_cast<std::ptrdiff_t>(kKeep));
    }

    const float w = S(ActivityWidth);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Panel);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(S(18), S(16)));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, S(6)));
    ImGui::BeginChild("##activity", ImVec2(w, height), ImGuiChildFlags_AlwaysUseWindowPadding);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    {
        const ImVec2 wp = ImGui::GetWindowPos();
        dl->AddLine(ImVec2(wp.x, wp.y), ImVec2(wp.x, wp.y + height), U32(Border));
    }

    {
        Font f(GetFonts().uiStrong, FontBase + 2);
        ImGui::TextUnformatted("Activity");
    }
    ImGui::Dummy(ImVec2(0, S(6)));

    const float lineX = ImGui::GetWindowPos().x + S(26);
    const float textX = S(46);
    const float r = S(5);

    // Timeline spine drawn first so dots sit on top.
    const ImVec2 start = ImGui::GetCursorScreenPos();
    const float spineTop = start.y + S(8);

    // "Now" marker.
    {
        Font f(GetFonts().uiStrong, FontSmall);
        const ImVec2 ts = ImGui::CalcTextSize("Now");
        const ImVec2 a(start.x, start.y);
        const ImVec2 b(a.x + ts.x + S(20), a.y + ts.y + S(6));
        dl->AddRectFilled(a, b, U32(AccentDeep), (b.y - a.y) * 0.5f);
        dl->AddText(ImVec2(a.x + S(10), a.y + S(3)), IM_COL32(255, 255, 255, 255), "Now");
        ImGui::Dummy(ImVec2(0, b.y - a.y + S(14)));
    }

    // Running jobs first (live), then log lines newest → oldest.
    const std::vector<JobPtr> jobs = ctx.jobs.Visible();
    float lastY = spineTop;
    auto emit = [&](const ImVec4& dot, const std::string& text, const std::string& when, bool live) {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float tw = w - textX - S(18);
        ImGui::SetCursorPosX(textX);
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + tw);
        ImGui::TextUnformatted(text.c_str());
        ImGui::PopTextWrapPos();
        ImGui::SetCursorPosX(textX);
        {
            Font f(GetFonts().ui, FontSmall - 1);
            ui::DimText(when);
        }
        const ImVec2 c(lineX, p.y + S(9));
        dl->AddLine(ImVec2(lineX, lastY), c, U32(Border), S(2));
        lastY = c.y;
        if (live) {
            dl->AddCircle(c, r + S(3), U32(dot, 0.35f), 0, S(2));
            dl->AddCircleFilled(c, r, U32(dot));
        } else {
            dl->AddCircleFilled(c, r, U32(dot));
        }
        ImGui::Dummy(ImVec2(0, S(10)));
    };

    for (const JobPtr& j : jobs) {
        const std::string detail = j->Detail();
        emit(Accent, detail.empty() ? j->Name() : j->Name() + "\n" + detail, "running", true);
    }

    size_t shown = 0;
    for (auto it = m_activity.rbegin(); it != m_activity.rend() && shown < 40; ++it, ++shown) {
        const ImVec4& dot = it->level == LogLevel::Error ? Danger : it->level == LogLevel::Warn ? Warning : Info;
        const std::time_t t = std::chrono::system_clock::to_time_t(it->time);
        std::tm tmv{};
        localtime_s(&tmv, &t);
        emit(dot, it->text, std::format("{:02}:{:02}", tmv.tm_hour, tmv.tm_min), false);
    }
    if (shown == 0 && jobs.empty()) {
        ui::DimText("Nothing yet. Scans, saves and cleanups will show up here.");
    }

    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

void WorkspaceScreen::BuildDockLayout(unsigned dockId, float width, float height)
{
    ImGui::DockBuilderRemoveNode(dockId);
    ImGui::DockBuilderAddNode(dockId, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockId, ImVec2(width, height));
    ImGuiID center = dockId;
    const ImGuiID bottom = ImGui::DockBuilderSplitNode(dockId, ImGuiDir_Down, 0.30f, nullptr, &center);
    ImGui::DockBuilderDockWindow(kContentWindow, center);
    ImGui::DockBuilderDockWindow(LogPanel::kWindowName, bottom);
    if (ImGuiDockNode* node = ImGui::DockBuilderGetNode(center))
        node->LocalFlags |= ImGuiDockNodeFlags_NoTabBar | ImGuiDockNodeFlags_NoDockingOverMe | ImGuiDockNodeFlags_NoUndocking;
    // The Log tab already has its own close button; drop the node's duplicate.
    if (ImGuiDockNode* node = ImGui::DockBuilderGetNode(bottom))
        node->LocalFlags |= ImGuiDockNodeFlags_NoCloseButton | ImGuiDockNodeFlags_NoWindowMenuButton;
    ImGui::DockBuilderFinish(dockId);
}

void WorkspaceScreen::DrawDockArea(AppContext& ctx, float width, float height)
{
    const ImGuiID dockId = ImGui::GetID("WorkspaceDock");

    // Re-dock the log at the bottom when it is reopened and its node was removed
    // (ImGui collapses an empty split when its last window closes).
    bool rebuild = !m_layoutBuilt || !ImGui::DockBuilderGetNode(dockId);
    if (ctx.showLog && !m_logWasShown) {
        ImGuiWindow* logWin = ImGui::FindWindowByName(LogPanel::kWindowName);
        if (!logWin || logWin->DockId == 0 || !ImGui::DockBuilderGetNode(logWin->DockId))
            rebuild = true;
    }
    m_logWasShown = ctx.showLog;
    if (rebuild) {
        BuildDockLayout(dockId, width, height);
        m_layoutBuilt = true;
    }

    ImGui::PushStyleColor(ImGuiCol_WindowBg, Background);
    ImGui::DockSpace(dockId, ImVec2(width, height), ImGuiDockNodeFlags_None);
    ImGui::PopStyleColor();
}

void WorkspaceScreen::DrawStatusBar(AppContext& ctx)
{
    ImGui::PushStyleColor(ImGuiCol_ChildBg, Panel);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(S(12), 0));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(S(10), 0));
    ImGui::BeginChild("##status", ImVec2(0, S(StatusBarHeight)), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoScrollbar);
    {
    Font f(GetFonts().ui, FontSmall);
    ImGui::SetCursorPosY((S(StatusBarHeight) - ImGui::GetTextLineHeight()) * 0.5f);

    if (ctx.devices.adbFound)
        ui::ColoredText(Success, "adb " ICON_CHECK);
    else
        ui::ColoredText(Danger, "adb " ICON_XMARK);
    ImGui::SameLine(0, S(12));
    {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float th = ImGui::GetTextLineHeight();
        ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x, p.y + th * 0.15f), ImVec2(p.x, p.y + th * 0.85f), U32(Border));
        ImGui::Dummy(ImVec2(1, th));
    }
    ImGui::SameLine(0, S(12));
    std::vector<JobPtr> jobs = ctx.jobs.Visible();
    // Save workers are shown as one line with queue totals, not as separate jobs.
    std::erase_if(jobs, [](const JobPtr& j) { return j->Name() == "Saving to PC"; });
    const auto save = ctx.saveQueue.GetStats();
    if (!ctx.ActiveConnected()) {
        ui::ColoredText(Warning, save.queued + save.active ? "Paused: phone disconnected (save queue waiting)" : "Paused: phone disconnected");
    } else if (save.status == SaveQueue::Status::Running) {
        const float sp = S(6);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (ImGui::GetTextLineHeight() - sp * 2) * 0.5f);
        ui::Spinner(sp, S(1.5f), Accent);
        ImGui::SameLine(0, S(8));
        ImGui::SetCursorPosY((S(StatusBarHeight) - ImGui::GetTextLineHeight()) * 0.5f);
        const int eta = save.etaSeconds < 0 ? -1 : static_cast<int>(save.etaSeconds);
        ImGui::TextUnformatted(std::format("Saving {}/{} \xC2\xB7 {}/s{}", save.done + save.skipped, save.total,
            ui::Bytes(static_cast<uint64_t>(save.bytesPerSec)),
            eta < 0 ? std::string() : eta < 60 ? std::format(" \xC2\xB7 ETA {}s", eta) : std::format(" \xC2\xB7 ETA {}m", (eta + 59) / 60))
                                   .c_str());
        ImGui::SameLine(0, S(10));
        ImGui::SetCursorPosY((S(StatusBarHeight) - S(6)) * 0.5f);
        ui::ProgressBarThin(save.bytesTotal ? static_cast<float>(save.bytesDone) / static_cast<float>(save.bytesTotal) : 0.0f, S(120), S(6), Accent);
        ImGui::SameLine(0, S(10));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(S(8), 0));
        ImGui::SetCursorPosY((S(StatusBarHeight) - ImGui::GetTextLineHeight()) * 0.5f);
        if (ui::GhostButton("Cancel##save"))
            ctx.saveQueue.CancelAll();
        ImGui::PopStyleVar();
    } else if (!jobs.empty()) {
        const JobPtr& job = jobs.front();
        const float sp = S(6);
        ImGui::SetCursorPosY(ImGui::GetCursorPosY() + (ImGui::GetTextLineHeight() - sp * 2) * 0.5f);
        ui::Spinner(sp, S(1.5f), Accent);
        ImGui::SameLine(0, S(8));
        ImGui::SetCursorPosY((S(StatusBarHeight) - ImGui::GetTextLineHeight()) * 0.5f);
        const std::string detail = job->Detail();
        ImGui::TextUnformatted(job->Name().c_str());
        if (!detail.empty()) {
            ImGui::SameLine(0, S(6));
            ui::DimText("\xC2\xB7 " + detail);
        }
        if (jobs.size() > 1) {
            ImGui::SameLine(0, S(6));
            ui::DimText(std::format("(+{} queued)", jobs.size() - 1));
        }
        ImGui::SameLine(0, S(12));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(S(8), 0));
        ImGui::SetCursorPosY((S(StatusBarHeight) - ImGui::GetTextLineHeight()) * 0.5f);
        if (ui::GhostButton("Cancel##job"))
            job->Cancel();
        ImGui::PopStyleVar();
    } else {
        ui::DimText("Idle");
    }

    const char* ver = kAppNameVersion;
    ImGui::SameLine(ImGui::GetContentRegionMax().x - ui::TextWidth(ver));
    ui::DimText(ver);

    // The whole bar opens the save queue (UI spec §4).
    if (ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        ctx.page = Page::SaveQueue;
    } // font scope must close before EndChild
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor();
}

void WorkspaceScreen::DrawPage(AppContext& ctx)
{
    // Shared page header (Overview draws its own greeting).
    if (ctx.page != Page::Overview) {
        for (const auto& item : kNav) {
            if (item.page != ctx.page)
                continue;
            const bool danger = item.page == Page::Nuke;
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(S(10), S(2)));
            ui::ColoredText(danger ? Danger : Accent, item.icon);
            ImGui::SameLine();
            {
                Font f(GetFonts().uiStrong, FontBase + 6);
                ImGui::TextUnformatted(item.label);
            }
            ui::DimText(item.blurb);
            ImGui::PopStyleVar();
            ImGui::Dummy(ImVec2(0, S(8)));
            break;
        }
    }
    if (auto& page = m_pages[static_cast<size_t>(ctx.page)])
        page->Draw(ctx);
}

} // namespace ps
