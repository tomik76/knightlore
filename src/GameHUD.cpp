#include "GameHUD.hpp"
#include <imgui.h>
#include <cmath>
#include <glm/gtc/constants.hpp>

void GameHUD::updateOverlay(vks::UIOverlay* overlay,
                            const GameWorld& world,
                            RenderSettings& settings,
                            uint32_t screenW,
                            uint32_t screenH,
                            bool& requestRestart,
                            bool& requestToggleForm)
{
    if (!overlay) return;

    // 1. Controls inside the built-in VulkanExampleBase UIOverlay window (F1 toggles visibility)
    if (overlay->header("Knight Lore: Vulkan 1.3")) {
        overlay->checkBox("Shadows (2048px PCF)", &settings.enableShadows);
        overlay->checkBox("GTAO Ambient Occlusion", &settings.enableGTAO);
        overlay->checkBox("Volumetric God Rays", &settings.enableVolumetricFog);
        overlay->checkBox("HDR Bloom + ACES", &settings.enableBloom);
        overlay->checkBox("ZX Spectrum Retro CRT (B)", &settings.zxRetroMode);
        overlay->checkBox("Classic Tank Controls", &settings.classicTankControls);
        overlay->checkBox("Free Orbit Camera (O)", &settings.freeCamera);
        overlay->sliderFloat("Day/Night Speed", &settings.dayNightSpeed, 0.0f, 5.0f);
        overlay->sliderFloat("Bloom Strength", &settings.bloomIntensity, 0.0f, 1.5f);
        overlay->sliderFloat("Fog Density", &settings.fogDensity, 0.0f, 1.5f);
        if (overlay->button("Toggle Sabreman/Werewolf (T)")) {
            requestToggleForm = true;
        }
        if (overlay->button("Restart Quest (N)")) {
            requestRestart = true;
        }
    }

    const ImGuiWindowFlags hudFlags =
        ImGuiWindowFlags_NoTitleBar |
        ImGuiWindowFlags_NoResize |
        ImGuiWindowFlags_NoMove |
        ImGuiWindowFlags_NoScrollbar |
        ImGuiWindowFlags_NoCollapse |
        ImGuiWindowFlags_NoSavedSettings |
        ImGuiWindowFlags_NoInputs |
        ImGuiWindowFlags_NoFocusOnAppearing;

    // 2. Top-center Knight Lore Classic Status Bar + Sun/Moon Pendulum
    float hudW = 540.0f;
    float hudX = std::max(10.0f, (float(screenW) - hudW) * 0.5f);
    ImGui::SetNextWindowPos(ImVec2(hudX, 12.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(hudW, 114.0f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.76f);
    ImGui::Begin("KnightLoreTopHUD", nullptr, hudFlags);

    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 winPos = ImGui::GetWindowPos();

    // Sun / Moon Pendulum Dial on left side of HUD
    ImVec2 dialCenter(winPos.x + 56.0f, winPos.y + 72.0f);
    float dialRadius = 38.0f;
    dl->AddCircleFilled(dialCenter, dialRadius + 4.0f, IM_COL32(18, 16, 28, 220), 24);
    dl->AddCircle(dialCenter, dialRadius + 4.0f, IM_COL32(210, 175, 95, 255), 24, 2.0f);

    float angle = world.dayNormalized() * glm::two_pi<float>();
    float orbX = dialCenter.x + std::cos(angle - glm::half_pi<float>()) * (dialRadius * 0.62f);
    float orbY = dialCenter.y + std::sin(angle - glm::half_pi<float>()) * (dialRadius * 0.62f);
    bool isNight = world.player.form == CharacterForm::Werewolf;
    ImU32 orbColor = isNight ? IM_COL32(160, 205, 255, 255) : IM_COL32(255, 215, 70, 255);
    dl->AddCircleFilled(ImVec2(orbX, orbY), 10.0f, orbColor, 16);
    dl->AddLine(ImVec2(dialCenter.x - dialRadius, dialCenter.y),
                ImVec2(dialCenter.x + dialRadius, dialCenter.y),
                IM_COL32(140, 130, 160, 150), 1.5f);

    ImGui::SetCursorPos(ImVec2(112.0f, 10.0f));
    ImGui::BeginGroup();
    ImGui::TextColored(isNight ? ImVec4(0.58f, 0.78f, 1.0f, 1.0f) : ImVec4(1.0f, 0.86f, 0.42f, 1.0f),
                       "DAY %d / %d   |   FORM: %s",
                       world.currentDay, GameWorld::MAX_DAYS,
                       isNight ? "WEREWOLF (NIGHT)" : "SABREMAN (DAY)");
    ImGui::Text("ROOM: %s", world.rooms[world.currentRoomIndex].name.c_str());
    ImGui::Text("LIVES: %d   SCORE: %d   CURE: %d / %d",
                world.player.lives, world.player.score,
                world.artifactsDelivered, GameWorld::TOTAL_ARTIFACTS);
    ImGui::Text("HELD: %-15s   WIZARD WANTS: %s",
                artifactName(world.player.heldArtifact),
                artifactName(world.requestedArtifact()));
    ImGui::TextColored(ImVec4(0.72f, 0.96f, 0.72f, 1.0f), "%s", world.statusMessage.c_str());
    ImGui::EndGroup();

    ImGui::End();

    // 3. Top-Right 4x4 Castle Minimap
    float mapSize = 148.0f;
    ImGui::SetNextWindowPos(ImVec2(float(screenW) - mapSize - 14.0f, 12.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(mapSize, mapSize), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.72f);
    ImGui::Begin("KnightLoreMinimap", nullptr, hudFlags);
    ImDrawList* mdl = ImGui::GetWindowDrawList();
    ImVec2 mPos = ImGui::GetWindowPos();
    float cell = 28.0f;
    float pad = 18.0f;
    for (int i = 0; i < (int)world.rooms.size(); ++i) {
        const auto& r = world.rooms[i];
        float rx = mPos.x + pad + r.gridX * cell;
        float ry = mPos.y + pad + r.gridZ * cell;
        ImU32 col = IM_COL32(45, 45, 60, 180);
        if (i == world.currentRoomIndex) {
            col = IM_COL32(255, 200, 60, 255);
        } else if (r.visited) {
            col = IM_COL32(95, 130, 185, 220);
        }
        mdl->AddRectFilled(ImVec2(rx + 2, ry + 2), ImVec2(rx + cell - 2, ry + cell - 2), col, 3.0f);
        if (i == 0) {
            mdl->AddRect(ImVec2(rx + 2, ry + 2), ImVec2(rx + cell - 2, ry + cell - 2), IM_COL32(80, 255, 140, 255), 3.0f, 15, 2.0f);
        }
    }
    ImGui::End();

    // 4. Bottom Controls Legend
    ImGui::SetNextWindowPos(ImVec2(12.0f, float(screenH) - 42.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(float(screenW) - 24.0f, 30.0f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.55f);
    ImGui::Begin("KnightLoreFooter", nullptr, hudFlags);
    ImGui::Text("Controls: [W/A/S/D] Move  |  [SPACE] Jump  |  [F] Pick up / Cauldron  |  [B] ZX Retro  |  [T] Transform  |  [N] Restart  |  [F1] Settings");
    ImGui::End();

    // 5. Center Banner for Title / Win / GameOver / Transforming
    if (world.state != GameState::Playing) {
        float bw = 460.0f;
        float bh = 110.0f;
        ImGui::SetNextWindowPos(ImVec2((float(screenW) - bw) * 0.5f, (float(screenH) - bh) * 0.5f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(bw, bh), ImGuiCond_Always);
        ImGui::SetNextWindowBgAlpha(0.86f);
        ImGui::Begin("KnightLoreStateBanner", nullptr, hudFlags);
        ImGui::SetCursorPos(ImVec2(22.0f, 18.0f));
        if (world.state == GameState::TitleScreen) {
            ImGui::TextColored(ImVec4(1.0f, 0.85f, 0.3f, 1.0f), "KNIGHT LORE : VULKAN 1.3 EDITION");
            ImGui::SetCursorPosX(22.0f);
            ImGui::Text("Find 6 artifacts in 40 days and brew the cure.");
            ImGui::SetCursorPosX(22.0f);
            ImGui::TextColored(ImVec4(0.5f, 1.0f, 0.6f, 1.0f), "Press SPACE or F to enter the Castle!");
        } else if (world.state == GameState::Transforming) {
            ImGui::TextColored(ImVec4(0.75f, 0.85f, 1.0f, 1.0f), "THE CURSE TAKES HOLD...");
            ImGui::SetCursorPosX(22.0f);
            ImGui::Text("%s", world.statusMessage.c_str());
        } else if (world.state == GameState::GameWin) {
            ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.55f, 1.0f), "VICTORY! THE WEREWOLF CURSE IS BROKEN!");
            ImGui::SetCursorPosX(22.0f);
            ImGui::Text("Final Score: %d in %d Days. Press N to play again.", world.player.score, world.currentDay);
        } else if (world.state == GameState::GameOver) {
            ImGui::TextColored(ImVec4(1.0f, 0.35f, 0.35f, 1.0f), "GAME OVER");
            ImGui::SetCursorPosX(22.0f);
            ImGui::Text("%s (Press N to restart)", world.statusMessage.c_str());
        } else {
            ImGui::TextColored(ImVec4(0.4f, 1.0f, 0.85f, 1.0f), "CAULDRON BREW ACCEPTED!");
            ImGui::SetCursorPosX(22.0f);
            ImGui::Text("%s", world.statusMessage.c_str());
        }
        ImGui::End();
    }
}
