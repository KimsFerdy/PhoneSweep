#include "transfer/SwapPlan.h"

#include <algorithm>
#include <unordered_set>

namespace ps {

namespace {

std::string BaseName(const std::string& path)
{
    const auto slash = path.find_last_of('/');
    return slash == std::string::npos ? path : path.substr(slash + 1);
}

} // namespace

void SwapPlan::SetItems(std::vector<SwapItem> items, std::string serial)
{
    m_serial = std::move(serial);
    m_items = std::move(items);
    m_index.clear();
    m_history.clear();
    m_names.clear();
    m_cursor = 0;

    std::unordered_set<std::string> used;
    m_names.reserve(m_items.size());
    for (size_t i = 0; i < m_items.size(); ++i) {
        m_items[i].state = SwapState::Pending;
        m_items[i].verified = m_items[i].released = m_items[i].swapped = m_items[i].deleteOnly = false;
        m_index[m_items[i].path] = i;

        // Two photos can share a name (IMG_0001.jpg in different folders): keep both, never overwrite.
        std::string name = BaseName(m_items[i].path);
        if (!used.insert(name).second) {
            const auto dot = name.find_last_of('.');
            const std::string stem = dot == std::string::npos ? name : name.substr(0, dot);
            const std::string ext = dot == std::string::npos ? std::string() : name.substr(dot);
            for (int n = 2;; ++n) {
                std::string cand = stem + " (" + std::to_string(n) + ")" + ext;
                if (used.insert(cand).second) {
                    name = std::move(cand);
                    break;
                }
            }
        }
        m_names.push_back(std::move(name));
    }
}

size_t SwapPlan::Decided() const
{
    return static_cast<size_t>(std::count_if(m_items.begin(), m_items.end(), [](const SwapItem& i) { return i.state != SwapState::Pending; }));
}

size_t SwapPlan::CountIn(SwapState s) const
{
    return static_cast<size_t>(std::count_if(m_items.begin(), m_items.end(), [s](const SwapItem& i) { return i.state == s; }));
}

void SwapPlan::Keep(double now)
{
    if (Finished())
        return;
    auto& it = m_items[m_cursor];
    it.state = SwapState::Kept;
    it.decidedAt = now;
    m_history.push_back(m_cursor);
    ++m_cursor;
}

std::optional<SaveRequest> SwapPlan::Swap(double now)
{
    if (Finished())
        return std::nullopt;
    auto& it = m_items[m_cursor];
    it.state = SwapState::Copying;
    it.decidedAt = now;
    it.verified = false;
    it.swapped = true;
    it.deleteOnly = false;

    SaveRequest req;
    req.devicePath = it.path;
    req.size = it.size;
    req.mtime = it.mtime;
    req.localRel = std::filesystem::path(m_subfolder) / m_names[m_cursor];
    req.kind = "file";

    m_history.push_back(m_cursor);
    ++m_cursor;
    return req;
}

void SwapPlan::Delete(double now)
{
    if (Finished())
        return;
    auto& it = m_items[m_cursor];
    it.state = SwapState::Trashing;
    it.decidedAt = now;
    it.verified = false;
    it.swapped = true;
    it.deleteOnly = true;
    m_history.push_back(m_cursor);
    ++m_cursor;
}

bool SwapPlan::IsDeleteOnly(const std::string& devicePath) const
{
    const auto it = m_index.find(devicePath);
    return it != m_index.end() && m_items[it->second].deleteOnly;
}

bool SwapPlan::CanUndo() const
{
    if (m_history.empty())
        return false;
    const auto& it = m_items[m_history.back()];
    return !it.released && it.state != SwapState::Pending;
}

std::optional<std::string> SwapPlan::Undo()
{
    if (!CanUndo())
        return std::nullopt;
    const size_t idx = m_history.back();
    m_history.pop_back();
    auto& it = m_items[idx];
    it.state = SwapState::Pending;
    it.verified = false;
    it.deleteOnly = false;
    m_cursor = idx;
    // A copy that is still running or finishes later is harmless: the state is Pending, so OnVerified is ignored
    // and the phone file is never released. The PC copy simply stays.
    return it.path;
}

SwapItem* SwapPlan::Find(const std::string& devicePath)
{
    const auto it = m_index.find(devicePath);
    return it == m_index.end() ? nullptr : &m_items[it->second];
}

void SwapPlan::OnVerified(const std::string& devicePath)
{
    auto* it = Find(devicePath);
    if (!it || it->state != SwapState::Copying)
        return;
    it->state = SwapState::Verified;
    it->verified = true;
}

void SwapPlan::OnFailed(const std::string& devicePath)
{
    auto* it = Find(devicePath);
    if (!it || it->state != SwapState::Copying)
        return;
    it->state = SwapState::Failed;
}

std::vector<std::string> SwapPlan::TakeDue(double now)
{
    std::vector<std::string> due;
    for (auto& it : m_items) {
        // A swap needs its PC copy verified first; a direct delete has no copy and only waits out the Undo window.
        const bool ready = (it.state == SwapState::Verified && it.verified) || (it.state == SwapState::Trashing && it.deleteOnly);
        if (!ready)
            continue;
        if (now - it.decidedAt < m_window)
            continue;
        it.state = SwapState::Released;
        it.released = true;
        due.push_back(it.path);
    }
    return due;
}

void SwapPlan::OnDeleteResult(const std::vector<std::string>& released, const std::vector<std::string>& gone)
{
    const std::unordered_set<std::string> goneSet(gone.begin(), gone.end());
    for (const auto& p : released) {
        auto* it = Find(p);
        if (!it || it->state != SwapState::Released)
            continue;
        it->state = goneSet.count(p) ? SwapState::Deleted : SwapState::Failed;
    }
}

bool SwapPlan::InSwap(const std::string& devicePath) const
{
    const auto it = m_index.find(devicePath);
    return it != m_index.end() && m_items[it->second].swapped;
}

std::vector<std::string> SwapPlan::CopyingPaths() const
{
    std::vector<std::string> out;
    for (const auto& it : m_items)
        if (it.state == SwapState::Copying)
            out.push_back(it.path);
    return out;
}

std::string SwapPlan::LocalNameFor(size_t i) const
{
    return i < m_names.size() ? m_names[i] : std::string();
}

SwapSet::SwapSet()
{
    const size_t n = static_cast<size_t>(Category::Count);
    m_plans.reserve(n);
    for (size_t i = 0; i < n; ++i)
        m_plans.emplace_back(SwapPlan::kDefaultUndoWindow, Subfolder(static_cast<Category>(i)));
}

const char* SwapSet::Subfolder(Category c)
{
    switch (c) {
    case Category::Images: return "Swap/Images";
    case Category::Videos: return "Swap/Videos";
    case Category::Music: return "Swap/Music";
    case Category::Documents: return "Swap/Documents";
    case Category::Archives: return "Swap/Apps";
    default: return "Swap/Other";
    }
}

const char* SwapSet::DisplayName(Category c)
{
    switch (c) {
    case Category::Images: return "Photos";
    case Category::Videos: return "Videos";
    case Category::Music: return "Music";
    case Category::Documents: return "Documents";
    case Category::Archives: return "Apps & archives";
    default: return "Other files";
    }
}

bool SwapSet::InSwap(const std::string& devicePath) const
{
    for (const auto& p : m_plans)
        if (p.InSwap(devicePath))
            return true;
    return false;
}

bool SwapSet::IsDeleteOnly(const std::string& devicePath) const
{
    for (const auto& p : m_plans)
        if (p.IsDeleteOnly(devicePath))
            return true;
    return false;
}

bool SwapSet::AnyItems() const
{
    for (const auto& p : m_plans)
        if (p.Count() > 0)
            return true;
    return false;
}

} // namespace ps
