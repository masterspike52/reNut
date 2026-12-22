#pragma once
#include <string>

#include "imgui.h"
#include "imgui_internal.h"

#include "renut_engine/app/renut_settings.h"
#include "renut_engine/game/keyboard_input.h"

// The SDK's settings window (F8) shows reNut's key binds as text: a click on one waits for a key instead, as in F4.
// It draws in the SDK's ImGui context, so a hook there watches for a bind's text box taking the click.
inline void BindKeysInSdkSettings(ImGuiContext *context) {
    ImGuiContextHook hook;
    hook.Type = ImGuiContextHookType_EndFramePre;
    hook.Callback = [](ImGuiContext *ctx, ImGuiContextHook *) {
        static std::string waiting;  // the bind clicked here, while it waits
        // The window's row: PushID(<full name>), then "##v" (settings_overlay.cpp).
        const ImGuiWindow *window = ctx->ActiveIdWindow;
        if (ctx->ActiveId && window && window->ParentWindow &&
            std::string(window->ParentWindow->Name) == "Settings##rex") {
            for (const std::string &name : renut::game::KeyBindNames()) {
                const std::string full = std::string(renut::settings::kScope) + "." + name;
                if (ImHashStr("##v", 0, ImHashStr(full.c_str(), 0, window->ID)) != ctx->ActiveId)
                    continue;
                ImGui::ClearActiveID();
                renut::game::StartBinding(name);
                waiting = renut::game::WaitingBind();
                break;
            }
        }
        if (waiting.empty())
            return;
        if (renut::game::WaitingBind() != waiting) {
            waiting.clear();
            return;
        }
        // The next key and click are the bind's, not the window's.
        ImGui::SetNextFrameWantCaptureKeyboard(false);
        ImGui::SetNextFrameWantCaptureMouse(false);
        ImGui::SetTooltip("%s: press a key or mouse button\n(Esc cancels, Delete unbinds)",
                          renut::game::KeyBindLabel(waiting).c_str());
    };
    ImGui::AddContextHook(context, &hook);
}
