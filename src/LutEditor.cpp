#include "LutEditor.h"
#include "ExrLoader.h"
#include "ExrWriter.h"
#include "DdsWriter.h"
#include "DdsReader.h"
#include "WicImageCodec.h"
#include "FileDialog.h"
#include "Logger.h"
#include "WindowConfig.h"
#include "resource.h"

#include <glad/glad.h>
#include <nlohmann/json.hpp>
#include "../external/imgui/imgui.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <limits>
#include <sstream>
#include <unordered_set>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#undef min
#undef max
#endif

namespace
{
bool isWicImageExtension(const std::string& extension)
{
    return extension == ".png" || extension == ".jpg" || extension == ".jpeg" ||
        extension == ".bmp" || extension == ".tif" || extension == ".tiff" ||
        extension == ".tga";
}

bool samePathComponent(const std::filesystem::path& left,
                       const std::filesystem::path& right)
{
#ifdef _WIN32
    const std::wstring leftComponent = left.native();
    const std::wstring rightComponent = right.native();
    return CompareStringOrdinal(leftComponent.c_str(),
                                static_cast<int>(leftComponent.size()),
                                rightComponent.c_str(),
                                static_cast<int>(rightComponent.size()),
                                TRUE) == CSTR_EQUAL;
#else
    return left == right;
#endif
}

bool pathIsWithin(const std::filesystem::path& child,
                  const std::filesystem::path& parent)
{
    auto childComponent = child.begin();
    for (auto parentComponent = parent.begin(); parentComponent != parent.end();
         ++parentComponent, ++childComponent)
    {
        if (childComponent == child.end() ||
            !samePathComponent(*childComponent, *parentComponent))
        {
            return false;
        }
    }
    return true;
}

bool pathRelativeTo(const std::filesystem::path& child,
                    const std::filesystem::path& parent,
                    std::filesystem::path& relative)
{
    if (!pathIsWithin(child, parent))
        return false;

    relative.clear();
    auto childComponent = child.begin();
    for (auto parentComponent = parent.begin(); parentComponent != parent.end();
         ++parentComponent, ++childComponent)
    {
        if (childComponent == child.end())
            return false;
    }
    for (; childComponent != child.end(); ++childComponent)
        relative /= *childComponent;
    return !relative.empty();
}

std::string modAssetCacheKey(const std::string& path)
{
    if (path.empty())
        return {};

    std::error_code error;
    std::filesystem::path normalized = std::filesystem::weakly_canonical(path, error);
    if (error)
        normalized = std::filesystem::path(path).lexically_normal();

    std::string key = normalized.string();
#ifdef _WIN32
    std::transform(key.begin(), key.end(), key.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
#endif
    return key;
}

std::filesystem::path stripTrailingSeparator(std::filesystem::path p)
{
    if (p.has_filename())
        return p;
    std::string s = p.string();
    while (s.size() > 1 && (s.back() == '\\' || s.back() == '/'))
    {
#ifdef _WIN32
        if (s.size() == 3 && s[1] == ':') break;
#endif
        s.pop_back();
    }
    return std::filesystem::path(s);
}
} // namespace

LutEditor::LutEditor()
    : updateChecker_("paytonrog", "paydex-lut-editor", "1.2.2"),
      showUpdatePopup_(false),
      updateNotificationShown_(false)
{
    dimensions.rows = 8;
    dimensions.cols = 23;
    groupByRows = true;

    exportFilename.fill('\0');
    strcpy(exportFilename.data(), "output.dds");
    modAssetSearch.fill('\0');
    clearUndoHistory();
    newPresetName.fill('\0');

    loadPresets();
    loadDebugShineData();

    WindowState windowState = WindowConfig::loadWindowState();
    fontSize = windowState.fontSize;
    showPixelGridWindow = windowState.showPixelGrid;
    showPresetsWindow = windowState.showRowPresets;
    showScratchPixelWindow = windowState.showScratchPixel;

    scratchPixel = {1.0f, 1.0f, 1.0f, 1.0f};
    updateChecker_.checkForUpdates();
}

LutEditor::~LutEditor()
{
    destroyPixelGridTexture();
}

void LutEditor::initializeGraphics()
{
    studioPanel.initializeGraphics();
}

void LutEditor::shutdownGraphics()
{
    studioPanel.shutdownGraphics();
    destroyPixelGridTexture();
}

bool LutEditor::loadEXR(const std::string& path)
{
    LUTGrid loadedLut;
    LUTDimensions loadedDimensions;
    if (!ExrLoader::load(path, loadedLut, loadedDimensions))
    {
        LOG_ERROR("Failed to load EXR: " + path);
        return false;
    }
    return setLoadedTexture(path, std::move(loadedLut), loadedDimensions, false, false);
}

bool LutEditor::loadDDS(const std::string& path)
{
    LUTGrid loadedLut;
    LUTDimensions loadedDimensions;
    bool isRgba32Float = false;
    if (!DdsReader::load(path, loadedLut, loadedDimensions, &isRgba32Float))
    {
        LOG_ERROR("Failed to load DDS: " + path);
        return false;
    }
    return setLoadedTexture(path, std::move(loadedLut), loadedDimensions, false, isRgba32Float);
}

bool LutEditor::loadImage(const std::string& path)
{
    LUTGrid loadedPixels;
    LUTDimensions loadedDimensions;
    if (!WicImageCodec::load(path, loadedPixels, loadedDimensions))
    {
        LOG_ERROR("Failed to load image: " + path);
        return false;
    }
    return setLoadedTexture(path, std::move(loadedPixels), loadedDimensions, true, false);
}

bool LutEditor::setLoadedTexture(const std::string& path, LUTGrid&& loadedPixels,
                                 const LUTDimensions& loadedDimensions, bool isImage,
                                 bool ddsQuickSaveCompatible)
{
    preserveActiveModAssetEdits();

    lut = std::move(loadedPixels);
    dimensions = loadedDimensions;
    exrLoaded = true;
    imageLoaded = isImage;
    currentDdsQuickSaveCompatible = ddsQuickSaveCompatible;
    currentExrPath = path;
    activeModRootPath = isModAssetPath(path) ? modRootPath : "";
    clearUndoHistory();
    currentAssetHasEdits = false;
    selection.clear();
    hasSnappedPixel = false;
    pixelGridTextureDirty = true;
    columnMappings.clear();
    mappingsLoaded = false;

    restoreModAssetEditsForCurrentFile();
    if (!imageLoaded)
        loadMappingForType(currentMappingType);

    updateExportFilename();
    return true;
}

bool LutEditor::isModAssetPath(const std::string& path) const
{
    return isFileWithinRoot(path, modRootPath);
}

bool LutEditor::isFileWithinRoot(const std::string& path, const std::string& rootPath) const
{
    if (path.empty() || rootPath.empty())
        return false;

    std::error_code error;
    const std::filesystem::path root = std::filesystem::weakly_canonical(rootPath, error);
    if (error) return false;
    const std::filesystem::path asset = std::filesystem::weakly_canonical(path, error);
    if (error) return false;
    return pathIsWithin(asset, root) && !pathIsWithin(root, asset);
}

void LutEditor::preserveActiveModAssetEdits()
{
    if (!currentAssetHasEdits || !isFileWithinRoot(currentExrPath, activeModRootPath))
        return;

    ModAssetEditState state;
    state.sourcePath = currentExrPath;
    state.sourceRoot = activeModRootPath;
    state.pixels = std::move(lut);
    state.dimensions = dimensions;
    state.undo = std::move(undoStack);
    state.redo = std::move(redoStack);
    modAssetEdits[modAssetCacheKey(currentExrPath)] = std::move(state);
}

void LutEditor::restoreModAssetEditsForCurrentFile()
{
    const std::string key = modAssetCacheKey(currentExrPath);
    const auto found = modAssetEdits.find(key);
    if (found == modAssetEdits.end())
        return;

    lut = std::move(found->second.pixels);
    dimensions = found->second.dimensions;
    activeModRootPath = found->second.sourceRoot;
    undoStack = std::move(found->second.undo);
    redoStack = std::move(found->second.redo);
    currentAssetHasEdits = true;
    pixelGridTextureDirty = true;
    modAssetEdits.erase(found);
}

bool LutEditor::createNewLUT(int rows, int cols)
{
    if (rows <= 0 || cols <= 0)
    {
        LOG_ERROR("Invalid dimensions for new LUT: " + std::to_string(rows) + " x " + std::to_string(cols));
        return false;
    }
    if (static_cast<uint64_t>(rows) * static_cast<uint64_t>(cols) > MAX_EDITABLE_PIXEL_COUNT)
    {
        LOG_ERROR("New LUT exceeds the 16-megapixel editing limit.");
        return false;
    }

    LUTDimensions oldDims = dimensions;
    LUTGrid oldGrid = lut;
    preserveActiveModAssetEdits();

    dimensions.rows = rows;
    dimensions.cols = cols;
    lut.assign(rows, std::vector<LUTEntry>(cols, LUTEntry{0.0f, 0.0f, 0.0f, 0.0f}));

    exrLoaded = true;
    imageLoaded = false;
    currentDdsQuickSaveCompatible = false;
    currentExrPath.clear();
    currentAssetHasEdits = false;
    activeModRootPath.clear();
    mappingsLoaded = false;
    selection.clear();
    hasSnappedPixel = false;
    pixelGridTextureDirty = true;

    recordGridResize(oldDims, oldGrid, "Create New LUT " + std::to_string(rows) + "x" + std::to_string(cols));
    loadMappingForType(currentMappingType);

    exportFilename.fill('\0');
    strcpy(exportFilename.data(), "new_lut.dds");
    return true;
}

bool LutEditor::saveDDS(const std::string& path)
{
    if (!exrLoaded) return false;

    std::string sourceExtension = std::filesystem::path(currentExrPath).extension().string();
    std::transform(sourceExtension.begin(), sourceExtension.end(), sourceExtension.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    if (sourceExtension == ".dds" && !currentDdsQuickSaveCompatible)
    {
        std::error_code error;
        if (std::filesystem::equivalent(path, currentExrPath, error) && !error)
        {
            LOG_ERROR("Refusing to overwrite a DDS with a different encoding. Export to a new file instead.");
            return false;
        }
    }

    if (!DdsWriter::save(path, lut, dimensions))
    {
        LOG_ERROR("Failed to save DDS: " + path);
        return false;
    }
    return true;
}

bool LutEditor::saveEXR(const std::string& path)
{
    if (!exrLoaded) return false;
    if (!ExrWriter::save(path, lut, dimensions))
    {
        LOG_ERROR("Failed to save EXR: " + path);
        return false;
    }
    return true;
}

bool LutEditor::savePNG(const std::string& path)
{
    if (!exrLoaded) return false;
    return WicImageCodec::savePng(path, lut, dimensions);
}

bool LutEditor::saveTGA(const std::string& path)
{
    if (!exrLoaded) return false;
    return WicImageCodec::saveTga(path, lut, dimensions);
}

bool LutEditor::quickSave()
{
    if (!exrLoaded || currentExrPath.empty() || imageLoaded)
        return false;

    size_t lastDot = currentExrPath.find_last_of('.');
    if (lastDot == std::string::npos)
        return false;

    std::string extension = currentExrPath.substr(lastDot + 1);
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });

    if (extension == "exr")
        return saveEXR(currentExrPath);
    if (extension == "dds")
    {
        if (!currentDdsQuickSaveCompatible)
        {
            LOG_WARNING("Quick Save disabled for incompatible DDS encoding.");
            return false;
        }
        return saveDDS(currentExrPath);
    }
    return false;
}

bool LutEditor::handleDroppedFile(const std::string& filePath)
{
    std::string extension = std::filesystem::path(filePath).extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    if (extension != ".exr" && extension != ".dds" && !isWicImageExtension(extension))
    {
        LOG_ERROR("Unsupported texture file: " + filePath);
        return false;
    }

    if (exrLoaded)
    {
        droppedFilePath = filePath;
        showConfirmationModal = true;
        return true;
    }

    if (extension == ".exr") return loadEXR(filePath);
    if (extension == ".dds") return loadDDS(filePath);
    return loadImage(filePath);
}

void LutEditor::loadMappings(int resourceId)
{
    std::vector<char> jsonData = loadResource(resourceId);
    if (jsonData.empty())
    {
        mappingsLoaded = false;
        return;
    }

    try
    {
        nlohmann::json j = nlohmann::json::parse(jsonData.begin(), jsonData.end());
        columnMappings.clear();

        if (j.contains("columns"))
        {
            for (auto& [colKey, colData] : j["columns"].items())
            {
                int colNum = std::stoi(colKey);
                ColumnMapping colMapping;
                colMapping.name = colData.value("name", "Unknown");
                colMapping.description = colData.value("description", "");

                if (colData.contains("channels"))
                {
                    for (auto& [channelKey, channelData] : colData["channels"].items())
                    {
                        ChannelMapping chMapping;
                        chMapping.type = channelData.value("type", "slider");
                        chMapping.min = channelData.value("min", 0.0f);
                        chMapping.max = channelData.value("max", 1.0f);
                        chMapping.description = channelData.value("description", "");

                        if (channelData.contains("options"))
                        {
                            for (auto& [optKey, optValue] : channelData["options"].items())
                                chMapping.options[optKey] = optValue.get<std::string>();
                        }
                        colMapping.channels[channelKey] = chMapping;
                    }
                }
                columnMappings[colNum] = colMapping;
            }
        }
        mappingsLoaded = true;
    }
    catch (const std::exception& e)
    {
        LOG_ERROR("Failed to parse mappings: " + std::string(e.what()));
        mappingsLoaded = false;
    }
}

void LutEditor::loadDebugShineData()
{
    std::vector<char> jsonData = loadResource(IDR_DEBUGSHINE_JSON);
    if (jsonData.empty()) return;

    try
    {
        nlohmann::json j = nlohmann::json::parse(jsonData.begin(), jsonData.end());
        debugColumn.clear();
        if (j.is_array())
        {
            for (const auto& entryJson : j)
            {
                if (entryJson.contains("r") && entryJson.contains("g") &&
                    entryJson.contains("b") && entryJson.contains("a"))
                {
                    debugColumn.push_back({
                        entryJson.at("r").get<float>(),
                        entryJson.at("g").get<float>(),
                        entryJson.at("b").get<float>(),
                        entryJson.at("a").get<float>()
                    });
                }
            }
        }
    }
    catch (const std::exception& e)
    {
        LOG_ERROR("Failed to parse debugshine.json: " + std::string(e.what()));
        debugColumn.clear();
    }
}

void LutEditor::draw()
{
    if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S))
    {
        if (quickSave())
            ImGui::OpenPopup("SaveNotification");
    }

    if (ImGui::BeginPopupModal("SaveNotification", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove))
    {
        static bool showDemocracyMessage = false;
        static bool messageDecided = false;
        if (!messageDecided)
        {
            showDemocracyMessage = ((rand() % 100 + 1) == 1);
            messageDecided = true;
        }
        ImGui::Text(showDemocracyMessage ? "For Democracy!" : "Saved!");

        static float popupTimer = 0.0f;
        popupTimer += ImGui::GetIO().DeltaTime;
        if (popupTimer >= 1.0f)
        {
            popupTimer = 0.0f;
            messageDecided = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    if (updateChecker_.isUpdateAvailable() && !updateNotificationShown_)
    {
        ImGui::OpenPopup("Update Available");
        updateNotificationShown_ = true;
    }

    if (ImGui::BeginPopupModal("Update Available", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        ImGui::Text("A new version of the LUT Editor is available!");
        ImGui::Text("Current version: 1.2.2");
        ImGui::Text("Latest version: %s", updateChecker_.getLatestVersion().c_str());
        ImGui::Separator();

        if (ImGui::Button("Github Page", ImVec2(120, 0)))
        {
#ifdef _WIN32
            ShellExecuteA(NULL, "open", updateChecker_.getReleaseUrl().c_str(), NULL, NULL, SW_SHOWNORMAL);
#endif
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Close", ImVec2(120, 0)))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    ImGui::Begin("Value Editor");
    showControls();
    if (exrLoaded)
    {
        showGrid();
    }
    else
    {
        ImGui::Separator();
        ImGui::Text("No file loaded. Use Options or LUT Studio Workspace to open or create an item.");
    }
    ImGui::End();

    if (showOptionsWindowFlag) showOptionsWindow();
    if (showModBrowserWindow) showModBrowserWindowUI();
    if (exrLoaded && showPixelGridWindow) showPixelGrid();
    showPresetsWindowUI();
    if (showScratchPixelWindow) showScratchPixelWindowUI();

    studioPanel.draw(
        lut, dimensions, exrLoaded,
        [this](int row, const std::vector<LUTEntry>& newRow, const std::string& desc)
        {
            if (row < 0 || row >= dimensions.rows) return;
            std::vector<std::pair<PixelPosition, std::pair<LUTEntry, LUTEntry>>> changes;
            for (int col = 0; col < dimensions.cols && col < static_cast<int>(newRow.size()); ++col)
            {
                const LUTEntry oldVal = lut[row][col];
                const LUTEntry newVal = newRow[col];
                if (oldVal.r != newVal.r || oldVal.g != newVal.g ||
                    oldVal.b != newVal.b || oldVal.a != newVal.a)
                {
                    changes.emplace_back(PixelPosition(row, col), std::make_pair(oldVal, newVal));
                    lut[row][col] = newVal;
                }
            }
            if (!changes.empty())
                recordMultiPixelChange(changes, desc);
            pixelGridTextureDirty = true;
        },
        [this](const CanvasDelta& delta, const std::string& desc)
        {
            std::vector<std::pair<PixelPosition, std::pair<LUTEntry, LUTEntry>>> changes;
            changes.reserve(delta.size());
            for (const auto& item : delta)
            {
                const int row = item.first.first;
                const int col = item.first.second;
                if (row >= 0 && row < dimensions.rows && col >= 0 && col < dimensions.cols)
                {
                    lut[row][col] = item.second.second;
                    changes.emplace_back(PixelPosition(row, col), item.second);
                }
            }
            if (!changes.empty())
                recordMultiPixelChange(changes, desc);
            pixelGridTextureDirty = true;
        },
        [this](const LUTGrid& pixels, const LUTDimensions& dims, const std::string& name)
        {
            LUTGrid copy = pixels;
            const bool treatAsImage = static_cast<uint64_t>(dims.rows) * dims.cols > 4096;
            setLoadedTexture(name, std::move(copy), dims, treatAsImage, false);
        });

    if (showConfirmationModal)
        ImGui::OpenPopup("Confirm File Load");

    if (ImGui::BeginPopupModal("Confirm File Load", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        if (isFileWithinRoot(currentExrPath, activeModRootPath))
            ImGui::Text("Switch files? Edited textures from this mod remain in the current session.\nExport the mod folder before closing to keep them.\n");
        else
            ImGui::Text("Are you sure you want to load a new file?\nAll unsaved changes will be lost.\n");
        ImGui::Separator();

        if (ImGui::Button("OK", ImVec2(120, 0)))
        {
            showConfirmationModal = false;
            std::string extension = std::filesystem::path(droppedFilePath).extension().string();
            std::transform(extension.begin(), extension.end(), extension.begin(),
                           [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            if (extension == ".exr") loadEXR(droppedFilePath);
            else if (extension == ".dds") loadDDS(droppedFilePath);
            else if (isWicImageExtension(extension)) loadImage(droppedFilePath);
            ImGui::CloseCurrentPopup();
        }
        ImGui::SetItemDefaultFocus();
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0)))
        {
            showConfirmationModal = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void LutEditor::updateExportFilename()
{
    if (!currentExrPath.empty())
    {
        size_t lastSlash = currentExrPath.find_last_of("/\\");
        std::string filename = (lastSlash != std::string::npos) ? currentExrPath.substr(lastSlash + 1) : currentExrPath;
        exportFilename.fill('\0');
        strncpy(exportFilename.data(), filename.c_str(), exportFilename.size() - 1);
    }
}

void LutEditor::showControls()
{
    if (!exrLoaded)
    {
        ImGui::Text("No file loaded");
        ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Open Options or LUT Studio Workspace to load files");
    }
    ImGui::Separator();
}

void LutEditor::showOptionsWindow()
{
    ImGui::Begin("Options", nullptr);

    ImGui::Text("Loose Mod Workspace:");
    if (ImGui::Button("Browse Mod Folder"))
    {
        std::string folderPath = FileDialog::selectFolder("Select an extracted mod folder", modRootPath);
        if (!folderPath.empty() && scanModAssets(folderPath))
            showModBrowserWindow = true;
    }
    ImGui::Separator();

    ImGui::Text("File Operations:");
    if (ImGui::Button("Load EXR"))
    {
        std::string filePath = FileDialog::openFile("Open EXR File", {{"EXR Files", "*.exr"}});
        if (!filePath.empty()) handleDroppedFile(filePath);
    }
    ImGui::SameLine();
    if (ImGui::Button("Load DDS"))
    {
        std::string filePath = FileDialog::openFile("Open DDS File", {{"DDS Files", "*.dds"}});
        if (!filePath.empty()) handleDroppedFile(filePath);
    }
    ImGui::SameLine();
    if (ImGui::Button("Load Image"))
    {
        std::string filePath = FileDialog::openFile(
            "Open Image Texture",
            {{"PNG, JPEG, BMP, TIFF, TGA", "*.png;*.jpg;*.jpeg;*.bmp;*.tif;*.tiff;*.tga"}});
        if (!filePath.empty()) handleDroppedFile(filePath);
    }
    ImGui::SameLine();
    if (ImGui::Button("New LUT"))
        ImGui::OpenPopup("New LUT Dimensions");

    if (ImGui::BeginPopupModal("New LUT Dimensions", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        static int newRows = 8;
        static int newCols = 23;
        ImGui::Text("Create a new LUT with all RGBA values set to 0");
        ImGui::Separator();
        ImGui::SetNextItemWidth(100); ImGui::InputInt("Rows", &newRows, 1, 10);
        newRows = std::max(1, newRows);
        ImGui::SetNextItemWidth(100); ImGui::InputInt("Columns", &newCols, 1, 10);
        newCols = std::max(1, newCols);
        ImGui::Separator();
        if (ImGui::Button("Create", ImVec2(120, 0)) && createNewLUT(newRows, newCols))
            ImGui::CloseCurrentPopup();
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0)))
            ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    ImGui::Separator();
    if (exrLoaded)
    {
        if (!imageLoaded)
        {
            ImGui::Text("LUT Settings:");
            const char* mappingTypeNames[] = {"Material", "Secondary Cape", "Pattern", "Unknown"};
            int currentMappingIndex = static_cast<int>(currentMappingType);
            if (ImGui::Combo("##MappingType", &currentMappingIndex, mappingTypeNames, 4))
            {
                MappingType newType = static_cast<MappingType>(currentMappingIndex);
                if (newType != currentMappingType)
                {
                    currentMappingType = newType;
                    loadMappingForType(currentMappingType);
                }
            }
        }

        ImGui::Separator();
        showUndoRedoControls();

        ImGui::Text("Export:");
        ImGui::Text("Filename: %s", exportFilename.data());
        auto exportWithExt = [&](const char* title, const char* filterName, const char* filterExt, const char* ext, auto saveFn)
        {
            std::string defaultName = exportFilename.data();
            if (defaultName.empty()) defaultName = std::string("output") + ext;
            else
            {
                size_t dot = defaultName.find_last_of('.');
                defaultName = (dot == std::string::npos ? defaultName : defaultName.substr(0, dot)) + ext;
            }
            std::string filePath = FileDialog::saveFile(title, {{filterName, filterExt}}, "", defaultName);
            if (!filePath.empty() && saveFn(filePath))
            {
                size_t lastSlash = filePath.find_last_of("/\\");
                std::string filename = (lastSlash != std::string::npos) ? filePath.substr(lastSlash + 1) : filePath;
                exportFilename.fill('\0');
                strncpy(exportFilename.data(), filename.c_str(), exportFilename.size() - 1);
            }
        };

        if (ImGui::Button("Export as EXR")) exportWithExt("Save EXR File", "EXR Files", "*.exr", ".exr", [&](const std::string& p) { return saveEXR(p); });
        ImGui::SameLine();
        if (ImGui::Button("Export as DDS")) exportWithExt("Save DDS File", "DDS Files", "*.dds", ".dds", [&](const std::string& p) { return saveDDS(p); });
        ImGui::SameLine();
        if (ImGui::Button("Export as PNG")) exportWithExt("Save PNG Texture", "PNG Files", "*.png", ".png", [&](const std::string& p) { return savePNG(p); });
        ImGui::SameLine();
        if (ImGui::Button("Export as TGA")) exportWithExt("Save TGA Texture", "TGA Files", "*.tga", ".tga", [&](const std::string& p) { return saveTGA(p); });
        ImGui::Separator();
    }

    ImGui::Text("Bulk Conversion:");
    if (ImGui::Button("Bulk Convert to EXR"))
    {
        std::string folderPath = FileDialog::selectFolder("Select folder with DDS files to convert to EXR");
        if (!folderPath.empty()) bulkConvertToEXR(folderPath);
    }
    ImGui::SameLine();
    if (ImGui::Button("Bulk Convert to DDS"))
    {
        std::string folderPath = FileDialog::selectFolder("Select folder with EXR files to convert to DDS");
        if (!folderPath.empty()) bulkConvertToDDS(folderPath);
    }

    ImGui::Separator();
    ImGui::Text("Debug Operations:");
    if (ImGui::Button("Temporarily Replace Current File With Debug LUT"))
        ImGui::OpenPopup("ConfirmReplaceDebugLut");

    if (ImGui::BeginPopupModal("ConfirmReplaceDebugLut", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove))
    {
        ImGui::Text("Replace the file on disk with an 8x23 debug LUT? Make sure you have a backup.");
        ImGui::Separator();
        if (ImGui::Button("Replace file on disk", ImVec2(200, 0)))
        {
            replaceFileWithDebugLut();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0))) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    ImGui::Separator();
    ImGui::Text("Window Visibility:");
    if (ImGui::Button("Toggle LUT Studio Workspace"))
        studioPanel.showStudioWindow = !studioPanel.showStudioWindow;

    auto saveToggles = [&]() {
        WindowState ws = WindowConfig::loadWindowState();
        ws.fontSize = fontSize;
        ws.showPixelGrid = showPixelGridWindow;
        ws.showRowPresets = showPresetsWindow;
        ws.showScratchPixel = showScratchPixelWindow;
        WindowConfig::saveWindowState(ws);
    };

    if (exrLoaded && ImGui::Button("Toggle Pixel Grid Window"))
    {
        showPixelGridWindow = !showPixelGridWindow;
        saveToggles();
    }
    if (ImGui::Button("Toggle Row Presets Window"))
    {
        showPresetsWindow = !showPresetsWindow;
        saveToggles();
    }
    if (ImGui::Button("Toggle Scratch Pixel"))
    {
        showScratchPixelWindow = !showScratchPixelWindow;
        saveToggles();
    }

    ImGui::Separator();
    ImGui::Text("UI Settings:");
    ImGui::SliderFloat("Font Size", &fontSize, 12.0f, 48.0f, "%.0f");
    if (ImGui::IsItemDeactivatedAfterEdit())
        saveToggles();

    ImGui::End();
}

bool LutEditor::scanModAssets(const std::string& folderPath)
{
    std::error_code error;
    if (!std::filesystem::is_directory(folderPath, error))
    {
        LOG_ERROR("Cannot browse mod folder: " + folderPath);
        return false;
    }

    std::vector<std::string> discoveredAssets;
    try
    {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(
                 folderPath, std::filesystem::directory_options::skip_permission_denied, error))
        {
            if (error || !entry.is_regular_file(error) || error)
                continue;

            std::string extension = entry.path().extension().string();
            std::transform(extension.begin(), extension.end(), extension.begin(),
                           [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            if (extension == ".exr" || extension == ".dds" || isWicImageExtension(extension))
                discoveredAssets.push_back(entry.path().string());
        }
    }
    catch (const std::filesystem::filesystem_error& e)
    {
        LOG_ERROR("Failed while scanning mod folder " + folderPath + ": " + e.what());
        return false;
    }

    std::sort(discoveredAssets.begin(), discoveredAssets.end());
    modRootPath = stripTrailingSeparator(std::filesystem::path(folderPath).lexically_normal()).string();
    modAssetPaths = std::move(discoveredAssets);
    return true;
}

bool LutEditor::exportCurrentModAssetCopy(const std::string& outputRoot)
{
    if (!exrLoaded || currentExrPath.empty() || modRootPath.empty())
    {
        LOG_ERROR("Open an asset from the Mod Asset Browser before exporting a mod copy.");
        return false;
    }
    return exportModAssetCopy(currentExrPath, lut, dimensions, outputRoot);
}

bool LutEditor::exportModAssetCopy(const std::string& sourceFilePath,
                                   const LUTGrid& pixels,
                                   const LUTDimensions& assetDimensions,
                                   const std::string& outputRoot)
{
    if (sourceFilePath.empty() || modRootPath.empty())
        return false;

    std::error_code error;
    const std::filesystem::path sourceRoot = std::filesystem::weakly_canonical(modRootPath, error);
    if (error) return false;
    const std::filesystem::path sourcePath = std::filesystem::weakly_canonical(sourceFilePath, error);
    if (error) return false;
    if (!pathIsWithin(sourcePath, sourceRoot) || pathIsWithin(sourceRoot, sourcePath))
        return false;

    std::filesystem::path relativePath;
    if (!pathRelativeTo(sourcePath, sourceRoot, relativePath))
        return false;
    const std::filesystem::path destinationRoot = std::filesystem::weakly_canonical(outputRoot, error);
    if (error || !std::filesystem::is_directory(destinationRoot, error) || error)
        return false;
    if (pathIsWithin(destinationRoot, sourceRoot))
        return false;

    std::filesystem::path destinationPath = destinationRoot / relativePath;
    std::string extension = sourcePath.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });

    if (extension != ".exr" && extension != ".dds" && extension != ".tga")
    {
        if (!isWicImageExtension(extension))
            return false;
        destinationPath.replace_extension(".png");
        if (extension != ".png")
        {
            std::filesystem::path sourcePngPath = sourcePath;
            sourcePngPath.replace_extension(".png");
            if (std::filesystem::exists(sourcePngPath, error) || error)
                return false;
        }
    }

    std::filesystem::create_directories(destinationPath.parent_path(), error);
    if (error) return false;

    if (extension == ".exr") return ExrWriter::save(destinationPath.string(), pixels, assetDimensions);
    if (extension == ".dds") return DdsWriter::save(destinationPath.string(), pixels, assetDimensions);
    if (extension == ".tga") return WicImageCodec::saveTga(destinationPath.string(), pixels, assetDimensions);
    return WicImageCodec::savePng(destinationPath.string(), pixels, assetDimensions);
}

bool LutEditor::exportModFolderCopy(const std::string& outputParent)
{
    modExportStatus.clear();
    modExportStatusIsError = false;

    const auto fail = [this](const std::string& message) {
        modExportStatus = message;
        modExportStatusIsError = true;
        LOG_ERROR(message);
        return false;
    };

    if (modRootPath.empty())
        return fail("Select a mod folder in the Mod Asset Browser first.");

    std::error_code error;
    const std::filesystem::path sourceRoot =
        stripTrailingSeparator(std::filesystem::weakly_canonical(modRootPath, error));
    if (error || !std::filesystem::is_directory(sourceRoot, error) || error)
        return fail("Could not access the selected mod folder.");

    const std::filesystem::path outputParentPath = std::filesystem::weakly_canonical(outputParent, error);
    if (error || !std::filesystem::is_directory(outputParentPath, error) || error)
        return fail("Could not access the selected output parent folder.");

    const std::string sourceFolderName = sourceRoot.filename().string();
    if (sourceFolderName.empty())
        return fail("Could not determine a name for the source mod folder.");

    const std::filesystem::path destinationRoot = outputParentPath / (sourceFolderName + "-edited");
    const std::filesystem::path normalizedDestination = std::filesystem::weakly_canonical(destinationRoot, error);
    if (error)
        return fail("Could not resolve the destination folder.");
    if (normalizedDestination == sourceRoot ||
        pathIsWithin(normalizedDestination, sourceRoot) ||
        pathIsWithin(sourceRoot, normalizedDestination))
        return fail("Choose an output parent separate from the source folder.");
    if (std::filesystem::exists(destinationRoot, error) || error)
        return fail("Destination already exists: " + destinationRoot.string());

    std::filesystem::path stagingRoot = destinationRoot;
    stagingRoot += ".paydex-tmp";
    if (std::filesystem::exists(stagingRoot, error) || error)
        return fail("Temporary export folder already exists: " + stagingRoot.string());
    if (!std::filesystem::create_directory(stagingRoot, error) || error)
        return fail("Could not create temporary export folder.");

    const auto failAndCleanup = [this, &stagingRoot](const std::string& message) {
        std::error_code cleanupError;
        std::filesystem::remove_all(stagingRoot, cleanupError);
        modExportStatus = message;
        modExportStatusIsError = true;
        LOG_ERROR(message);
        return false;
    };

    std::filesystem::recursive_directory_iterator iterator(sourceRoot, error);
    const std::filesystem::recursive_directory_iterator end;
    if (error) return failAndCleanup("Could not scan source mod folder.");

    while (iterator != end)
    {
        const std::filesystem::directory_entry& entry = *iterator;
        const std::filesystem::file_status status = entry.symlink_status(error);
        if (error || std::filesystem::is_symlink(status))
            return failAndCleanup("Mod folder contains a symbolic link or unreadable entry.");

        const std::filesystem::path relativePath = entry.path().lexically_relative(sourceRoot);
        const std::filesystem::path destinationPath = stagingRoot / relativePath;
        if (std::filesystem::is_directory(status))
        {
            std::filesystem::create_directories(destinationPath, error);
            if (error) return failAndCleanup("Could not create output subfolder.");
        }
        else if (std::filesystem::is_regular_file(status))
        {
            std::filesystem::create_directories(destinationPath.parent_path(), error);
            if (error || !std::filesystem::copy_file(entry.path(), destinationPath,
                                                    std::filesystem::copy_options::none, error) || error)
                return failAndCleanup("Could not copy " + relativePath.string());
        }
        else
        {
            return failAndCleanup("Unsupported filesystem entry: " + relativePath.string());
        }
        iterator.increment(error);
        if (error) return failAndCleanup("Error scanning source mod folder.");
    }

    std::vector<std::filesystem::path> convertedSourcePaths;
    std::unordered_set<std::string> convertedOutputKeys;
    const auto saveSessionAsset = [&](const std::string& assetPath,
                                      const LUTGrid& pixels,
                                      const LUTDimensions& assetDimensions)
    {
        std::string extension = std::filesystem::path(assetPath).extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        const bool convertsToPng =
            extension != ".exr" && extension != ".dds" && extension != ".tga" &&
            extension != ".png" && isWicImageExtension(extension);
        std::filesystem::path relativePath;
        if (convertsToPng)
        {
            std::error_code pathError;
            const std::filesystem::path normalizedAsset = std::filesystem::weakly_canonical(assetPath, pathError);
            if (pathError || !pathRelativeTo(normalizedAsset, sourceRoot, relativePath))
                return false;
            std::filesystem::path convertedPath = relativePath;
            convertedPath.replace_extension(".png");
            if (!convertedOutputKeys.insert(modAssetCacheKey((stagingRoot / convertedPath).string())).second)
                return false;
        }
        if (!exportModAssetCopy(assetPath, pixels, assetDimensions, stagingRoot.string()))
            return false;
        if (convertsToPng)
            convertedSourcePaths.push_back(std::move(relativePath));
        return true;
    };

    size_t cachedEditsExported = 0;
    for (const auto& [key, state] : modAssetEdits)
    {
        if (!isModAssetPath(state.sourcePath) || key == modAssetCacheKey(currentExrPath))
            continue;
        if (!saveSessionAsset(state.sourcePath, state.pixels, state.dimensions))
            return failAndCleanup("Could not write a cached texture edit into the mod copy.");
        ++cachedEditsExported;
    }

    size_t activeEditCount = 0;
    if (exrLoaded && currentAssetHasEdits && isModAssetPath(currentExrPath))
    {
        if (!saveSessionAsset(currentExrPath, lut, dimensions))
            return failAndCleanup("Could not write the active texture into the mod copy.");
        activeEditCount = 1;
    }

    for (const std::filesystem::path& relativePath : convertedSourcePaths)
    {
        std::filesystem::remove(stagingRoot / relativePath, error);
        if (error) return failAndCleanup("Could not remove a converted source texture.");
    }

    std::filesystem::rename(stagingRoot, destinationRoot, error);
    if (error) return failAndCleanup("Could not finalize the mod folder copy.");

    modExportStatus = "Exported mod folder with " + std::to_string(cachedEditsExported + activeEditCount) +
                      " edited texture(s): " + destinationRoot.string();
    modExportStatusIsError = false;
    return true;
}

void LutEditor::showModBrowserWindowUI()
{
    if (!ImGui::Begin("Mod Asset Browser", &showModBrowserWindow))
    {
        ImGui::End();
        return;
    }

    ImGui::TextWrapped("Folder: %s", modRootPath.c_str());
    if (ImGui::Button("Choose Another Folder"))
    {
        std::string folderPath = FileDialog::selectFolder("Select an extracted mod folder", modRootPath);
        if (!folderPath.empty()) scanModAssets(folderPath);
    }
    ImGui::SameLine();
    if (ImGui::Button("Refresh")) scanModAssets(modRootPath);
    ImGui::SameLine();
    if (ImGui::Button("Export Current Asset Copy"))
    {
        const std::string outputRoot = FileDialog::selectFolder("Select a separate mod output folder");
        if (!outputRoot.empty()) exportCurrentModAssetCopy(outputRoot);
    }
    if (ImGui::Button("Export Edited Mod Folder Copy"))
    {
        const std::string outputParent = FileDialog::selectFolder("Choose a parent folder for the new mod copy");
        if (!outputParent.empty()) exportModFolderCopy(outputParent);
    }
    if (!modExportStatus.empty())
    {
        ImGui::TextColored(modExportStatusIsError ? ImVec4(1.0f, 0.35f, 0.35f, 1.0f) : ImVec4(0.35f, 0.85f, 0.45f, 1.0f),
                           "%s", modExportStatus.c_str());
    }

    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##ModAssetSearch", "Filter by file name or path", modAssetSearch.data(), modAssetSearch.size());

    size_t cachedEditCount = 0;
    const std::string activeAssetKey = currentExrPath.empty() ? std::string() : modAssetCacheKey(currentExrPath);
    for (const auto& entry : modAssetEdits)
    {
        if (entry.first != activeAssetKey && isModAssetPath(entry.second.sourcePath))
            ++cachedEditCount;
    }
    const size_t activeEditCount = (currentAssetHasEdits && isModAssetPath(currentExrPath)) ? 1 : 0;
    ImGui::Text("%zu supported textures; %zu edited in this session", modAssetPaths.size(), cachedEditCount + activeEditCount);
    ImGui::Separator();

    if (ImGui::BeginChild("ModAssetList", ImVec2(0, 0), true))
    {
        const std::string filter = modAssetSearch.data();
        for (size_t index = 0; index < modAssetPaths.size(); ++index)
        {
            const std::string& assetPath = modAssetPaths[index];
            const std::string relativePath = std::filesystem::path(assetPath).lexically_relative(modRootPath).string();
            if (!filter.empty())
            {
                std::string lcPath = relativePath, lcFilter = filter;
                std::transform(lcPath.begin(), lcPath.end(), lcPath.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                std::transform(lcFilter.begin(), lcFilter.end(), lcFilter.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
                if (lcPath.find(lcFilter) == std::string::npos) continue;
            }
            ImGui::PushID(static_cast<int>(index));
            ImGui::TextWrapped("%s", relativePath.c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton("Open")) handleDroppedFile(assetPath);
            ImGui::Separator();
            ImGui::PopID();
        }
    }
    ImGui::EndChild();
    ImGui::End();
}

void LutEditor::showScratchPixelWindowUI()
{
    if (!showScratchPixelWindow)
        return;

    ImGui::Begin("Scratch Pixel", &showScratchPixelWindow, ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::Text("'Right Click' in the pixel grid pastes this color.");

    ImVec4 colorVec(scratchPixel.r, scratchPixel.g, scratchPixel.b, scratchPixel.a);
    float width = ImGui::GetContentRegionAvail().x;
    ImGui::ColorButton("Current Color Preview", colorVec, ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoPicker, ImVec2(width, 60));
    ImGui::Separator();

    float color[4] = { scratchPixel.r, scratchPixel.g, scratchPixel.b, scratchPixel.a };
    if (ImGui::ColorPicker4("##picker", color, ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_NoSmallPreview))
    {
        scratchPixel.r = color[0];
        scratchPixel.g = color[1];
        scratchPixel.b = color[2];
        scratchPixel.a = color[3];
    }

    ImGui::End();
}

bool LutEditor::drawChannelControlWithUndo(const std::string& label, float& value, const ChannelMapping& mapping, int row, int col, int channel)
{
    bool changed = false;

    if (mapping.type == "disabled")
    {
        ImGui::Text("%s: Disabled (%s)", label.c_str(), mapping.description.c_str());
        return false;
    }
    else if (mapping.type == "dropdown")
    {
        std::string currentKey;
        float closestDiff = std::numeric_limits<float>::max();

        for (const auto& [key, desc] : mapping.options)
        {
            try
            {
                float keyValue = std::stof(key);
                float diff = std::abs(value - keyValue);
                if (diff < closestDiff)
                {
                    closestDiff = diff;
                    currentKey = key;
                }
            }
            catch (...) {}
        }

        std::string preview = mapping.options.count(currentKey) ? mapping.options.at(currentKey) : "Unknown";
        if (ImGui::BeginCombo(label.c_str(), preview.c_str()))
        {
            for (const auto& [key, desc] : mapping.options)
            {
                bool isSelected = (currentKey == key);
                if (ImGui::Selectable(desc.c_str(), isSelected))
                {
                    try
                    {
                        float newValue = std::stof(key);
                        if (newValue != value)
                        {
                            setPixelChannel(row, col, channel, newValue, "Change " + label);
                            changed = true;
                        }
                    }
                    catch (...) {}
                }
                if (isSelected)
                    ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }

        if (!mapping.description.empty())
        {
            ImGui::SameLine();
            ImGui::TextDisabled("(?)");
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", mapping.description.c_str());
        }
    }
    else
    {
        std::string sliderLabel = label + "##" + label;
        std::string sliderKey = std::to_string(row) + "_" + std::to_string(col) + "_" + std::to_string(channel);

        static std::map<std::string, float> originalValues;
        static std::map<std::string, bool> editingStates;
        static std::map<std::string, bool> wasActiveLastFrame;
        static std::map<std::string, char[32]> textBuffers;
        static std::map<std::string, bool> inputActiveStates;

        bool wasActiveBefore = wasActiveLastFrame[sliderKey];
        if (!editingStates[sliderKey])
            originalValues[sliderKey] = value;

        bool sliderChanged = ImGui::SliderFloat(sliderLabel.c_str(), &value, mapping.min, mapping.max, "%.3f", ImGuiSliderFlags_None);
        bool sliderActive = ImGui::IsItemActive();
        if (sliderChanged)
            pixelGridTextureDirty = true;

        if (sliderActive && !wasActiveBefore && !editingStates[sliderKey])
            editingStates[sliderKey] = true;
        wasActiveLastFrame[sliderKey] = sliderActive;

        ImGui::SameLine();
        std::string inputLabel = "##input_" + sliderKey;

        if (!inputActiveStates[sliderKey] || sliderChanged || textBuffers.find(sliderKey) == textBuffers.end())
            snprintf(textBuffers[sliderKey], sizeof(textBuffers[sliderKey]), "%.3f", value);

        ImGui::SetNextItemWidth(80);
        if (ImGui::InputText(inputLabel.c_str(), textBuffers[sliderKey], sizeof(textBuffers[sliderKey]),
                             ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CharsDecimal))
        {
            float newValue = static_cast<float>(std::atof(textBuffers[sliderKey]));
            if (newValue != value)
            {
                LUTEntry oldEntry = lut[row][col];
                LUTEntry newEntry = lut[row][col];
                switch (channel)
                {
                    case 0: oldEntry.r = value; newEntry.r = newValue; break;
                    case 1: oldEntry.g = value; newEntry.g = newValue; break;
                    case 2: oldEntry.b = value; newEntry.b = newValue; break;
                    case 3: oldEntry.a = value; newEntry.a = newValue; break;
                }
                value = newValue;
                recordPixelChange(row, col, oldEntry, newEntry, "Manual Input " + label);
                changed = true;
            }
            snprintf(textBuffers[sliderKey], sizeof(textBuffers[sliderKey]), "%.3f", value);
        }
        inputActiveStates[sliderKey] = ImGui::IsItemActive();

        if (!sliderActive && editingStates[sliderKey])
        {
            if (originalValues[sliderKey] != value)
            {
                LUTEntry oldEntry = lut[row][col];
                LUTEntry newEntry = lut[row][col];
                switch (channel)
                {
                    case 0: oldEntry.r = originalValues[sliderKey]; break;
                    case 1: oldEntry.g = originalValues[sliderKey]; break;
                    case 2: oldEntry.b = originalValues[sliderKey]; break;
                    case 3: oldEntry.a = originalValues[sliderKey]; break;
                }
                recordPixelChange(row, col, oldEntry, newEntry, "Change " + label);
                changed = true;
            }
            editingStates[sliderKey] = false;
            originalValues.erase(sliderKey);
        }

        if (!mapping.description.empty())
        {
            ImGui::SameLine();
            ImGui::TextDisabled("(?)");
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", mapping.description.c_str());
        }
    }

    return changed;
}

bool LutEditor::drawColorPickerControlWithUndo(const std::string& label, LUTEntry& entry, const ColumnMapping& colMapping, int row, int col)
{
    bool hasR = colMapping.channels.count("R") && colMapping.channels.at("R").type != "disabled";
    bool hasG = colMapping.channels.count("G") && colMapping.channels.at("G").type != "disabled";
    bool hasB = colMapping.channels.count("B") && colMapping.channels.at("B").type != "disabled";
    bool hasA = colMapping.channels.count("A") && colMapping.channels.at("A").type != "disabled";
    bool showColorPicker = hasR && hasG && hasB &&
                           colMapping.channels.at("R").type == "slider" &&
                           colMapping.channels.at("G").type == "slider" &&
                           colMapping.channels.at("B").type == "slider";

    if (showColorPicker)
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - 60.0f);

    ImGui::Text("%s", label.c_str());
    if (!colMapping.description.empty())
    {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.7f, 0.7f, 0.7f, 1.0f));
        ImGui::TextWrapped("%s", colMapping.description.c_str());
        ImGui::PopStyleColor();
    }

    if (showColorPicker)
        ImGui::PopTextWrapPos();

    bool changed = false;
    float color[4] = { entry.r, entry.g, entry.b, entry.a };

    if (showColorPicker)
    {
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 29);
        float initial_y = ImGui::GetCursorPosY();
        ImGui::SetCursorPosY(initial_y - ImGui::GetStyle().FramePadding.y - 20);

        static std::map<std::string, LUTEntry> originalColorValues;
        std::string popup_id = "color_picker_popup##" + std::to_string(row) + "_" + std::to_string(col);

        if (ImGui::ColorButton("##color_button", ImVec4(entry.r, entry.g, entry.b, entry.a), 0, ImVec2(40, 40)))
        {
            ImGui::OpenPopup(popup_id.c_str());
            originalColorValues[popup_id] = entry;
        }

        if (ImGui::BeginPopup(popup_id.c_str()))
        {
            ImGuiColorEditFlags picker_flags = ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_NoSmallPreview;
            if (!hasA)
                picker_flags |= ImGuiColorEditFlags_NoAlpha;

            if (ImGui::ColorPicker4("##picker", color, picker_flags))
            {
                entry.r = color[0];
                entry.g = color[1];
                entry.b = color[2];
                if (hasA) entry.a = color[3];
                pixelGridTextureDirty = true;
            }
            ImGui::EndPopup();
        }
        else if (originalColorValues.count(popup_id))
        {
            const LUTEntry& originalEntry = originalColorValues.at(popup_id);
            if (originalEntry.r != entry.r || originalEntry.g != entry.g ||
                originalEntry.b != entry.b || (hasA && originalEntry.a != entry.a))
            {
                LUTEntry finalEntry = entry;
                lut[row][col] = originalEntry;
                setPixelValue(row, col, finalEntry, "Color Picker");
                changed = true;
            }
            originalColorValues.erase(popup_id);
        }
    }

    float* values[4] = { &entry.r, &entry.g, &entry.b, &entry.a };
    const char* channels[4] = { "R", "G", "B", "A" };
    for (int c = 0; c < 4; c++)
    {
        if (colMapping.channels.count(channels[c]))
        {
            const auto& chMapping = colMapping.channels.at(channels[c]);
            if (drawChannelControlWithUndo(channels[c], *values[c], chMapping, row, col, c))
                changed = true;
        }
    }

    return changed;
}

bool LutEditor::isColorColumn(int columnNum) const
{
    if (!mappingsLoaded || !columnMappings.count(columnNum))
        return false;
    const auto& colMapping = columnMappings.at(columnNum);
    bool hasR = colMapping.channels.count("R") && colMapping.channels.at("R").type == "slider";
    bool hasG = colMapping.channels.count("G") && colMapping.channels.at("G").type == "slider";
    bool hasB = colMapping.channels.count("B") && colMapping.channels.at("B").type == "slider";
    if (!hasR || !hasG || !hasB) return false;

    const auto& rM = colMapping.channels.at("R");
    const auto& gM = colMapping.channels.at("G");
    const auto& bM = colMapping.channels.at("B");
    return rM.min == 0.0f && rM.max == 1.0f && gM.min == 0.0f && gM.max == 1.0f && bM.min == 0.0f && bM.max == 1.0f;
}

bool LutEditor::isColorRow(int) const { return true; }

void LutEditor::displayGridCell(int outerIndex, int innerIndex, bool isRowGrouping)
{
    int row = isRowGrouping ? outerIndex : innerIndex;
    int col = isRowGrouping ? innerIndex : outerIndex;
    int colDisplayNum = col + 1;

    LUTEntry& entry = lut[row][col];
    ImGui::PushID(row * dimensions.cols + col);

    if (hasSnappedPixel && snappedPixel.row == row && snappedPixel.col == col)
    {
        ImGui::SetScrollHereY(0.0f);
        hasSnappedPixel = false;
    }

    std::string label = isRowGrouping
        ? ("Column " + std::to_string(colDisplayNum))
        : ("Row " + std::to_string(row + 1));

    if (mappingsLoaded && columnMappings.count(colDisplayNum) && isRowGrouping)
        label += ": " + columnMappings.at(colDisplayNum).name;

    if (mappingsLoaded && columnMappings.count(colDisplayNum) && isColorColumn(colDisplayNum))
    {
        drawColorPickerControlWithUndo(label, entry, columnMappings.at(colDisplayNum), row, col);
    }
    else
    {
        ImGui::Text("%s:", label.c_str());
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
        if (mappingsLoaded && columnMappings.count(colDisplayNum) && isRowGrouping)
        {
            const auto& colMapping = columnMappings.at(colDisplayNum);
            if (!colMapping.description.empty())
            {
                ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.7f, 0.7f, 0.7f, 1.0f));
                ImGui::TextWrapped("%s", colMapping.description.c_str());
                ImGui::PopStyleColor();
            }
        }
        ImGui::PopTextWrapPos();

        float* values[4] = {&entry.r, &entry.g, &entry.b, &entry.a};
        const char* channels[4] = {"R", "G", "B", "A"};
        ChannelMapping defaultMapping{"slider", 0.0f, 1.0f, {}, ""};

        for (int c = 0; c < 4; c++)
        {
            if (mappingsLoaded && columnMappings.count(colDisplayNum) && columnMappings.at(colDisplayNum).channels.count(channels[c]))
                drawChannelControlWithUndo(channels[c], *values[c], columnMappings.at(colDisplayNum).channels.at(channels[c]), row, col, c);
            else
                drawChannelControlWithUndo(channels[c], *values[c], defaultMapping, row, col, c);
        }
    }

    ImGui::Separator();
    ImGui::PopID();
}

void LutEditor::showGrid()
{
    const uint64_t pixelCount = static_cast<uint64_t>(dimensions.rows) * static_cast<uint64_t>(dimensions.cols);
    if (imageLoaded || pixelCount > 4096)
    {
        ImGui::Text("Texture mode: select a texel in Pixel Grid to edit its RGBA value.");
        if (ImGui::Button("Flip Horizontal")) flipTextureWithUndo(true);
        ImGui::SameLine();
        if (ImGui::Button("Flip Vertical")) flipTextureWithUndo(false);

        if (selection.hasSelection && selection.getPixelCount() == 1)
        {
            PixelPosition pixel = selection.isRectangular ? selection.start : selection.pixels.front();
            if (pixel.row >= 0 && pixel.row < dimensions.rows && pixel.col >= 0 && pixel.col < dimensions.cols)
            {
                static PixelPosition texelEditPos;
                static LUTEntry texelPreEdit;
                static bool texelEditing = false;

                LUTEntry& entry = lut[pixel.row][pixel.col];
                float color[4] = {entry.r, entry.g, entry.b, entry.a};
                bool changed = ImGui::ColorEdit4("Selected Texel RGBA", color, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR);
                if (ImGui::IsItemActivated())
                {
                    texelEditPos = pixel;
                    texelPreEdit = entry;
                    texelEditing = true;
                }
                if (changed)
                {
                    if (!texelEditing || !(texelEditPos == pixel))
                    {
                        texelEditPos = pixel;
                        texelPreEdit = entry;
                        texelEditing = true;
                    }
                    entry = {color[0], color[1], color[2], color[3]};
                    pixelGridTextureDirty = true;
                }
                if (ImGui::IsItemDeactivatedAfterEdit() && texelEditing && texelEditPos == pixel)
                {
                    LUTEntry finalEntry = entry;
                    lut[pixel.row][pixel.col] = texelPreEdit;
                    setPixelValue(pixel.row, pixel.col, finalEntry, "Edit Texture Texel");
                    texelEditing = false;
                }
            }
        }
        else
        {
            ImGui::TextDisabled("Select exactly one texel to edit it.");
        }
        ImGui::Separator();
        return;
    }

    ImGui::Checkbox("Group by Rows", &groupByRows);
    ImGui::Separator();
    ImGui::BeginChild("Grid", ImVec2(0, 0), true, ImGuiWindowFlags_HorizontalScrollbar);

    if (groupByRows)
    {
        for (int row = 0; row < dimensions.rows; row++)
        {
            int rowNum = row + 1;
            if (hasSnappedPixel && snappedPixel.row == row)
                ImGui::SetNextItemOpen(true, ImGuiCond_Always);

            if (ImGui::CollapsingHeader(("Row " + std::to_string(rowNum)).c_str()))
            {
                for (int col = 0; col < dimensions.cols; col++)
                    displayGridCell(row, col, true);
            }
        }
    }
    else
    {
        for (int col = 0; col < dimensions.cols; col++)
        {
            int columnNum = col + 1;
            std::string headerLabel = (mappingsLoaded && columnMappings.count(columnNum))
                ? ("Column " + std::to_string(columnNum) + ": " + columnMappings.at(columnNum).name)
                : ("Column " + std::to_string(columnNum));

            if (hasSnappedPixel && snappedPixel.col == col)
                ImGui::SetNextItemOpen(true, ImGuiCond_Always);

            if (ImGui::CollapsingHeader(headerLabel.c_str()))
            {
                if (mappingsLoaded && columnMappings.count(columnNum))
                {
                    const auto& colMapping = columnMappings.at(columnNum);
                    if (!colMapping.description.empty())
                    {
                        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.7f, 0.7f, 0.7f, 1.0f));
                        ImGui::TextWrapped("%s", colMapping.description.c_str());
                        ImGui::PopStyleColor();
                    }
                }
                ImGui::Separator();
                for (int row = 0; row < dimensions.rows; row++)
                    displayGridCell(col, row, false);
                ImGui::Spacing();
                ImGui::Spacing();
            }
        }
    }

    ImGui::EndChild();
}

void LutEditor::flipTexture(bool horizontal)
{
    if (horizontal)
    {
        for (auto& row : lut)
            std::reverse(row.begin(), row.end());
    }
    else
    {
        for (int row = 0; row < dimensions.rows / 2; ++row)
            std::swap(lut[row], lut[dimensions.rows - row - 1]);
    }
    selection.clear();
    hasSnappedPixel = false;
    pixelGridTextureDirty = true;
}

void LutEditor::flipTextureWithUndo(bool horizontal)
{
    auto action = std::make_shared<UndoRedoAction>(
        UndoRedoAction::Type::GridFlip,
        horizontal ? "Flip Texture Horizontally" : "Flip Texture Vertically");
    action->flipHorizontal = horizontal;
    pushUndoAction(action);
    flipTexture(horizontal);
}

ImVec4 LutEditor::clampToDisplayColor(const LUTEntry& entry)
{
    float r = std::max(0.0f, std::min(1.0f, std::isfinite(entry.r) ? entry.r : 0.0f));
    float g = std::max(0.0f, std::min(1.0f, std::isfinite(entry.g) ? entry.g : 0.0f));
    float b = std::max(0.0f, std::min(1.0f, std::isfinite(entry.b) ? entry.b : 0.0f));
    float a = std::max(0.0f, std::min(1.0f, std::isfinite(entry.a) ? entry.a : 0.0f));
    return ImVec4(r, g, b, a);
}

void LutEditor::destroyPixelGridTexture()
{
    if (pixelGridTextureId != 0)
    {
        GLuint tex = static_cast<GLuint>(pixelGridTextureId);
        glDeleteTextures(1, &tex);
        pixelGridTextureId = 0;
        pixelGridTexWidth = 0;
        pixelGridTexHeight = 0;
    }
}

void LutEditor::updatePixelGridTexture(bool showAlpha)
{
    if (!exrLoaded || dimensions.cols <= 0 || dimensions.rows <= 0)
        return;

    if (!pixelGridTextureDirty && pixelGridTextureAlpha == showAlpha &&
        pixelGridTexWidth == dimensions.cols && pixelGridTexHeight == dimensions.rows &&
        pixelGridTextureId != 0)
    {
        return;
    }

    if (pixelGridTextureId == 0)
    {
        GLuint tex = 0;
        glGenTextures(1, &tex);
        pixelGridTextureId = static_cast<unsigned int>(tex);
        glBindTexture(GL_TEXTURE_2D, tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    else
    {
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(pixelGridTextureId));
    }

    std::vector<uint8_t> rgba(static_cast<size_t>(dimensions.rows) * dimensions.cols * 4);
    for (int r = 0; r < dimensions.rows; ++r)
    {
        for (int c = 0; c < dimensions.cols; ++c)
        {
            const ImVec4 col = clampToDisplayColor(lut[r][c]);
            const size_t idx = (static_cast<size_t>(r) * dimensions.cols + c) * 4;
            rgba[idx + 0] = static_cast<uint8_t>(col.x * 255.0f + 0.5f);
            rgba[idx + 1] = static_cast<uint8_t>(col.y * 255.0f + 0.5f);
            rgba[idx + 2] = static_cast<uint8_t>(col.z * 255.0f + 0.5f);
            rgba[idx + 3] = showAlpha ? static_cast<uint8_t>(col.w * 255.0f + 0.5f) : 255;
        }
    }

    if (pixelGridTexWidth != dimensions.cols || pixelGridTexHeight != dimensions.rows)
    {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, dimensions.cols, dimensions.rows,
                     0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        pixelGridTexWidth = dimensions.cols;
        pixelGridTexHeight = dimensions.rows;
    }
    else
    {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, dimensions.cols, dimensions.rows,
                        GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    }

    pixelGridTextureDirty = false;
    pixelGridTextureAlpha = showAlpha;
}

void LutEditor::showPixelGrid()
{
    ImGui::Begin("Pixel Grid", &showPixelGridWindow, ImGuiWindowFlags_None);
    ImGui::Text("Visual representation of LUT (%d x %d). Values are clamped to 0-1 for display.", dimensions.rows, dimensions.cols);
    ImGui::Separator();

    if (ImGui::Button("Copy") || (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_C)))
        copySelection();
    ImGui::SameLine();
    if (ImGui::Button("Clear Selection") || ImGui::IsKeyPressed(ImGuiKey_Escape))
        clearSelection();
    ImGui::SameLine();
    if (selection.hasSelection)
        ImGui::Text("Selection: %zu pixels", selection.getPixelCount());
    else
        ImGui::Text("Selection: None");

    if (ImGui::CollapsingHeader("Instructions"))
    {
        ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Left click + drag: Select rectangle");
        ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Ctrl + left click: Toggle individual pixels");
        ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Middle click: Scroll to pixel in editor window");
        ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Right click: Paste scratch pixel color");
        ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Ctrl+C: Copy selection | Ctrl+V: Paste at mouse | Esc: Clear");
    }

    static bool showAlpha = false;
    ImGui::Checkbox("Show Alpha Channel", &showAlpha);
    ImGui::SameLine();
    ImGui::Checkbox("Show Debug Column", &showDebugColumn);

    static float gridZoom = 1.0f;
    ImGui::SetNextItemWidth(180.0f);
    ImGui::SliderFloat("Zoom", &gridZoom, 0.25f, 64.0f, "%.2fx");
    ImGui::Separator();

    ImVec2 windowSize = ImGui::GetContentRegionAvail();
    int totalCols = dimensions.cols + (showDebugColumn ? 1 : 0);
    float fitCellSize = std::min(std::max(1.0f, windowSize.x) / std::max(1, totalCols),
                                 std::max(1.0f, windowSize.y) / std::max(1, dimensions.rows));
    float cellSize = std::min(70.0f, std::max(0.25f, fitCellSize * gridZoom));
    ImVec2 gridSize(totalCols * cellSize + (showDebugColumn ? 10.0f : 0.0f), dimensions.rows * cellSize);

    ImGui::BeginChild("PixelGridCanvas", ImVec2(0, 0), false, ImGuiWindowFlags_HorizontalScrollbar);
    ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("pixel_grid_canvas", gridSize);
    bool isGridHovered = ImGui::IsItemHovered();
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImVec2 clipMin = drawList->GetClipRectMin();
    const ImVec2 clipMax = drawList->GetClipRectMax();
    const int firstVisibleRow = std::max(0, std::min(dimensions.rows, static_cast<int>(std::floor((clipMin.y - canvasPos.y) / cellSize))));
    const int lastVisibleRow = std::max(0, std::min(dimensions.rows, static_cast<int>(std::ceil((clipMax.y - canvasPos.y) / cellSize))));

    static bool isDragging = false;
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left))
        isDragging = false;

    float gridXOffset = 0.0f;
    if (showDebugColumn && !debugColumn.empty())
    {
        const int numDebugRows = std::min({dimensions.rows, static_cast<int>(debugColumn.size()), 8});
        for (int row = firstVisibleRow; row < std::min(lastVisibleRow, numDebugRows); row++)
        {
            ImVec4 color = clampToDisplayColor(debugColumn[row]);
            ImVec2 cellPos(canvasPos.x, canvasPos.y + row * cellSize);
            ImVec2 cellEnd(cellPos.x + cellSize, cellPos.y + cellSize);
            drawList->AddRectFilled(cellPos, cellEnd, ImGui::ColorConvertFloat4ToU32(ImVec4(color.x, color.y, color.z, 1.0f)));
            if (cellSize >= 6.0f)
                drawList->AddRect(cellPos, cellEnd, IM_COL32(128, 128, 128, 255));
        }
        gridXOffset = cellSize + 10.0f;
    }

    updatePixelGridTexture(showAlpha);
    const ImVec2 imageMin(canvasPos.x + gridXOffset, canvasPos.y);
    const ImVec2 imageMax(imageMin.x + dimensions.cols * cellSize, imageMin.y + dimensions.rows * cellSize);
    if (showAlpha)
        drawList->AddRectFilled(imageMin, imageMax, IM_COL32(48, 48, 48, 255));
    drawList->AddImage((ImTextureID)(intptr_t)pixelGridTextureId, imageMin, imageMax);

    if (cellSize >= 6.0f)
    {
        const int firstVisibleCol = std::max(0, std::min(dimensions.cols, static_cast<int>(std::floor((clipMin.x - imageMin.x) / cellSize))));
        const int lastVisibleCol = std::max(0, std::min(dimensions.cols, static_cast<int>(std::ceil((clipMax.x - imageMin.x) / cellSize))));
        for (int r = firstVisibleRow; r <= lastVisibleRow; ++r)
            drawList->AddLine(ImVec2(imageMin.x, imageMin.y + r * cellSize), ImVec2(imageMax.x, imageMin.y + r * cellSize), IM_COL32(128, 128, 128, 120));
        for (int c = firstVisibleCol; c <= lastVisibleCol; ++c)
            drawList->AddLine(ImVec2(imageMin.x + c * cellSize, imageMin.y), ImVec2(imageMin.x + c * cellSize, imageMax.y), IM_COL32(128, 128, 128, 120));
    }

    if (isGridHovered && ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_V))
    {
        ImVec2 mousePos = ImGui::GetMousePos();
        int mouseRow = static_cast<int>((mousePos.y - canvasPos.y) / cellSize);
        int mouseCol = static_cast<int>((mousePos.x - canvasPos.x - gridXOffset) / cellSize);
        if (mouseRow >= 0 && mouseRow < dimensions.rows && mouseCol >= 0 && mouseCol < dimensions.cols)
            pasteSelection(mouseRow, mouseCol);
    }

    if (isGridHovered)
    {
        ImVec2 mousePos = ImGui::GetMousePos();
        int mouseRow = static_cast<int>((mousePos.y - canvasPos.y) / cellSize);
        int mouseCol = static_cast<int>((mousePos.x - canvasPos.x - gridXOffset) / cellSize);

        if (mouseRow >= 0 && mouseRow < dimensions.rows && mouseCol >= 0 && mouseCol < dimensions.cols)
        {
            const LUTEntry& entry = lut[mouseRow][mouseCol];
            ImGui::SetTooltip("Row %d, Col %d\nR: %.3f\nG: %.3f\nB: %.3f\nA: %.3f",
                              mouseRow + 1, mouseCol + 1, entry.r, entry.g, entry.b, entry.a);

            if (ImGui::IsMouseDown(ImGuiMouseButton_Right))
                setPixelValue(mouseRow, mouseCol, scratchPixel, "Paste Scratch Pixel");

            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            {
                if (!ImGui::GetIO().KeyCtrl)
                {
                    selection.clear();
                    selection.start = PixelPosition(mouseRow, mouseCol);
                    selection.end = PixelPosition(mouseRow, mouseCol);
                    selection.isRectangular = true;
                    selection.hasSelection = true;
                    isDragging = true;
                }
                else
                {
                    if (!selection.hasSelection)
                    {
                        selection.clear();
                        selection.isRectangular = false;
                        selection.hasSelection = true;
                    }
                    if (selection.isRectangular)
                    {
                        selection.pixels = selection.getAllPixels();
                        selection.isRectangular = false;
                    }
                    PixelPosition clickedPixel(mouseRow, mouseCol);
                    auto it = std::find(selection.pixels.begin(), selection.pixels.end(), clickedPixel);
                    if (it != selection.pixels.end()) selection.pixels.erase(it);
                    else selection.pixels.push_back(clickedPixel);
                    if (selection.pixels.empty()) selection.hasSelection = false;
                }
            }

            if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle))
            {
                snappedPixel = PixelPosition(mouseRow, mouseCol);
                hasSnappedPixel = true;
                studioPanel.selectedZone = std::clamp(mouseRow, 0, std::max(0, dimensions.rows - 1));
            }
        }

        if (isDragging && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
        {
            int dragRow = std::max(0, std::min(static_cast<int>((mousePos.y - canvasPos.y) / cellSize), dimensions.rows - 1));
            int dragCol = std::max(0, std::min(static_cast<int>((mousePos.x - canvasPos.x - gridXOffset) / cellSize), dimensions.cols - 1));
            selection.end = PixelPosition(dragRow, dragCol);
        }
    }

    if (isDragging && ImGui::IsMouseReleased(ImGuiMouseButton_Left))
        isDragging = false;

    drawSelectionOverlay(drawList, canvasPos, cellSize);
    ImGui::EndChild();
    ImGui::End();
}

bool LutEditor::Selection::contains(int row, int col) const
{
    if (!hasSelection) return false;
    if (isRectangular)
    {
        return row >= std::min(start.row, end.row) && row <= std::max(start.row, end.row) &&
               col >= std::min(start.col, end.col) && col <= std::max(start.col, end.col);
    }
    for (const auto& pixel : pixels)
        if (pixel.row == row && pixel.col == col) return true;
    return false;
}

std::size_t LutEditor::Selection::getPixelCount() const
{
    if (!hasSelection) return 0;
    if (!isRectangular) return pixels.size();
    return static_cast<std::size_t>(std::abs(end.row - start.row) + 1) *
           static_cast<std::size_t>(std::abs(end.col - start.col) + 1);
}

std::vector<LutEditor::PixelPosition> LutEditor::Selection::getAllPixels() const
{
    std::vector<PixelPosition> result;
    if (!hasSelection) return result;
    if (isRectangular)
    {
        int minRow = std::min(start.row, end.row), maxRow = std::max(start.row, end.row);
        int minCol = std::min(start.col, end.col), maxCol = std::max(start.col, end.col);
        for (int row = minRow; row <= maxRow; row++)
            for (int col = minCol; col <= maxCol; col++)
                result.emplace_back(row, col);
        return result;
    }
    return pixels;
}

void LutEditor::copySelection()
{
    if (!selection.hasSelection || !exrLoaded) return;
    copyToSystemClipboard();
}

void LutEditor::pasteSelection(int targetRow, int targetCol)
{
    if (!exrLoaded) return;
#ifdef _WIN32
    if (!OpenClipboard(nullptr)) return;
    HANDLE hData = GetClipboardData(CF_TEXT);
    if (!hData) { CloseClipboard(); return; }
    char* pData = static_cast<char*>(GlobalLock(hData));
    if (!pData) { CloseClipboard(); return; }
    std::string clipboardText(pData);
    GlobalUnlock(hData);
    CloseClipboard();

    const std::string header = "PAYDEX_LUT_CLIPBOARD:";
    if (clipboardText.size() < header.size() || clipboardText.substr(0, header.length()) != header)
        return;

    try
    {
        nlohmann::json clipboardJson = nlohmann::json::parse(clipboardText.substr(header.length()));
        int pastedCount = 0;
        std::vector<std::pair<PixelPosition, std::pair<LUTEntry, LUTEntry>>> changes;

        for (const auto& pixelJson : clipboardJson["pixels"])
        {
            int destRow = targetRow + pixelJson.value("relativeRow", 0);
            int destCol = targetCol + pixelJson.value("relativeCol", 0);
            if (destRow >= 0 && destRow < dimensions.rows && destCol >= 0 && destCol < dimensions.cols)
            {
                LUTEntry oldValue = lut[destRow][destCol];
                LUTEntry newValue{
                    pixelJson.contains("r") && pixelJson["r"].is_number() ? pixelJson["r"].get<float>() : 0.0f,
                    pixelJson.contains("g") && pixelJson["g"].is_number() ? pixelJson["g"].get<float>() : 0.0f,
                    pixelJson.contains("b") && pixelJson["b"].is_number() ? pixelJson["b"].get<float>() : 0.0f,
                    pixelJson.contains("a") && pixelJson["a"].is_number() ? pixelJson["a"].get<float>() : 0.0f
                };
                lut[destRow][destCol] = newValue;
                changes.emplace_back(PixelPosition(destRow, destCol), std::make_pair(oldValue, newValue));
                pastedCount++;
            }
        }
        if (!changes.empty())
        {
            recordMultiPixelChange(changes, "Paste " + std::to_string(pastedCount) + " pixels");
            pixelGridTextureDirty = true;
        }
    }
    catch (const std::exception& e)
    {
        LOG_WARNING("Failed to parse clipboard data: " + std::string(e.what()));
    }
#endif
}

void LutEditor::clearSelection() { selection.clear(); }

void LutEditor::drawSelectionOverlay(ImDrawList* drawList, ImVec2 canvasPos, float cellSize)
{
    if (!selection.hasSelection) return;
    float gridXOffset = showDebugColumn ? cellSize + 10.0f : 0.0f;

    if (selection.isRectangular)
    {
        int firstRow = std::min(selection.start.row, selection.end.row), lastRow = std::max(selection.start.row, selection.end.row);
        int firstCol = std::min(selection.start.col, selection.end.col), lastCol = std::max(selection.start.col, selection.end.col);
        if (firstRow < 0 || lastRow >= dimensions.rows || firstCol < 0 || lastCol >= dimensions.cols) return;
        ImVec2 selMin(canvasPos.x + firstCol * cellSize + gridXOffset, canvasPos.y + firstRow * cellSize);
        ImVec2 selMax(canvasPos.x + (lastCol + 1) * cellSize + gridXOffset, canvasPos.y + (lastRow + 1) * cellSize);
        drawList->AddRectFilled(selMin, selMax, IM_COL32(255, 255, 0, 50));
        drawList->AddRect(selMin, selMax, IM_COL32(255, 255, 0, 255), 0.0f, 0, 3.0f);
        return;
    }

    const ImVec2 clipMin = drawList->GetClipRectMin();
    const ImVec2 clipMax = drawList->GetClipRectMax();
    for (const PixelPosition& pixel : selection.pixels)
    {
        if (pixel.row < 0 || pixel.row >= dimensions.rows || pixel.col < 0 || pixel.col >= dimensions.cols) continue;
        ImVec2 cellMin(canvasPos.x + pixel.col * cellSize + gridXOffset, canvasPos.y + pixel.row * cellSize);
        ImVec2 cellMax(cellMin.x + cellSize, cellMin.y + cellSize);
        if (cellMax.x < clipMin.x || cellMin.x > clipMax.x || cellMax.y < clipMin.y || cellMin.y > clipMax.y) continue;
        drawList->AddRectFilled(cellMin, cellMax, IM_COL32(255, 255, 0, 50));
        drawList->AddRect(cellMin, cellMax, IM_COL32(255, 255, 0, 255), 0.0f, 0, 3.0f);
    }
}

#ifdef _WIN32
bool LutEditor::hasSystemClipboardData()
{
    if (!OpenClipboard(nullptr)) return false;
    HANDLE hData = GetClipboardData(CF_TEXT);
    if (!hData) { CloseClipboard(); return false; }
    char* pData = static_cast<char*>(GlobalLock(hData));
    if (!pData) { CloseClipboard(); return false; }
    std::string clipboardText(pData);
    GlobalUnlock(hData);
    CloseClipboard();
    const std::string header = "PAYDEX_LUT_CLIPBOARD:";
    return clipboardText.size() >= header.size() && clipboardText.substr(0, header.length()) == header;
}

bool LutEditor::copyToSystemClipboard()
{
    if (!selection.hasSelection || !exrLoaded) return false;
    auto selectedPixels = selection.getAllPixels();
    if (selectedPixels.empty()) return false;

    int minRow = selectedPixels[0].row, maxRow = selectedPixels[0].row;
    int minCol = selectedPixels[0].col, maxCol = selectedPixels[0].col;
    for (const auto& pixel : selectedPixels)
    {
        minRow = std::min(minRow, pixel.row); maxRow = std::max(maxRow, pixel.row);
        minCol = std::min(minCol, pixel.col); maxCol = std::max(maxCol, pixel.col);
    }

    nlohmann::json clipboardJson;
    clipboardJson["width"] = maxCol - minCol + 1;
    clipboardJson["height"] = maxRow - minRow + 1;
    clipboardJson["pixels"] = nlohmann::json::array();

    auto finiteOrZero = [](float v) { return std::isfinite(v) ? v : 0.0f; };
    for (const auto& pixel : selectedPixels)
    {
        if (pixel.row >= 0 && pixel.row < dimensions.rows && pixel.col >= 0 && pixel.col < dimensions.cols)
        {
            clipboardJson["pixels"].push_back({
                {"relativeRow", pixel.row - minRow},
                {"relativeCol", pixel.col - minCol},
                {"r", finiteOrZero(lut[pixel.row][pixel.col].r)},
                {"g", finiteOrZero(lut[pixel.row][pixel.col].g)},
                {"b", finiteOrZero(lut[pixel.row][pixel.col].b)},
                {"a", finiteOrZero(lut[pixel.row][pixel.col].a)}
            });
        }
    }

    std::string clipboardData = "PAYDEX_LUT_CLIPBOARD:" + clipboardJson.dump();
    if (!OpenClipboard(nullptr)) return false;
    EmptyClipboard();
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, clipboardData.size() + 1);
    if (hMem)
    {
        char* pMem = static_cast<char*>(GlobalLock(hMem));
        if (pMem)
        {
            strcpy(pMem, clipboardData.c_str());
            GlobalUnlock(hMem);
            if (!SetClipboardData(CF_TEXT, hMem))
                GlobalFree(hMem);
        }
        else
        {
            GlobalFree(hMem);
        }
    }
    CloseClipboard();
    return true;
}
#else
bool LutEditor::hasSystemClipboardData() { return false; }
bool LutEditor::copyToSystemClipboard() { return false; }
#endif

void LutEditor::loadMappingForType(MappingType type)
{
    switch (type)
    {
        case MappingType::Material: loadMappings(IDR_MAPPINGS_8X23); break;
        case MappingType::Cape: loadMappings(IDR_MAPPINGS_5X16); break;
        case MappingType::Pattern: loadMappings(IDR_MAPPINGS_1X3); break;
        case MappingType::Unknown: generateUnknownMapping(); break;
    }
}

void LutEditor::generateUnknownMapping()
{
    columnMappings.clear();
    for (int col = 1; col <= dimensions.cols; col++)
    {
        ColumnMapping colMapping;
        colMapping.name = "Column " + std::to_string(col);
        colMapping.description = "Generic column with -25 to 25 range";
        const char* channels[4] = {"R", "G", "B", "A"};
        for (int c = 0; c < 4; c++)
            colMapping.channels[channels[c]] = {"slider", -25.0f, 25.0f, {}, std::string(channels[c]) + " channel (-25 to 25)"};
        columnMappings[col] = colMapping;
    }
    mappingsLoaded = true;
}

void LutEditor::pushUndoAction(std::shared_ptr<UndoRedoAction> action)
{
    redoStack.clear();
    undoStack.push_back(action);
    currentAssetHasEdits = true;
    while (undoStack.size() > MAX_UNDO_HISTORY)
        undoStack.pop_front();
}

void LutEditor::undo()
{
    if (undoStack.empty()) return;
    auto action = undoStack.back();
    undoStack.pop_back();

    switch (action->actionType)
    {
        case UndoRedoAction::Type::PixelChange:
        case UndoRedoAction::Type::MultiPixelChange:
            for (const auto& pd : action->pixelChanges)
            {
                if (pd.row >= 0 && pd.row < dimensions.rows && pd.col >= 0 && pd.col < dimensions.cols)
                    lut[pd.row][pd.col] = pd.oldValue;
            }
            break;
        case UndoRedoAction::Type::GridResize:
            dimensions = action->oldDimensions;
            lut = action->oldGrid;
            selection.clear();
            hasSnappedPixel = false;
            break;
        case UndoRedoAction::Type::GridFlip:
            flipTexture(action->flipHorizontal);
            break;
    }
    pixelGridTextureDirty = true;
    redoStack.push_back(action);
    while (redoStack.size() > MAX_UNDO_HISTORY)
        redoStack.pop_front();
}

void LutEditor::redo()
{
    if (redoStack.empty()) return;
    auto action = redoStack.back();
    redoStack.pop_back();

    switch (action->actionType)
    {
        case UndoRedoAction::Type::PixelChange:
        case UndoRedoAction::Type::MultiPixelChange:
            for (const auto& pd : action->pixelChanges)
            {
                if (pd.row >= 0 && pd.row < dimensions.rows && pd.col >= 0 && pd.col < dimensions.cols)
                    lut[pd.row][pd.col] = pd.newValue;
            }
            break;
        case UndoRedoAction::Type::GridResize:
            dimensions = action->newDimensions;
            lut.assign(static_cast<size_t>(dimensions.rows),
                       std::vector<LUTEntry>(static_cast<size_t>(dimensions.cols)));
            selection.clear();
            hasSnappedPixel = false;
            break;
        case UndoRedoAction::Type::GridFlip:
            flipTexture(action->flipHorizontal);
            break;
    }
    pixelGridTextureDirty = true;
    undoStack.push_back(action);
}

void LutEditor::clearUndoHistory()
{
    undoStack.clear();
    redoStack.clear();
}

void LutEditor::recordPixelChange(int row, int col, const LUTEntry& oldValue, const LUTEntry& newValue, const std::string& description)
{
    auto action = std::make_shared<UndoRedoAction>(UndoRedoAction::Type::PixelChange, description);
    action->pixelChanges.push_back({row, col, oldValue, newValue});
    pushUndoAction(action);
    pixelGridTextureDirty = true;
}

void LutEditor::recordMultiPixelChange(const std::vector<std::pair<PixelPosition, std::pair<LUTEntry, LUTEntry>>>& changes, const std::string& description)
{
    if (changes.empty()) return;
    auto action = std::make_shared<UndoRedoAction>(UndoRedoAction::Type::MultiPixelChange, description);
    for (const auto& change : changes)
        action->pixelChanges.push_back({change.first.row, change.first.col, change.second.first, change.second.second});
    pushUndoAction(action);
    pixelGridTextureDirty = true;
}

void LutEditor::recordGridResize(const LUTDimensions& oldDims, const LUTGrid& oldGrid, const std::string& description)
{
    auto action = std::make_shared<UndoRedoAction>(UndoRedoAction::Type::GridResize, description);
    action->oldDimensions = oldDims;
    action->newDimensions = dimensions;
    action->oldGrid = oldGrid;
    pushUndoAction(action);
    pixelGridTextureDirty = true;
}

void LutEditor::setPixelValue(int row, int col, const LUTEntry& newValue, const std::string& description)
{
    if (row < 0 || row >= dimensions.rows || col < 0 || col >= dimensions.cols) return;
    LUTEntry oldValue = lut[row][col];
    if (oldValue.r != newValue.r || oldValue.g != newValue.g || oldValue.b != newValue.b || oldValue.a != newValue.a)
    {
        recordPixelChange(row, col, oldValue, newValue, description);
        lut[row][col] = newValue;
    }
}

void LutEditor::setPixelChannel(int row, int col, int channel, float newValue, const std::string& description)
{
    if (row < 0 || row >= dimensions.rows || col < 0 || col >= dimensions.cols || channel < 0 || channel > 3) return;
    LUTEntry oldValue = lut[row][col];
    LUTEntry newEntry = oldValue;
    switch (channel)
    {
        case 0: newEntry.r = newValue; break;
        case 1: newEntry.g = newValue; break;
        case 2: newEntry.b = newValue; break;
        case 3: newEntry.a = newValue; break;
    }
    if (oldValue.r != newEntry.r || oldValue.g != newEntry.g || oldValue.b != newEntry.b || oldValue.a != newEntry.a)
    {
        recordPixelChange(row, col, oldValue, newEntry, description);
        lut[row][col] = newEntry;
    }
}

void LutEditor::showUndoRedoControls()
{
    ImGui::Text("Undo/Redo:");
    if (ImGui::Button("Undo") || (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z) && !ImGui::GetIO().KeyShift))
        undo();
    if (!canUndo()) { ImGui::SameLine(); ImGui::TextDisabled("(None)"); }
    else
    {
        ImGui::SameLine();
        ImGui::Text("(%zu)", undoStack.size());
        if (ImGui::IsItemHovered() && !undoStack.empty())
            ImGui::SetTooltip("Last action: %s", undoStack.back()->description.c_str());
    }

    ImGui::SameLine();
    if (ImGui::Button("Redo") || (ImGui::GetIO().KeyCtrl && ImGui::GetIO().KeyShift && ImGui::IsKeyPressed(ImGuiKey_Z)))
        redo();
    if (!canRedo()) { ImGui::SameLine(); ImGui::TextDisabled("(None)"); }
    else
    {
        ImGui::SameLine();
        ImGui::Text("(%zu)", redoStack.size());
        if (ImGui::IsItemHovered() && !redoStack.empty())
            ImGui::SetTooltip("Next action: %s", redoStack.back()->description.c_str());
    }

    ImGui::SameLine();
    if (ImGui::Button("Clear History"))
        clearUndoHistory();
    ImGui::Separator();
}

std::string LutEditor::getExecutableDir()
{
#ifdef _WIN32
    char buffer[MAX_PATH];
    GetModuleFileNameA(nullptr, buffer, MAX_PATH);
    return std::filesystem::path(buffer).parent_path().string();
#else
    return std::filesystem::current_path().string();
#endif
}

bool LutEditor::bulkConvertToEXR(const std::string& folderPath)
{
    if (folderPath.empty()) return false;
    try
    {
        namespace fs = std::filesystem;
        if (!fs::exists(folderPath) || !fs::is_directory(folderPath)) return false;
        int convertedCount = 0;
        for (const auto& entry : fs::directory_iterator(folderPath))
        {
            if (!entry.is_regular_file()) continue;
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (ext == ".dds")
            {
                LUTGrid tempLut; LUTDimensions tempDims;
                if (DdsReader::load(entry.path().string(), tempLut, tempDims))
                {
                    fs::path out = entry.path();
                    out.replace_extension(".exr");
                    if (ExrWriter::save(out.string(), tempLut, tempDims)) convertedCount++;
                }
            }
        }
        return convertedCount > 0;
    }
    catch (...) { return false; }
}

bool LutEditor::bulkConvertToDDS(const std::string& folderPath)
{
    if (folderPath.empty()) return false;
    try
    {
        namespace fs = std::filesystem;
        if (!fs::exists(folderPath) || !fs::is_directory(folderPath)) return false;
        int convertedCount = 0;
        for (const auto& entry : fs::directory_iterator(folderPath))
        {
            if (!entry.is_regular_file()) continue;
            std::string ext = entry.path().extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            if (ext == ".exr")
            {
                LUTGrid tempLut; LUTDimensions tempDims;
                if (ExrLoader::load(entry.path().string(), tempLut, tempDims))
                {
                    fs::path out = entry.path();
                    out.replace_extension(".dds");
                    if (DdsWriter::save(out.string(), tempLut, tempDims)) convertedCount++;
                }
            }
        }
        return convertedCount > 0;
    }
    catch (...) { return false; }
}

void LutEditor::saveRowAsPreset(int row)
{
    if (row < 0 || row >= dimensions.rows || !exrLoaded) return;
    std::string presetNameStr(newPresetName.data());
    if (presetNameStr.empty() || rowPresets.find(presetNameStr) != rowPresets.end()) return;

    std::vector<LUTEntry> rowData;
    for (int col = 0; col < dimensions.cols; col++)
        rowData.push_back(lut[row][col]);

    rowPresets[presetNameStr] = RowPreset(presetNameStr, rowData);
    savePresets();
    newPresetName.fill('\0');
}

void LutEditor::applyPresetToRow(int targetRow, const std::string& presetName)
{
    if (targetRow < 0 || targetRow >= dimensions.rows || rowPresets.find(presetName) == rowPresets.end()) return;
    const RowPreset& preset = rowPresets[presetName];
    std::vector<std::pair<PixelPosition, std::pair<LUTEntry, LUTEntry>>> changes;

    for (int col = 0; col < dimensions.cols && col < static_cast<int>(preset.rowData.size()); col++)
    {
        LUTEntry oldValue = lut[targetRow][col];
        LUTEntry newValue = preset.rowData[col];
        if (oldValue.r != newValue.r || oldValue.g != newValue.g || oldValue.b != newValue.b || oldValue.a != newValue.a)
        {
            changes.emplace_back(PixelPosition(targetRow, col), std::make_pair(oldValue, newValue));
            lut[targetRow][col] = newValue;
        }
    }
    if (!changes.empty())
    {
        recordMultiPixelChange(changes, "Apply preset '" + presetName + "' to row " + std::to_string(targetRow + 1));
        pixelGridTextureDirty = true;
    }
}

void LutEditor::loadPresets()
{
    std::ifstream file(WindowConfig::getRowPresetsConfigFilePath());
    if (!file.is_open()) return;
    try
    {
        nlohmann::json j;
        file >> j;
        rowPresets.clear();
        for (const auto& [presetName, presetData] : j.items())
        {
            RowPreset preset;
            preset.name = presetName;
            preset.timestamp = presetData.value("timestamp", "");
            if (presetData.contains("rowData"))
            {
                for (const auto& e : presetData["rowData"])
                    preset.rowData.push_back({e.value("r", 0.0f), e.value("g", 0.0f), e.value("b", 0.0f), e.value("a", 0.0f)});
            }
            rowPresets[presetName] = preset;
        }
    }
    catch (...) { rowPresets.clear(); }
}

void LutEditor::savePresets()
{
    std::ofstream file(WindowConfig::getRowPresetsConfigFilePath());
    if (!file.is_open()) return;
    try
    {
        nlohmann::json j;
        for (const auto& [presetName, preset] : rowPresets)
        {
            nlohmann::json presetJson;
            presetJson["timestamp"] = preset.timestamp;
            nlohmann::json rowDataJson = nlohmann::json::array();
            for (const auto& entry : preset.rowData)
                rowDataJson.push_back({{"r", entry.r}, {"g", entry.g}, {"b", entry.b}, {"a", entry.a}});
            presetJson["rowData"] = rowDataJson;
            j[presetName] = presetJson;
        }
        file << j.dump(2);
    }
    catch (...) {}
}

void LutEditor::deletePreset(const std::string& presetName)
{
    if (rowPresets.erase(presetName) > 0)
        savePresets();
}

void LutEditor::showPresetsWindowUI()
{
    if (!showPresetsWindow) return;
    ImGui::Begin("Row Presets", &showPresetsWindow);
    ImGui::Text("Row Preset Management");
    ImGui::Separator();

    static int saveRowNum = 1;
    ImGui::SetNextItemWidth(100);
    ImGui::InputInt("Row##SaveRow", &saveRowNum, 1, 1);
    saveRowNum = std::max(1, std::min(saveRowNum, std::max(1, dimensions.rows)));
    ImGui::InputText("Preset Name##NewPreset", newPresetName.data(), newPresetName.size());
    if (ImGui::Button("Save Preset") && strlen(newPresetName.data()) > 0)
        saveRowAsPreset(saveRowNum - 1);

    ImGui::Separator();
    static int applyRowNum = 1;
    ImGui::SetNextItemWidth(100);
    ImGui::InputInt("Row##ApplyRow", &applyRowNum, 1, 1);
    applyRowNum = std::max(1, std::min(applyRowNum, std::max(1, dimensions.rows)));

    std::vector<std::string> sortedPresetNames;
    for (const auto& pair : rowPresets) sortedPresetNames.push_back(pair.first);
    std::sort(sortedPresetNames.begin(), sortedPresetNames.end());

    if (ImGui::BeginCombo("Select Preset##PresetCombo", selectedPreset.empty() ? "Select a preset..." : selectedPreset.c_str()))
    {
        for (const auto& presetName : sortedPresetNames)
        {
            bool isSelected = (selectedPreset == presetName);
            if (ImGui::Selectable(presetName.c_str(), isSelected)) selectedPreset = presetName;
            if (isSelected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    if (ImGui::Button("Apply Preset") && !selectedPreset.empty())
        applyPresetToRow(applyRowNum - 1, selectedPreset);

    ImGui::Separator();
    ImGui::Text("Existing Presets (%zu):", rowPresets.size());
    for (const auto& presetName : sortedPresetNames)
    {
        ImGui::PushID(presetName.c_str());
        ImGui::Text("%s", presetName.c_str());
        ImGui::SameLine();
        if (ImGui::SmallButton("Delete")) deletePreset(presetName);
        ImGui::PopID();
    }
    ImGui::End();
}

bool LutEditor::replaceFileWithDebugLut()
{
    if (currentExrPath.empty()) return false;
    std::vector<char> exrData = loadResource(IDR_DEBUGSHINE_EXR);
    if (exrData.empty()) return false;

    LUTGrid debugLut; LUTDimensions debugDims;
    if (!ExrLoader::loadFromMemory(exrData, debugLut, debugDims)) return false;

    LUTGrid tempLut(dimensions.rows, std::vector<LUTEntry>(dimensions.cols, LUTEntry{0, 0, 0, 0}));
    for (int row = 0; row < dimensions.rows && row < debugDims.rows; row++)
        for (int col = 0; col < dimensions.cols && col < debugDims.cols; col++)
            tempLut[row][col] = debugLut[row][col];

    std::string ext = std::filesystem::path(currentExrPath).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    if (ext == ".exr") return ExrWriter::save(currentExrPath, tempLut, dimensions);
    if (ext == ".dds") return DdsWriter::save(currentExrPath, tempLut, dimensions);
    return false;
}

std::string LutEditor::getCurrentFileName() const
{
    if (currentExrPath.empty()) return "";
    size_t lastSlash = currentExrPath.find_last_of("/\\");
    return (lastSlash != std::string::npos) ? currentExrPath.substr(lastSlash + 1) : currentExrPath;
}

float LutEditor::getFontSize() const { return fontSize; }

std::vector<char> LutEditor::loadResource(int resourceId)
{
#ifdef _WIN32
    HRSRC hRes = FindResource(NULL, MAKEINTRESOURCE(resourceId), RT_RCDATA);
    if (hRes == NULL) return {};
    HGLOBAL hResLoad = LoadResource(NULL, hRes);
    if (hResLoad == NULL) return {};
    void* pResData = LockResource(hResLoad);
    DWORD dwSize = SizeofResource(NULL, hRes);
    const char* pData = static_cast<const char*>(pResData);
    return std::vector<char>(pData, pData + dwSize);
#else
    (void)resourceId;
    return {};
#endif
}
