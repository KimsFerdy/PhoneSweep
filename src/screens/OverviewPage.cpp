#include "screens/OverviewPage.h"

#include "app/AppContext.h"
#include "scan/AppSession.h"
#include "scan/FileStore.h"
#include "report/Exporter.h"
#include "screens/AppsPage.h"
#include "scan/ScanSession.h"
#include "ui/Icons.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <format>

namespace ps {

using namespace ps::theme;

namespace {

// Big rounded tile button (dashboard actions). Returns true when clicked.
bool ActionTile(const char* id, const char* icon, const char* title, const char* sub, const ImVec4& base, float w, float h, bool enabled)
{
    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::PushID(id);
    ImGui::InvisibleButton("##tile", ImVec2(w, h));
    ImGui::PopID();
    const bool hovered = enabled && ImGui::IsItemHovered();
    const bool held = enabled && ImGui::IsItemActive();
    const bool clicked = enabled && ImGui::IsItemClicked();
    if (hovered)
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

    ImVec4 fill = base;
    if (hovered)
        fill = Mix(base, ImVec4(1, 1, 1, 1), held ? 0.0f : 0.10f);
    const float a = enabled ? 1.0f : 0.40f;
    const ImU32 fg = IM_COL32(255, 255, 255, static_cast<int>(255 * a));
    const ImU32 fgDim = IM_COL32(255, 255, 255, static_cast<int>(200 * a));

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float r = S(RoundPanel) + S(4);
    // Soft shadow, then body.
    dl->AddRectFilled(ImVec2(p.x, p.y + S(4)), ImVec2(p.x + w, p.y + h + S(4)), U32(base, 0.18f * a), r);
    dl->AddRectFilled(p, ImVec2(p.x + w, p.y + h), U32(fill, a), r);
    // Glossy highlight at the top-right (cheap "gradient").
    dl->PushClipRect(p, ImVec2(p.x + w, p.y + h), true);
    dl->AddCircleFilled(ImVec2(p.x + w - S(10), p.y + S(6)), h * 0.75f, IM_COL32(255, 255, 255, static_cast<int>(18 * a)), 48);
    dl->PopClipRect();

    const float ic = h * 0.46f;
    const ImVec2 ic0(p.x + S(18), p.y + (h - ic) * 0.5f);
    dl->AddRectFilled(ic0, ImVec2(ic0.x + ic, ic0.y + ic), IM_COL32(255, 255, 255, static_cast<int>(46 * a)), ic * 0.32f);
    {
        Font f(GetFonts().ui, FontBase + 2);
        const ImVec2 ts = ImGui::CalcTextSize(icon);
        dl->AddText(ImVec2(ic0.x + (ic - ts.x) * 0.5f, ic0.y + (ic - ts.y) * 0.5f), fg, icon);
    }
    const float tx = ic0.x + ic + S(14);
    dl->PushClipRect(p, ImVec2(p.x + w - S(8), p.y + h), true);
    {
        Font f(GetFonts().uiStrong, FontBase + 1);
        const ImVec2 ts = ImGui::CalcTextSize(title);
        const bool hasSub = sub && *sub;
        dl->AddText(ImVec2(tx, p.y + (h - ts.y) * 0.5f - (hasSub ? S(9) : 0)), fg, title);
    }
    if (sub && *sub) {
        Font f(GetFonts().ui, FontSmall);
        const ImVec2 ts = ImGui::CalcTextSize(sub);
        dl->AddText(ImVec2(tx, p.y + h * 0.5f + S(4) + (ts.y * 0.0f)), fgDim, sub);
    }
    dl->PopClipRect();
    return clicked;
}

const char* Greeting()
{
    const std::time_t t = std::time(nullptr);
    std::tm tmv{};
    localtime_s(&tmv, &t);
    if (tmv.tm_hour < 12)
        return "Good morning";
    if (tmv.tm_hour < 18)
        return "Good afternoon";
    return "Good evening";
}

} // namespace

void OverviewPage::Draw(AppContext& ctx)
{
    const ImVec2 winPos = ImGui::GetWindowPos();
    const ImVec2 winSize = ImGui::GetWindowSize();
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float gap = S(16);
    const float leftW = std::floor((avail.x - gap) * 0.6f);
    const float rightW = avail.x - gap - leftW;
    // The storage panel measures its own content each frame; never clip it.
    const float topH = std::max(S(290), m_storageNeed);

    // Scan failed with nothing to show: the error card is the dashboard.
    if (ctx.files.Files().empty() && ctx.scan.GetState() == ScanSession::State::Failed) {
        ImGui::Dummy(ImVec2(0, S(24)));
        const auto o = ctx.scan.Outcome();
        if (ui::ErrorCard("scanerr", o.error, o.errorDetail, ICON_ROTATE "  Retry scan"))
            ctx.requestScan = true;
        return;
    }

    DrawHeader(ctx);
    DrawStats(ctx, avail.x, gap);
    ImGui::Dummy(ImVec2(0, gap - ImGui::GetStyle().ItemSpacing.y));
    DrawTiles(ctx, avail.x, gap);
    ImGui::Dummy(ImVec2(0, gap - ImGui::GetStyle().ItemSpacing.y));
    DrawStorage(ctx, leftW, topH);
    ImGui::SameLine(0, gap);
    DrawAttention(ctx, rightW, topH);
    ImGui::Dummy(ImVec2(0, gap - ImGui::GetStyle().ItemSpacing.y));
    DrawBiggest(ctx, avail.x, std::max(S(260), avail.y * 0.45f));
    ImGui::Dummy(ImVec2(0, S(70))); // room so the floating button never covers the last row

    DrawTrimModal(ctx);
    DrawFab(ctx, winPos, winSize);
}

void OverviewPage::DrawHeader(AppContext& ctx)
{
    {
        Font f(GetFonts().uiStrong, FontBase + 9);
        ImGui::TextUnformatted(Greeting());
    }
    const std::string& name = ctx.activeInfo.displayName;
    ui::DimText(name.empty() ? std::string("Here is what is on your phone.") : std::format("Here is what is on your {}.", name));
    ImGui::Dummy(ImVec2(0, S(10)));
}

void OverviewPage::DrawStats(AppContext& ctx, float w, float gap)
{
    const FileStore& store = ctx.files;
    const auto& st = ctx.activeInfo.storage;
    const Totals& kept = store.Kept();

    struct Stat {
        const char* icon;
        const char* label;
        std::string value;
        std::string sub;
        ImVec4 color;
    };
    std::vector<Stat> stats;
    if (st && st.value().total) {
        stats.push_back({ ICON_HARD_DRIVE, "Storage used", ui::Bytes(st->used),
            std::format("{:.0f}% of {}", st->UsedFraction() * 100.0, ui::Bytes(st->total)), Accent });
        stats.push_back({ ICON_GAUGE, "Free space", ui::Bytes(st->free),
            st->UsedFraction() > 0.9 ? "Running low" : "Plenty of room", st->UsedFraction() > 0.9 ? Danger : Success });
    } else {
        stats.push_back({ ICON_HARD_DRIVE, "Scanned size", ui::Bytes(store.All().bytes), "from the last scan", Accent });
        stats.push_back({ ICON_GAUGE, "Free space", "-", "unknown", TextDim });
    }
    stats.push_back({ ICON_FILES, "Files found", ui::Count(store.All().count),
        store.Protected().count ? std::format("{} left alone", ui::Count(store.Protected().count)) : std::string("in this scan"), Info });
    stats.push_back({ ICON_FLOPPY, "Marked to keep", ui::Count(kept.count),
        kept.count ? ui::Bytes(kept.bytes) : std::string("nothing marked yet"), Warning });

    const int n = static_cast<int>(stats.size());
    const float cw = std::floor((w - gap * (n - 1)) / static_cast<float>(n));
    const float ch = S(96);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (int i = 0; i < n; ++i) {
        if (i)
            ImGui::SameLine(0, gap);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(cw, ch));
        const Stat& s = stats[static_cast<size_t>(i)];
        dl->AddRectFilled(p, ImVec2(p.x + cw, p.y + ch), U32(Panel), S(RoundPanel));
        dl->AddRect(p, ImVec2(p.x + cw, p.y + ch), U32(Border), S(RoundPanel));
        {
            Font f(GetFonts().ui, FontSmall);
            dl->AddText(ImVec2(p.x + S(16), p.y + S(14)), U32(TextDim), s.label);
        }
        {
            Font f(GetFonts().uiStrong, FontBase + 10);
            dl->AddText(ImVec2(p.x + S(16), p.y + S(32)), U32(Text), s.value.c_str());
        }
        {
            Font f(GetFonts().ui, FontSmall);
            dl->AddText(ImVec2(p.x + S(16), p.y + ch - S(24)), U32(s.color), s.sub.c_str());
        }
        const float ic = S(34);
        const ImVec2 i0(p.x + cw - ic - S(14), p.y + S(14));
        dl->AddRectFilled(i0, ImVec2(i0.x + ic, i0.y + ic), U32(s.color, 0.14f), S(10));
        const ImVec2 ts = ImGui::CalcTextSize(s.icon);
        dl->AddText(ImVec2(i0.x + (ic - ts.x) * 0.5f, i0.y + (ic - ts.y) * 0.5f), U32(s.color), s.icon);
    }
}

void OverviewPage::DrawTiles(AppContext& ctx, float w, float gap)
{
    const bool connected = ctx.ActiveConnected();
    const bool scanning = ctx.scan.Running();
    const bool haveFiles = !ctx.files.Files().empty();
    const Totals& kept = ctx.files.Kept();
    const bool light = IsLight();
    const ImVec4 base = light ? Accent : Mix(Accent, Background, 0.45f);
    const ImVec4 deep = light ? AccentDeep : Mix(Accent, Background, 0.65f);

    const float tw = std::floor((w - gap * 3) / 4.0f);
    const float th = S(88);

    if (scanning) {
        if (ActionTile("rescan", ICON_XMARK, "Cancel scan", "Stop scanning", base, tw, th, true))
            ctx.scan.Cancel();
    } else if (ActionTile("rescan", ICON_ROTATE, "Rescan", "Refresh files and apps", base, tw, th, connected)) {
        ctx.requestScan = true;
        ctx.requestAppScan = true;
    }
    ImGui::SameLine(0, gap);
    if (ActionTile("dupes", ICON_FILES, "Find duplicates", "Junk and repeated files", base, tw, th, haveFiles))
        ctx.page = Page::Cleanup;
    ImGui::SameLine(0, gap);
    {
        const std::string sub = kept.count ? std::format("{} \xC2\xB7 {}", ui::Count(kept.count), ui::Bytes(kept.bytes)) : std::string("Mark files to keep first");
        if (ActionTile("save", ICON_FLOPPY, "Save everything", sub.c_str(), deep, tw, th, kept.count > 0 && connected)) {
            ctx.requestSaveKept = true;
            ctx.page = Page::SaveQueue;
        }
        ImGui::SetItemTooltip("Saves every file marked KEEP that isn't verified on the PC yet.");
    }
    ImGui::SameLine(0, gap);
    if (ActionTile("export", ICON_FILE_EXPORT, "Export report", "applist, scan report, log", base, tw, th,
            haveFiles || !ctx.apps.Apps().empty()))
        ctx.requestExport = Export_All;
}

void OverviewPage::DrawTrimModal(AppContext& ctx)
{
    if (m_confirmTrim) {
        ImGui::OpenPopup("Clear app caches?");
        m_confirmTrim = false;
    }
    ImGui::SetNextWindowSize(ImVec2(S(440), 0));
    if (ImGui::BeginPopupModal("Clear app caches?", nullptr, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove)) {
        ImGui::TextWrapped("Android will drop every app's cached data to free space. Apps rebuild caches as needed; "
                           "your photos, messages and settings are not touched.");
        ImGui::Dummy(ImVec2(0, S(8)));
        if (ui::PrimaryButton(ICON_BROOM "  Clear caches")) {
            ctx.requestTrimCaches = true;
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ui::SecondaryButton("Cancel") || ImGui::IsKeyPressed(ImGuiKey_Escape))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }
}

void OverviewPage::DrawFab(AppContext& ctx, ImVec2 winPos, ImVec2 winSize)
{
    const float d = S(54);
    const ImVec2 pos(winPos.x + winSize.x - d - S(28), winPos.y + winSize.y - d - S(24));
    ImGui::SetNextWindowPos(pos);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
    ImGui::Begin("##fab", nullptr,
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground
            | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoScrollbar);
    ImGui::PopStyleVar(2);

    const ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##fabbtn", ImVec2(d, d));
    const bool hovered = ImGui::IsItemHovered();
    if (hovered)
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    if (ImGui::IsItemClicked())
        ImGui::OpenPopup("##fabmenu");
    const bool open = ImGui::IsPopupOpen("##fabmenu");

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 c(p.x + d * 0.5f, p.y + d * 0.5f);
    const ImVec4 col = IsLight() ? AccentDeep : Accent;
    dl->AddCircleFilled(ImVec2(c.x, c.y + S(4)), d * 0.5f, U32(col, 0.25f), 40);
    dl->AddCircleFilled(c, d * 0.5f, U32(hovered ? Mix(col, ImVec4(1, 1, 1, 1), 0.10f) : col), 40);
    // Plus drawn as two bars; rotates to an X while the menu is open.
    const float arm = S(9);
    const ImU32 white = IsLight() ? IM_COL32(255, 255, 255, 255) : U32(Background);
    if (open) {
        dl->AddLine(ImVec2(c.x - arm * 0.75f, c.y - arm * 0.75f), ImVec2(c.x + arm * 0.75f, c.y + arm * 0.75f), white, S(2.5f));
        dl->AddLine(ImVec2(c.x - arm * 0.75f, c.y + arm * 0.75f), ImVec2(c.x + arm * 0.75f, c.y - arm * 0.75f), white, S(2.5f));
    } else {
        dl->AddLine(ImVec2(c.x - arm, c.y), ImVec2(c.x + arm, c.y), white, S(2.5f));
        dl->AddLine(ImVec2(c.x, c.y - arm), ImVec2(c.x, c.y + arm), white, S(2.5f));
    }

    ImGui::SetNextWindowPos(ImVec2(p.x + d, p.y - S(10)), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
    if (ImGui::BeginPopup("##fabmenu")) {
        const bool connected = ctx.ActiveConnected();
        const bool haveFiles = !ctx.files.Files().empty();
        if (ImGui::MenuItem(ICON_ROTATE "  Rescan", nullptr, false, connected && !ctx.scan.Running())) {
            ctx.requestScan = true;
            ctx.requestAppScan = true;
        }
        if (ImGui::MenuItem(ICON_FILES "  Find duplicates & junk", nullptr, false, haveFiles))
            ctx.page = Page::Cleanup;
        if (ImGui::MenuItem(ICON_FLOPPY "  Save everything important", nullptr, false, ctx.files.Kept().count > 0 && connected)) {
            ctx.requestSaveKept = true;
            ctx.page = Page::SaveQueue;
        }
        if (ImGui::MenuItem(ICON_BROOM "  Clear all app caches", nullptr, false, connected))
            m_confirmTrim = true;
        if (ImGui::MenuItem(ICON_FILE_EXPORT "  Export report", nullptr, false, haveFiles || !ctx.apps.Apps().empty()))
            ctx.requestExport = Export_All;
        ImGui::EndPopup();
    }
    ImGui::End();
}

void OverviewPage::DrawStorage(AppContext& ctx, float w, float h)
{
    const FileStore& store = ctx.files;
    ui::BeginPanel("##storage", ICON_HARD_DRIVE "  Storage", ImVec2(w, h));

    ui::DonutSegment segs[kCategoryCount];
    for (size_t c = 0; c < kCategoryCount; ++c)
        segs[c] = { static_cast<double>(store.ByCategory(static_cast<Category>(c)).bytes), ui::CategoryColor(static_cast<uint8_t>(c)) };

    const float radius = std::min(S(92), (h - S(70)) * 0.5f);
    const bool scanning = ctx.scan.Running();
    ImGui::BeginGroup();
    ImGui::Dummy(ImVec2(0, S(6)));
    ui::Donut(segs, static_cast<int>(kCategoryCount), radius, S(18), ui::Bytes(store.All().bytes),
        scanning ? std::format("{} files\xE2\x80\xA6", ui::Count(store.All().count)) : std::format("in {} files", ui::Count(store.All().count)));
    ImGui::EndGroup();

    ImGui::SameLine(0, S(28));
    ImGui::BeginGroup();
    const float legendW = ImGui::GetContentRegionAvail().x;
    const float groupX = ImGui::GetCursorPosX(); // window-local; SameLine(x) would be group-relative
    auto rightAlign = [&](std::string_view text) {
        ImGui::SameLine();
        ImGui::SetCursorPosX(groupX + legendW - ui::TextWidth(text));
    };
    auto legendRow = [&](const ImVec4& col, const char* label, uint64_t bytes, bool dot = true) {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        if (dot)
            ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(p.x + S(4), p.y + ImGui::GetTextLineHeight() * 0.5f), S(4), U32(col));
        ImGui::SetCursorPosX(groupX + S(16));
        if (dot)
            ImGui::TextUnformatted(label);
        else
            ui::DimText(label);
        const std::string b = ui::Bytes(bytes);
        rightAlign(b);
        ui::DimText(b);
    };
    // Biggest categories first.
    std::array<size_t, kCategoryCount> order{};
    for (size_t i = 0; i < order.size(); ++i)
        order[i] = i;
    std::ranges::sort(order, [&](size_t a, size_t b) {
        return store.ByCategory(static_cast<Category>(a)).bytes > store.ByCategory(static_cast<Category>(b)).bytes;
    });
    for (size_t c : order)
        legendRow(ui::CategoryColor(static_cast<uint8_t>(c)), CategoryName(static_cast<Category>(c)),
            store.ByCategory(static_cast<Category>(c)).bytes);

    // Messaging media is usually what fills a phone: call it out.
    const uint64_t wa = store.BySource(Source::WhatsApp).bytes + store.BySource(Source::WhatsAppBusiness).bytes;
    const uint64_t tg = store.BySource(Source::Telegram).bytes;
    if (wa || tg) {
        ImGui::Dummy(ImVec2(0, S(2)));
        if (wa)
            legendRow(Success, "  WhatsApp media", wa, false);
        if (tg)
            legendRow(Success, "  Telegram media", tg, false);
    }
    ImGui::Dummy(ImVec2(0, S(6)));
    ui::HLine(0.7f);
    ImGui::Dummy(ImVec2(0, S(4)));

    // Per-volume capacity bars.
    {
        Font f(GetFonts().ui, FontSmall);
        for (const auto& v : store.Volumes()) {
            if (!v.totalBytes)
                continue;
            const double frac = static_cast<double>(v.usedBytes) / static_cast<double>(v.totalBytes);
            ImGui::TextUnformatted(v.label.c_str());
            const std::string right = std::format("{} free of {}", ui::Bytes(v.freeBytes), ui::Bytes(v.totalBytes));
            rightAlign(right);
            ui::ColoredText(frac > 0.9 ? Danger : TextDim, right);
            ui::StorageBar(frac, legendW, S(6));
            ImGui::Dummy(ImVec2(0, S(2)));
        }
        if (store.Volumes().empty() && ctx.activeInfo.storage) {
            const auto& s = *ctx.activeInfo.storage;
            ImGui::TextUnformatted("Internal");
            ui::StorageBar(s.UsedFraction(), legendW, S(6));
        }
    }
    ImGui::EndGroup();
    m_storageNeed = ImGui::GetCursorPosY() + S(14); // content height incl. padding, used next frame
    ui::EndPanel();
}

void OverviewPage::DrawBiggest(AppContext& ctx, float w, float h)
{
    const FileStore& store = ctx.files;
    if (store.Version() != m_biggestVersion) {
        m_biggest.clear();
        const auto& f = store.Files();
        for (uint32_t i = 0; i < f.size(); ++i)
            if (!f[i].IsProtected())
                m_biggest.push_back(i);
        const size_t n = std::min<size_t>(10, m_biggest.size());
        std::partial_sort(m_biggest.begin(), m_biggest.begin() + n, m_biggest.end(),
            [&](uint32_t a, uint32_t b) { return f[a].size > f[b].size; });
        m_biggest.resize(n);
        m_biggestVersion = store.Version();
    }

    ui::BeginPanel("##biggest", ICON_FILE "  Biggest files", ImVec2(w, h));
    if (m_biggest.empty()) {
        if (ctx.scan.Running())
            ui::SkeletonRows(6, S(30));
        else
            ui::EmptyState(ICON_FILES, "Nothing scanned yet");
    }
    const float rowH = S(30);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const size_t fits = static_cast<size_t>(std::max(1.0f, ImGui::GetContentRegionAvail().y / rowH));
    for (size_t k = 0; k < std::min(fits, m_biggest.size()); ++k) {
        const uint32_t fi = m_biggest[k];
        const FileEntry& e = store.Files()[fi];
        ImGui::PushID(static_cast<int>(fi));
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float rw = ImGui::GetContentRegionAvail().x;
        if (ImGui::InvisibleButton("##big", ImVec2(rw, rowH))) {
            ctx.focusFile = fi;
            ctx.page = Page::Files;
        }
        const bool hovered = ImGui::IsItemHovered();
        if (hovered) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            dl->AddRectFilled(p, ImVec2(p.x + rw, p.y + rowH), U32(PanelHover, 0.7f), S(RoundButton));
            ImGui::SetTooltip("%s\nClick to open in Files", e.path.c_str());
        }
        const float ty = p.y + (rowH - ImGui::GetTextLineHeight()) * 0.5f;
        dl->AddText(ImVec2(p.x + S(8), ty), U32(ui::CategoryColor(static_cast<uint8_t>(e.category))),
            ui::CategoryIcon(static_cast<uint8_t>(e.category)));
        const std::string size = ui::Bytes(e.size);
        const char* src = e.source == Source::Other ? "" : SourceName(e.source);
        const float rightW = S(220);
        dl->PushClipRect(ImVec2(p.x + S(34), p.y), ImVec2(p.x + rw - rightW, p.y + rowH), true);
        dl->AddText(ImVec2(p.x + S(34), ty), U32(Text), e.Name().data(), e.Name().data() + e.Name().size());
        dl->PopClipRect();
        dl->AddText(ImVec2(p.x + rw - rightW + S(10), ty), U32(Text), size.c_str());
        dl->AddText(ImVec2(p.x + rw - rightW + S(100), ty), U32(TextDim), src);
        ImGui::PopID();
    }
    ui::EndPanel();
}

void OverviewPage::DrawAttention(AppContext& ctx, float w, float h)
{
    const FileStore& store = ctx.files;
    ui::BeginPanel("##attention", ICON_BELL "  Attention", ImVec2(w, h));

    int shown = 0;
    auto item = [&](const char* icon, const ImVec4& col, const std::string& text) {
        ui::ColoredText(col, icon);
        ImGui::SameLine(0, S(10));
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextUnformatted(text.c_str());
        ImGui::PopTextWrapPos();
        ImGui::Dummy(ImVec2(0, S(2)));
        ++shown;
    };

    for (const auto& v : store.Volumes()) {
        if (v.totalBytes && static_cast<double>(v.usedBytes) / static_cast<double>(v.totalBytes) > 0.9)
            item(ICON_WARNING, Danger, std::format("{} storage is {:.0f}% full ({} free)", v.label,
                                           100.0 * static_cast<double>(v.usedBytes) / static_cast<double>(v.totalBytes), ui::Bytes(v.freeBytes)));
    }
    // Apps first after storage: most important, and it must stay visible at 150%.
    // (Clickable: opens Apps with the Flagged filter.)
    if (const size_t flagged = ctx.apps.FlaggedCount(); flagged) {
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const size_t high = ctx.apps.HighRiskCount();
        item(ICON_WARNING, high ? Danger : Warning,
            high ? std::format("{} apps with high-risk access ({} flagged in total)  " ICON_CHEVRON_RIGHT, high, flagged)
                 : std::format("{} apps flagged  " ICON_CHEVRON_RIGHT, flagged));
        if (ImGui::IsMouseHoveringRect(p, ImVec2(p.x + ImGui::GetContentRegionAvail().x, ImGui::GetCursorScreenPos().y))) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                AppsPage::RequestFlaggedFilter();
                ctx.page = Page::Apps;
            }
        }
    }
    if (const size_t boot = ctx.apps.BootCount(); boot)
        item(ICON_POWER, Info, std::format("{} apps start at boot", boot));
    if (ctx.apps.Running()) {
        Font f(GetFonts().ui, FontSmall);
        ui::DimText(ICON_CUBES "  Scanning apps\xE2\x80\xA6");
    }

    const Totals wa{ store.BySource(Source::WhatsApp).count + store.BySource(Source::WhatsAppBusiness).count,
        store.BySource(Source::WhatsApp).bytes + store.BySource(Source::WhatsAppBusiness).bytes };
    if (wa.count)
        item(ICON_INFO, Info, std::format("{} WhatsApp media files \xC2\xB7 {}", ui::Count(wa.count), ui::Bytes(wa.bytes)));
    if (const auto& tg = store.BySource(Source::Telegram); tg.count)
        item(ICON_INFO, Info, std::format("{} Telegram media files \xC2\xB7 {}", ui::Count(tg.count), ui::Bytes(tg.bytes)));
    if (const auto& ar = store.ByCategory(Category::Archives); ar.count)
        item(ICON_INFO, Info, std::format("{} APKs/archives \xC2\xB7 {} (old installers are often safe to drop)", ui::Count(ar.count),
                                  ui::Bytes(ar.bytes)));
    if (store.Protected().count)
        item(ICON_LOCK, TextDim, std::format("{} files in app-data / hidden folders \xC2\xB7 {} (left alone)",
                                     ui::Count(store.Protected().count), ui::Bytes(store.Protected().bytes)));

    const auto o = ctx.scan.Outcome();
    if (o.permissionDenied)
        item(ICON_WARNING, Warning, std::format("{} folders couldn't be read (permission denied)", ui::Count(o.permissionDenied)));
    if (o.unreadableNames)
        item(ICON_WARNING, Warning, std::format("{} files have broken names the phone can't open", ui::Count(o.unreadableNames)));

    if (shown == 0 && !ctx.scan.Running() && store.Files().empty())
        ui::DimText("Run a scan to see what needs attention.");
    ui::EndPanel();
}

} // namespace ps
