#pragma once
#include "scan/FileModel.h"
#include "screens/IScreen.h"
#include "screens/PreviewKit.h"

#include <array>
#include <string>
#include <vector>

namespace ps {

struct AppContext;
class SwapPlan;

// Swap (v1.2): files pass by one at a time, one type at a time (photos, videos, music, documents, apps, other).
// Left arrow = keep on the phone, right arrow = swap (copy to the PC, verify, then delete from the phone
// after an Undo window). The decisions and the safety rules live in SwapPlan (one per type, see SwapSet);
// App deletes verified swaps from the phone.
class SwapPage final : public IScreen {
public:
    void Draw(AppContext& ctx) override;

private:
    // One list per file type; switching tabs keeps each list and its position.
    struct Slot {
        std::vector<FileEntry> entries; // parallel to the plan (copies: FileStore indices move after deletes)
        bool built = false;
        std::string serial;
    };

    void Build(AppContext& ctx, Category c);
    void DoKeep(AppContext& ctx, SwapPlan& plan);
    void DoSwap(AppContext& ctx, SwapPlan& plan);
    void DoUndo(SwapPlan& plan);
    void DoDelete(SwapPlan& plan);
    void DrawStatus(AppContext& ctx);
    void DrawTabs(AppContext& ctx);

    PreviewKit m_kit;
    std::array<Slot, static_cast<size_t>(Category::Count)> m_slots;
    int m_tab = 0; // the file type shown; same order as Category
    // Direct delete needs two confirmations: the first press arms it for the file on screen, the second deletes.
    // Down, a decision, or a different file on screen disarms it.
    bool m_armed = false;
    std::string m_armedPath;
};

} // namespace ps
