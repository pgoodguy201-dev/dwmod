#include "imgui.h"
#include <cstdio>

extern bool g_menu_visible;
extern float g_wep_damage;
extern int   g_wep_mag;
extern float g_wep_rpm;
extern float g_wep_recoil;
extern void  features_apply();
static bool g_style_done = false;
static int g_tab = 0;

// Neverlose 风格：纯黑底 + 细边框 + 紫色强调 + 小圆角
static void apply_nl_style() {
    ImGuiStyle& s = ImGui::GetStyle();
    s.WindowRounding = 6.0f;
    s.ChildRounding = 4.0f;
    s.FrameRounding = 3.0f;
    s.PopupRounding = 4.0f;
    s.GrabRounding = 2.0f;
    s.ScrollbarRounding = 3.0f;
    s.WindowBorderSize = 1.0f;
    s.FrameBorderSize = 0.0f;
    s.WindowPadding = ImVec2(0, 0);
    s.FramePadding = ImVec2(8, 4);
    s.ItemSpacing = ImVec2(8, 6);

    ImVec4* c = s.Colors;
    c[ImGuiCol_WindowBg]       = ImVec4(0.055f, 0.055f, 0.065f, 0.98f);
    c[ImGuiCol_ChildBg]        = ImVec4(0.075f, 0.075f, 0.088f, 1.00f);
    c[ImGuiCol_Border]         = ImVec4(0.20f, 0.20f, 0.24f, 1.00f);
    c[ImGuiCol_Text]           = ImVec4(0.90f, 0.90f, 0.93f, 1.00f);
    c[ImGuiCol_TextDisabled]   = ImVec4(0.45f, 0.45f, 0.50f, 1.00f);
    c[ImGuiCol_FrameBg]        = ImVec4(0.12f, 0.12f, 0.14f, 1.00f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.16f, 0.16f, 0.19f, 1.00f);
    c[ImGuiCol_FrameBgActive]  = ImVec4(0.20f, 0.20f, 0.24f, 1.00f);
    c[ImGuiCol_SliderGrab]     = ImVec4(0.56f, 0.37f, 0.96f, 1.00f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.66f, 0.47f, 1.00f, 1.00f);
    c[ImGuiCol_CheckMark]      = ImVec4(0.56f, 0.37f, 0.96f, 1.00f);
    c[ImGuiCol_Button]         = ImVec4(0.14f, 0.14f, 0.17f, 1.00f);
    c[ImGuiCol_ButtonHovered]  = ImVec4(0.22f, 0.22f, 0.27f, 1.00f);
    c[ImGuiCol_ButtonActive]   = ImVec4(0.56f, 0.37f, 0.96f, 1.00f);
    c[ImGuiCol_Header]         = ImVec4(0.18f, 0.18f, 0.22f, 1.00f);
    c[ImGuiCol_HeaderHovered]  = ImVec4(0.24f, 0.24f, 0.30f, 1.00f);
    c[ImGuiCol_HeaderActive]   = ImVec4(0.56f, 0.37f, 0.96f, 0.85f);
    c[ImGuiCol_Separator]      = ImVec4(0.20f, 0.20f, 0.24f, 1.00f);
}

void draw_fab();

void draw_menu() {
    if (!g_style_done) { apply_nl_style(); g_style_done = true; }

    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f),
                            ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(620, 420), ImGuiCond_Always);
    ImGui::Begin("##dwmod", nullptr,
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoBringToFrontOnFocus);

    // 顶部标题条
    {
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.08f, 0.10f, 1.0f));
        ImGui::BeginChild("##topbar", ImVec2(0, 56), true);
        ImGui::SetCursorPos(ImVec2(16, 14));
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.70f, 0.50f, 1.00f, 1.0f));
        ImGui::Text("DUMMY WAR");
        ImGui::PopStyleColor();
        ImGui::SameLine();
        ImGui::TextDisabled("| mod menu");
        {
            ImGuiIO& iop = ImGui::GetIO();
            ImGui::SameLine();
            ImGui::TextDisabled("m=%.0f,%.0f d=%d", iop.MousePos.x, iop.MousePos.y, (int)iop.MouseDown[0]);
        }
        ImGui::SameLine(ImGui::GetWindowWidth() - 44);
        if (ImGui::Button("x##hide", ImVec2(28, 28))) g_menu_visible = false;
        ImGui::EndChild();
        ImGui::PopStyleColor();
    }

    // 左侧标签
    ImGui::BeginChild("##tabs", ImVec2(150, 0), true);
    const char* tabs[] = { "人物", "武器", "视觉", "杂项" };
    for (int i = 0; i < 4; i++) {
        bool sel = (g_tab == i);
        if (sel) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.56f, 0.37f, 0.96f, 0.85f));
        if (ImGui::Button(tabs[i], ImVec2(-1, 42))) g_tab = i;
        if (sel) ImGui::PopStyleColor();
    }
    ImGui::EndChild();

    ImGui::SameLine();
    ImGui::BeginChild("##content", ImVec2(0, 0), true);
    static bool demo_bool = false;
    static float demo_slider = 1.0f;
    ImGui::Spacing();
    if (g_tab == 0) {
        ImGui::TextDisabled("人物");
        ImGui::Separator();
        ImGui::Checkbox("预览开关", &demo_bool);
        ImGui::SliderFloat("预览数值", &demo_slider, 0.0f, 10.0f, "%.2f");
    } else if (g_tab == 1) {
        ImGui::TextDisabled("武器");
        ImGui::Separator();
        ImGui::SliderFloat("伤害倍率", &g_wep_damage, 0.5f, 20.0f, "x%.1f");
        ImGui::SliderInt("弹匣容量", &g_wep_mag, -1, 200);
        ImGui::SliderFloat("射速倍率", &g_wep_rpm, 0.5f, 10.0f, "x%.1f");
        ImGui::SliderFloat("后坐力倍率", &g_wep_recoil, 0.0f, 3.0f, "x%.2f");
        ImGui::Spacing();
        if (ImGui::Button("应用到所有武器", ImVec2(-1, 38))) features_apply();
        ImGui::TextDisabled("弹匣 -1 = 不修改");
    } else if (g_tab == 2) {
        ImGui::TextDisabled("视觉");
        ImGui::Separator();
        ImGui::Text("占位");
    } else {
        ImGui::TextDisabled("杂项");
        ImGui::Separator();
        ImGui::Text("占位");
    }
    ImGui::EndChild();

    ImGui::End();
}

// ===== 可拖动悬浮球 =====
static ImVec2 g_fab_pos = ImVec2(70, 320);
static bool g_fab_drag = false;
static ImVec2 g_fab_drag_start = ImVec2(0, 0);

void draw_fab() {
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(g_fab_pos, ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(64, 64), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##fab", nullptr,
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBringToFrontOnFocus);

    ImGui::InvisibleButton("##fabbtn", ImVec2(64, 64));
    bool active = ImGui::IsItemActive();
    bool activated = ImGui::IsItemActivated();
    bool deactivated = ImGui::IsItemDeactivated();

    if (activated) { g_fab_drag = false; g_fab_drag_start = io.MousePos; }
    if (active) {
        ImVec2 d(io.MousePos.x - g_fab_drag_start.x, io.MousePos.y - g_fab_drag_start.y);
        if (d.x * d.x + d.y * d.y > 36.0f) g_fab_drag = true;
        if (g_fab_drag) { g_fab_pos.x += io.MouseDelta.x; g_fab_pos.y += io.MouseDelta.y; }
    }
    if (deactivated && !g_fab_drag) g_menu_visible = !g_menu_visible;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 c(g_fab_pos.x + 32, g_fab_pos.y + 32);
    ImU32 bg = g_menu_visible ? IM_COL32(143, 94, 245, 235) : IM_COL32(40, 40, 48, 235);
    ImU32 edge = IM_COL32(180, 150, 255, 255);
    dl->AddCircleFilled(c, 30.0f, bg, 32);
    dl->AddCircle(c, 30.0f, edge, 32, 2.0f);
    const char* txt = "NL";
    ImVec2 ts = ImGui::CalcTextSize(txt);
    dl->AddText(ImVec2(c.x - ts.x / 2, c.y - ts.y / 2), IM_COL32(255, 255, 255, 255), txt);

    ImGui::End();
    ImGui::PopStyleVar();
}
