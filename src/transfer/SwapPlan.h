#pragma once
#include "scan/FileModel.h"
#include "transfer/Puller.h"

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace ps {

// Swap (v1.2): flip through phone photos; Keep leaves one on the phone, Swap moves it to the PC.
// Pure logic, no UI and no adb, so it can be tested. Time is passed in (seconds, any monotonic clock).
//
// Safety rule: a swapped photo is only ever released for deletion after the PC copy was reported
// verified (OnVerified), and never before the Undo window has passed.
enum class SwapState : uint8_t {
    Pending,  // not decided yet
    Kept,     // stays on the phone
    Copying,  // swap chosen, copy queued, not verified yet
    Verified, // PC copy verified, waiting out the Undo window
    Released, // handed out for deletion from the phone
    Deleted,  // gone from the phone
    Failed,   // copy failed, or the phone delete did not happen; the phone file is untouched or still there
    Trashing, // direct delete chosen (no PC copy), waiting out the Undo window
};

struct SwapItem {
    std::string path; // path on the phone
    uint64_t size = 0;
    int64_t mtime = 0;
    SwapState state = SwapState::Pending;
    double decidedAt = 0;
    bool verified = false; // copy verified (may arrive before the Undo window ends)
    bool released = false; // handed out for deletion; from here Undo is no longer possible
    bool swapped = false;  // Swap or Delete was chosen at least once (even if undone): the Swap flow owns this file's delete
    bool deleteOnly = false; // the current choice is a direct delete (no PC copy)
};

class SwapPlan {
public:
    static constexpr double kDefaultUndoWindow = 10.0; // seconds

    // subfolder = where the PC copies land, relative to the device's backup folder (e.g. "Swap/Images").
    explicit SwapPlan(double undoWindowSeconds = kDefaultUndoWindow, std::string subfolder = "Swap/Images")
        : m_window(undoWindowSeconds), m_subfolder(std::move(subfolder))
    {
    }
    const std::string& Subfolder() const { return m_subfolder; }

    // Replaces the list. Cursor goes to the first item. serial = the phone this list belongs to:
    // deletes are only ever sent to that phone.
    void SetItems(std::vector<SwapItem> items, std::string serial = {});
    void Clear() { SetItems({}); }
    const std::string& Serial() const { return m_serial; }
    size_t Count() const { return m_items.size(); }
    const SwapItem& Item(size_t i) const { return m_items[i]; }
    // Index of the photo on screen, or Count() when everything is decided.
    size_t Cursor() const { return m_cursor; }
    bool Finished() const { return m_cursor >= m_items.size(); }
    // Items decided so far (anything but Pending).
    size_t Decided() const;
    size_t CountIn(SwapState s) const;

    // Decide the photo on screen. No-ops once Finished().
    void Keep(double now);
    // Returns the request to enqueue on the SaveQueue (localRel = <subfolder>/<name>), or nullopt if Finished().
    std::optional<SaveRequest> Swap(double now);

    // Direct delete of the photo on screen: no PC copy. The page asks for a double confirmation first;
    // the file still waits out the Undo window before it leaves the phone. No-op once Finished().
    void Delete(double now);
    bool IsDeleteOnly(const std::string& devicePath) const;

    // Undo the most recent decision. Only possible before the delete was released.
    // Returns the phone path that was undone (the caller can cancel UI state), or nullopt if there is nothing to undo.
    std::optional<std::string> Undo();
    bool CanUndo() const;

    // Queue events. Unknown paths and paths not currently Copying/Verified are ignored, so a verification
    // that arrives after Undo can never cause a delete.
    void OnVerified(const std::string& devicePath);
    void OnFailed(const std::string& devicePath);

    // Phone paths whose Undo window has passed and whose copy is verified. Marks them Released.
    std::vector<std::string> TakeDue(double now);
    // Result of the phone delete for a released batch: what is gone, and the rest is marked Failed.
    void OnDeleteResult(const std::vector<std::string>& released, const std::vector<std::string>& gone);

    bool Tracks(const std::string& devicePath) const { return m_index.count(devicePath) != 0; }
    // True once Swap was chosen for this path (even if undone). The generic "move mode" delete must skip these,
    // otherwise it would bypass the Undo window.
    bool InSwap(const std::string& devicePath) const;
    // Phone paths currently waiting for their copy (so the caller can poll the SaveQueue).
    std::vector<std::string> CopyingPaths() const;
    double UndoWindow() const { return m_window; }

    // Local name used for the PC copy: file name, de-duplicated within this plan.
    std::string LocalNameFor(size_t i) const;

private:
    SwapItem* Find(const std::string& devicePath);

    double m_window;
    std::string m_subfolder;
    std::string m_serial;
    std::vector<SwapItem> m_items;
    std::unordered_map<std::string, size_t> m_index;
    std::vector<std::string> m_names; // unique local file name per item
    std::vector<size_t> m_history;    // decided items, oldest first
    size_t m_cursor = 0;
};

// One SwapPlan per file type (photos, videos, music, ...), each with its own PC subfolder. The type lists
// are independent: a phone path belongs to exactly one category, so a path is never in two plans.
class SwapSet {
public:
    SwapSet();
    SwapPlan& For(Category c) { return m_plans[static_cast<size_t>(c)]; }
    const SwapPlan& For(Category c) const { return m_plans[static_cast<size_t>(c)]; }
    std::vector<SwapPlan>& All() { return m_plans; }
    const std::vector<SwapPlan>& All() const { return m_plans; }

    static const char* Subfolder(Category c);  // "Swap/Videos", ...
    static const char* DisplayName(Category c); // "Photos", "Videos", "APKs & archives", ...

    // True once Swap was chosen for this path in any list (move mode must leave those to the Undo window).
    bool InSwap(const std::string& devicePath) const;
    bool IsDeleteOnly(const std::string& devicePath) const;
    // Any list that has not been dropped yet.
    bool AnyItems() const;

private:
    std::vector<SwapPlan> m_plans;
};

} // namespace ps
