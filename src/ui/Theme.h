#pragma once
#include <imgui.h>

#include <filesystem>

namespace ps::theme {

// ---- Palette (UI spec §1) ----------------------------------------------------

constexpr ImVec4 Hex(unsigned rgb, float a = 1.0f)
{
    return ImVec4(((rgb >> 16) & 0xFF) / 255.0f, ((rgb >> 8) & 0xFF) / 255.0f, (rgb & 0xFF) / 255.0f, a);
}

// Mutable so the theme can switch between light and dark at runtime (see SetLight()).
// Every name is a plain ImVec4 global; the values live in Theme.cpp.
extern ImVec4 Background;   // page behind the cards
extern ImVec4 Panel;        // sidebar, top bar, big surfaces
extern ImVec4 PanelRaised;  // cards, inputs, secondary buttons
extern ImVec4 PanelHover;
extern ImVec4 Border;
extern ImVec4 Text;
extern ImVec4 TextDim;

extern ImVec4 Accent;
extern ImVec4 AccentDeep;   // big action tiles, pressed states
extern ImVec4 Info;
extern ImVec4 Success;
extern ImVec4 Warning;
extern ImVec4 Danger; // Nuke / delete / uninstall only

extern ImVec4 CatImages;
extern ImVec4 CatVideos;
extern ImVec4 CatMusic;
extern ImVec4 CatDocs;
extern ImVec4 CatArchives;
extern ImVec4 CatOther;
extern ImVec4 CatApps;

// Switches every colour above. Call before Apply().
void SetLight(bool light);
bool IsLight();
// The accent colour with a given alpha (soft highlights that must follow the theme).
inline ImVec4 AccentA(float a) { return ImVec4(Accent.x, Accent.y, Accent.z, a); }
// Alpha for drop shadows: light themes need much softer ones.
float ShadowAlpha();

inline ImU32 U32(const ImVec4& c, float alphaMul = 1.0f) { return ImGui::GetColorU32(ImVec4(c.x, c.y, c.z, c.w * alphaMul)); }
// Same as U32 but ignores style.Alpha (for things drawn during fades that must stay solid).
inline ImU32 U32Raw(const ImVec4& c, float alphaMul = 1.0f) { return ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, c.w * alphaMul)); }
ImVec4 Mix(const ImVec4& a, const ImVec4& b, float t);

// ---- Metrics (unscaled px; multiply by Dpi()) -------------------------------

inline constexpr float FontBase = 15.0f;
inline constexpr float FontSmall = 13.0f;
inline constexpr float FontH2 = 22.0f;
inline constexpr float FontH1 = 30.0f;

inline constexpr float RoundPanel = 14.0f; // soft, card-like corners
inline constexpr float RoundButton = 9.0f;
inline constexpr float Pad = 14.0f;
inline constexpr float PadLarge = 16.0f;
inline constexpr float SidebarWidth = 84.0f; // slim icon rail (icon + short label)
inline constexpr float ActivityWidth = 290.0f; // right-hand activity feed
inline constexpr float ActivityHideBelow = 1280.0f; // window width under which the feed is hidden
inline constexpr float SidebarCollapsedWidth = 56.0f;
inline constexpr float SidebarCollapseBelow = 1100.0f;
inline constexpr float TopBarHeight = 48.0f;
inline constexpr float StatusBarHeight = 30.0f;

// ---- Fonts -----------------------------------------------------------------

struct Fonts {
    ImFont* ui = nullptr;       // Inter Regular + icons
    ImFont* uiStrong = nullptr; // Inter SemiBold + icons (headings, buttons)
    ImFont* mono = nullptr;     // JetBrains Mono + icons (paths, packages, logs)
};

// Loads fonts from `dir`. Falls back to ImGui's default font if files are missing.
Fonts LoadFonts(const std::filesystem::path& dir);
const Fonts& GetFonts();

// Applies colours/metrics for a given scale (DPI scale x user UI scale).
void Apply(float scale);
float Dpi(); // current scale
inline float S(float px) { return px * Dpi(); }

// RAII font push: Font f(GetFonts().uiStrong, FontH2);
class Font {
public:
    Font(ImFont* font, float unscaledSize) { ImGui::PushFont(font, unscaledSize); }
    ~Font() { ImGui::PopFont(); }
    Font(const Font&) = delete;
    Font& operator=(const Font&) = delete;
};

} // namespace ps::theme
