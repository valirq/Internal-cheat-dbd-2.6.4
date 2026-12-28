#pragma once

#include "CheatCore.h"
#include "KittycheatLogo.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <unordered_map>

inline void ApplyCustomTheme()
{
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 7.0f;
    style.ChildRounding = 6.0f;
    style.FrameRounding = 5.0f;
    style.PopupRounding = 6.0f;
    style.ScrollbarRounding = 6.0f;
    style.GrabRounding = 5.0f;
    style.TabRounding = 5.0f;
    style.WindowPadding = ImVec2(12.0f, 10.0f);
    style.FramePadding = ImVec2(9.0f, 6.0f);
    style.ItemSpacing = ImVec2(8.0f, 7.0f);
    style.ItemInnerSpacing = ImVec2(7.0f, 5.0f);
    style.IndentSpacing = 14.0f;
    style.ScrollbarSize = 10.0f;
    style.GrabMinSize = 12.0f;
    style.WindowBorderSize = 1.0f;
    style.ChildBorderSize = 1.0f;
    style.FrameBorderSize = 0.0f;
    style.PopupBorderSize = 1.0f;
    style.AntiAliasedLines = true;
    style.AntiAliasedFill = true;

    ImVec4* c = style.Colors;
    c[ImGuiCol_Text] = ImVec4(0.91f, 0.93f, 0.96f, 1.00f);
    c[ImGuiCol_TextDisabled] = ImVec4(0.48f, 0.52f, 0.58f, 1.00f);
    c[ImGuiCol_WindowBg] = ImVec4(0.055f, 0.063f, 0.078f, 1.00f);
    c[ImGuiCol_ChildBg] = ImVec4(0.070f, 0.080f, 0.098f, 1.00f);
    c[ImGuiCol_PopupBg] = ImVec4(0.080f, 0.091f, 0.110f, 0.99f);
    c[ImGuiCol_Border] = ImVec4(0.16f, 0.19f, 0.23f, 0.85f);
    c[ImGuiCol_FrameBg] = ImVec4(0.105f, 0.120f, 0.145f, 1.00f);
    c[ImGuiCol_FrameBgHovered] = ImVec4(0.14f, 0.17f, 0.21f, 1.00f);
    c[ImGuiCol_FrameBgActive] = ImVec4(0.17f, 0.21f, 0.26f, 1.00f);
    c[ImGuiCol_TitleBg] = ImVec4(0.045f, 0.052f, 0.065f, 1.00f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.060f, 0.072f, 0.090f, 1.00f);
    c[ImGuiCol_CheckMark] = ImVec4(0.39f, 0.66f, 0.91f, 1.00f);
    c[ImGuiCol_SliderGrab] = ImVec4(0.34f, 0.59f, 0.84f, 1.00f);
    c[ImGuiCol_SliderGrabActive] = ImVec4(0.47f, 0.72f, 0.94f, 1.00f);
    c[ImGuiCol_Button] = ImVec4(0.105f, 0.125f, 0.155f, 1.00f);
    c[ImGuiCol_ButtonHovered] = ImVec4(0.16f, 0.21f, 0.27f, 1.00f);
    c[ImGuiCol_ButtonActive] = ImVec4(0.20f, 0.28f, 0.36f, 1.00f);
    c[ImGuiCol_Header] = ImVec4(0.13f, 0.18f, 0.23f, 1.00f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.17f, 0.24f, 0.31f, 1.00f);
    c[ImGuiCol_HeaderActive] = ImVec4(0.20f, 0.29f, 0.38f, 1.00f);
    c[ImGuiCol_Separator] = ImVec4(0.16f, 0.19f, 0.23f, 0.85f);
    c[ImGuiCol_SeparatorHovered] = ImVec4(0.31f, 0.51f, 0.70f, 1.00f);
    c[ImGuiCol_SeparatorActive] = ImVec4(0.39f, 0.64f, 0.86f, 1.00f);
    c[ImGuiCol_ResizeGrip] = ImVec4(0.30f, 0.49f, 0.66f, 0.25f);
    c[ImGuiCol_ResizeGripHovered] = ImVec4(0.34f, 0.59f, 0.82f, 0.70f);
    c[ImGuiCol_ResizeGripActive] = ImVec4(0.42f, 0.68f, 0.91f, 0.90f);
    c[ImGuiCol_Tab] = ImVec4(0.075f, 0.088f, 0.108f, 1.00f);
    c[ImGuiCol_TabHovered] = ImVec4(0.17f, 0.24f, 0.31f, 1.00f);
    c[ImGuiCol_TabActive] = ImVec4(0.13f, 0.19f, 0.25f, 1.00f);
    c[ImGuiCol_TabUnfocused] = ImVec4(0.055f, 0.065f, 0.080f, 1.00f);
    c[ImGuiCol_TabUnfocusedActive] = ImVec4(0.095f, 0.12f, 0.15f, 1.00f);
}

namespace MenuAnimation
{
    inline float Clamp01(float value)
    {
        return (std::max)(0.0f, (std::min)(1.0f, value));
    }

    inline float Ease(float current, float target, float speed)
    {
        const float dt = ImGui::GetIO().DeltaTime;
        const float amount = Clamp01(dt * speed);
        return current + (target - current) * amount;
    }

    inline float SmoothStep(float value)
    {
        value = Clamp01(value);
        return value * value * (3.0f - 2.0f * value);
    }

    inline ImVec4 Lerp(const ImVec4& a, const ImVec4& b, float t)
    {
        return ImVec4(
            a.x + (b.x - a.x) * t,
            a.y + (b.y - a.y) * t,
            a.z + (b.z - a.z) * t,
            a.w + (b.w - a.w) * t);
    }

    inline float& Value(ImGuiID id, float initial = 0.0f)
    {
        static std::unordered_map<ImGuiID, float> values;
        auto it = values.find(id);
        if (it == values.end())
            it = values.emplace(id, initial).first;
        return it->second;
    }

    inline float Animate(ImGuiID id, bool active, float speed = 12.0f)
    {
        float& value = Value(id, active ? 1.0f : 0.0f);
        value = Ease(value, active ? 1.0f : 0.0f, speed);
        return value;
    }
}

namespace MenuState
{
    inline int selectedPage = 0;
}

namespace MenuHelpers
{
    inline void SectionHeader(const char* title)
    {
        ImGui::PushID(title);
        ImGui::Spacing();

        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.72f, 0.74f, 0.78f, 1.0f));
        ImGui::TextUnformatted(UiText(title));
        ImGui::PopStyleColor();

        ImGui::Spacing();
        ImGui::PushStyleColor(ImGuiCol_Separator, ImVec4(0.20f, 0.20f, 0.25f, 0.70f));
        ImGui::Separator();
        ImGui::PopStyleColor();
        ImGui::Spacing();

        ImGui::PopID();
    }

    inline void BeginCard(const char* label, const char* id, float height)
    {
        ImGui::PushID(id ? id : label);
        const ImVec2 pos = ImGui::GetCursorScreenPos();
        const ImVec2 size(ImGui::GetContentRegionAvail().x, height);
        const bool hovered = ImGui::IsMouseHoveringRect(pos, ImVec2(pos.x + size.x, pos.y + size.y));
        const ImGuiID animationId = ImGui::GetID("##card_hover");
        const float hover = MenuAnimation::Animate(animationId, hovered, 13.0f);

        const ImVec4 normalBg(0.075f, 0.078f, 0.095f, 1.0f);
        const ImVec4 hoveredBg(0.110f, 0.108f, 0.140f, 1.0f);

        ImGui::PushStyleColor(ImGuiCol_ChildBg, MenuAnimation::Lerp(normalBg, hoveredBg, hover));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.16f + hover * 0.05f, 0.20f + hover * 0.05f,
            0.25f + hover * 0.07f, 0.55f + hover * 0.35f));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 6.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 4.0f));

        ImGui::BeginChild("##card", ImVec2(0.0f, height), true,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    }

    inline void EndCard()
    {
        ImGui::EndChild();
        ImGui::PopStyleVar(3);
        ImGui::PopStyleColor(2);
        ImGui::PopID();
    }

    inline float MeasureWrappedTextHeight(const char* text, float width)
    {
        const char* visibleText = UiText(text);
        return ImGui::CalcTextSize(visibleText, nullptr, false,
            (std::max)(1.0f, width)).y;
    }

    inline float GetInlineLabelWidth(float contentWidth)
    {
        const float desired = contentWidth * 0.38f;
        return (std::clamp)(desired, 120.0f,
            (std::max)(120.0f, contentWidth - 150.0f));
    }

    inline bool AnimatedButton(const char* label, const ImVec2& size)
    {
        const char* visibleLabel = UiText(label);
        const ImVec2 cursor = ImGui::GetCursorScreenPos();
        const ImVec2 textSize = ImGui::CalcTextSize(visibleLabel);
        const ImVec2 framePadding = ImGui::GetStyle().FramePadding;
        ImVec2 hitSize = size;
        if (hitSize.x <= 0.0f) hitSize.x = textSize.x + framePadding.x * 2.0f;
        if (hitSize.y <= 0.0f) hitSize.y = textSize.y + framePadding.y * 2.0f;
        const bool hovered = ImGui::IsMouseHoveringRect(
            cursor, ImVec2(cursor.x + hitSize.x, cursor.y + hitSize.y));
        const ImGuiID animationId = ImGui::GetID(label);
        const float hover = MenuAnimation::Animate(animationId, hovered, 18.0f);
        const bool pressed = ImGui::Button(visibleLabel, size);
        if (hover > 0.01f) {
            ImGui::GetWindowDrawList()->AddRect(
                ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                ImGui::GetColorU32(ImVec4(0.39f, 0.64f, 0.86f, hover * 0.65f)),
                6.0f, 0, 1.0f + hover * 0.45f);
        }
        return pressed;
    }

    inline void FeatureBindCard(
        const char* label,
        bool* plainEnabled,
        std::atomic<bool>* atomicEnabled,
        std::atomic<int>* bindKey,
        std::atomic<bool>* captureBind,
        std::atomic<bool>* waitRelease,
        const std::string& bindName,
        const char* cardId,
        bool survivorOnly = false)
    {
        if ((!plainEnabled && !atomicEnabled) || !bindKey || !captureBind || !waitRelease)
            return;

        constexpr float switchW = 36.0f;
        constexpr float switchH = 19.0f;
        constexpr float gearW = 30.0f;
        const float parentContentWidth = (std::max)(120.0f,
            ImGui::GetContentRegionAvail().x - ImGui::GetStyle().WindowPadding.x * 2.0f - 2.0f);
        const float leftTextWidth = (std::max)(100.0f,
            parentContentWidth - switchW - gearW - 8.0f - 28.0f);
        const float labelHeight = MeasureWrappedTextHeight(label, leftTextWidth);
        const float cardHeight = (std::max)(48.0f, labelHeight + 34.0f);

        BeginCard(label, cardId, cardHeight);
        const bool enabled = atomicEnabled
            ? atomicEnabled->load(std::memory_order_acquire)
            : *plainEnabled;

        ImGui::SetCursorPos(ImVec2(10.0f, 5.0f));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + leftTextWidth);
        ImGui::TextUnformatted(UiText(label));
        ImGui::PopTextWrapPos();
        ImGui::SetCursorPos(ImVec2(10.0f, 5.0f + labelHeight + 2.0f));
        ImGui::TextDisabled(UiText("Hold: %s"), UiText(bindName.c_str()));

        const float right = ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x;
        const float controlsY = (cardHeight - switchH) * 0.5f;
        ImGui::SetCursorPos(ImVec2(right - gearW - switchW - 8.0f, controlsY));
        ImGui::InvisibleButton("##feature_switch", ImVec2(switchW, switchH));
        const bool switchHovered = ImGui::IsItemHovered();
        if (ImGui::IsItemClicked()) {
            if (atomicEnabled)
                atomicEnabled->store(!enabled, std::memory_order_release);
            else
                *plainEnabled = !enabled;
        }

        const ImGuiID switchId = ImGui::GetID("##feature_switch_animation");
        float& switchT = MenuAnimation::Value(switchId, enabled ? 1.0f : 0.0f);
        switchT = MenuAnimation::Ease(switchT, enabled ? 1.0f : 0.0f, 17.0f);
        const ImVec2 switchMin = ImGui::GetItemRectMin();
        const ImVec2 switchMax = ImGui::GetItemRectMax();
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->AddRectFilled(switchMin, switchMax,
            ImGui::GetColorU32(MenuAnimation::Lerp(
                ImVec4(0.20f, 0.21f, 0.24f, 1.0f),
                ImVec4(0.34f, 0.59f, 0.84f, 1.0f), switchT)), switchH * 0.5f);
        if (switchHovered)
            draw->AddRect(switchMin, switchMax, IM_COL32(110, 165, 210, 105), switchH * 0.5f, 0, 1.0f);
        const float knobX = switchMin.x + 9.5f + switchT * (switchW - 19.0f);
        draw->AddCircleFilled(ImVec2(knobX, (switchMin.y + switchMax.y) * 0.5f),
            6.5f, IM_COL32(248, 246, 255, 255));

        ImGui::SetCursorPos(ImVec2(right - gearW, (cardHeight - 30.0f) * 0.5f));
        ImGui::InvisibleButton("##feature_gear", ImVec2(gearW, 30.0f));
        const bool gearHovered = ImGui::IsItemHovered();
        const bool gearClicked = ImGui::IsItemClicked();
        const ImVec2 gearMin = ImGui::GetItemRectMin();
        const ImVec2 gearMax = ImGui::GetItemRectMax();
        const ImVec2 gearCenter((gearMin.x + gearMax.x) * 0.5f,
            (gearMin.y + gearMax.y) * 0.5f);
        const ImGuiID gearId = ImGui::GetID("##feature_gear_animation");
        float& gearHover = MenuAnimation::Value(gearId, 0.0f);
        gearHover = MenuAnimation::Ease(gearHover, gearHovered ? 1.0f : 0.0f, 15.0f);
        float& gearAngle = MenuAnimation::Value(ImGui::GetID("##feature_gear_rotation"), 0.0f);
        if (gearHovered) gearAngle += ImGui::GetIO().DeltaTime * 2.8f;

        const ImVec4 gearBg = MenuAnimation::Lerp(
            ImVec4(0.095f, 0.110f, 0.132f, 1.0f),
            ImVec4(0.15f, 0.20f, 0.26f, 1.0f), gearHover);
        const ImU32 gearIcon = ImGui::GetColorU32(MenuAnimation::Lerp(
            ImVec4(0.58f, 0.59f, 0.65f, 1.0f),
            ImVec4(0.63f, 0.79f, 0.94f, 1.0f), gearHover));
        draw->AddRectFilled(gearMin, gearMax, ImGui::GetColorU32(gearBg), 6.0f);
        draw->AddRect(gearMin, gearMax,
            ImGui::GetColorU32(ImVec4(0.25f, 0.39f, 0.52f, 0.28f + gearHover * 0.45f)),
            6.0f, 0, 1.0f + gearHover * 0.35f);
        constexpr float tau = 6.28318530718f;
        for (int tooth = 0; tooth < 12; ++tooth) {
            const float angle = gearAngle + tau * static_cast<float>(tooth) / 12.0f;
            const ImVec2 p1(gearCenter.x + std::cos(angle) * 6.0f,
                gearCenter.y + std::sin(angle) * 6.0f);
            const ImVec2 p2(gearCenter.x + std::cos(angle) * 9.5f,
                gearCenter.y + std::sin(angle) * 9.5f);
            draw->AddLine(p1, p2, gearIcon, 2.8f);
        }
        draw->AddCircle(gearCenter, 6.8f, gearIcon, 36, 2.2f);
        draw->AddCircleFilled(gearCenter, 2.6f, ImGui::GetColorU32(gearBg), 24);
        draw->AddCircle(gearCenter, 2.6f, gearIcon, 24, 1.0f);

        if (gearClicked)
            ImGui::OpenPopup("##feature_settings_popup");

        ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.075f, 0.087f, 0.105f, 0.99f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.25f, 0.39f, 0.52f, 0.85f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 10.0f));
        if (ImGui::BeginPopup("##feature_settings_popup")) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.62f, 0.78f, 0.92f, 1.0f));
            ImGui::TextUnformatted(UiText(label));
            ImGui::PopStyleColor();
            ImGui::Spacing();
            ImGui::TextDisabled(UiText("Current bind: %s"), UiText(bindName.c_str()));
            if (AnimatedButton(captureBind->load(std::memory_order_acquire)
                ? "Waiting for bind..." : "Change bind", ImVec2(0.0f, 28.0f))) {
                waitRelease->store(true, std::memory_order_release);
                captureBind->store(true, std::memory_order_release);
            }
            if (survivorOnly) {
                ImGui::Spacing();
                ImGui::TextDisabled(UiText("Survivor only; camera stays independent."));
            }
            ImGui::EndPopup();
        }
        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);
        EndCard();
    }

    inline bool ToggleCard(const char* label, bool* value, const char* id = nullptr)
    {
        if (!value) return false;

        constexpr float switchW = 36.0f;
        constexpr float switchH = 19.0f;
        const float parentContentWidth = (std::max)(120.0f,
            ImGui::GetContentRegionAvail().x - ImGui::GetStyle().WindowPadding.x * 2.0f - 2.0f);
        const float labelWidth = (std::max)(100.0f, parentContentWidth - switchW - 34.0f);
        const float labelHeight = MeasureWrappedTextHeight(label, labelWidth);
        const float cardHeight = (std::max)(38.0f, labelHeight + 18.0f);

        BeginCard(label, id, cardHeight);

        ImGui::SetCursorPos(ImVec2(10.0f, (cardHeight - labelHeight) * 0.5f));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + labelWidth);
        ImGui::TextUnformatted(UiText(label));
        ImGui::PopTextWrapPos();

        ImGui::SetCursorPos(ImVec2(ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x - switchW,
            (cardHeight - switchH) * 0.5f));
        ImGui::InvisibleButton("##switch", ImVec2(switchW, switchH));

        const bool hovered = ImGui::IsItemHovered();
        const bool clicked = ImGui::IsItemClicked();
        if (clicked) *value = !*value;

        const ImGuiID animationId = ImGui::GetID("##switch_animation");
        float& t = MenuAnimation::Value(animationId, *value ? 1.0f : 0.0f);
        t = MenuAnimation::Ease(t, *value ? 1.0f : 0.0f, 17.0f);

        const ImVec2 min = ImGui::GetItemRectMin();
        const ImVec2 max = ImGui::GetItemRectMax();
        ImDrawList* draw = ImGui::GetWindowDrawList();

        const ImVec4 offColor(0.20f, 0.21f, 0.24f, 1.0f);
        const ImVec4 onColor(0.58f, 0.44f, 0.86f, 1.0f);
        const ImVec4 background = MenuAnimation::Lerp(offColor, onColor, t);

        draw->AddRectFilled(min, max, ImGui::GetColorU32(background), switchH * 0.5f);
        if (hovered)
            draw->AddRect(min, max, IM_COL32(110, 165, 210, 105), switchH * 0.5f, 0, 1.0f);

        const float knobX = min.x + 9.5f + t * (switchW - 19.0f);
        draw->AddCircleFilled(ImVec2(knobX, (min.y + max.y) * 0.5f), 6.5f, IM_COL32(248, 246, 255, 255));

        EndCard();
        return clicked;
    }

    inline void ObjectSettingsCard(
        const char* label,
        bool* textEnabled,
        bool* chamsEnabled,
        float color[4],
        const char* id = nullptr,
        bool* onlyHexTotems = nullptr,
        float* espDistanceMeters = nullptr)
    {
        if (!textEnabled || !chamsEnabled || !color)
            return;

        BeginCard(label, id, 38.0f);

        ImGui::SetCursorPosY(11.0f);
        ImGui::TextUnformatted(UiText(label));

        const float buttonWidth = 32.0f;
        ImGui::SetCursorPos(ImVec2(ImGui::GetWindowWidth() - ImGui::GetStyle().WindowPadding.x - buttonWidth, 4.0f));

        ImGui::InvisibleButton("##object_gear", ImVec2(buttonWidth, 30.0f));
        const bool hovered = ImGui::IsItemHovered();
        const bool clicked = ImGui::IsItemClicked();
        const ImVec2 rmin = ImGui::GetItemRectMin();
        const ImVec2 rmax = ImGui::GetItemRectMax();
        const ImVec2 center((rmin.x + rmax.x) * 0.5f, (rmin.y + rmax.y) * 0.5f);
        ImDrawList* draw = ImGui::GetWindowDrawList();

        const ImGuiID gearId = ImGui::GetID("##gear_animation");
        float& gearHover = MenuAnimation::Value(gearId, 0.0f);
        gearHover = MenuAnimation::Ease(gearHover, hovered ? 1.0f : 0.0f, 15.0f);

        float& gearAngle = MenuAnimation::Value(ImGui::GetID("##gear_rotation"), 0.0f);
        if (hovered) gearAngle += ImGui::GetIO().DeltaTime * 2.8f;

        const ImVec4 buttonBg = MenuAnimation::Lerp(
            ImVec4(0.095f, 0.110f, 0.132f, 1.0f),
            ImVec4(0.15f, 0.20f, 0.26f, 1.0f), gearHover);
        const ImU32 bgColor = ImGui::GetColorU32(buttonBg);
        const ImU32 borderColor = ImGui::GetColorU32(
            ImVec4(0.25f, 0.39f, 0.52f, 0.28f + gearHover * 0.45f));
        const ImU32 iconColor = ImGui::GetColorU32(MenuAnimation::Lerp(
            ImVec4(0.58f, 0.59f, 0.65f, 1.0f),
            ImVec4(0.63f, 0.79f, 0.94f, 1.0f), gearHover));

        draw->AddRectFilled(rmin, rmax, bgColor, 6.0f);
        draw->AddRect(rmin, rmax, borderColor, 6.0f, 0, 1.0f + gearHover * 0.35f);

        constexpr float tau = 6.28318530718f;
        for (int tooth = 0; tooth < 12; ++tooth) {
            const float angle = gearAngle + (tau * tooth / 12.0f);
            const ImVec2 p1(center.x + std::cos(angle) * 6.0f, center.y + std::sin(angle) * 6.0f);
            const ImVec2 p2(center.x + std::cos(angle) * 9.5f, center.y + std::sin(angle) * 9.5f);
            draw->AddLine(p1, p2, iconColor, 2.8f);
        }
        draw->AddCircle(center, 6.8f, iconColor, 36, 2.2f);
        draw->AddCircleFilled(center, 2.6f, bgColor, 24);
        draw->AddCircle(center, 2.6f, iconColor, 24, 1.0f);

        if (clicked)
            ImGui::OpenPopup("##object_settings_popup");

        ImGui::PushStyleColor(ImGuiCol_PopupBg, ImVec4(0.075f, 0.087f, 0.105f, 0.99f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.25f, 0.39f, 0.52f, 0.85f));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 8.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(12.0f, 10.0f));

        if (ImGui::BeginPopup("##object_settings_popup")) {
            ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.62f, 0.78f, 0.92f, 1.0f));
            ImGui::TextUnformatted(UiText(label));
            ImGui::PopStyleColor();

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();

            ImGui::Checkbox(UiText("Text"), textEnabled);
            ImGui::Checkbox(UiText("Chams"), chamsEnabled);
            if (onlyHexTotems)
                ImGui::Checkbox(UiText("Only Hex Totems"), onlyHexTotems);

            if (espDistanceMeters) {
                ImGui::Spacing();
                ImGui::TextUnformatted(UiText("ESP distance"));
                int distancePercent = static_cast<int>(std::round(
                    (std::clamp)(*espDistanceMeters, 0.0f, 500.0f) / 5.0f));
                distancePercent = (std::clamp)(distancePercent, 0, 100);
                ImGui::SetNextItemWidth(-1.0f);
                ImGui::SliderInt("##entity_esp_distance", &distancePercent, 0, 100, "");
                *espDistanceMeters = static_cast<float>(distancePercent * 5);
                ImGui::Text("%d", distancePercent);
            }

            ImGui::Spacing();
            ImGui::ColorEdit4(UiText("Chams color"), color,
                ImGuiColorEditFlags_NoInputs | ImGuiColorEditFlags_AlphaBar);
            ImGui::EndPopup();
        }

        ImGui::PopStyleVar(2);
        ImGui::PopStyleColor(2);

        EndCard();
    }

    inline bool SliderCard(const char* label, float* value, float minVal, float maxVal, const char* fmt, const char* id = nullptr)
    {
        if (!value) return false;
        const float parentContentWidth = (std::max)(280.0f,
            ImGui::GetContentRegionAvail().x - ImGui::GetStyle().WindowPadding.x * 2.0f - 2.0f);
        const float labelWidth = GetInlineLabelWidth(parentContentWidth);
        const float labelHeight = MeasureWrappedTextHeight(label, labelWidth);
        const float cardHeight = (std::max)(42.0f, labelHeight + 18.0f);
        BeginCard(label, id, cardHeight);

        const float controlX = 10.0f + labelWidth + 12.0f;
        const float controlY = (cardHeight - ImGui::GetFrameHeight()) * 0.5f;
        ImGui::SetCursorPos(ImVec2(10.0f, (cardHeight - labelHeight) * 0.5f));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + labelWidth);
        ImGui::TextUnformatted(UiText(label));
        ImGui::PopTextWrapPos();
        ImGui::SetCursorPos(ImVec2(controlX, controlY));
        ImGui::SetNextItemWidth((std::max)(100.0f, ImGui::GetWindowWidth() - controlX - 20.0f));
        const bool changed = ImGui::SliderFloat("##slider", value, minVal, maxVal, fmt);

        EndCard();
        return changed;
    }

    inline bool ComboCard(const char* label, int* value, const char* items, const char* id = nullptr)
    {
        if (!value) return false;
        const float parentContentWidth = (std::max)(280.0f,
            ImGui::GetContentRegionAvail().x - ImGui::GetStyle().WindowPadding.x * 2.0f - 2.0f);
        const float labelWidth = GetInlineLabelWidth(parentContentWidth);
        const float labelHeight = MeasureWrappedTextHeight(label, labelWidth);
        const float cardHeight = (std::max)(42.0f, labelHeight + 18.0f);
        BeginCard(label, id, cardHeight);

        const float controlX = 10.0f + labelWidth + 12.0f;
        const float controlY = (cardHeight - ImGui::GetFrameHeight()) * 0.5f;
        ImGui::SetCursorPos(ImVec2(10.0f, (cardHeight - labelHeight) * 0.5f));
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + labelWidth);
        ImGui::TextUnformatted(UiText(label));
        ImGui::PopTextWrapPos();
        ImGui::SetCursorPos(ImVec2(controlX, controlY));
        ImGui::SetNextItemWidth((std::max)(100.0f, ImGui::GetWindowWidth() - controlX - 20.0f));
        const bool changed = ImGui::Combo("##combo", value, items);

        EndCard();
        return changed;
    }

    inline void SidebarButton(const char* label, int page, int currentPage)
    {
        const bool selected = page == currentPage;
        const ImVec2 size(ImGui::GetContentRegionAvail().x, 34.0f);

        ImGui::PushID(page);
        const ImGuiID animationId = ImGui::GetID("##sidebar_animation");
        float& highlight = MenuAnimation::Value(animationId, selected ? 1.0f : 0.0f);
        highlight = MenuAnimation::Ease(highlight, selected ? 1.0f : 0.0f, 14.0f);

        const ImVec4 normalColor(0.075f, 0.078f, 0.095f, 0.0f);
        const ImVec4 selectedColor(0.15f, 0.13f, 0.24f, 1.0f);
        const ImVec4 buttonColor = MenuAnimation::Lerp(normalColor, selectedColor, highlight);

        ImGui::PushStyleColor(ImGuiCol_Button, buttonColor);
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.16f, 0.21f, 0.27f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.20f, 0.28f, 0.36f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_Text, MenuAnimation::Lerp(
            ImVec4(0.62f, 0.64f, 0.67f, 1.0f),
            ImVec4(0.91f, 0.94f, 0.97f, 1.0f), highlight));

        if (ImGui::Button(UiText(label), size))
            MenuState::selectedPage = page;

        const ImVec2 min = ImGui::GetItemRectMin();
        const ImVec2 max = ImGui::GetItemRectMax();
        ImDrawList* draw = ImGui::GetWindowDrawList();

        if (highlight > 0.01f) {
            draw->AddRectFilled(ImVec2(min.x, min.y + 6.0f), ImVec2(min.x + 3.0f, max.y - 6.0f),
                ImGui::GetColorU32(ImVec4(0.39f, 0.64f, 0.86f, highlight)), 2.0f);
        }

        ImGui::PopStyleColor(4);
        ImGui::PopID();
    }
}

struct KittycheatLogoTextureState
{
    ID3D11ShaderResourceView* view = nullptr;
    ID3D11Device* device = nullptr;
};

inline KittycheatLogoTextureState& GetKittycheatLogoTextureState()
{
    static KittycheatLogoTextureState state{};
    return state;
}

inline ID3D11ShaderResourceView* GetKittycheatLogoTexture()
{
    KittycheatLogoTextureState& state = GetKittycheatLogoTextureState();

    if (!d3d_device)
        return nullptr;

    if (state.view && state.device == d3d_device)
        return state.view;

    if (state.view)
    {
        state.view->Release();
        state.view = nullptr;
    }
    state.device = nullptr;

    D3D11_TEXTURE2D_DESC textureDesc{};
    textureDesc.Width = g_kittyLogoWidth;
    textureDesc.Height = g_kittyLogoHeight;
    textureDesc.MipLevels = 1;
    textureDesc.ArraySize = 1;
    textureDesc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    textureDesc.SampleDesc.Count = 1;
    textureDesc.Usage = D3D11_USAGE_IMMUTABLE;
    textureDesc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA initialData{};
    initialData.pSysMem = g_kittyLogoPixels;
    initialData.SysMemPitch = g_kittyLogoWidth * 4;

    ID3D11Texture2D* texture = nullptr;
    if (FAILED(d3d_device->CreateTexture2D(&textureDesc, &initialData, &texture)) || !texture)
        return nullptr;

    const HRESULT result = d3d_device->CreateShaderResourceView(texture, nullptr, &state.view);
    texture->Release();
    if (FAILED(result))
    {
        state.view = nullptr;
        return nullptr;
    }

    state.device = d3d_device;
    return state.view;
}

inline void ReleaseKittycheatLogoTexture()
{
    KittycheatLogoTextureState& state = GetKittycheatLogoTextureState();
    if (state.view)
    {
        state.view->Release();
        state.view = nullptr;
    }
    state.device = nullptr;
}

inline void RenderMenu()
{
    if (globals.unloading.load(std::memory_order_acquire))
        return;

    static float windowAnimation = 0.0f;
    static float pageAnimation = 1.0f;
    static int previousPage = MenuState::selectedPage;

    windowAnimation = MenuAnimation::Ease(windowAnimation, globals.show_menu ? 1.0f : 0.0f, 14.0f);
    if (windowAnimation < 0.01f)
        return;

    if (MenuState::selectedPage < 0 || MenuState::selectedPage > 2)
        MenuState::selectedPage = 0;

    if (previousPage != MenuState::selectedPage) {
        previousPage = MenuState::selectedPage;
        pageAnimation = 0.0f;
    }
    pageAnimation = MenuAnimation::Ease(pageAnimation, 1.0f, 13.0f);

    const float alpha = MenuAnimation::Clamp01(windowAnimation);
    const float pageAlpha = MenuAnimation::Clamp01(pageAnimation);
    const float pageOffset = (1.0f - pageAlpha) * 5.0f;

    static constexpr const char* entityNames[] = {
        "Pallets", "Generators", "Windows", "Killer glow", "Survivors",
        "Traps", "Hatch", "Hooks", "Totems", "Exit gates", "Chests", "Lockers"
    };

    static constexpr const char* pageTitles[] = {
        "Visuals", "Exploits", "Settings"
    };
    static constexpr const char* pageDescriptions[] = {
        "Player and world overlay options",
        "Movement, automation and camera options",
        "Language and menu options"
    };

    bool open = globals.show_menu;

    ImGui::SetNextWindowSize(ImVec2(820.0f, 610.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSizeConstraints(ImVec2(700.0f, 500.0f), ImVec2(1250.0f, 900.0f));
    ImGui::SetNextWindowBgAlpha(1.0f);

    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.055f, 0.063f, 0.078f, 1.0f));

    const bool visible = ImGui::Begin("##MenuWindow", &open,
        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);

    if (visible)
    {
        const float sidebarWidth = 166.0f;

        // Left navigation panel.
        ImGui::BeginChild("##Sidebar", ImVec2(sidebarWidth, 0.0f), true,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        {
            ImGui::BeginChild("##Brand", ImVec2(0.0f, 72.0f), false,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            {
                if (ID3D11ShaderResourceView* logo = GetKittycheatLogoTexture()) {
                    ImGui::SetCursorPos(ImVec2(8.0f, 9.0f));
                    ImGui::Image(reinterpret_cast<ImTextureID>(logo), ImVec2(42.0f, 42.0f));
                    ImGui::SetCursorPos(ImVec2(58.0f, 15.0f));
                }
                else {
                    ImGui::SetCursorPos(ImVec2(12.0f, 15.0f));
                }
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.93f, 0.95f, 0.98f, 1.0f));
                ImGui::TextUnformatted("Kittycheat");
                ImGui::PopStyleColor();
                if (ID3D11ShaderResourceView* logo = GetKittycheatLogoTexture()) {
                    (void)logo;
                    ImGui::SetCursorPos(ImVec2(58.0f, 35.0f));
                }
                else {
                    ImGui::SetCursorPos(ImVec2(12.0f, 35.0f));
                }
                ImGui::TextDisabled(UiText("Menu"));
            }
            ImGui::EndChild();

            ImGui::Spacing();
            ImGui::Separator();
            ImGui::Spacing();
            MenuHelpers::SidebarButton("Visuals", 0, MenuState::selectedPage);
            MenuHelpers::SidebarButton("Exploits", 1, MenuState::selectedPage);
            MenuHelpers::SidebarButton("Settings", 2, MenuState::selectedPage);
        }
        ImGui::EndChild();

        ImGui::SameLine();

        // Main page area.
        ImGui::BeginChild("##MainPanel", ImVec2(0.0f, 0.0f), false,
            ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
        {
            ImGui::BeginChild("##PageHeader", ImVec2(0.0f, 72.0f), false,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
            {
                ImGui::SetCursorPos(ImVec2(12.0f, 10.0f));
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.93f, 0.95f, 0.98f, 1.0f));
                ImGui::SetWindowFontScale(1.16f);
                ImGui::TextUnformatted(UiText(pageTitles[MenuState::selectedPage]));
                ImGui::SetWindowFontScale(1.0f);
                ImGui::PopStyleColor();
                ImGui::SetCursorPos(ImVec2(13.0f, 40.0f));
                ImGui::TextDisabled(UiText(pageDescriptions[MenuState::selectedPage]));
            }
            ImGui::EndChild();

            ImGui::Separator();
            ImGui::Spacing();

            ImGui::BeginChild("##PageContent", ImVec2(0.0f, 0.0f), false,
                ImGuiWindowFlags_AlwaysVerticalScrollbar);
            {
                ImGui::PushStyleVar(ImGuiStyleVar_Alpha, alpha * pageAlpha);
                ImGui::SetCursorPosY(ImGui::GetCursorPosY() + pageOffset);

                switch (MenuState::selectedPage)
                {
                case 0:
                {
                    MenuHelpers::SectionHeader("Players");
                    MenuHelpers::ObjectSettingsCard("Killer",
                        &config::g_entityTextEnabled[(int)EntityType::Killer],
                        &config::chams[(int)EntityType::Killer].enabled,
                        config::chams[(int)EntityType::Killer].color, nullptr, nullptr,
                        &config::g_espDistanceMeters[static_cast<size_t>(EntityType::Killer)]);
                    MenuHelpers::ObjectSettingsCard("Survivors",
                        &config::g_entityTextEnabled[(int)EntityType::Survivor],
                        &config::chams[(int)EntityType::Survivor].enabled,
                        config::chams[(int)EntityType::Survivor].color, nullptr, nullptr,
                        &config::g_espDistanceMeters[static_cast<size_t>(EntityType::Survivor)]);

                    MenuHelpers::SectionHeader("World objects");
                    MenuHelpers::ToggleCard("ESP / native outlines", &config::g_espEnabled);
                    for (int i = 0; i < static_cast<int>(EntityType::Count); ++i) {
                        if (i == (int)EntityType::Killer || i == (int)EntityType::Survivor)
                            continue;
                        MenuHelpers::ObjectSettingsCard(entityNames[i],
                            &config::g_entityTextEnabled[static_cast<size_t>(i)],
                            &config::chams[i].enabled,
                            config::chams[i].color, nullptr,
                            i == static_cast<int>(EntityType::Totem) ? &config::g_totemHexOnly : nullptr,
                            &config::g_espDistanceMeters[static_cast<size_t>(i)]);
                    }
                    break;
                }
                case 1:
                {
                    MenuHelpers::SectionHeader("Movement");
                    MenuHelpers::FeatureBindCard("Speed Hack (1.10x)", &config::g_speedHack, nullptr,
                        &config::g_speedBindVirtualKey, &config::g_captureSpeedBind,
                        &config::g_speedBindWaitRelease, config::GetSpeedBindName(),
                        "speed_hack");
                    MenuHelpers::FeatureBindCard("Moonwalk", nullptr, &config::g_moonwalkEnabled,
                        &config::g_moonwalkBindVirtualKey, &config::g_captureMoonwalkBind,
                        &config::g_moonwalkBindWaitRelease, config::GetMoonwalkBindName(),
                        "moonwalk", true);
                    MenuHelpers::ToggleCard("Jump (Space)", &config::g_jumpEnabled);

                    MenuHelpers::SectionHeader("Automation");
                    MenuHelpers::ToggleCard("Auto Skill Check", &config::g_autoSkillCheck);
                    bool autoHookStruggle = config::g_autoHookStruggle.load(std::memory_order_acquire);
                    if (MenuHelpers::ToggleCard("Auto Struggle (Hook Stage 2)", &autoHookStruggle))
                        config::g_autoHookStruggle.store(autoHookStruggle, std::memory_order_release);
                    const char* skillCheckTargetItems = config::IsRussian()
                        ? "Хорошая\0Отличная\0" : "Good\0Great\0";
                    MenuHelpers::ComboCard("Target", &config::g_skillCheckTarget, skillCheckTargetItems);
                    ImGui::Spacing();
                    ImGui::TextDisabled(UiText("Activation key: %s"),
                        UiText(config::GetSkillCheckBindName().c_str()));
                    if (MenuHelpers::AnimatedButton(
                        config::g_captureSkillCheckBind ? "Waiting for bind..." : "Change bind",
                        ImVec2(0.0f, 28.0f))) {
                        config::g_skillCheckBindWaitRelease = true;
                        config::g_captureSkillCheckBind = true;
                    }

                    MenuHelpers::SectionHeader("Camera");
                    MenuHelpers::ToggleCard("FOV changer", &config::g_fovEnabled);
                    MenuHelpers::SliderCard("FOV", &config::g_fovValue, 90.0f, 120.0f, "%.0f");
                    break;
                }
                case 2:
                {
                    const char* languageItems = config::IsRussian()
                        ? "Английский\0Русский\0" : "English\0Russian\0";
                    MenuHelpers::SectionHeader("Preferences");
                    MenuHelpers::ComboCard("Language", &config::g_language, languageItems, "language");

                    MenuHelpers::SectionHeader("Menu");
                    ImGui::Text(UiText("Toggle bind: %s"), UiText(config::GetMenuToggleBindName().c_str()));
                    if (MenuHelpers::AnimatedButton(
                        config::g_captureMenuToggleBind ? "Waiting for bind..." : "Change menu bind",
                        ImVec2(0.0f, 32.0f))) {
                        config::g_captureMenuToggleBind = true;
                        config::g_menuToggleBindWaitRelease = true;
                    }
                    break;
                }
                }

                ImGui::PopStyleVar();
            }
            ImGui::EndChild();
        }
        ImGui::EndChild();
    }

    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);

    if (!open)
        globals.show_menu = false;
}