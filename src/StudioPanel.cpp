#include "StudioPanel.h"
#include "FileDialog.h"
#include "Logger.h"
#include "WindowConfig.h"
#include "../external/imgui/imgui.h"

#include <algorithm>
#include <cctype>
#include <filesystem>

namespace
{
std::string userLooksPath()
{
    return (std::filesystem::path(WindowConfig::getConfigDirPath()) / "user_looks.json").string();
}

bool containsCaseInsensitive(const std::string& haystack, const std::string& needle)
{
    if (needle.empty()) return true;
    auto it = std::search(
        haystack.begin(), haystack.end(),
        needle.begin(), needle.end(),
        [](char a, char b) {
            return std::tolower(static_cast<unsigned char>(a)) ==
                   std::tolower(static_cast<unsigned char>(b));
        });
    return it != haystack.end();
}
} // namespace

StudioPanel::StudioPanel()
{
    globalSettings_ = ProjectManager::loadGlobalSettings();
    lookLibrary_.loadUserLooks(userLooksPath());

    project_.helldivers2Dir = globalSettings_.lastHelldivers2Dir;
    project_.variants.push_back(ModVariantOption{});
    project_.showcaseSquad[0].enabled = true;

    if (!project_.helldivers2Dir.empty())
    {
        std::string msg;
        archive_.mountGameDirectory(project_.helldivers2Dir, msg);
        statusBanner_ = msg;
    }
}

void StudioPanel::initializeGraphics()
{
    preview3D_.initialize();
}

void StudioPanel::shutdownGraphics()
{
    preview3D_.shutdown();
}

void StudioPanel::draw(LUTGrid& activeGrid,
                       LUTDimensions& activeDims,
                       bool hasActiveTexture,
                       const ApplyRowCallback& onApplyRow,
                       const ApplyGridCallback& onApplyCanvasDelta,
                       const LoadItemTextureCallback& onLoadTexture)
{
    if (!showStudioWindow)
        return;

    if (!ImGui::Begin("LUT Studio Workspace", &showStudioWindow))
    {
        ImGui::End();
        return;
    }

    drawProjectAndModBar(activeGrid, activeDims, onLoadTexture);

    if (!statusBanner_.empty())
    {
        ImGui::TextColored(statusIsError_ ? ImVec4(1.0f, 0.35f, 0.35f, 1.0f)
                                          : ImVec4(0.45f, 0.85f, 0.55f, 1.0f),
                           "%s", statusBanner_.c_str());
    }
    ImGui::Separator();

    if (ImGui::BeginTabBar("StudioTabs"))
    {
        if (ImGui::BeginTabItem("Zones, Looks & Themes"))
        {
            drawZoneAndLooksTab(activeGrid, activeDims, hasActiveTexture, onApplyRow);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("3D Shader Preview"))
        {
            drawPreview3DTab(activeGrid, activeDims, hasActiveTexture);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Decal & Mask Painter"))
        {
            drawCanvasToolsTab(activeGrid, activeDims, hasActiveTexture, onApplyCanvasDelta);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Showcase (4K)"))
        {
            drawShowcaseTab();
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }

    drawCatalogPopup(onLoadTexture);
    ImGui::End();
}

void StudioPanel::drawProjectAndModBar(LUTGrid& activeGrid, LUTDimensions& activeDims,
                                       const LoadItemTextureCallback& onLoadTexture)
{
    if (project_.activeVariantIndex >= 0 &&
        project_.activeVariantIndex < static_cast<int>(project_.variants.size()))
    {
        auto& variant = project_.variants[project_.activeVariantIndex];
        if (project_.activeItemIndex >= 0 &&
            project_.activeItemIndex < static_cast<int>(variant.items.size()))
        {
            variant.items[project_.activeItemIndex].pixels = activeGrid;
            variant.items[project_.activeItemIndex].dimensions = activeDims;
        }
    }

    if (ImGui::Button("Set HD2 Folder"))
    {
        std::string dir = FileDialog::selectFolder("Select Helldivers 2 Install Directory", project_.helldivers2Dir);
        if (!dir.empty())
        {
            project_.helldivers2Dir = dir;
            globalSettings_.lastHelldivers2Dir = dir;
            ProjectManager::saveGlobalSettings(globalSettings_);
            std::string msg;
            statusIsError_ = !archive_.mountGameDirectory(dir, msg);
            statusBanner_ = msg;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("+ Item"))
        ImGui::OpenPopup("ItemCatalogPopup");

    ImGui::SameLine();
    if (ImGui::Button("Open Project"))
    {
        std::string p = FileDialog::openFile("Open LUT Studio Project", {{"LUT Studio Project", "*.json"}});
        if (!p.empty())
        {
            StudioProject loaded;
            if (ProjectManager::loadProject(p, loaded))
            {
                project_ = std::move(loaded);
                statusIsError_ = false;
                statusBanner_ = "Loaded project: " + project_.projectName;
                if (!project_.variants.empty() && !project_.variants[0].items.empty())
                {
                    const auto& it = project_.variants[0].items[0];
                    if (!it.pixels.empty())
                        onLoadTexture(it.pixels, it.dimensions, it.displayName);
                }
            }
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Save Project"))
    {
        std::string p = project_.projectFilePath.empty()
            ? FileDialog::saveFile("Save LUT Studio Project", {{"LUT Studio Project", "*.json"}}, "", "mod_project.lutstudio.json")
            : project_.projectFilePath;
        if (!p.empty() && ProjectManager::saveProject(project_, p))
        {
            project_.projectFilePath = p;
            globalSettings_.lastProjectPath = p;
            ProjectManager::saveGlobalSettings(globalSettings_);
            statusIsError_ = false;
            statusBanner_ = "Saved project to " + p;
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Import Mod (.zip/.7z/.patch)"))
    {
        std::string p = FileDialog::openFile(
            "Import Existing Mod",
            {{"Mod Archives & Patches", "*.zip;*.7z;*"}});
        if (!p.empty())
        {
            std::string msg;
            statusIsError_ = !ProjectManager::importExistingMod(p, archive_, project_, msg);
            statusBanner_ = msg;
            if (!statusIsError_ && !project_.variants.empty() && !project_.variants.back().items.empty())
            {
                const auto& it = project_.variants.back().items.front();
                onLoadTexture(it.pixels, it.dimensions, it.displayName);
            }
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Build Mod (.zip)"))
    {
        std::string zipPath = FileDialog::saveFile("Build Mod Package", {{"Zip Archive", "*.zip"}}, "", project_.projectName + ".zip");
        if (!zipPath.empty())
        {
            std::string msg;
            statusIsError_ = !ProjectManager::buildModPackage(project_, archive_, zipPath, msg);
            statusBanner_ = msg;
        }
    }

    if (!project_.variants.empty())
    {
        project_.activeVariantIndex = std::clamp(
            project_.activeVariantIndex, 0, static_cast<int>(project_.variants.size()) - 1);
        ImGui::SetNextItemWidth(180.0f);
        if (ImGui::BeginCombo("Variant", project_.variants[project_.activeVariantIndex].name.c_str()))
        {
            for (int i = 0; i < static_cast<int>(project_.variants.size()); ++i)
            {
                if (ImGui::Selectable(project_.variants[i].name.c_str(), i == project_.activeVariantIndex))
                {
                    project_.activeVariantIndex = i;
                    if (!project_.variants[i].items.empty())
                    {
                        project_.activeItemIndex = 0;
                        const auto& it = project_.variants[i].items[0];
                        if (!it.pixels.empty())
                            onLoadTexture(it.pixels, it.dimensions, it.displayName);
                    }
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::Button("+ Variant"))
        {
            ModVariantOption cloned = project_.variants[project_.activeVariantIndex];
            cloned.name = "Variant " + std::to_string(project_.variants.size() + 1);
            project_.variants.push_back(std::move(cloned));
            project_.activeVariantIndex = static_cast<int>(project_.variants.size()) - 1;
        }
    }
}

void StudioPanel::drawCatalogPopup(const LoadItemTextureCallback& onLoadTexture)
{
    if (!ImGui::BeginPopupModal("ItemCatalogPopup", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;

    ImGui::Text("Add Item to Active Variant");
    ImGui::Separator();
    ImGui::InputTextWithHint("##CatalogSearch", "Search items...", catalogSearch_.data(), catalogSearch_.size());

    const auto& catalog = archive_.getCatalog();
    if (catalog.empty())
    {
        ImGui::TextWrapped("Archive catalog is empty (connect HD2SDK-CommunityEdition TOC parser in StingrayArchive), or create a blank studio item below:");
        if (ImGui::Button("Add Blank 8x23 Material LUT"))
        {
            ProjectItemEdit item;
            item.itemId = "custom_material_" + std::to_string(project_.variants[project_.activeVariantIndex].items.size() + 1);
            item.displayName = "Material LUT";
            item.role = StudioTextureRole::MaterialLut;
            item.dimensions = {8, 23};
            item.pixels.assign(8, std::vector<LUTEntry>(23));
            project_.variants[project_.activeVariantIndex].items.push_back(item);
            project_.activeItemIndex = static_cast<int>(project_.variants[project_.activeVariantIndex].items.size()) - 1;
            onLoadTexture(item.pixels, item.dimensions, item.displayName);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Add Blank 5x16 Cape LUT"))
        {
            ProjectItemEdit item;
            item.itemId = "custom_cape_" + std::to_string(project_.variants[project_.activeVariantIndex].items.size() + 1);
            item.displayName = "Cape LUT";
            item.role = StudioTextureRole::CapeLut;
            item.dimensions = {5, 16};
            item.pixels.assign(5, std::vector<LUTEntry>(16));
            project_.variants[project_.activeVariantIndex].items.push_back(item);
            project_.activeItemIndex = static_cast<int>(project_.variants[project_.activeVariantIndex].items.size()) - 1;
            onLoadTexture(item.pixels, item.dimensions, item.displayName);
            ImGui::CloseCurrentPopup();
        }
    }
    else
    {
        ImGui::BeginChild("CatalogScroll", ImVec2(480, 320), true);
        for (const auto& entry : catalog)
        {
            if (catalogCategoryFilter_ >= 0 && static_cast<int>(entry.category) != catalogCategoryFilter_)
                continue;
            if (!containsCaseInsensitive(entry.displayName, catalogSearch_.data()))
                continue;

            ImGui::Text("[%s] %s", assetCategoryName(entry.category), entry.displayName.c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton(("Add##" + entry.id).c_str()))
            {
                ProjectItemEdit item;
                item.itemId = entry.id;
                item.displayName = entry.displayName;
                item.category = entry.category;
                item.role = entry.primaryRole;
                item.targetTextureHash = entry.nameHash;
                std::string err;
                if (archive_.extractTexture(entry, item.pixels, item.dimensions, err))
                {
                    project_.variants[project_.activeVariantIndex].items.push_back(item);
                    project_.activeItemIndex = static_cast<int>(project_.variants[project_.activeVariantIndex].items.size()) - 1;
                    onLoadTexture(item.pixels, item.dimensions, item.displayName);
                }
                else
                {
                    statusIsError_ = true;
                    statusBanner_ = err;
                }
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndChild();
    }

    if (ImGui::Button("Close"))
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

void StudioPanel::drawZoneAndLooksTab(LUTGrid& activeGrid, LUTDimensions& activeDims,
                                      bool hasActiveTexture, const ApplyRowCallback& onApplyRow)
{
    if (!hasActiveTexture || activeGrid.empty())
    {
        ImGui::TextDisabled("Load a LUT or add an item to edit zones, looks, and themes.");
        return;
    }

    selectedZone = std::clamp(selectedZone, 0, std::max(0, activeDims.rows - 1));

    ImGui::Text("1-Click Whole-Set Themes:");
    if (ImGui::BeginCombo("##ThemeCombo", "Choose a theme to apply across all zones..."))
    {
        for (const auto& theme : lookLibrary_.getThemes())
        {
            if (ImGui::Selectable(theme.name.c_str()))
            {
                for (int r = 0; r < std::min(activeDims.rows, 8); ++r)
                {
                    if (const MaterialLook* look = lookLibrary_.findLook(theme.zoneLookIds[r]))
                    {
                        onApplyRow(r, LookLibrary::toLutRow(*look, activeDims.cols),
                                   "Apply Theme '" + theme.name + "'");
                    }
                }
            }
            if (ImGui::IsItemHovered() && !theme.description.empty())
                ImGui::SetTooltip("%s", theme.description.c_str());
        }
        ImGui::EndCombo();
    }

    ImGui::Separator();
    ImGui::Text("Active Zone (ID Mask Row):");
    for (int r = 0; r < activeDims.rows; ++r)
    {
        if (r > 0) ImGui::SameLine();
        std::string label = "Z" + std::to_string(r + 1);
        const bool selected = (r == selectedZone);
        if (selected) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.85f, 0.62f, 0.12f, 1.0f));
        if (ImGui::Button(label.c_str())) selectedZone = r;
        if (selected) ImGui::PopStyleColor();
    }

    if (activeDims.cols >= 23)
    {
        MaterialLook zone = LookLibrary::extractFromRow(activeGrid[selectedZone], "Zone " + std::to_string(selectedZone + 1));

        static int preDragZone = -1;
        static std::vector<LUTEntry> preDragRow;
        bool anyChanged = false;
        bool anyDeactivated = false;

        auto track = [&](bool changed) {
            if (ImGui::IsItemActivated() && (preDragZone != selectedZone || preDragRow.empty()))
            {
                preDragZone = selectedZone;
                preDragRow = activeGrid[selectedZone];
            }
            if (ImGui::IsItemDeactivatedAfterEdit())
                anyDeactivated = true;
            anyChanged |= changed;
        };

        ImGui::Separator();
        ImGui::Text("Zone %d Semantic Material Controls:", selectedZone + 1);
        track(ImGui::ColorEdit3("Main Color", zone.primaryColor.data()));
        track(ImGui::ColorEdit3("Wear / Secondary Color", zone.secondaryWearColor.data()));
        track(ImGui::ColorEdit3("Scratch Inner Color", zone.scratchInnerColor.data()));

        bool metalChanged = ImGui::SliderFloat("Metalness", &zone.metallicMask[0], 0.0f, 1.0f);
        if (metalChanged)
        {
            zone.metallicMask[1] = zone.metallicMask[0];
            zone.metallicMask[2] = zone.metallicMask[0];
            zone.metallicMask[3] = zone.metallicMask[0];
        }
        track(metalChanged);

        track(ImGui::SliderFloat("Roughness (0=Gloss, 10=Matte)", &zone.roughness, 0.0f, 10.0f));
        track(ImGui::SliderFloat("Wear Intensity", &zone.wearMaskWeights[0], -5.0f, 10.0f));
        track(ImGui::SliderFloat("Scratches Intensity", &zone.scratchMaskWeights[2], -5.0f, 10.0f));
        track(ImGui::SliderFloat("Clearcoat (Gloss Mask)", &zone.clearcoatGlossMask[2], -10.0f, 10.0f));
        track(ImGui::SliderFloat("Emissive Glow", &zone.emissiveGlow, 0.0f, 0.06f, "%.4f"));
        track(ImGui::ColorEdit4("Oil-Slick / Curvature Sheen", zone.curvatureSheen.data()));
        if (zone.curvatureSheen[3] > 0.01f)
            zone.primaryAlphaMode = 1.0f;

        track(ImGui::SliderInt("Cloth / Bump Profile", &zone.bumpMapIndex, 0, 25));
        track(ImGui::SliderFloat("Bump Intensity", &zone.bumpIntensity, 0.0f, 1.0f));
        track(ImGui::Checkbox("Enable Camo", &zone.enableCamo));
        if (zone.enableCamo)
        {
            zone.camoType = std::max(0, zone.camoType);
            track(ImGui::SliderInt("Camo Type", &zone.camoType, 0, 5));
            track(ImGui::SliderFloat("Camo Size", &zone.camoSize, 0.1f, 25.0f));
            track(ImGui::ColorEdit3("Camo 1", zone.camoColors[0].data()));
            track(ImGui::ColorEdit3("Camo 2", zone.camoColors[1].data()));
            track(ImGui::ColorEdit3("Camo 3", zone.camoColors[2].data()));
            track(ImGui::ColorEdit3("Camo 4", zone.camoColors[3].data()));
        }

        if (anyChanged)
        {
            if (preDragZone != selectedZone || preDragRow.empty())
            {
                preDragZone = selectedZone;
                preDragRow = activeGrid[selectedZone];
            }
            activeGrid[selectedZone] = LookLibrary::toLutRow(zone, activeDims.cols);
        }
        if (anyDeactivated && preDragZone == selectedZone && !preDragRow.empty())
        {
            const auto finalRow = activeGrid[selectedZone];
            activeGrid[selectedZone] = preDragRow;
            onApplyRow(selectedZone, finalRow, "Edit Zone " + std::to_string(selectedZone + 1));
            preDragZone = -1;
            preDragRow.clear();
        }

        ImGui::InputTextWithHint("##SaveLookName", "Save Zone as Custom Look...",
                                 customLookName_.data(), customLookName_.size());
        ImGui::SameLine();
        if (ImGui::Button("Save Look") && customLookName_[0] != '\0')
        {
            zone.id = std::string("user_") + customLookName_.data();
            zone.name = customLookName_.data();
            zone.category = "Custom";
            lookLibrary_.addOrUpdateUserLook(zone);
            lookLibrary_.saveUserLooks(userLooksPath());
            customLookName_.fill('\0');
        }
    }

    ImGui::Separator();
    ImGui::Text("Material Looks (%zu Built-In + Custom):", lookLibrary_.getLooks().size());
    ImGui::InputTextWithHint("##LookSearch", "Filter looks (chrome, camo, leather, glow...)",
                             lookSearch_.data(), lookSearch_.size());

    if (ImGui::BeginChild("LookBrowser", ImVec2(0, 240), true))
    {
        for (const auto& look : lookLibrary_.getLooks())
        {
            if (!containsCaseInsensitive(look.name + " " + look.category, lookSearch_.data()))
                continue;

            ImGui::ColorButton(("##sw_" + look.id).c_str(),
                               ImVec4(look.primaryColor[0], look.primaryColor[1], look.primaryColor[2], 1.0f),
                               ImGuiColorEditFlags_NoTooltip, ImVec2(18, 18));
            ImGui::SameLine();
            ImGui::Text("[%s] %s", look.category.c_str(), look.name.c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton(("Apply##" + look.id).c_str()))
            {
                onApplyRow(selectedZone, LookLibrary::toLutRow(look, activeDims.cols),
                           "Apply Look '" + look.name + "' to Zone " + std::to_string(selectedZone + 1));
            }
        }
    }
    ImGui::EndChild();
}

void StudioPanel::drawCanvasToolsTab(LUTGrid& activeGrid, LUTDimensions& activeDims,
                                     bool hasActiveTexture, const ApplyGridCallback& onApplyCanvasDelta)
{
    if (!hasActiveTexture || activeGrid.empty())
    {
        ImGui::TextDisabled("Load a decal sheet, cape mask, or pattern mask first.");
        return;
    }

    ImGui::Text("Cape Design & Pattern Mask Painter (%dx%d)", activeDims.cols, activeDims.rows);
    ImGui::SliderInt("Brush Radius", &brush_.radius, 0, 64);
    ImGui::SliderFloat("Brush Opacity", &brush_.opacity, 0.0f, 1.0f);
    ImGui::SliderFloat("Brush Hardness", &brush_.hardness, 0.0f, 1.0f);
    float col[4] = {brush_.color.r, brush_.color.g, brush_.color.b, brush_.color.a};
    if (ImGui::ColorEdit4("Brush RGBA", col))
        brush_.color = {col[0], col[1], col[2], col[3]};

    ImGui::Checkbox("Erase", &brush_.eraseMode); ImGui::SameLine();
    ImGui::Checkbox("Mirror X", &brush_.mirrorX); ImGui::SameLine();
    ImGui::Checkbox("Mirror Y", &brush_.mirrorY);

    ImGui::Checkbox("R", &brush_.channelMask[0]); ImGui::SameLine();
    ImGui::Checkbox("G", &brush_.channelMask[1]); ImGui::SameLine();
    ImGui::Checkbox("B", &brush_.channelMask[2]); ImGui::SameLine();
    ImGui::Checkbox("A", &brush_.channelMask[3]);

    static int paintX = 0, paintY = 0;
    ImGui::InputInt("Target X", &paintX);
    ImGui::InputInt("Target Y", &paintY);
    if (ImGui::Button("Dab Brush"))
    {
        LUTGrid working = activeGrid;
        const CanvasDelta delta = CanvasPainter::paintLine(working, activeDims, paintX, paintY, paintX, paintY, brush_);
        if (!delta.empty())
            onApplyCanvasDelta(delta, "Brush Dab");
    }
    ImGui::SameLine();
    if (ImGui::Button("Flood Fill"))
    {
        LUTGrid working = activeGrid;
        const CanvasDelta delta = CanvasPainter::floodFill(working, activeDims, paintX, paintY, brush_);
        if (!delta.empty())
            onApplyCanvasDelta(delta, "Flood Fill");
    }

    ImGui::Separator();
    ImGui::Text("Decal Sheet Editor:");
    if (ImGui::Button("Load Decal Image"))
    {
        std::string decalPath = FileDialog::openFile(
            "Load Decal Overlay",
            {{"Images", "*.png;*.tga;*.dds;*.exr;*.jpg;*.bmp"}});
        if (!decalPath.empty())
            hasLoadedDecal_ = CanvasPainter::loadDecalFromFile(decalPath, activeDecal_);
    }
    if (hasLoadedDecal_)
    {
        ImGui::SameLine();
        ImGui::Text("Loaded: %s (%dx%d)", activeDecal_.name.c_str(),
                    activeDecal_.dimensions.cols, activeDecal_.dimensions.rows);
        ImGui::SliderFloat("Center X", &activeDecal_.centerX, 0.0f, 1.0f);
        ImGui::SliderFloat("Center Y", &activeDecal_.centerY, 0.0f, 1.0f);
        ImGui::SliderFloat("Scale X", &activeDecal_.scaleX, 0.02f, 1.0f);
        ImGui::SliderFloat("Scale Y", &activeDecal_.scaleY, 0.02f, 1.0f);
        ImGui::SliderFloat("Rotation (deg)", &activeDecal_.rotationDeg, -180.0f, 180.0f);
        ImGui::SliderFloat("Decal Opacity", &activeDecal_.opacity, 0.0f, 1.0f);
        ImGui::ColorEdit4("Decal Tint", activeDecal_.tint.data());
        if (ImGui::Button("Stamp Decal onto Active Sheet"))
        {
            LUTGrid working = activeGrid;
            const CanvasDelta delta = CanvasPainter::stampDecal(working, activeDims, activeDecal_);
            if (!delta.empty())
                onApplyCanvasDelta(delta, "Stamp Decal '" + activeDecal_.name + "'");
        }
    }
}

void StudioPanel::drawPreview3DTab(const LUTGrid& activeGrid, const LUTDimensions& activeDims,
                                   bool hasActiveTexture)
{
    if (!preview3D_.isInitialized())
    {
        ImGui::TextColored(ImVec4(1.0f, 0.4f, 0.4f, 1.0f),
                           "3D preview renderer failed to initialize OpenGL 3.3 shaders.");
        return;
    }

    if (hasActiveTexture)
        preview3D_.updateLutTexture(activeGrid, activeDims);

    ImGui::SliderFloat("Exposure", &lighting_.exposure, 0.2f, 3.0f);
    ImGui::SliderFloat("Ambient", &lighting_.ambientStrength, 0.0f, 1.0f);
    ImGui::SliderFloat3("Sun Dir", lighting_.sunDir.data(), -1.0f, 1.0f);
    ImGui::Checkbox("Transparent BG", &lighting_.transparentBackground);

    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const int vpW = std::max(128, static_cast<int>(avail.x));
    const int vpH = std::max(128, static_cast<int>(avail.y));
    preview3D_.renderViewport(vpW, vpH, camera_, lighting_);

    const ImVec2 imgPos = ImGui::GetCursorScreenPos();
    ImGui::Image((ImTextureID)(intptr_t)preview3D_.getColorTextureId(),
                 ImVec2(static_cast<float>(vpW), static_cast<float>(vpH)),
                 ImVec2(0, 1), ImVec2(1, 0));

    if (ImGui::IsItemHovered())
    {
        if (ImGui::IsMouseDragging(ImGuiMouseButton_Right))
        {
            const ImVec2 d = ImGui::GetIO().MouseDelta;
            camera_.yawDeg -= d.x * 0.5f;
            camera_.pitchDeg = std::clamp(camera_.pitchDeg + d.y * 0.5f, -80.0f, 80.0f);
        }
        camera_.distance = std::clamp(camera_.distance - ImGui::GetIO().MouseWheel * 0.25f, 0.8f, 12.0f);

        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        {
            const ImVec2 mp = ImGui::GetMousePos();
            const float u = (mp.x - imgPos.x) / static_cast<float>(vpW);
            const float v = (mp.y - imgPos.y) / static_cast<float>(vpH);
            const int picked = preview3D_.pickZoneAtNormalizedUv(u, v);
            if (picked >= 0)
                selectedZone = picked;
        }
    }
}

void StudioPanel::drawShowcaseTab()
{
    ImGui::Text("4K Squad Showcase Key Art Renderer (3840x2160)");
    for (int i = 0; i < 4; ++i)
    {
        auto& slot = project_.showcaseSquad[i];
        ImGui::PushID(i);
        ImGui::Checkbox(("Enable Slot " + std::to_string(i + 1)).c_str(), &slot.enabled);
        if (slot.enabled)
        {
            ImGui::SliderFloat3("Position", slot.position.data(), -5.0f, 5.0f);
            ImGui::SliderFloat("Yaw", &slot.yawDegrees, -180.0f, 180.0f);
            ImGui::SliderFloat("Scale", &slot.scale, 0.2f, 3.0f);
        }
        ImGui::Separator();
        ImGui::PopID();
    }

    if (ImGui::Button("Export 4K Showcase PNG"))
    {
        std::string outPng = FileDialog::saveFile("Save 4K Showcase PNG", {{"PNG Image", "*.png"}}, "", "showcase_4k.png");
        if (!outPng.empty())
        {
            const bool ok = preview3D_.renderShowcase4K(outPng, project_, camera_, lighting_);
            statusIsError_ = !ok;
            statusBanner_ = ok ? ("Exported 4K Showcase PNG: " + outPng)
                               : "Failed to export 4K Showcase PNG.";
        }
    }
}
