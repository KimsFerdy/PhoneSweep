#pragma once
#include "scan/FileModel.h"
#include "screens/IScreen.h"
#include "screens/PreviewKit.h"

#include <string>
#include <vector>

namespace ps {

struct AppContext;

// Swap (v1.2): phone photos pass by one at a time. Left arrow = keep on the phone,
// right arrow = swap (copy to the PC, verify, then delete from the phone after an Undo window).
// The decisions and the safety rules live in SwapPlan; App deletes verified swaps from the phone.
class SwapPage final : public IScreen {
public:
    void Draw(AppContext& ctx) override;

private:
    void Build(AppContext& ctx);
    void DoKeep(AppContext& ctx);
    void DoSwap(AppContext& ctx);
    void DoUndo(AppContext& ctx);
    void DrawStatus(AppContext& ctx);

    PreviewKit m_kit;
    std::vector<FileEntry> m_entries; // parallel to the plan (copies: FileStore indices move after deletes)
    bool m_built = false;
    std::string m_builtSerial;
};

} // namespace ps
