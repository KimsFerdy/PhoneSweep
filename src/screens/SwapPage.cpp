#include "screens/SwapPage.h"

#include "app/AppContext.h"
#include "scan/FileStore.h"
#include "scan/ScanSession.h"
#include "thumbs/ThumbCache.h"
#include "transfer/Manifest.h"
#include "transfer/Puller.h"
#include "transfer/SwapPlan.h"
#include "ui/Icons.h"
#include "ui/Theme.h"
#include "ui/Widgets.h"

#include <imgui.h>

#include <algorithm>
#include <format>

namespace ps {

using namespace ps::theme;

void SwapPage::Build(AppContext& ctx)
{
    // Newest photos first; anything already saved and verified on the PC is not offered again.
    std::vector<const FileEntry*> imgs;
    for (const auto& f : ctx.files.Files())
        if (f.category == Category::Images && !ctx.verified.IsVerified(f.path, f.size, f.mtime))
            imgs.push_back(&f);
    std::sort(imgs.begin(), imgs.end(), [](const FileEntry* a, const FileEntry* b) { return a->mtime > b->mtime; });

    m_entries.clear();
    std::vector<SwapItem> items;
    m_entries.reserve(imgs.size());
    items.reserve(imgs.size());
    for (const auto* f : imgs) {
        m_entries.push_back(*f);
        SwapItem it;
        it.path = f->path;
        it.size = f->size;
        it.mtime = f->mtime;
        items.push_back(std::move(it));
    }
    ctx.swap.SetItems(std::move(items), ctx.activeSerial);
    m_built = true;
    m_builtSerial = ctx.activeSerial;
    m_kit.ResetZoom();
}

void SwapPage::DoKeep(AppContext& ctx)
{
    ctx.swap.Keep(ImGui::GetTime());
}

void SwapPage::DoSwap(AppContext& ctx)
{
    if (ctx.swap.Finished())
        return;
    if (auto req = ctx.swap.Swap(ImGui::GetTime()))
        ctx.saveQueue.Enqueue({ std::move(*req) });
}

void SwapPage::DoUndo(AppContext& ctx)
{
    ctx.swap.Undo();
}

void SwapPage::DrawStatus(AppContext& ctx)
{
    const auto& p = ctx.swap;
    const size_t copying = p.CountIn(SwapState::Copying), waiting = p.CountIn(SwapState::Verified);
    const size_t moved = p.CountIn(SwapState::Deleted), failed = p.CountIn(SwapState::Failed), kept = p.CountIn(SwapState::Kept);
    Font f(GetFonts().ui, FontSmall);
    std::string s = std::format("{} kept   \xC2\xB7   {} copying   \xC2\xB7   {} waiting to leave the phone   \xC2\xB7   {} moved", ui::Count(kept),
        ui::Count(copying), ui::Count(waiting), ui::Count(moved));
    if (failed)
        s += std::format("   \xC2\xB7   {} failed (still on the phone)", ui::Count(failed));
    ui::DimText(s);
}

void SwapPage::Draw(AppContext& ctx)
{
    m_kit.Pump(ctx);

    if (!ctx.ActiveConnected() && ctx.swap.Count() == 0) {
        ui::EmptyState(ICON_PHONE, "Connect the phone", "Swap needs the phone connected.");
        return;
    }
    if (ctx.files.Files().empty()) {
        ui::EmptyState(ICON_ROTATE, ctx.scan.Running() ? "Scanning the phone..." : "Scan the phone first",
            "Swap goes through the photos found by the scan.");
        return;
    }
    if (!m_built || m_builtSerial != ctx.activeSerial || ctx.swap.Serial() != ctx.activeSerial || m_entries.size() != ctx.swap.Count())
        Build(ctx);

    auto& plan = ctx.swap;
    if (plan.Count() == 0) {
        ui::EmptyState(ICON_CHECK, "Nothing to swap", "Every photo on the phone is already saved on the PC.");
        return;
    }

    const bool canSwap = ctx.ActiveConnected() && !ctx.saveFolder.empty();

    // Header: position + progress.
    {
        const size_t pos = std::min(plan.Cursor() + 1, plan.Count());
        {
            Font f(GetFonts().uiStrong, FontH2 - 4);
            ImGui::TextUnformatted(plan.Finished() ? "All photos reviewed" : std::string(m_entries[plan.Cursor()].Name()).c_str());
        }
        ImGui::SameLine(ImGui::GetContentRegionMax().x - S(120));
        ImGui::AlignTextToFramePadding();
        ui::DimText(std::format("{} / {}", ui::Count(pos), ui::Count(plan.Count())));
        ImGui::ProgressBar(static_cast<float>(plan.Decided()) / static_cast<float>(plan.Count()), ImVec2(-1, S(6)), "");
    }
    ImGui::Dummy(ImVec2(0, S(6)));

    if (plan.Finished()) {
        ui::EmptyState(ICON_CHECK, "All photos reviewed", "Photos you swapped leave the phone once their PC copy is verified.");
        DrawStatus(ctx);
        if (ui::SecondaryButton(ICON_ROTATE "  Reload the list", ImVec2(S(200), 0)))
            Build(ctx);
        ImGui::SameLine(0, S(10));
        if (ui::SecondaryButton(ICON_ARROW_LEFT "  Undo last", ImVec2(S(160), 0), plan.CanUndo()))
            DoUndo(ctx);
        return;
    }

    const FileEntry& e = m_entries[plan.Cursor()];

    // Preview fills the page; buttons sit below it.
    const float footerH = S(96);
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const ImVec2 b(a.x + ImGui::GetContentRegionAvail().x, a.y + std::max(S(160), ImGui::GetContentRegionAvail().y - footerH));
    m_kit.Draw(ctx, e, a, b, true);

    // Warm the next photos so the next flip is instant.
    for (size_t k = 1; k <= 2 && plan.Cursor() + k < m_entries.size(); ++k) {
        const FileEntry& n = m_entries[plan.Cursor() + k];
        ctx.thumbs.Request(n, k == 1 ? ThumbVariant::Full : ThumbVariant::Preview);
    }

    ImGui::SetCursorScreenPos(ImVec2(a.x, b.y + S(10)));
    const float gap = S(12);
    const float w = (ImGui::GetContentRegionAvail().x - gap * 2) / 3.0f;
    const float bh = S(44);
    if (ui::SecondaryButton(ICON_ARROW_LEFT "  Keep on phone", ImVec2(w, bh)))
        DoKeep(ctx);
    ImGui::SetItemTooltip("Left arrow. The photo stays on the phone.");
    ImGui::SameLine(0, gap);
    if (ui::GhostButton(ICON_ROTATE "  Undo", ImVec2(w, bh)) && plan.CanUndo())
        DoUndo(ctx);
    ImGui::SetItemTooltip("Ctrl+Z. Takes back the last choice while the photo is still on the phone.");
    ImGui::SameLine(0, gap);
    if (ui::PrimaryButton("Swap to PC  " ICON_ARROW_RIGHT, ImVec2(w, bh), canSwap))
        DoSwap(ctx);
    ImGui::SetItemTooltip("Right arrow. Copies it to the PC, checks the copy, then removes it from the phone.");

    ImGui::Dummy(ImVec2(0, S(4)));
    DrawStatus(ctx);

    // Keys: single presses only, so holding an arrow can never swap a whole roll by accident.
    if (!ImGui::GetIO().WantTextInput && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false))
            DoKeep(ctx);
        else if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, false) && canSwap)
            DoSwap(ctx);
        else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Z))
            DoUndo(ctx);
    }
}

} // namespace ps
