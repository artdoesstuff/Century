#pragma once

#include "imgui.h"

static void apply_century_theme() {
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding    = 8.0f;
    st.FrameRounding     = 4.0f;
    st.PopupRounding     = 8.0f;
    st.ScrollbarRounding = 4.0f;
    st.GrabRounding      = 4.0f;
    st.TabRounding       = 4.0f;
    st.WindowBorderSize  = 1.0f;
    st.FrameBorderSize   = 0.0f;
    st.WindowPadding     = {14.0f, 12.0f};
    st.FramePadding      = {8.0f,  4.0f};  // reduce vertical pad so widgets don't sit too tall
    st.ItemSpacing       = {8.0f,  5.0f};  // tighter row spacing to compensate for taller TTF line height
    st.ItemInnerSpacing  = {6.0f,  4.0f};
    st.ScrollbarSize     = 10.0f;

    ImVec4* c = st.Colors;
    c[ImGuiCol_WindowBg]           = {0.051f, 0.059f, 0.078f, 1.0f}; // --bg-base
    c[ImGuiCol_ChildBg]            = {0.075f, 0.086f, 0.118f, 1.0f}; // --bg-mid
    c[ImGuiCol_PopupBg]            = {0.102f, 0.118f, 0.161f, 1.0f}; // --bg-surface
    c[ImGuiCol_Border]             = {0.165f, 0.188f, 0.282f, 1.0f}; // --border
    c[ImGuiCol_FrameBg]            = {0.129f, 0.153f, 0.227f, 1.0f}; // --bg-elevated
    c[ImGuiCol_FrameBgHovered]     = {0.153f, 0.180f, 0.259f, 1.0f};
    c[ImGuiCol_FrameBgActive]      = {0.188f, 0.220f, 0.306f, 1.0f};
    c[ImGuiCol_TitleBg]            = {0.051f, 0.059f, 0.078f, 1.0f};
    c[ImGuiCol_TitleBgActive]      = {0.075f, 0.086f, 0.118f, 1.0f};
    c[ImGuiCol_MenuBarBg]          = {0.075f, 0.086f, 0.118f, 1.0f};
    c[ImGuiCol_ScrollbarBg]        = {0.0f,   0.0f,   0.0f,   0.0f};
    c[ImGuiCol_ScrollbarGrab]      = {0.165f, 0.188f, 0.282f, 1.0f};
    c[ImGuiCol_ScrollbarGrabHovered]={0.220f, 0.251f, 0.376f, 1.0f};
    c[ImGuiCol_CheckMark]          = {0.486f, 0.416f, 0.969f, 1.0f}; // accent
    c[ImGuiCol_SliderGrab]         = {0.486f, 0.416f, 0.969f, 1.0f};
    c[ImGuiCol_Button]             = {0.129f, 0.153f, 0.227f, 1.0f};
    c[ImGuiCol_ButtonHovered]      = {0.486f, 0.416f, 0.969f, 0.85f};
    c[ImGuiCol_ButtonActive]       = {0.486f, 0.416f, 0.969f, 1.0f};
    c[ImGuiCol_Header]             = {0.486f, 0.416f, 0.969f, 0.22f};
    c[ImGuiCol_HeaderHovered]      = {0.486f, 0.416f, 0.969f, 0.35f};
    c[ImGuiCol_HeaderActive]       = {0.486f, 0.416f, 0.969f, 0.55f};
    c[ImGuiCol_Separator]          = {0.165f, 0.188f, 0.282f, 1.0f};
    c[ImGuiCol_Tab]                = {0.075f, 0.086f, 0.118f, 1.0f};
    c[ImGuiCol_TabHovered]         = {0.486f, 0.416f, 0.969f, 0.5f};
    c[ImGuiCol_TabActive]          = {0.486f, 0.416f, 0.969f, 1.0f};
    c[ImGuiCol_Text]               = {0.906f, 0.914f, 0.945f, 1.0f}; // --text-primary
    c[ImGuiCol_TextDisabled]       = {0.333f, 0.369f, 0.478f, 1.0f}; // --text-muted
    c[ImGuiCol_NavHighlight]       = {0.486f, 0.416f, 0.969f, 1.0f};
    c[ImGuiCol_ResizeGrip]         = {0.486f, 0.416f, 0.969f, 0.3f};
    c[ImGuiCol_ResizeGripHovered]  = {0.486f, 0.416f, 0.969f, 0.6f};
    c[ImGuiCol_ResizeGripActive]   = {0.486f, 0.416f, 0.969f, 1.0f};
}

static const ImVec4 COL_ACCENT    = {0.486f, 0.416f, 0.969f, 1.0f};
static const ImVec4 COL_GOLD      = {0.788f, 0.659f, 0.298f, 1.0f};
static const ImVec4 COL_GREEN     = {0.243f, 0.812f, 0.557f, 1.0f};
static const ImVec4 COL_RED       = {0.949f, 0.420f, 0.420f, 1.0f};
static const ImVec4 COL_ORANGE    = {0.910f, 0.549f, 0.227f, 1.0f};
static const ImVec4 COL_TEXT_SEC  = {0.541f, 0.576f, 0.698f, 1.0f};
static const ImVec4 COL_TEXT_MUT  = {0.333f, 0.369f, 0.478f, 1.0f};
static const ImVec4 COL_BG_SURF   = {0.102f, 0.118f, 0.161f, 1.0f};
static const ImVec4 COL_BG_ELEV   = {0.129f, 0.153f, 0.227f, 1.0f};

static void accent_button_colors() {
    ImGui::PushStyleColor(ImGuiCol_Button,        COL_ACCENT);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, {0.561f,0.494f,0.976f,1.0f});
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  {0.420f,0.357f,0.847f,1.0f});
}

static void danger_button_colors() {
    ImGui::PushStyleColor(ImGuiCol_Button,        COL_RED);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, {0.957f,0.475f,0.475f,1.0f});
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  {0.800f,0.302f,0.302f,1.0f});
}

static void colored_text(const char* txt, ImVec4 col) {
    ImGui::PushStyleColor(ImGuiCol_Text, col);
    ImGui::TextUnformatted(txt);
    ImGui::PopStyleColor();
}

static void section_header(const char* txt) {
    ImGui::Spacing();
    ImGui::PushStyleColor(ImGuiCol_Text, COL_TEXT_MUT);
    ImGui::TextUnformatted(txt);
    ImGui::PopStyleColor();
    ImGui::Separator();
    ImGui::Spacing();
}
