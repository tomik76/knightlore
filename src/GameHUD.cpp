/*
* Game HUD implementation for Knight Lore: Vulkan 1.3 Edition
*/

#include "GameHUD.hpp"
#include <imgui.h>

void GameHUD::render(vks::UIOverlay* uiOverlay, const GameWorld& world, bool showDebugPanel) {
    if (!uiOverlay) return;

    uiOverlay->begin();
    
    // Top HUD Bar
    ImGui::SetNextWindowPos(ImVec2(10, 10), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(300, 120), ImGuiCond_Always);
    ImGui::Begin("Knight Lore HUD", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoInputs);
    
    ImGui::Text("ROOM: %s", world.rooms[world.currentRoomIndex].name.c_str());
    ImGui::Text("FORM: %s", (world.player.form == CharacterForm::Sabreman) ? "Sabreman (Day)" : "Werewolf (Night)");
    ImGui::Text("LIVES: %d", world.player.lives);
    ImGui::Text("ARTIFACTS: %d / 5", world.artifactsCollectedCount);
    ImGui::Text("CURSE TIMER: %.1fs", world.player.curseTimer);
    
    ImGui::End();

    if (showDebugPanel) {
        ImGui::SetNextWindowPos(ImVec2(10, 140), ImGuiCond_FirstUseEver);
        ImGui::SetNextWindowSize(ImVec2(350, 200), ImGuiCond_FirstUseEver);
        ImGui::Begin("Vulkan 1.3 Graphics & Controls Panel", &showDebugPanel);
        ImGui::Text("Engine: Vulkan 1.3 Core (Dynamic Rendering + Sync2)");
        ImGui::Text("Controls:");
        ImGui::Text("  WASD / Arrows - Move Isometric");
        ImGui::Text("  Space - Jump");
        ImGui::Text("  E / Enter - Pickup / Cauldron Drop");
        ImGui::Text("  F1 - Toggle this Debug Panel");
        ImGui::Text("  R - Restart Game");
        ImGui::End();
    }

    uiOverlay->end();
}
