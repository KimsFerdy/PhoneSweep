#include "ui/Theme.h"

#include "util/Log.h"
#include "util/Utf8.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace ps::theme {

ImVec4 Background, Panel, PanelRaised, PanelHover, Border, Text, TextDim;
ImVec4 Accent, AccentDeep, Info, Success, Warning, Danger;
ImVec4 CatImages, CatVideos, CatMusic, CatDocs, CatArchives, CatOther, CatApps;

namespace {
Fonts g_fonts;
float g_scale = 1.0f;
bool g_light = false;
} // namespace

void SetLight(bool light)
{
    g_light = light;
    if (light) { // soft teal-and-white, cards float on a barely tinted page
        Background = Hex(0xF3F8F8);
        Panel = Hex(0xFFFFFF);
        PanelRaised = Hex(0xFFFFFF);
        PanelHover = Hex(0xE6F1F1);
        Border = Hex(0xDDE9E9);
        Text = Hex(0x10213F);
        TextDim = Hex(0x75869C);
        Accent = Hex(0x2A9A9D);
        AccentDeep = Hex(0x0E7C7B);
        Info = Hex(0x3B7DDD);
        Success = Hex(0x23A862);
        Warning = Hex(0xD9961F);
        Danger = Hex(0xE5484D);
        CatImages = Hex(0x3B7DDD);
        CatVideos = Hex(0x8B5CF6);
        CatMusic = Hex(0xE8588A);
        CatDocs = Hex(0xD9961F);
        CatArchives = Hex(0x23A862);
        CatOther = Hex(0x75869C);
        CatApps = Hex(0x2A9A9D);
    } else {
        Background = Hex(0x0F1115);
        Panel = Hex(0x161A20);
        PanelRaised = Hex(0x1D222A);
        PanelHover = Hex(0x232933);
        Border = Hex(0x2A303A);
        Text = Hex(0xE6E9EF);
        TextDim = Hex(0x8A93A3);
        Accent = Hex(0x3DD6C6);
        AccentDeep = Hex(0x1FA99B);
        Info = Hex(0x5AA9FF);
        Success = Hex(0x4CD07D);
        Warning = Hex(0xF2B84B);
        Danger = Hex(0xFF5C5C);
        CatImages = Hex(0x5AA9FF);
        CatVideos = Hex(0xB07CFF);
        CatMusic = Hex(0xFF8FB1);
        CatDocs = Hex(0xF2B84B);
        CatArchives = Hex(0x4CD07D);
        CatOther = Hex(0x8A93A3);
        CatApps = Hex(0x3DD6C6);
    }
}

bool IsLight() { return g_light; }
float ShadowAlpha() { return g_light ? 0.10f : 0.35f; }

namespace {
struct InitPalette { InitPalette() { SetLight(false); } } g_initPalette;
} // namespace

ImVec4 Mix(const ImVec4& a, const ImVec4& b, float t)
{
    return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t);
}

const Fonts& GetFonts() { return g_fonts; }
float Dpi() { return g_scale; }

Fonts LoadFonts(const std::filesystem::path& dir)
{
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();

    auto load = [&](const wchar_t* file) -> ImFont* {
        const auto path = dir / file;
        std::error_code ec;
        if (!std::filesystem::is_regular_file(path, ec)) {
            LogWarn("Font missing: {}", Narrow(path.wstring()));
            return nullptr;
        }
        ImFontConfig cfg;
        cfg.OversampleH = 2; // ignored by FreeType, harmless
        ImFont* f = io.Fonts->AddFontFromFileTTF(Narrow(path.wstring()).c_str(), FontBase, &cfg);
        if (!f)
            return nullptr;

        // Merge the icon font into every face so icons can sit inline in any text.
        const auto iconPath = dir / L"fa-solid-900.ttf";
        if (std::filesystem::is_regular_file(iconPath, ec)) {
            ImFontConfig icfg;
            icfg.MergeMode = true;
            icfg.GlyphMinAdvanceX = FontBase * 1.25f; // fixed-width icons line up in lists
            icfg.GlyphOffset = ImVec2(0.0f, 0.5f);
            io.Fonts->AddFontFromFileTTF(Narrow(iconPath.wstring()).c_str(), FontBase * 0.92f, &icfg);
        }

        // System fallbacks for file names: emoji, symbols, and scripts Inter lacks.
        // Glyphs load on demand (ImGui 1.92+), so unused fallbacks cost nothing.
        wchar_t winDir[MAX_PATH];
        if (GetWindowsDirectoryW(winDir, MAX_PATH)) {
            const auto fontsDir = std::filesystem::path(winDir) / L"Fonts";
            for (const wchar_t* fallback : { L"seguiemj.ttf", L"seguisym.ttf", L"segoeui.ttf", L"msyh.ttc", L"Nirmala.ttc" }) {
                const auto fp = fontsDir / fallback;
                if (!std::filesystem::is_regular_file(fp, ec))
                    continue;
                ImFontConfig fcfg;
                fcfg.MergeMode = true;
                io.Fonts->AddFontFromFileTTF(Narrow(fp.wstring()).c_str(), FontBase, &fcfg);
            }
        }
        return f;
    };

    g_fonts.ui = load(L"Inter-Regular.ttf");
    g_fonts.uiStrong = load(L"Inter-SemiBold.ttf");
    g_fonts.mono = load(L"JetBrainsMono-Regular.ttf");

    if (!g_fonts.ui) {
        ImFont* def = io.Fonts->AddFontDefault();
        g_fonts.ui = def;
    }
    if (!g_fonts.uiStrong)
        g_fonts.uiStrong = g_fonts.ui;
    if (!g_fonts.mono)
        g_fonts.mono = g_fonts.ui;
    io.FontDefault = g_fonts.ui;
    return g_fonts;
}

void Apply(float scale)
{
    g_scale = scale;

    ImGuiStyle style; // start from defaults so repeated Apply() calls don't compound scaling
    if (g_light)
        ImGui::StyleColorsLight(&style);
    else
        ImGui::StyleColorsDark(&style);

    style.WindowPadding = ImVec2(Pad, Pad);
    style.FramePadding = ImVec2(10.0f, 6.0f);
    style.CellPadding = ImVec2(8.0f, 6.0f);
    style.ItemSpacing = ImVec2(10.0f, 8.0f);
    style.ItemInnerSpacing = ImVec2(8.0f, 6.0f);
    style.IndentSpacing = 18.0f;
    style.ScrollbarSize = 12.0f;
    style.GrabMinSize = 10.0f;

    style.WindowRounding = RoundPanel;
    style.ChildRounding = RoundPanel;
    style.PopupRounding = RoundPanel;
    style.FrameRounding = RoundButton;
    style.GrabRounding = RoundButton;
    style.ScrollbarRounding = 6.0f;
    style.TabRounding = RoundButton;

    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
    style.PopupBorderSize = 1.0f;
    style.FrameBorderSize = g_light ? 1.0f : 0.0f;
    style.TabBorderSize = 0.0f;
    style.SeparatorTextBorderSize = 1.0f;
    style.WindowMenuButtonPosition = ImGuiDir_None;

    style.ScaleAllSizes(scale);
    style.FontSizeBase = FontBase;
    style.FontScaleDpi = scale;

    ImVec4* c = style.Colors;
    c[ImGuiCol_Text] = Text;
    c[ImGuiCol_TextDisabled] = TextDim;
    c[ImGuiCol_WindowBg] = Background;
    c[ImGuiCol_ChildBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_PopupBg] = PanelRaised;
    c[ImGuiCol_Border] = Border;
    c[ImGuiCol_BorderShadow] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_FrameBg] = PanelRaised;
    c[ImGuiCol_FrameBgHovered] = PanelHover;
    c[ImGuiCol_FrameBgActive] = Mix(PanelHover, Accent, g_light ? 0.12f : 0.15f);
    c[ImGuiCol_TitleBg] = Panel;
    c[ImGuiCol_TitleBgActive] = Panel;
    c[ImGuiCol_TitleBgCollapsed] = Panel;
    c[ImGuiCol_MenuBarBg] = Panel;
    c[ImGuiCol_ScrollbarBg] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ScrollbarGrab] = Border;
    c[ImGuiCol_ScrollbarGrabHovered] = Mix(Border, TextDim, 0.4f);
    c[ImGuiCol_ScrollbarGrabActive] = TextDim;
    c[ImGuiCol_CheckMark] = g_light ? Hex(0xFFFFFF) : Background;
    c[ImGuiCol_CheckboxSelectedBg] = Accent; // filled teal box with a dark tick
    c[ImGuiCol_InputTextCursor] = Accent;
    c[ImGuiCol_TextLink] = Info;
    c[ImGuiCol_SliderGrab] = Accent;
    c[ImGuiCol_SliderGrabActive] = Mix(Accent, Text, 0.3f);
    c[ImGuiCol_Button] = PanelRaised;
    c[ImGuiCol_ButtonHovered] = PanelHover;
    c[ImGuiCol_ButtonActive] = Mix(PanelHover, Accent, 0.2f);
    c[ImGuiCol_Header] = AccentA(0.14f);
    c[ImGuiCol_HeaderHovered] = AccentA(0.10f);
    c[ImGuiCol_HeaderActive] = AccentA(0.20f);
    c[ImGuiCol_Separator] = Border;
    c[ImGuiCol_SeparatorHovered] = Accent;
    c[ImGuiCol_SeparatorActive] = Accent;
    c[ImGuiCol_ResizeGrip] = ImVec4(0, 0, 0, 0);
    c[ImGuiCol_ResizeGripHovered] = AccentA(0.4f);
    c[ImGuiCol_ResizeGripActive] = Accent;
    c[ImGuiCol_Tab] = Panel;
    c[ImGuiCol_TabHovered] = PanelHover;
    c[ImGuiCol_TabSelected] = PanelRaised;
    c[ImGuiCol_TabSelectedOverline] = Accent;
    c[ImGuiCol_TabDimmed] = Panel;
    c[ImGuiCol_TabDimmedSelected] = PanelRaised;
    c[ImGuiCol_TabDimmedSelectedOverline] = Border;
    c[ImGuiCol_DockingPreview] = AccentA(0.35f);
    c[ImGuiCol_DockingEmptyBg] = Background;
    c[ImGuiCol_PlotHistogram] = Accent;
    c[ImGuiCol_TableHeaderBg] = g_light ? Mix(Panel, Accent, 0.06f) : Panel;
    c[ImGuiCol_TableBorderStrong] = Border;
    c[ImGuiCol_TableBorderLight] = ImVec4(Border.x, Border.y, Border.z, 0.6f);
    c[ImGuiCol_TableRowBg] = Panel; // tables read as white cards on the pale page
    c[ImGuiCol_TableRowBgAlt] = g_light ? Mix(Panel, Accent, 0.035f) : Mix(Panel, Text, 0.02f);
    c[ImGuiCol_TextSelectedBg] = AccentA(0.30f);
    c[ImGuiCol_NavCursor] = Accent;
    c[ImGuiCol_ModalWindowDimBg] = g_light ? Hex(0x10213F, 0.35f) : Hex(0x000000, 0.55f);

    ImGui::GetStyle() = style;
}

} // namespace ps::theme
