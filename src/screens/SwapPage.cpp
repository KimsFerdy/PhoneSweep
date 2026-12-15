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

namespace {

const char* TypeNoun(Category c, bool plural)
{
    switch (c) {
    case Category::Images: return plural ? "photos" : "photo";
    case Category::Videos: return plural ? "videos" : "video";
    case Category::Music: return plural ? "songs" : "song";
    case Category::Documents: return plural ? "documents" : "document";
    case Category::Archives: return plural ? "apps and archives" : "app or archive";
    default: return plural ? "files" : "file";
    }
}

} // namespace

void SwapPage::Build(AppContext& ctx, Category c)
{
    // Newest first; anything already saved and verified on the PC is not offered again.
    std::vector<const FileEntry*> found;
    for (const auto& f : ctx.files.Files())
        if (f.category == c && !ctx.verified.IsVerified(f.path, f.size, f.mtime))
            found.push_back(&f);
    std::sort(found.begin(), found.end(), [](const FileEntry* a, const FileEntry* b) { return a->mtime > b->mtime; });

    auto& slot = m_slots[static_cast<size_t>(c)];
    slot.entries.clear();
    std::vector<SwapItem> items;
    slot.entries.reserve(found.size());
    items.reserve(found.size());
    for (const auto* f : found) {
        slot.entries.push_back(*f);
        SwapItem it;
        it.path = f->path;
        it.size = f->size;
        it.mtime = f->mtime;
        items.push_back(std::move(it));
    }
    ctx.swap.For(c).SetItems(std::move(items), ctx.activeSerial);
    slot.built = true;
    slot.serial = ctx.activeSerial;
    m_kit.ResetZoom();
}

void SwapPage::DoDelete(SwapPlan& plan)
{
    m_armed = false;
    if (plan.Finished())
        return;
    m_kit.StopAudio();
    plan.Delete(ImGui::GetTime());
    m_kit.ResetZoom();
}

void SwapPage::DoKeep(AppContext&, SwapPlan& plan)
{
    m_armed = false;
    m_kit.StopAudio();
    plan.Keep(ImGui::GetTime());
    m_kit.ResetZoom();
}

void SwapPage::DoSwap(AppContext& ctx, SwapPlan& plan)
{
    m_armed = false;
    if (plan.Finished())
        return;
    m_kit.StopAudio();
    if (auto req = plan.Swap(ImGui::GetTime()))
        ctx.saveQueue.Enqueue({ std::move(*req) });
    m_kit.ResetZoom();
}

void SwapPage::DoUndo(SwapPlan& plan)
{
    m_armed = false;
    m_kit.StopAudio();
    plan.Undo();
    m_kit.ResetZoom();
}

void SwapPage::DrawStatus(AppContext& ctx)
{
    const auto& p = ctx.swap.For(static_cast<Category>(m_tab));
    const size_t copying = p.CountIn(SwapState::Copying), waiting = p.CountIn(SwapState::Verified);
    const size_t deleting = p.CountIn(SwapState::Trashing);
    const size_t moved = p.CountIn(SwapState::Deleted), failed = p.CountIn(SwapState::Failed), kept = p.CountIn(SwapState::Kept);
    Font f(GetFonts().ui, FontSmall);
    std::string s = std::format("{} kept   \xC2\xB7   {} copying   \xC2\xB7   {} waiting to leave the phone   \xC2\xB7   {} moved", ui::Count(kept),
        ui::Count(copying), ui::Count(waiting), ui::Count(moved));
    if (deleting)
        s += std::format("   \xC2\xB7   {} being deleted", ui::Count(deleting));
    if (failed)
        s += std::format("   \xC2\xB7   {} failed (still on the phone)", ui::Count(failed));
    ui::DimText(s);
}

void SwapPage::DrawTabs(AppContext& ctx)
{
    // Tab order matches the Category enum, so the tab index is the category.
    const int before = m_tab;
    ui::Tabs(m_tab, { ICON_IMAGE "  Photos", ICON_FILM "  Videos", ICON_MUSIC "  Music", ICON_FILE_LINES "  Documents",
                        ICON_FILE_ZIPPER "  Apps", ICON_FILE "  Other" });
    if (m_tab != before) {
        m_armed = false;
        m_kit.StopAudio();
        m_kit.ResetZoom();
    }
    (void)ctx;
}

void SwapPage::Draw(AppContext& ctx)
{
    m_kit.Pump(ctx);

    if (!ctx.ActiveConnected() && !ctx.swap.AnyItems()) {
        ui::EmptyState(ICON_PHONE, "Connect the phone", "Swap needs the phone connected.");
        return;
    }
    if (ctx.files.Files().empty()) {
        ui::EmptyState(ICON_ROTATE, ctx.scan.Running() ? "Scanning the phone..." : "Scan the phone first",
            "Swap goes through the files found by the scan.");
        return;
    }

    DrawTabs(ctx);
    ImGui::Dummy(ImVec2(0, S(4)));

    const Category cat = static_cast<Category>(std::clamp(m_tab, 0, static_cast<int>(Category::Count) - 1));
    auto& slot = m_slots[static_cast<size_t>(cat)];
    auto& plan = ctx.swap.For(cat);
    if (!slot.built || slot.serial != ctx.activeSerial || plan.Serial() != ctx.activeSerial || slot.entries.size() != plan.Count())
        Build(ctx, cat);

    if (plan.Count() == 0) {
        ui::EmptyState(ICON_CHECK, std::format("No {} to swap", TypeNoun(cat, true)),
            std::format("Every {} on the phone is already saved on the PC, or the scan found none.", TypeNoun(cat, false)));
        return;
    }

    const bool canSwap = ctx.ActiveConnected() && !ctx.saveFolder.empty();

    // Header: position + progress.
    {
        const size_t pos = std::min(plan.Cursor() + 1, plan.Count());
        {
            Font f(GetFonts().uiStrong, FontH2 - 4);
            ImGui::TextUnformatted(plan.Finished() ? std::format("All {} reviewed", TypeNoun(cat, true)).c_str()
                                                   : std::string(slot.entries[plan.Cursor()].Name()).c_str());
        }
        ImGui::SameLine(ImGui::GetContentRegionMax().x - S(120));
        ImGui::AlignTextToFramePadding();
        ui::DimText(std::format("{} / {}", ui::Count(pos), ui::Count(plan.Count())));
        if (!plan.Finished()) {
            const FileEntry& cur = slot.entries[plan.Cursor()];
            ui::DimText(std::format("{}   \xC2\xB7   {}", ui::Bytes(cur.size), FolderCaption(cur.path)));
        }
        ImGui::ProgressBar(static_cast<float>(plan.Decided()) / static_cast<float>(plan.Count()), ImVec2(-1, S(6)), "");
    }
    ImGui::Dummy(ImVec2(0, S(6)));

    if (plan.Finished()) {
        ui::EmptyState(ICON_CHECK, std::format("All {} reviewed", TypeNoun(cat, true)),
            std::format("{} you swapped leave the phone once their PC copy is verified.", SwapSet::DisplayName(cat)));
        DrawStatus(ctx);
        if (ui::SecondaryButton(ICON_ROTATE "  Reload the list", ImVec2(S(200), 0)))
            Build(ctx, cat);
        ImGui::SameLine(0, S(10));
        if (ui::SecondaryButton(ICON_ARROW_LEFT "  Undo last", ImVec2(S(160), 0), plan.CanUndo()))
            DoUndo(plan);
        return;
    }

    const FileEntry& e = slot.entries[plan.Cursor()];
    if (m_armed && m_armedPath != e.path)
        m_armed = false; // another file is on screen now (Undo, reload): the confirmation does not carry over
    const bool canDelete = ctx.ActiveConnected();

    // Preview fills the page; buttons sit below it.
    const float footerH = S(150);
    const ImVec2 a = ImGui::GetCursorScreenPos();
    const ImVec2 b(a.x + ImGui::GetContentRegionAvail().x, a.y + std::max(S(160), ImGui::GetContentRegionAvail().y - footerH));
    m_kit.Draw(ctx, e, a, b, cat == Category::Images);

    // Warm the next files so the next flip is instant (only types that show a picture).
    if (cat == Category::Images || cat == Category::Videos) {
        for (size_t k = 1; k <= 2 && plan.Cursor() + k < slot.entries.size(); ++k) {
            const FileEntry& n = slot.entries[plan.Cursor() + k];
            ctx.thumbs.Request(n, (k == 1 && cat == Category::Images) ? ThumbVariant::Full : ThumbVariant::Preview);
        }
    }

    ImGui::SetCursorScreenPos(ImVec2(a.x, b.y + S(10)));
    const float gap = S(12);
    const float w = (ImGui::GetContentRegionAvail().x - gap * 2) / 3.0f;
    const float bh = S(44);
    if (ui::SecondaryButton(ICON_ARROW_LEFT "  Keep on phone", ImVec2(w, bh)))
        DoKeep(ctx, plan);
    ImGui::SetItemTooltip("Left arrow. The file stays on the phone.");
    ImGui::SameLine(0, gap);
    if (ui::GhostButton(ICON_ROTATE "  Undo", ImVec2(w, bh)) && plan.CanUndo())
        DoUndo(plan);
    ImGui::SetItemTooltip("Ctrl+Z. Takes back the last choice while the file is still on the phone.");
    ImGui::SameLine(0, gap);
    if (ui::PrimaryButton("Swap to PC  " ICON_ARROW_RIGHT, ImVec2(w, bh), canSwap))
        DoSwap(ctx, plan);
    ImGui::SetItemTooltip("Right arrow. Copies it to the PC, checks the copy, then removes it from the phone.");

    // Direct delete: no PC copy, so it asks twice. Up arrow = first press arms it, second press deletes. Down cancels.
    ImGui::Dummy(ImVec2(0, S(2)));
    if (!m_armed) {
        if (ui::GhostButton(ICON_TRASH "  Delete from phone (Up arrow, twice)", ImVec2(w * 2 + gap, S(36))) && canDelete) {
            m_armed = true;
            m_armedPath = e.path;
        }
        ImGui::SetItemTooltip("Up arrow, then Up arrow again. Deletes it from the phone without saving a copy on the PC.");
    } else {
        if (ui::DangerButton(ICON_TRASH "  Confirm: delete from phone, no PC copy (Up arrow)", ImVec2(w * 2 + gap, S(36)), canDelete))
            DoDelete(plan);
        ImGui::SetItemTooltip("Up arrow. Nothing is saved on the PC. You can still Undo for a few seconds.");
        ImGui::SameLine(0, gap);
        if (ui::SecondaryButton("Cancel (Down arrow)", ImVec2(w, S(36))))
            m_armed = false;
    }

    ImGui::Dummy(ImVec2(0, S(4)));
    DrawStatus(ctx);

    // Keys: single presses only, so holding an arrow can never swap a whole roll by accident.
    if (!ImGui::GetIO().WantTextInput && !ImGui::IsPopupOpen("", ImGuiPopupFlags_AnyPopupId | ImGuiPopupFlags_AnyPopupLevel)) {
        const bool left = ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false);
        const bool right = ImGui::IsKeyPressed(ImGuiKey_RightArrow, false);
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, false)) {
            m_armed = false; // back to normal
        } else if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, false)) {
            if (canDelete) {
                if (!m_armed) {
                    m_armed = true;
                    m_armedPath = e.path;
                } else {
                    DoDelete(plan);
                }
            }
        } else if (m_armed && (left || right)) {
            m_armed = false; // a sideways key while confirming only cancels: no surprise swap
        } else if (left) {
            DoKeep(ctx, plan);
        } else if (right && canSwap) {
            DoSwap(ctx, plan);
        } else if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Z)) {
            DoUndo(plan);
        }
    }
}

} // namespace ps
