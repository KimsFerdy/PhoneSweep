// Swap: a photo leaves the phone only after its PC copy is verified and the Undo window has passed.
#include "transfer/SwapPlan.h"

#include <doctest/doctest.h>

using namespace ps;

namespace {

SwapPlan MakePlan(std::initializer_list<const char*> paths, double window = 10.0)
{
    SwapPlan p(window);
    std::vector<SwapItem> items;
    for (const char* s : paths) {
        SwapItem i;
        i.path = s;
        i.size = 100;
        items.push_back(i);
    }
    p.SetItems(std::move(items));
    return p;
}

} // namespace

TEST_CASE("Swap builds a request under Swap/Images and advances the cursor")
{
    auto p = MakePlan({ "/sdcard/DCIM/Camera/a.jpg", "/sdcard/DCIM/Camera/b.jpg" });
    const auto req = p.Swap(0);
    REQUIRE(req.has_value());
    CHECK(req->devicePath == "/sdcard/DCIM/Camera/a.jpg");
    CHECK(req->localRel == std::filesystem::path("Swap/Images/a.jpg"));
    CHECK(p.Cursor() == 1);
    CHECK(p.Item(0).state == SwapState::Copying);
}

TEST_CASE("Keep never queues a copy and never releases a delete")
{
    auto p = MakePlan({ "/a.jpg" });
    p.Keep(0);
    CHECK(p.Item(0).state == SwapState::Kept);
    CHECK(p.Finished());
    p.OnVerified("/a.jpg");
    CHECK(p.TakeDue(1000).empty());
}

TEST_CASE("Nothing is released before the copy is verified")
{
    auto p = MakePlan({ "/a.jpg" });
    p.Swap(0);
    CHECK(p.TakeDue(1000).empty()); // window long over, but never verified
    CHECK(p.Item(0).state == SwapState::Copying);
}

TEST_CASE("A failed copy never reaches the delete list")
{
    auto p = MakePlan({ "/a.jpg" });
    p.Swap(0);
    p.OnFailed("/a.jpg");
    p.OnVerified("/a.jpg"); // late or bogus event
    CHECK(p.Item(0).state == SwapState::Failed);
    CHECK(p.TakeDue(1000).empty());
}

TEST_CASE("Verified items wait out the Undo window")
{
    auto p = MakePlan({ "/a.jpg" }, 10.0);
    p.Swap(5.0);
    p.OnVerified("/a.jpg");
    CHECK(p.TakeDue(14.9).empty());
    const auto due = p.TakeDue(15.0);
    REQUIRE(due.size() == 1);
    CHECK(due[0] == "/a.jpg");
    CHECK(p.Item(0).state == SwapState::Released);
    CHECK(p.TakeDue(100).empty()); // only released once
}

TEST_CASE("A slow copy is released as soon as it verifies after the window")
{
    auto p = MakePlan({ "/a.jpg" }, 10.0);
    p.Swap(0);
    CHECK(p.TakeDue(60).empty());
    p.OnVerified("/a.jpg");
    CHECK(p.TakeDue(60).size() == 1);
}

TEST_CASE("Undo inside the window cancels the delete")
{
    auto p = MakePlan({ "/a.jpg", "/b.jpg" });
    p.Swap(0);
    p.OnVerified("/a.jpg");
    const auto undone = p.Undo();
    REQUIRE(undone.has_value());
    CHECK(*undone == "/a.jpg");
    CHECK(p.Cursor() == 0);
    CHECK(p.Item(0).state == SwapState::Pending);
    CHECK(p.TakeDue(1000).empty());
}

TEST_CASE("A verification that arrives after Undo cannot cause a delete")
{
    auto p = MakePlan({ "/a.jpg" });
    p.Swap(0);
    p.Undo();
    p.OnVerified("/a.jpg");
    CHECK(p.Item(0).state == SwapState::Pending);
    CHECK(p.TakeDue(1000).empty());
}

TEST_CASE("Undo is impossible once the delete was released")
{
    auto p = MakePlan({ "/a.jpg" });
    p.Swap(0);
    p.OnVerified("/a.jpg");
    REQUIRE(p.TakeDue(10).size() == 1);
    CHECK_FALSE(p.CanUndo());
    CHECK_FALSE(p.Undo().has_value());
    CHECK(p.Item(0).state == SwapState::Released);
}

TEST_CASE("Undo walks back one decision at a time, Keep included")
{
    auto p = MakePlan({ "/a.jpg", "/b.jpg", "/c.jpg" });
    p.Keep(0);
    p.Swap(1);
    CHECK(p.Cursor() == 2);
    CHECK(p.Undo().value() == "/b.jpg");
    CHECK(p.Undo().value() == "/a.jpg");
    CHECK_FALSE(p.Undo().has_value());
    CHECK(p.Cursor() == 0);
}

TEST_CASE("Delete result: what is gone is Deleted, the rest is Failed and stays on the phone")
{
    auto p = MakePlan({ "/a.jpg", "/b.jpg" });
    p.Swap(0);
    p.Swap(0);
    p.OnVerified("/a.jpg");
    p.OnVerified("/b.jpg");
    const auto due = p.TakeDue(10);
    REQUIRE(due.size() == 2);
    p.OnDeleteResult(due, { "/a.jpg" });
    CHECK(p.Item(0).state == SwapState::Deleted);
    CHECK(p.Item(1).state == SwapState::Failed);
}

TEST_CASE("Same file name from two folders does not overwrite")
{
    auto p = MakePlan({ "/sdcard/DCIM/Camera/IMG_1.jpg", "/sdcard/Pictures/IMG_1.jpg" });
    const auto r1 = p.Swap(0);
    const auto r2 = p.Swap(0);
    REQUIRE(r1.has_value());
    REQUIRE(r2.has_value());
    CHECK(r1->localRel != r2->localRel);
    CHECK(r2->localRel == std::filesystem::path("Swap/Images/IMG_1 (2).jpg"));
}

TEST_CASE("InSwap stays true after Undo so move mode cannot bypass the Undo window")
{
    auto p = MakePlan({ "/a.jpg", "/b.jpg" });
    p.Swap(0);
    p.Undo();
    p.Keep(1);
    CHECK(p.InSwap("/a.jpg"));
    CHECK_FALSE(p.InSwap("/b.jpg"));
    CHECK_FALSE(p.InSwap("/unknown.jpg"));
}

TEST_CASE("Deciding past the end is a no-op")
{
    auto p = MakePlan({ "/a.jpg" });
    p.Keep(0);
    CHECK(p.Finished());
    p.Keep(0);
    CHECK_FALSE(p.Swap(0).has_value());
    CHECK(p.Decided() == 1);
}

TEST_CASE("Each file type copies into its own Swap subfolder")
{
    SwapSet set;
    CHECK(std::string(SwapSet::Subfolder(Category::Images)) == "Swap/Images");
    CHECK(std::string(SwapSet::Subfolder(Category::Videos)) == "Swap/Videos");
    CHECK(std::string(SwapSet::Subfolder(Category::Music)) == "Swap/Music");
    CHECK(std::string(SwapSet::Subfolder(Category::Documents)) == "Swap/Documents");
    CHECK(std::string(SwapSet::Subfolder(Category::Archives)) == "Swap/Apps");
    CHECK(std::string(SwapSet::Subfolder(Category::Other)) == "Swap/Other");

    SwapItem v;
    v.path = "/sdcard/Movies/clip.mp4";
    v.size = 5;
    set.For(Category::Videos).SetItems({ v }, "S1");
    const auto req = set.For(Category::Videos).Swap(0);
    REQUIRE(req.has_value());
    CHECK(req->localRel == std::filesystem::path("Swap/Videos/clip.mp4"));
}

TEST_CASE("SwapSet InSwap sees a swap in any list; lists are independent")
{
    SwapSet set;
    SwapItem a, m;
    a.path = "/sdcard/Download/app.apk";
    m.path = "/sdcard/Music/song.mp3";
    set.For(Category::Archives).SetItems({ a }, "S1");
    set.For(Category::Music).SetItems({ m }, "S1");
    CHECK_FALSE(set.InSwap(a.path));
    set.For(Category::Archives).Swap(0);
    CHECK(set.InSwap(a.path));
    CHECK_FALSE(set.InSwap(m.path));
    CHECK(set.AnyItems());

    // A verified, due apk is released by its own list only.
    set.For(Category::Archives).OnVerified(a.path);
    set.For(Category::Music).OnVerified(a.path); // wrong list: ignored
    CHECK(set.For(Category::Music).TakeDue(100).empty());
    CHECK(set.For(Category::Archives).TakeDue(100).size() == 1);
}

TEST_CASE("Direct delete queues no copy and waits out the Undo window")
{
    auto p = MakePlan({ "/a.jpg", "/b.jpg" }, 10.0);
    p.Delete(5.0);
    CHECK(p.Item(0).state == SwapState::Trashing);
    CHECK(p.IsDeleteOnly("/a.jpg"));
    CHECK(p.InSwap("/a.jpg")); // move mode must leave it to the Undo window
    CHECK(p.CopyingPaths().empty());
    CHECK(p.Cursor() == 1);
    CHECK(p.TakeDue(14.9).empty());
    const auto due = p.TakeDue(15.0);
    REQUIRE(due.size() == 1);
    CHECK(due[0] == "/a.jpg");
    CHECK(p.Item(0).state == SwapState::Released);
    p.OnDeleteResult(due, { "/a.jpg" });
    CHECK(p.Item(0).state == SwapState::Deleted);
}

TEST_CASE("Undo cancels a direct delete before it is released")
{
    auto p = MakePlan({ "/a.jpg" });
    p.Delete(0);
    REQUIRE(p.Undo().has_value());
    CHECK(p.Item(0).state == SwapState::Pending);
    CHECK_FALSE(p.IsDeleteOnly("/a.jpg"));
    CHECK(p.TakeDue(1000).empty());
}

TEST_CASE("A verification event cannot turn a direct delete into a swap, and Delete past the end is a no-op")
{
    auto p = MakePlan({ "/a.jpg" });
    p.Delete(0);
    p.OnVerified("/a.jpg"); // ignored: not Copying
    CHECK(p.Item(0).state == SwapState::Trashing);
    p.Delete(0);
    CHECK(p.Decided() == 1);
}
