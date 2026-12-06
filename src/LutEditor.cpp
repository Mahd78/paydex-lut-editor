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

#include <nlohmann/json.hpp>
#include "../external/imgui/imgui.h"

#include <fstream>
#include <iostream>
#include <sstream>
#include <limits>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <filesystem>
#include <utility>
#include <unordered_set>
#include <vector>

#ifdef _WIN32
#include <windows.h>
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
    {
        return false;
    }

    relative.clear();
    auto childComponent = child.begin();
    for (auto parentComponent = parent.begin(); parentComponent != parent.end();
         ++parentComponent, ++childComponent)
    {
        if (childComponent == child.end())
        {
            return false;
        }
    }
    for (; childComponent != child.end(); ++childComponent)
    {
        relative /= *childComponent;
    }
    return !relative.empty();
}

std::string modAssetCacheKey(const std::string& path)
{
    if (path.empty())
    {
        return {};
    }

    std::error_code error;
    std::filesystem::path normalized = std::filesystem::weakly_canonical(path, error);
    if (error)
    {
        normalized = std::filesystem::path(path).lexically_normal();
    }

    std::string key = normalized.string();
#ifdef _WIN32
    std::transform(key.begin(), key.end(), key.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
#endif
    return key;
}
}

// ------------------------------------------------------------
// Constructor
// ------------------------------------------------------------
LutEditor::LutEditor()
    : updateChecker_("paytonrog", "paydex-lut-editor", "1.2.2"), showUpdatePopup_(false), updateNotificationShown_(false) // Initialize here
{
    // Initialize with default dimensions
    dimensions.rows = 8;
    dimensions.cols = 23;
    // Don't load mappings yet - wait for EXR to be loaded to determine format
    groupByRows = true;  // Default to row grouping
    
    // Initialize export filename
    exportFilename.fill('\0');
    strcpy(exportFilename.data(), "output.dds");
    modAssetSearch.fill('\0');
    
    // Initialize undo/redo system
    clearUndoHistory();
    
    // Initialize preset name buffer
    newPresetName.fill('\0');
    
    // Load presets on startup
    loadPresets();

    // Load debug data on startup
    loadDebugShineData();

    // Load window state
    WindowState windowState = WindowConfig::loadWindowState();
    fontSize = windowState.fontSize;
    showPixelGridWindow = windowState.showPixelGrid;
    showPresetsWindow = windowState.showRowPresets;
    showScratchPixelWindow = windowState.showScratchPixel;

    // Initialize scratch pixel
    scratchPixel = {1.0f, 1.0f, 1.0f, 1.0f}; // Default to white

    updateChecker_.checkForUpdates();
}

LutEditor::~LutEditor()
{
    
}

// ------------------------------------------------------------
// Load EXR into LUT
// ------------------------------------------------------------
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

// ------------------------------------------------------------
// Load DDS into LUT
// ------------------------------------------------------------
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

    return setLoadedTexture(path, std::move(loadedLut), loadedDimensions, false,
                            isRgba32Float);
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
    columnMappings.clear();
    mappingsLoaded = false;

    restoreModAssetEditsForCurrentFile();
    if (!imageLoaded)
    {
        loadMappingForType(currentMappingType);
    }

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
    {
        return false;
    }

    std::error_code error;
    const std::filesystem::path root =
        std::filesystem::weakly_canonical(rootPath, error);
    if (error)
    {
        return false;
    }
    const std::filesystem::path asset =
        std::filesystem::weakly_canonical(path, error);
    if (error)
    {
        return false;
    }
    return pathIsWithin(asset, root) && !pathIsWithin(root, asset);
}

void LutEditor::preserveActiveModAssetEdits()
{
    if (!currentAssetHasEdits ||
        !isFileWithinRoot(currentExrPath, activeModRootPath))
    {
        return;
    }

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
    {
        return;
    }

    lut = std::move(found->second.pixels);
    dimensions = found->second.dimensions;
    activeModRootPath = found->second.sourceRoot;
    undoStack = std::move(found->second.undo);
    redoStack = std::move(found->second.redo);
    currentAssetHasEdits = true;
    modAssetEdits.erase(found);
}

// ------------------------------------------------------------
// Create a new LUT with custom dimensions and all RGBA values set to 0
// ------------------------------------------------------------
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

    // Store old dimensions and grid for undo
    LUTDimensions oldDims = dimensions;
    LUTGrid oldGrid = lut;
    preserveActiveModAssetEdits();

    // Create new dimensions
    dimensions.rows = rows;
    dimensions.cols = cols;

    // Create new grid with all RGBA values set to 0
    lut.clear();
    lut.resize(rows);
    for (int row = 0; row < rows; row++)
    {
        lut[row].resize(cols);
        for (int col = 0; col < cols; col++)
        {
            lut[row][col] = LUTEntry{0.0f, 0.0f, 0.0f, 0.0f};
        }
    }

    exrLoaded = true;
    imageLoaded = false;
    currentDdsQuickSaveCompatible = false;
    currentExrPath = ""; // No file path for new LUT
    currentAssetHasEdits = false;
    activeModRootPath.clear();
    mappingsLoaded = false;
    selection.clear();
    hasSnappedPixel = false;
    
    // Record grid resize for undo
    recordGridResize(oldDims, oldGrid, "Create New LUT " + std::to_string(rows) + "x" + std::to_string(cols));
    
    // Load mappings based on current mapping type
    loadMappingForType(currentMappingType);
    
    // Set default export filename
    exportFilename.fill('\0');
    strcpy(exportFilename.data(), "new_lut.dds");
    
    LOG_INFO("Created new LUT: " + std::to_string(rows) + " x " + std::to_string(cols));
    return true;
}

// ------------------------------------------------------------
// Save LUT as DDS
// ------------------------------------------------------------
bool LutEditor::saveDDS(const std::string& path)
{
    if (!exrLoaded)
        return false;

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

// ------------------------------------------------------------
// Save LUT as EXR
// ------------------------------------------------------------
bool LutEditor::saveEXR(const std::string& path)
{
    if (!exrLoaded)
        return false;

    if (!ExrWriter::save(path, lut, dimensions))
    {
        LOG_ERROR("Failed to save EXR: " + path);
        return false;
    }

    return true;
}

bool LutEditor::savePNG(const std::string& path)
{
    if (!exrLoaded)
    {
        return false;
    }

    return WicImageCodec::savePng(path, lut, dimensions);
}

bool LutEditor::saveTGA(const std::string& path)
{
    if (!exrLoaded)
    {
        return false;
    }

    return WicImageCodec::saveTga(path, lut, dimensions);
}

// ------------------------------------------------------------
// Quick save (CTRL+S) - saves with same name/extension as originally opened file
// ------------------------------------------------------------
bool LutEditor::quickSave()
{
    if (!exrLoaded || currentExrPath.empty())
    {
        LOG_WARNING("No file loaded or no original file path available for quick save");
        return false;
    }
    if (imageLoaded)
    {
        LOG_WARNING("Quick Save is disabled for decoded images because the source encoding and metadata may not be preserved. Export as PNG or TGA to save a converted copy.");
        return false;
    }

    // Get file extension to determine save format
    size_t lastDot = currentExrPath.find_last_of('.');
    if (lastDot == std::string::npos)
    {
        LOG_ERROR("Original file has no extension, cannot determine save format");
        return false;
    }
    
    std::string extension = currentExrPath.substr(lastDot + 1);
    
    // Convert to lowercase for comparison
    std::transform(extension.begin(), extension.end(), extension.begin(), ::tolower);
    
    bool success = false;
    if (extension == "exr")
    {
        LOG_INFO("Quick saving as EXR: " + currentExrPath);
        success = saveEXR(currentExrPath);
    }
    else if (extension == "dds")
    {
        if (!currentDdsQuickSaveCompatible)
        {
            LOG_WARNING("Quick Save is disabled because DDS export would change the source encoding. Use Export as DDS to save a converted copy.");
            return false;
        }
        LOG_INFO("Quick saving as DDS: " + currentExrPath);
        success = saveDDS(currentExrPath);
    }
    else
    {
        LOG_ERROR("Unsupported file extension for quick save: " + extension);
        return false;
    }
    
    if (success)
    {
        LOG_INFO("Quick save successful: " + currentExrPath);
    }
    else
    {
        LOG_ERROR("Quick save failed: " + currentExrPath);
    }
    
    return success;
}

// ------------------------------------------------------------
// Handle dropped file (drag and drop support)
// ------------------------------------------------------------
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
    
    // if no file is loaded, just load it
    bool success = false;
    if (extension == ".exr")
    {
        success = loadEXR(filePath);
    }
    else if (extension == ".dds")
    {
        success = loadDDS(filePath);
    }
    else if (isWicImageExtension(extension))
    {
        success = loadImage(filePath);
    }

    return success;
}

// ------------------------------------------------------------
// Load mappings from JSON resource
// ------------------------------------------------------------
void LutEditor::loadMappings(int resourceId)
{
    std::vector<char> jsonData = loadResource(resourceId);
    if (jsonData.empty())
    {
        LOG_WARNING("Could not open mappings resource with ID: " + std::to_string(resourceId));
        mappingsLoaded = false;
        return;
    }

    try
    {
        nlohmann::json j = nlohmann::json::parse(jsonData.begin(), jsonData.end());

        columnMappings.clear();

        if (j.contains("columns"))
        {
            auto& columns = j["columns"];
            for (auto& [colKey, colData] : columns.items())
            {
                int colNum = std::stoi(colKey);
                ColumnMapping colMapping;
                
                colMapping.name = colData.value("name", "Unknown");
                colMapping.description = colData.value("description", "");

                if (colData.contains("channels"))
                {
                    auto& channels = colData["channels"];
                    for (auto& [channelKey, channelData] : channels.items())
                    {
                        ChannelMapping chMapping;
                        chMapping.type = channelData.value("type", "slider");
                        chMapping.min = channelData.value("min", 0.0f);
                        chMapping.max = channelData.value("max", 1.0f);
                        chMapping.description = channelData.value("description", "");

                        if (channelData.contains("options"))
                        {
                            auto& options = channelData["options"];
                            for (auto& [optKey, optValue] : options.items())
                            {
                                chMapping.options[optKey] = optValue.get<std::string>();
                            }
                        }

                        colMapping.channels[channelKey] = chMapping;
                    }
                }

                columnMappings[colNum] = colMapping;
            }
        }

        mappingsLoaded = true;
        LOG_INFO("Loaded mappings for " + std::to_string(columnMappings.size()) + " columns from resource ID: " + std::to_string(resourceId));
    }
    catch (std::exception& e)
    {
        LOG_ERROR("Failed to parse mappings from resource ID " + std::to_string(resourceId) + ": " + std::string(e.what()));
        mappingsLoaded = false;
    }
}

// ------------------------------------------------------------
// Load debug shine data from JSON
// ------------------------------------------------------------
void LutEditor::loadDebugShineData()
{
    // Load the embedded resource data
    std::vector<char> jsonData = loadResource(IDR_DEBUGSHINE_JSON);

    if (jsonData.empty())
    {
        LOG_WARNING("Could not open debugshine.json from resources.");
        return;
    }

    try
    {
        // Parse the JSON data directly from the vector of chars
        nlohmann::json j = nlohmann::json::parse(jsonData.begin(), jsonData.end());

        debugColumn.clear();

        if (j.is_array())
        {
            for (const auto& entryJson : j)
            {
                if (entryJson.contains("r") && entryJson.contains("g") && entryJson.contains("b") && entryJson.contains("a"))
                {
                    LUTEntry entry;
                    entry.r = entryJson.at("r").get<float>();
                    entry.g = entryJson.at("g").get<float>();
                    entry.b = entryJson.at("b").get<float>();
                    entry.a = entryJson.at("a").get<float>();
                    debugColumn.push_back(entry);
                }
            }
            LOG_INFO("Loaded " + std::to_string(debugColumn.size()) + " entries from debugshine.json resource");
        }
    }
    catch (std::exception& e)
    {
        LOG_ERROR("Failed to parse debugshine.json resource: " + std::string(e.what()));
        debugColumn.clear();
    }
}


// ------------------------------------------------------------
// Draw the entire editor
// ------------------------------------------------------------
void LutEditor::draw()
{
    // Check for CTRL+S keyboard shortcut (global check)
    if (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S))
    {
        if (quickSave())
        {
            LOG_INFO("Quick save completed successfully via CTRL+S");
            // Show save notification popup
            ImGui::OpenPopup("SaveNotification");
        }
        else
        {
            LOG_WARNING("Quick save failed via CTRL+S");
        }
    }

    // Show save notification popup
    if (ImGui::BeginPopupModal("SaveNotification", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoMove))
    {
        // 1% chance to show "For Democracy!" instead of "Saved!"
        static bool showDemocracyMessage = false;
        static bool messageDecided = false;
        
        if (!messageDecided)
        {
            // Generate random number between 1-100
            int randomChance = rand() % 100 + 1;
            showDemocracyMessage = (randomChance == 1); // 1% chance
            messageDecided = true;
        }
        
        if (showDemocracyMessage)
        {
            ImGui::Text("For Democracy!");
        }
        else
        {
            ImGui::Text("Saved!");
        }
        
        // Auto-close after a short delay
        static float popupTimer = 0.0f;
        popupTimer += ImGui::GetIO().DeltaTime;
        
        if (popupTimer >= 1.0f) // Show for 1 second
        {
            popupTimer = 0.0f;
            messageDecided = false; // Reset for next save
            ImGui::CloseCurrentPopup();
        }
        
        ImGui::EndPopup();
    }

    if (updateChecker_.isUpdateAvailable() && !updateNotificationShown_)
    {
        ImGui::OpenPopup("Update Available");
        updateNotificationShown_ = true; // This ensures the popup is only shown once per session
    }

    if (ImGui::BeginPopupModal("Update Available", NULL, ImGuiWindowFlags_AlwaysAutoResize))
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
        {
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
    

    ImGui::Begin("Value Editor");

    // Show minimal controls in main window
    showControls();
    
    if (exrLoaded)
    {
        showGrid();
    }
    else
    {
        ImGui::Separator();
        ImGui::Text("No file loaded. Use the Options window to load a supported texture file.");
        ImGui::Text("Go to Windows -> Options to access file loading and other settings.");
    }

    ImGui::End();
    
    // Show options window
    if (showOptionsWindowFlag)
    {
        showOptionsWindow();
    }

    if (showModBrowserWindow)
    {
        showModBrowserWindowUI();
    }
    
    // Show pixel grid window if data is loaded
    if (exrLoaded && showPixelGridWindow)
    {
        showPixelGrid();
    }
    
    // Show presets window
    showPresetsWindowUI();

    // Show scratch pixel window
    if (showScratchPixelWindow)
    {
        showScratchPixelWindowUI();
    }

    if (showConfirmationModal)
    {
        ImGui::OpenPopup("Confirm File Load");
    }

    if (ImGui::BeginPopupModal("Confirm File Load", NULL, ImGuiWindowFlags_AlwaysAutoResize))
    {
        if (isFileWithinRoot(currentExrPath, activeModRootPath))
        {
            ImGui::Text("Switch files? Edited textures from this mod remain in the current session.\nExport the mod folder before closing to keep them.\n");
        }
        else
        {
            ImGui::Text("Are you sure you want to load a new file?\nAll unsaved changes will be lost.\n");
        }
        ImGui::Separator();

        if (ImGui::Button("OK", ImVec2(120, 0)))
        {
            showConfirmationModal = false;
            
            std::string extension = std::filesystem::path(droppedFilePath).extension().string();
            std::transform(extension.begin(), extension.end(), extension.begin(),
                           [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            if (extension == ".exr")
            {
                loadEXR(droppedFilePath);
            }
            else if (extension == ".dds")
            {
                loadDDS(droppedFilePath);
            }
            else if (isWicImageExtension(extension))
            {
                loadImage(droppedFilePath);
            }
            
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

// ------------------------------------------------------------
// Update export filename based on current file
// ------------------------------------------------------------
void LutEditor::updateExportFilename()
{
    if (!currentExrPath.empty())
    {
        // Extract just the filename (including extension) from the full path
        size_t lastSlash = currentExrPath.find_last_of("/\\");
        std::string filename;
        
        if (lastSlash != std::string::npos)
        {
            filename = currentExrPath.substr(lastSlash + 1);
        }
        else
        {
            filename = currentExrPath;
        }
        
        exportFilename.fill('\0');
        strncpy(exportFilename.data(), filename.c_str(), exportFilename.size() - 1);
    }
}

// ------------------------------------------------------------
// Show minimal control panel in main window
// ------------------------------------------------------------
void LutEditor::showControls()
{
    // Basic file info
    if (exrLoaded)
    {
        
        // Show quick save shortcut info
        
    }
    else
    {
        ImGui::Text("No file loaded");
        ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Open the Options window to load files");
    }
    
    ImGui::Separator();
}

// ------------------------------------------------------------
// Show options window
// ------------------------------------------------------------
void LutEditor::showOptionsWindow()
{
    ImGui::Begin("Options", nullptr);

    ImGui::Text("Loose Mod Workspace:");
    ImGui::TextWrapped("Browse extracted mod folders and open supported texture files directly.");
    if (ImGui::Button("Browse Mod Folder"))
    {
        std::string folderPath = FileDialog::selectFolder("Select an extracted mod folder", modRootPath);
        if (!folderPath.empty() && scanModAssets(folderPath))
        {
            showModBrowserWindow = true;
        }
    }
    ImGui::Separator();
    
    // File loading section
    ImGui::Text("File Operations:");
    ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Tip: Drag and drop supported texture files onto the main window.");
    
    if (ImGui::Button("Load EXR"))
    {
        // Use Windows file dialog for EXR files
        std::vector<FileDialog::Filter> filters = {
            {"EXR Files", "*.exr"},
            {"OpenEXR Files", "*.exr"}
        };
        
        std::string filePath = FileDialog::openFile("Open EXR File", filters);
        if (!filePath.empty())
        {
            handleDroppedFile(filePath);
        }
    }
    
    ImGui::SameLine();
    if (ImGui::Button("Load DDS"))
    {
        // Use Windows file dialog for DDS files
        std::vector<FileDialog::Filter> filters = {
            {"DDS Files", "*.dds"},
            {"DirectDraw Surface", "*.dds"}
        };
        
        std::string filePath = FileDialog::openFile("Open DDS File", filters);
        if (!filePath.empty())
        {
            handleDroppedFile(filePath);
        }
    }

    ImGui::SameLine();
    if (ImGui::Button("Load Image"))
    {
        std::vector<FileDialog::Filter> filters = {
            {"PNG, JPEG, BMP, TIFF, TGA", "*.png;*.jpg;*.jpeg;*.bmp;*.tif;*.tiff;*.tga"}
        };
        std::string filePath = FileDialog::openFile("Open Image Texture", filters);
        if (!filePath.empty())
        {
            handleDroppedFile(filePath);
        }
    }

    ImGui::SameLine();
    if (ImGui::Button("New LUT"))
    {
        // Show a popup dialog to get dimensions for new LUT
        ImGui::OpenPopup("New LUT Dimensions");
    }
    
    // New LUT dimensions popup
    if (ImGui::BeginPopupModal("New LUT Dimensions", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        static int newRows = 8;
        static int newCols = 23;
        
        ImGui::Text("Create a new LUT with all RGBA values set to 0");
        ImGui::Separator();
        
        ImGui::SetNextItemWidth(100);
        ImGui::InputInt("Rows", &newRows, 1, 10);
        newRows = std::max(1, newRows);
        
        ImGui::SetNextItemWidth(100);
        ImGui::InputInt("Columns", &newCols, 1, 10);
        newCols = std::max(1, newCols);
        
        ImGui::Separator();
        
        if (ImGui::Button("Create", ImVec2(120, 0)))
        {
            if (createNewLUT(newRows, newCols))
            {
                ImGui::CloseCurrentPopup();
            }
        }
        
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0)))
        {
            ImGui::CloseCurrentPopup();
        }
        
        ImGui::EndPopup();
    }
    
    ImGui::Separator();
    
    // Mapping type selection - only show when file is loaded
    if (exrLoaded)
    {
        if (imageLoaded)
        {
            ImGui::Text("Texture Settings:");
        }
        else
        {
            ImGui::Text("LUT Settings:");

            ImGui::Text("Mapping Type:");
            ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Select the type of LUT mapping to use");
            const char* mappingTypeNames[] = {"Material", "Secondary Cape", "Pattern", "Unknown"};
            int currentMappingIndex = static_cast<int>(currentMappingType);

            if (ImGui::Combo("##MappingType", &currentMappingIndex, mappingTypeNames, 4))
            {
                MappingType newType = static_cast<MappingType>(currentMappingIndex);
                if (newType != currentMappingType)
                {
                    currentMappingType = newType;
                    loadMappingForType(currentMappingType);
                    LOG_INFO("Changed mapping type to: " + std::string(mappingTypeNames[currentMappingIndex]));
                }
            }
        }
        
        

        
        ImGui::Separator();
        
        // Undo/Redo section - only show when file is loaded
        showUndoRedoControls();
        
        // Export section
        ImGui::Text("Export:");
        ImGui::Text("Filename: %s", exportFilename.data());
        std::string loadedExtension = std::filesystem::path(currentExrPath).extension().string();
        std::transform(loadedExtension.begin(), loadedExtension.end(), loadedExtension.begin(),
                       [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
        if (loadedExtension == ".dds" && !currentDdsQuickSaveCompatible)
        {
            ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f),
                               "Ctrl+S disabled: this DDS encoding cannot be preserved. Export as DDS writes RGBA32 float.");
        }
        else if (isWicImageExtension(loadedExtension))
        {
            ImGui::TextColored(ImVec4(1.0f, 0.7f, 0.3f, 1.0f),
                               "Ctrl+S disabled: decoded image encoding and metadata may not be preserved. Export as PNG or TGA to save a converted copy.");
        }
        else
        {
            ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f),
                               "Press Ctrl+S to quick save (overwrites currently edited file)");
        }
        

        if (ImGui::Button("Export as EXR"))
        {
            // Use Windows file dialog for saving EXR
            std::vector<FileDialog::Filter> filters = {
                {"EXR Files", "*.exr"},
                {"OpenEXR Files", "*.exr"}
            };
            
            std::string defaultName = std::string(exportFilename.data());
            if (defaultName.empty())
            {
                defaultName = "output.exr";
            }
            else
            {
                // Change extension to .exr if it's not already
                size_t lastDot = defaultName.find_last_of('.');
                if (lastDot != std::string::npos)
                {
                    defaultName = defaultName.substr(0, lastDot) + ".exr";
                }
                else
                {
                    defaultName += ".exr";
                }
            }
            
            std::string filePath = FileDialog::saveFile("Save EXR File", filters, "", defaultName);
            if (!filePath.empty())
            {
                saveEXR(filePath);
                
                // Update the filename field with the saved path
                size_t lastSlash = filePath.find_last_of("/\\");
                std::string filename = (lastSlash != std::string::npos) ? filePath.substr(lastSlash + 1) : filePath;
                exportFilename.fill('\0');
                strncpy(exportFilename.data(), filename.c_str(), exportFilename.size() - 1);
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Export as DDS"))
        {
            // Use Windows file dialog for saving DDS
            std::vector<FileDialog::Filter> filters = {
                {"DDS Files", "*.dds"},
                {"DirectDraw Surface", "*.dds"}
            };
            
            std::string defaultName = std::string(exportFilename.data());
            if (defaultName.empty())
            {
                defaultName = "output.dds";
            }
            else
            {
                // Change extension to .dds if it's not already
                size_t lastDot = defaultName.find_last_of('.');
                if (lastDot != std::string::npos)
                {
                    defaultName = defaultName.substr(0, lastDot) + ".dds";
                }
                else
                {
                    defaultName += ".dds";
                }
            }
            
            std::string filePath = FileDialog::saveFile("Save DDS File", filters, "", defaultName);
            if (!filePath.empty())
            {
                saveDDS(filePath);
                
                // Update the filename field with the saved path
                size_t lastSlash = filePath.find_last_of("/\\");
                std::string filename = (lastSlash != std::string::npos) ? filePath.substr(lastSlash + 1) : filePath;
                exportFilename.fill('\0');
                strncpy(exportFilename.data(), filename.c_str(), exportFilename.size() - 1);
            }
        }

        ImGui::SameLine();
        if (ImGui::Button("Export as PNG"))
        {
            std::vector<FileDialog::Filter> filters = {
                {"PNG Files", "*.png"}
            };
            std::string defaultName = std::string(exportFilename.data());
            if (defaultName.empty())
            {
                defaultName = "output.png";
            }
            else
            {
                const size_t lastDot = defaultName.find_last_of('.');
                defaultName = (lastDot == std::string::npos
                    ? defaultName
                    : defaultName.substr(0, lastDot)) + ".png";
            }

            std::string filePath = FileDialog::saveFile("Save PNG Texture", filters, "", defaultName);
            if (!filePath.empty() && savePNG(filePath))
            {
                const size_t lastSlash = filePath.find_last_of("/\\");
                const std::string filename =
                    (lastSlash == std::string::npos) ? filePath : filePath.substr(lastSlash + 1);
                exportFilename.fill('\0');
                strncpy(exportFilename.data(), filename.c_str(), exportFilename.size() - 1);
            }
        }

        ImGui::SameLine();
        if (ImGui::Button("Export as TGA"))
        {
            std::vector<FileDialog::Filter> filters = {
                {"TGA Files", "*.tga"}
            };
            std::string defaultName = std::string(exportFilename.data());
            if (defaultName.empty())
            {
                defaultName = "output.tga";
            }
            else
            {
                const size_t lastDot = defaultName.find_last_of('.');
                defaultName = (lastDot == std::string::npos
                    ? defaultName
                    : defaultName.substr(0, lastDot)) + ".tga";
            }

            std::string filePath = FileDialog::saveFile("Save TGA Texture", filters, "", defaultName);
            if (!filePath.empty() && saveTGA(filePath))
            {
                const size_t lastSlash = filePath.find_last_of("/\\");
                const std::string filename =
                    (lastSlash == std::string::npos) ? filePath : filePath.substr(lastSlash + 1);
                exportFilename.fill('\0');
                strncpy(exportFilename.data(), filename.c_str(), exportFilename.size() - 1);
            }
        }
        
        
        ImGui::Separator();
    }
    
    // Bulk conversion section
    ImGui::Text("Bulk Conversion:");
    ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Convert all files in a folder to different format");
    
    if (ImGui::Button("Bulk Convert to EXR"))
    {
        std::string folderPath = FileDialog::selectFolder("Select folder with DDS files to convert to EXR");
        if (!folderPath.empty())
        {
            bulkConvertToEXR(folderPath);
        }
    }
    
    ImGui::SameLine();
    if (ImGui::Button("Bulk Convert to DDS"))
    {
        std::string folderPath = FileDialog::selectFolder("Select folder with EXR files to convert to DDS");
        if (!folderPath.empty())
        {
            bulkConvertToDDS(folderPath);
        }
    }

    // New button for the debug LUT
    ImGui::Separator();
    ImGui::Text("Debug Operations:");
    if (ImGui::Button("Temporarily Replace Current File With Debug LUT"))
    {
        ImGui::OpenPopup("ConfirmReplaceDebugLut");
    }

    // New modal for debug LUT replacement
    if (ImGui::BeginPopupModal("ConfirmReplaceDebugLut", nullptr, ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove))
    {
        ImGui::Text("This functionality lets you easily test models in Blender by replacing the current LUT file on disk with a flamboyant debug LUT.");
        ImGui::Text("Are you sure you want to replace the file on the disk with a 8 x 23 debug LUT?");
        ImGui::Text("You will still be editing your current LUT. You will need to make sure to save your current LUT before closing this program or all of your data will be lost.");
        ImGui::Text("Consider making a backup.");
        
        ImGui::Separator();

        if (ImGui::Button("Replace file on disk", ImVec2(200, 0)))
        {
            if (replaceFileWithDebugLut())
            {
                LOG_INFO("Successfully replaced file with debug LUT.");
            }
            ImGui::CloseCurrentPopup();
        }

        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 0)))
        {
            ImGui::CloseCurrentPopup();
        }
        
        ImGui::EndPopup();
    }
    
    ImGui::Separator();
    
    // Window visibility controls
    ImGui::Text("Window Visibility:");
    
    if (exrLoaded)
    {
        if (ImGui::Button("Toggle Pixel Grid Window"))
        {
            showPixelGridWindow = !showPixelGridWindow;
            // Save window state immediately when toggled
            WindowState currentHostWindowState = WindowConfig::loadWindowState();
            currentHostWindowState.showPixelGrid = showPixelGridWindow;
            currentHostWindowState.showRowPresets = showPresetsWindow;
            currentHostWindowState.showScratchPixel = showScratchPixelWindow;
            WindowConfig::saveWindowState(currentHostWindowState);
        }
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Visual representation of the LUT");
    }
    
    if (ImGui::Button("Toggle Row Presets Window"))
    {
        showPresetsWindow = !showPresetsWindow;
        // Save window state immediately when toggled
        WindowState currentHostWindowState = WindowConfig::loadWindowState();
        currentHostWindowState.showPixelGrid = showPixelGridWindow;
        currentHostWindowState.showRowPresets = showPresetsWindow;
        currentHostWindowState.showScratchPixel = showScratchPixelWindow;
        WindowConfig::saveWindowState(currentHostWindowState);
    }
    ImGui::SameLine();
    ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Manage and apply row presets");

    if (ImGui::Button("Toggle Scratch Pixel"))
    {
        showScratchPixelWindow = !showScratchPixelWindow;
        // Save window state immediately when toggled
        WindowState currentHostWindowState = WindowConfig::loadWindowState();
        currentHostWindowState.showPixelGrid = showPixelGridWindow;
        currentHostWindowState.showRowPresets = showPresetsWindow;
        currentHostWindowState.showScratchPixel = showScratchPixelWindow;
        WindowConfig::saveWindowState(currentHostWindowState);
    }
    ImGui::SameLine();
    ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "A pixel for color picking");

     ImGui::Separator();
    
    // UI Font Size
    ImGui::Text("UI Settings:");
    ImGui::SliderFloat("Font Size", &fontSize, 12.0f, 48.0f, "%.0f");
    if (ImGui::IsItemDeactivatedAfterEdit())
    {
        WindowState currentHostWindowState = WindowConfig::loadWindowState();
        currentHostWindowState.fontSize = fontSize;
        currentHostWindowState.showPixelGrid = showPixelGridWindow;
        currentHostWindowState.showRowPresets = showPresetsWindow;
        currentHostWindowState.showScratchPixel = showScratchPixelWindow;
        WindowConfig::saveWindowState(currentHostWindowState);
    }
    ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Restart the application to see the font size change.");

    
    
    ImGui::End();
}

bool LutEditor::scanModAssets(const std::string& folderPath)
{
    std::error_code error;
    if (!std::filesystem::is_directory(folderPath, error))
    {
        LOG_ERROR("Cannot browse mod folder: " + folderPath +
                  (error ? " (" + error.message() + ")" : " (not a directory)"));
        return false;
    }

    std::vector<std::string> discoveredAssets;
    try
    {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(folderPath))
        {
            if (!entry.is_regular_file())
            {
                continue;
            }

            std::string extension = entry.path().extension().string();
            std::transform(extension.begin(), extension.end(), extension.begin(),
                           [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
            if (extension == ".exr" || extension == ".dds" || isWicImageExtension(extension))
            {
                discoveredAssets.push_back(entry.path().string());
            }
        }
    }
    catch (const std::filesystem::filesystem_error& e)
    {
        LOG_ERROR("Failed while scanning mod folder " + folderPath + ": " + e.what());
        return false;
    }

    std::sort(discoveredAssets.begin(), discoveredAssets.end());
    modRootPath = std::filesystem::path(folderPath).lexically_normal().string();
    modAssetPaths = std::move(discoveredAssets);
    LOG_INFO("Found " + std::to_string(modAssetPaths.size()) + " editable LUT textures in " + modRootPath);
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
    {
        LOG_ERROR("Cannot export a mod texture without a source file and selected mod folder.");
        return false;
    }

    std::error_code error;
    const std::filesystem::path sourceRoot =
        std::filesystem::weakly_canonical(modRootPath, error);
    if (error)
    {
        LOG_ERROR("Could not resolve the source mod folder: " + error.message());
        return false;
    }

    const std::filesystem::path sourcePath =
        std::filesystem::weakly_canonical(sourceFilePath, error);
    if (error)
    {
        LOG_ERROR("Could not resolve the source texture path: " + error.message());
        return false;
    }
    if (!pathIsWithin(sourcePath, sourceRoot) || pathIsWithin(sourceRoot, sourcePath))
    {
        LOG_ERROR("The source texture is not inside the selected mod folder.");
        return false;
    }

    std::filesystem::path relativePath;
    if (!pathRelativeTo(sourcePath, sourceRoot, relativePath))
    {
        LOG_ERROR("Could not derive the texture path relative to the mod folder.");
        return false;
    }
    const std::filesystem::path destinationRoot =
        std::filesystem::weakly_canonical(outputRoot, error);
    if (error || !std::filesystem::is_directory(destinationRoot, error) || error)
    {
        LOG_ERROR("Could not access the mod output folder" +
                  (error ? ": " + error.message() : "."));
        return false;
    }
    if (pathIsWithin(destinationRoot, sourceRoot))
    {
        LOG_ERROR("Choose an output folder that is not the source mod folder or one of its subfolders.");
        return false;
    }

    std::filesystem::path destinationPath = destinationRoot / relativePath;
    std::string extension = sourcePath.extension().string();
    std::transform(extension.begin(), extension.end(), extension.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });

    if (extension != ".exr" && extension != ".dds" && extension != ".tga")
    {
        if (isWicImageExtension(extension))
        {
            destinationPath.replace_extension(".png");
            if (extension != ".png")
            {
                std::filesystem::path sourcePngPath = sourcePath;
                sourcePngPath.replace_extension(".png");
                if (std::filesystem::exists(sourcePngPath, error))
                {
                    LOG_ERROR("Cannot convert " + sourcePath.filename().string() +
                              " because a PNG with the same output path already exists in the mod.");
                    return false;
                }
                if (error)
                {
                    LOG_ERROR("Could not check for a PNG conversion collision: " + error.message());
                    return false;
                }
            }
        }
        else
        {
            LOG_ERROR("Unsupported source texture format for mod export: " + extension);
            return false;
        }
    }

    std::filesystem::create_directories(destinationPath.parent_path(), error);
    if (error)
    {
        LOG_ERROR("Could not create mod output folder " +
                  destinationPath.parent_path().string() + ": " + error.message());
        return false;
    }

    bool success = false;
    if (extension == ".exr")
    {
        success = ExrWriter::save(destinationPath.string(), pixels, assetDimensions);
    }
    else if (extension == ".dds")
    {
        success = DdsWriter::save(destinationPath.string(), pixels, assetDimensions);
    }
    else if (extension == ".tga")
    {
        success = WicImageCodec::saveTga(destinationPath.string(), pixels, assetDimensions);
    }
    else
    {
        success = WicImageCodec::savePng(destinationPath.string(), pixels, assetDimensions);
    }

    if (!success)
    {
        return false;
    }

    LOG_INFO("Exported mod texture copy: " + destinationPath.string());
    return true;
}

bool LutEditor::exportModFolderCopy(const std::string& outputParent)
{
    modExportStatus.clear();
    modExportStatusIsError = false;

    const auto fail = [this](const std::string& message)
    {
        modExportStatus = message;
        modExportStatusIsError = true;
        LOG_ERROR(message);
        return false;
    };

    if (modRootPath.empty() || !exrLoaded || currentExrPath.empty())
    {
        return fail("Open an asset from the Mod Asset Browser before exporting a mod folder copy.");
    }

    std::error_code error;
    const std::filesystem::path sourceRoot =
        std::filesystem::weakly_canonical(modRootPath, error);
    if (error || !std::filesystem::is_directory(sourceRoot, error) || error)
    {
        return fail("Could not access the selected mod folder" +
                    (error ? ": " + error.message() : "."));
    }

    const std::filesystem::path currentPath =
        std::filesystem::weakly_canonical(currentExrPath, error);
    if (error)
    {
        return fail("Could not resolve the currently loaded asset: " + error.message());
    }
    std::filesystem::path relativeAssetPath;
    if (!pathRelativeTo(currentPath, sourceRoot, relativeAssetPath))
    {
        return fail("The currently loaded asset is not inside the selected mod folder.");
    }

    const std::filesystem::path outputParentPath =
        std::filesystem::weakly_canonical(outputParent, error);
    if (error || !std::filesystem::is_directory(outputParentPath, error) || error)
    {
        return fail("Could not access the selected output parent folder" +
                    (error ? ": " + error.message() : "."));
    }

    const std::string sourceFolderName = sourceRoot.filename().string();
    if (sourceFolderName.empty())
    {
        return fail("Could not determine a name for the source mod folder.");
    }

    const std::filesystem::path destinationRoot =
        outputParentPath / (sourceFolderName + "-edited");
    const std::filesystem::path normalizedDestination =
        std::filesystem::weakly_canonical(destinationRoot, error);
    if (error)
    {
        return fail("Could not resolve the destination folder: " + error.message());
    }

    if (normalizedDestination == sourceRoot ||
         pathIsWithin(normalizedDestination, sourceRoot) ||
         pathIsWithin(sourceRoot, normalizedDestination))
    {
        return fail("Choose an output parent that keeps the new mod copy separate from the source.");
    }

    if (std::filesystem::exists(destinationRoot, error))
    {
        return fail("The destination already exists; choose another output parent: " +
                    destinationRoot.string());
    }
    if (error)
    {
        return fail("Could not check the destination folder: " + error.message());
    }

    std::filesystem::path stagingRoot = destinationRoot;
    stagingRoot += ".paydex-tmp";
    if (std::filesystem::exists(stagingRoot, error))
    {
        return fail("A temporary export folder already exists; remove or rename it first: " +
                    stagingRoot.string());
    }
    if (error)
    {
        return fail("Could not check the temporary export folder: " + error.message());
    }

    if (!std::filesystem::create_directory(stagingRoot, error) || error)
    {
        return fail("Could not create the temporary export folder" +
                    (error ? ": " + error.message() : "."));
    }

    const auto cleanupStaging = [&stagingRoot]()
    {
        std::error_code cleanupError;
        std::filesystem::remove_all(stagingRoot, cleanupError);
        return cleanupError;
    };
    const auto failAndCleanup = [this, &cleanupStaging](const std::string& message)
    {
        std::string fullMessage = message;
        const std::error_code cleanupError = cleanupStaging();
        if (cleanupError)
        {
            fullMessage += " Temporary output cleanup also failed: " + cleanupError.message();
        }
        modExportStatus = fullMessage;
        modExportStatusIsError = true;
        LOG_ERROR(fullMessage);
        return false;
    };

    std::filesystem::recursive_directory_iterator iterator(sourceRoot, error);
    const std::filesystem::recursive_directory_iterator end;
    if (error)
    {
        return failAndCleanup("Could not scan the source mod folder: " + error.message());
    }

    while (iterator != end)
    {
        const std::filesystem::directory_entry& entry = *iterator;
        const std::filesystem::file_status status = entry.symlink_status(error);
        if (error)
        {
            return failAndCleanup("Could not inspect a source mod entry: " + error.message());
        }
        if (std::filesystem::is_symlink(status))
        {
            return failAndCleanup("The mod folder contains a symbolic link; export was stopped to avoid copying data outside the mod.");
        }

        const std::filesystem::path relativePath = entry.path().lexically_relative(sourceRoot);
        const std::filesystem::path destinationPath = stagingRoot / relativePath;
        if (std::filesystem::is_directory(status))
        {
            std::filesystem::create_directories(destinationPath, error);
            if (error)
            {
                return failAndCleanup("Could not create an output subfolder: " + error.message());
            }
        }
        else if (std::filesystem::is_regular_file(status))
        {
            std::filesystem::create_directories(destinationPath.parent_path(), error);
            if (error)
            {
                return failAndCleanup("Could not create an output subfolder: " + error.message());
            }

            if (!std::filesystem::copy_file(entry.path(), destinationPath,
                                            std::filesystem::copy_options::none, error) ||
                error)
            {
                return failAndCleanup("Could not copy " + relativePath.string() +
                                      (error ? ": " + error.message() : "."));
            }
        }
        else
        {
            return failAndCleanup("The mod folder contains an unsupported filesystem entry: " +
                                  relativePath.string());
        }

        iterator.increment(error);
        if (error)
        {
            return failAndCleanup("Could not continue scanning the source mod folder: " +
                                  error.message());
        }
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
            const std::filesystem::path normalizedAsset =
                std::filesystem::weakly_canonical(assetPath, pathError);
            if (pathError || !pathRelativeTo(normalizedAsset, sourceRoot, relativePath))
            {
                return false;
            }
            std::filesystem::path convertedPath = relativePath;
            convertedPath.replace_extension(".png");
            if (!convertedOutputKeys.insert(
                    modAssetCacheKey((stagingRoot / convertedPath).string())).second)
            {
                LOG_ERROR("Multiple mod textures convert to the same PNG output path: " +
                          convertedPath.string());
                return false;
            }
        }

        if (!exportModAssetCopy(assetPath, pixels, assetDimensions, stagingRoot.string()))
        {
            return false;
        }
        if (convertsToPng)
        {
            convertedSourcePaths.push_back(std::move(relativePath));
        }
        return true;
    };

    size_t cachedEditsExported = 0;
    for (const auto& [key, state] : modAssetEdits)
    {
        if (!isModAssetPath(state.sourcePath) ||
            key == modAssetCacheKey(currentExrPath))
        {
            continue;
        }
        if (!saveSessionAsset(state.sourcePath, state.pixels, state.dimensions))
        {
            return failAndCleanup("Could not write a cached texture edit into the mod copy.");
        }
        ++cachedEditsExported;
    }

    if (!saveSessionAsset(currentExrPath, lut, dimensions))
    {
        return failAndCleanup("Could not write the active texture into the mod copy.");
    }

    for (const std::filesystem::path& relativePath : convertedSourcePaths)
    {
        std::filesystem::remove(stagingRoot / relativePath, error);
        if (error)
        {
            return failAndCleanup("Could not remove a converted source texture from the mod copy: " +
                                  error.message());
        }
    }

    std::filesystem::rename(stagingRoot, destinationRoot, error);
    if (error)
    {
        return failAndCleanup("Could not finalize the mod folder copy: " + error.message());
    }

    const size_t activeEditCount = currentAssetHasEdits ? 1 : 0;
    modExportStatus = "Exported the mod folder with " +
        std::to_string(cachedEditsExported + activeEditCount) +
        " edited texture(s): " + destinationRoot.string();
    modExportStatusIsError = false;
    LOG_INFO(modExportStatus);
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
        if (!folderPath.empty())
        {
            scanModAssets(folderPath);
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("Refresh"))
    {
        scanModAssets(modRootPath);
    }
    ImGui::SameLine();
    if (ImGui::Button("Export Current Asset Copy"))
    {
        const std::string outputRoot =
            FileDialog::selectFolder("Select a separate mod output folder");
        if (!outputRoot.empty())
        {
            exportCurrentModAssetCopy(outputRoot);
        }
    }
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Exports the edited asset to a separate folder while keeping its relative path.");
    }
    if (ImGui::Button("Export Edited Mod Folder Copy"))
    {
        const std::string outputParent =
            FileDialog::selectFolder("Choose a parent folder for the new mod copy");
        if (!outputParent.empty())
        {
            exportModFolderCopy(outputParent);
        }
    }
    if (ImGui::IsItemHovered())
    {
        ImGui::SetTooltip("Copies the full extracted mod and writes every texture edited in this session into the copy. The new folder is named <mod>-edited; large mods may take time.");
    }
    if (!modExportStatus.empty())
    {
        ImGui::TextColored(modExportStatusIsError ? ImVec4(1.0f, 0.35f, 0.35f, 1.0f)
                                                 : ImVec4(0.35f, 0.85f, 0.45f, 1.0f),
                           "%s", modExportStatus.c_str());
    }

    ImGui::SetNextItemWidth(-1.0f);
    ImGui::InputTextWithHint("##ModAssetSearch", "Filter by file name or path", modAssetSearch.data(), modAssetSearch.size());
    size_t cachedEditCount = 0;
    const std::string activeAssetKey =
        currentExrPath.empty() ? std::string() : modAssetCacheKey(currentExrPath);
    for (const auto& entry : modAssetEdits)
    {
        if (entry.first != activeAssetKey &&
            isModAssetPath(entry.second.sourcePath))
        {
            ++cachedEditCount;
        }
    }
    const size_t activeEditCount =
        currentAssetHasEdits && isModAssetPath(currentExrPath) ? 1 : 0;
    ImGui::Text("%zu supported textures; %zu edited in this session",
                modAssetPaths.size(), cachedEditCount + activeEditCount);
    ImGui::Separator();

    const bool assetListVisible = ImGui::BeginChild("ModAssetList", ImVec2(0, 0), true);
    if (assetListVisible)
    {
        const std::string filter = modAssetSearch.data();
        if (modAssetPaths.empty())
        {
            ImGui::TextDisabled("No supported texture files found in this folder.");
        }

        for (size_t index = 0; index < modAssetPaths.size(); ++index)
        {
            const std::string& assetPath = modAssetPaths[index];
            const std::string relativePath =
                std::filesystem::path(assetPath).lexically_relative(modRootPath).string();
            if (!filter.empty() && relativePath.find(filter) == std::string::npos)
            {
                std::string lowercasePath = relativePath;
                std::string lowercaseFilter = filter;
                std::transform(lowercasePath.begin(), lowercasePath.end(), lowercasePath.begin(),
                               [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
                std::transform(lowercaseFilter.begin(), lowercaseFilter.end(), lowercaseFilter.begin(),
                               [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
                if (lowercasePath.find(lowercaseFilter) == std::string::npos)
                {
                    continue;
                }
            }

            ImGui::PushID(static_cast<int>(index));
            ImGui::TextWrapped("%s", relativePath.c_str());
            ImGui::SameLine();
            if (ImGui::SmallButton("Open"))
            {
                handleDroppedFile(assetPath);
            }
            ImGui::Separator();
            ImGui::PopID();
        }
    }
    ImGui::EndChild();

    ImGui::End();
}


// ------------------------------------------------------------
// Show scratch pixel window
// ------------------------------------------------------------
void LutEditor::showScratchPixelWindowUI()
{
    if (!showScratchPixelWindow)
        return;

    ImGui::Begin("Scratch Pixel", &showScratchPixelWindow, ImGuiWindowFlags_AlwaysAutoResize);
    ImGui::Text("'Right Click' in the pixel grid pastes this color.");

    // Display a color preview square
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


// ------------------------------------------------------------
// UI wrapper methods that record undo actions
// ------------------------------------------------------------

// Draw channel control with undo recording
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
        // Find current selection
        std::string currentKey = "";
        float closestDiff = std::numeric_limits<float>::max();
        
        for (const auto& [key, desc] : mapping.options)
        {
            float keyValue = std::stof(key);
            float diff = std::abs(value - keyValue);
            if (diff < closestDiff)
            {
                closestDiff = diff;
                currentKey = key;
            }
        }
        
        std::string preview = mapping.options.count(currentKey) ? mapping.options.at(currentKey) : "Unknown";
        
        if (ImGui::BeginCombo(label.c_str(), preview.c_str()))
        {
            for (const auto& [key, desc] : mapping.options)
            {
                bool isSelected = (currentKey == key);
                if (ImGui::Selectable(desc.c_str(), isSelected))
                {
                    float oldValue = value;
                    float newValue = std::stof(key);
                    if (newValue != oldValue)
                    {
                        setPixelChannel(row, col, channel, newValue, "Change " + label);
                        changed = true;
                    }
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
    else // slider
    {
        std::string sliderLabel = label + "##" + label;
        
        // Create a unique key for this specific slider
        std::string sliderKey = std::to_string(row) + "_" + std::to_string(col) + "_" + std::to_string(channel);
        
        // Use static maps to track per-slider state
        static std::map<std::string, float> originalValues;
        static std::map<std::string, bool> editingStates;
        static std::map<std::string, bool> wasActiveLastFrame;
        static std::map<std::string, char[32]> textBuffers;
        
        // Store the original value BEFORE drawing the slider if we're not already editing
        bool wasActiveBefore = wasActiveLastFrame[sliderKey];
        if (!editingStates[sliderKey])
        {
            originalValues[sliderKey] = value;
        }
        
        // Draw slider with text input capability
        bool sliderChanged = ImGui::SliderFloat(sliderLabel.c_str(), &value, mapping.min, mapping.max, "%.3f", ImGuiSliderFlags_None);
        bool sliderActive = ImGui::IsItemActive();
        
        // Check if we're starting to edit this slider (transition from inactive to active)
        if (sliderActive && !wasActiveBefore && !editingStates[sliderKey])
        {
            // We already stored the original value above, just mark as editing
            editingStates[sliderKey] = true;
            LOG_INFO("DEBUG: Started editing slider " + sliderKey + " - stored original value: " + std::to_string(originalValues[sliderKey]));
        }
        
        // Update the tracking state for next frame
        wasActiveLastFrame[sliderKey] = sliderActive;
        
        // Add text input field on the same line
        ImGui::SameLine();
        
        // Create text input for manual value entry
        std::string inputLabel = "##input_" + sliderKey;
        
        // UNCONDITIONAL UPDATE: Always update the text buffer with the slider's value
        // to ensure it reflects the current state, whether dragging or not.
        if (sliderChanged || textBuffers.find(sliderKey) == textBuffers.end())
        {
            snprintf(textBuffers[sliderKey], sizeof(textBuffers[sliderKey]), "%.3f", value);
        }
        
        ImGui::SetNextItemWidth(80);
        if (ImGui::InputText(inputLabel.c_str(), textBuffers[sliderKey], sizeof(textBuffers[sliderKey]), ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_CharsDecimal))
        {
            // Parse the input text and update the value
            float newValue = std::atof(textBuffers[sliderKey]);
            
            if (newValue != value)
            {
                // Record the change
                LUTEntry oldEntry = lut[row][col];
                LUTEntry newEntry = lut[row][col];
                
                // Set the old value for the specific channel
                switch (channel)
                {
                    case 0: oldEntry.r = value; break;
                    case 1: oldEntry.g = value; break;
                    case 2: oldEntry.b = value; break;
                    case 3: oldEntry.a = value; break;
                }
                
                // Update the value
                value = newValue;
                
                // Set the new value for the specific channel
                switch (channel)
                {
                    case 0: newEntry.r = newValue; break;
                    case 1: newEntry.g = newValue; break;
                    case 2: newEntry.b = newValue; break;
                    case 3: newEntry.a = newValue; break;
                }
                
                // Record the change
                recordPixelChange(row, col, oldEntry, newEntry, "Manual Input " + label);
                changed = true;
            }
            
            // Update text buffer to reflect the committed value
            snprintf(textBuffers[sliderKey], sizeof(textBuffers[sliderKey]), "%.3f", value);
        }
        
        // Check if we finished editing this slider (transition from active to inactive)
        if (!sliderActive && editingStates[sliderKey])
        {
            LOG_INFO("DEBUG: Slider " + sliderKey + " deactivated after edit - checking for changes");
            LOG_INFO("DEBUG: Original value: " + std::to_string(originalValues[sliderKey]) + ", New value: " + std::to_string(value));
            
            // Check if the value actually changed
            if (originalValues[sliderKey] != value)
            {
                LOG_INFO("DEBUG: Value changed - recording undo");
                
                // Create the old and new LUT entries manually using our captured original value
                LUTEntry oldEntry = lut[row][col];
                LUTEntry newEntry = lut[row][col];
                
                // Set the old value for the specific channel to our captured original
                switch (channel)
                {
                    case 0: oldEntry.r = originalValues[sliderKey]; break;
                    case 1: oldEntry.g = originalValues[sliderKey]; break;
                    case 2: oldEntry.b = originalValues[sliderKey]; break;
                    case 3: oldEntry.a = originalValues[sliderKey]; break;
                }
                
                // Record the change directly
                recordPixelChange(row, col, oldEntry, newEntry, "Change " + label);
                changed = true;
            }
            else
            {
                LOG_INFO("DEBUG: No change detected");
            }
            
            // Reset editing state for this slider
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

// Draw color picker control with undo recording
bool LutEditor::drawColorPickerControlWithUndo(const std::string& label, LUTEntry& entry, const ColumnMapping& colMapping, int row, int col)
{
    // Determine if the color picker will be shown
    bool hasR = colMapping.channels.count("R") && colMapping.channels.at("R").type != "disabled";
    bool hasG = colMapping.channels.count("G") && colMapping.channels.at("G").type != "disabled";
    bool hasB = colMapping.channels.count("B") && colMapping.channels.at("B").type != "disabled";
    bool hasA = colMapping.channels.count("A") && colMapping.channels.at("A").type != "disabled";
    bool showColorPicker = hasR && hasG && hasB &&
                           colMapping.channels.at("R").type == "slider" &&
                           colMapping.channels.at("G").type == "slider" &&
                           colMapping.channels.at("B").type == "slider";

    // Set wrap position before drawing text if the color picker is present
    if (showColorPicker)
    {
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - 60.0f); // 50 for button + 10 for spacing
    }

    ImGui::Text("%s", label.c_str());
    if (!colMapping.description.empty())
    {
        ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.7f, 0.7f, 0.7f, 1.0f));
        ImGui::TextWrapped("%s", colMapping.description.c_str());
        ImGui::PopStyleColor();
    }

    if (showColorPicker)
    {
        ImGui::PopTextWrapPos();
    }


    bool changed = false;

    // Create a color picker for RGB channels
    float color[4] = { entry.r, entry.g, entry.b, entry.a };

    // Only show color picker if we have RGB channels that are sliders
    if (showColorPicker)
    {
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 29);

        // Adjust vertical position to align better with the text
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
             if (!hasA || colMapping.channels.at("A").type == "disabled")
            {
                picker_flags |= ImGuiColorEditFlags_NoAlpha;
            }

            if (ImGui::ColorPicker4("##picker", color, picker_flags))
            {
                // Live update for visual feedback, but DON'T record undo yet.
                entry.r = color[0];
                entry.g = color[1];
                entry.b = color[2];
                if (hasA) entry.a = color[3];
            }
            ImGui::EndPopup();
        }
        else
        {
            // This 'else' block executes when the popup is not open.
            // If we have an original value stored, it means the popup was just closed.
            if (originalColorValues.count(popup_id))
            {
                const LUTEntry& originalEntry = originalColorValues.at(popup_id);
                if (originalEntry.r != entry.r || originalEntry.g != entry.g || originalEntry.b != entry.b || (hasA && originalEntry.a != entry.a))
                {
                    // The color has changed. Now we record the undo action.
                    // We need to revert the lut entry to the original value before calling setPixelValue
                    // so that the correct 'oldValue' is recorded.
                    LUTEntry finalEntry = entry;
                    lut[row][col] = originalEntry; // Revert
                    setPixelValue(row, col, finalEntry, "Color Picker");
                    changed = true;
                }
                originalColorValues.erase(popup_id);
            }
        }
    }

    // Always show individual channel controls as well
    float* values[4] = { &entry.r, &entry.g, &entry.b, &entry.a };
    const char* channels[4] = { "R", "G", "B", "A" };

    for (int c = 0; c < 4; c++)
    {
        if (colMapping.channels.count(channels[c]))
        {
            const auto& chMapping = colMapping.channels.at(channels[c]);
            if (drawChannelControlWithUndo(channels[c], *values[c], chMapping, row, col, c))
            {
                changed = true;
            }
        }
    }

    return changed;
}


// ------------------------------------------------------------
// Check if a column represents a color that should use color picker
// ------------------------------------------------------------
bool LutEditor::isColorColumn(int columnNum) const
{
    if (!mappingsLoaded || !columnMappings.count(columnNum))
    {
        return false;
    }
    
    const auto& colMapping = columnMappings.at(columnNum);
    
    // Check if this column has RGB channels that are all sliders with 0-1 range
    bool hasR = colMapping.channels.count("R") && colMapping.channels.at("R").type == "slider";
    bool hasG = colMapping.channels.count("G") && colMapping.channels.at("G").type == "slider";
    bool hasB = colMapping.channels.count("B") && colMapping.channels.at("B").type == "slider";
    
    if (!hasR || !hasG || !hasB)
    {
        return false;
    }
    
    // Check if RGB channels all have 0-1 range
    const auto& rMapping = colMapping.channels.at("R");
    const auto& gMapping = colMapping.channels.at("G");
    const auto& bMapping = colMapping.channels.at("B");
    
    bool rgbIs0to1 = (rMapping.min == 0.0f && rMapping.max == 1.0f &&
                      gMapping.min == 0.0f && gMapping.max == 1.0f &&
                      bMapping.min == 0.0f && bMapping.max == 1.0f);
    
    return rgbIs0to1;
}

// ------------------------------------------------------------
// Check if a row represents a color that should use color picker
// ------------------------------------------------------------
bool LutEditor::isColorRow(int rowNum) const
{
    // For row-based grouping, we can define which rows contain color data
    // This is more flexible and can be customized based on your needs
    // For now, let's assume all rows can contain color data
    return true;
}



// ------------------------------------------------------------
// Helper function to display a single grid cell
// ------------------------------------------------------------
void LutEditor::displayGridCell(int outerIndex, int innerIndex, bool isRowGrouping)
{
    int row = isRowGrouping ? outerIndex : innerIndex;
    int col = isRowGrouping ? innerIndex : outerIndex;
    int colDisplayNum = col + 1;
    
    LUTEntry& entry = lut[row][col];
    ImGui::PushID(row * dimensions.cols + col);

    // Auto-scroll to snapped pixel if it matches this cell
    if (hasSnappedPixel && snappedPixel.row == row && snappedPixel.col == col)
    {
        ImGui::SetScrollHereY(0.0f); // Center vertically
        hasSnappedPixel = false; // Reset after scrolling
    }
    
    std::string label;
    if (isRowGrouping)
    {
        label = "Column " + std::to_string(colDisplayNum);
    }
    else
    {
        label = "Row " + std::to_string(row + 1);
    }
    
    // Add column/row name if we have mappings (only for columns in column grouping mode)
    if (mappingsLoaded && columnMappings.count(colDisplayNum))
    {
        const auto& colMapping = columnMappings.at(colDisplayNum);
        if (isRowGrouping)
        {
            label += ": " + colMapping.name;
        }
        else
        {
            // For column grouping, we show the column name in the header, not per cell
        }
    }
    
    // Check if this is a color column and use color picker if appropriate
    if (mappingsLoaded && columnMappings.count(colDisplayNum) && isColorColumn(colDisplayNum))
    {
        const auto& colMapping = columnMappings.at(colDisplayNum);
        drawColorPickerControlWithUndo(label, entry, colMapping, row, col);
    }
    else
    {
        ImGui::Text("%s:", label.c_str());
        ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x);
        
        // Show column description if available (only for columns)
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
        
        // Draw individual channel controls
        float* values[4] = {&entry.r, &entry.g, &entry.b, &entry.a};
        const char* channels[4] = {"R", "G", "B", "A"};
        
        for (int c = 0; c < 4; c++)
        {
            if (mappingsLoaded && columnMappings.count(colDisplayNum))
            {
                const auto& colMapping = columnMappings.at(colDisplayNum);
                if (colMapping.channels.count(channels[c]))
                {
                    const auto& chMapping = colMapping.channels.at(channels[c]);
                    drawChannelControlWithUndo(channels[c], *values[c], chMapping, row, col, c);
                }
                else
                {
                    float oldValue = *values[c];
                    if (ImGui::SliderFloat(channels[c], values[c], 0.0f, 1.0f, "%.3f"))
                    {
                        if (*values[c] != oldValue)
                        {
                            setPixelChannel(row, col, c, *values[c], "Change " + std::string(channels[c]));
                        }
                    }
                }
            }
            else
            {
                float oldValue = *values[c];
                if (ImGui::SliderFloat(channels[c], values[c], 0.0f, 1.0f, "%.3f"))
                {
                    if (*values[c] != oldValue)
                    {
                        setPixelChannel(row, col, c, *values[c], "Change " + std::string(channels[c]));
                    }
                }
            }
        }
    }
    
    ImGui::Separator();
    ImGui::PopID();
}

// ------------------------------------------------------------
// Show the dynamic LUT grid
// ------------------------------------------------------------
void LutEditor::showGrid()
{
    const uint64_t pixelCount =
        static_cast<uint64_t>(dimensions.rows) * static_cast<uint64_t>(dimensions.cols);
    if (imageLoaded || pixelCount > 4096)
    {
        ImGui::Text("Texture mode: select a texel in Pixel Grid to edit its RGBA value.");
        if (ImGui::Button("Flip Horizontal"))
        {
            flipTextureWithUndo(true);
        }
        ImGui::SameLine();
        if (ImGui::Button("Flip Vertical"))
        {
            flipTextureWithUndo(false);
        }
        if (selection.hasSelection && selection.getPixelCount() == 1)
        {
            PixelPosition pixel = selection.isRectangular ? selection.start : selection.pixels.front();
            LUTEntry& entry = lut[pixel.row][pixel.col];
            float color[4] = {entry.r, entry.g, entry.b, entry.a};
            if (ImGui::ColorEdit4("Selected Texel RGBA", color, ImGuiColorEditFlags_Float | ImGuiColorEditFlags_HDR))
            {
                setPixelValue(pixel.row, pixel.col, {color[0], color[1], color[2], color[3]},
                              "Edit Texture Texel");
            }
        }
        else
        {
            ImGui::TextDisabled("Select exactly one texel to edit it.");
        }
        ImGui::Separator();
        return;
    }

    // Add toggle for grouping mode
    ImGui::Checkbox("Group by Rows", &groupByRows);
    
    ImGui::Separator();
    ImGui::BeginChild("Grid", ImVec2(0,0), true, ImGuiWindowFlags_HorizontalScrollbar);

    if (groupByRows)
    {
        // Display by rows - each row shows all columns for that row
        for (int row = 0; row < dimensions.rows; row++)
        {
            int rowNum = row + 1; // 1-based indexing for display
            
            // Auto-scroll to snapped pixel if it matches this cell
            if (hasSnappedPixel && snappedPixel.row == row)
            {
                ImGui::SetNextItemOpen(true, ImGuiCond_Always); // Open the header
            }

            // Row header
            if (ImGui::CollapsingHeader(("Row " + std::to_string(rowNum)).c_str())) {
                // Show all columns for this row
                for (int col = 0; col < dimensions.cols; col++)
                {
                    displayGridCell(row, col, true);
                }
            }
        }
    }
    else
    {
        // Display by columns - each column shows all rows for that column
        for (int col = 0; col < dimensions.cols; col++)
        {
            int columnNum = col + 1; // 1-based indexing for display
            
            // Column header with collapsible header
            std::string headerLabel;
            if (mappingsLoaded && columnMappings.count(columnNum))
            {
                const auto& colMapping = columnMappings.at(columnNum);
                headerLabel = "Column " + std::to_string(columnNum) + ": " + colMapping.name;
            }
            else
            {
                headerLabel = "Column " + std::to_string(columnNum);
            }

            // Auto-scroll to snapped pixel if it matches this cell
            if (hasSnappedPixel && snappedPixel.col == col)
            {
                ImGui::SetNextItemOpen(true, ImGuiCond_Always); // Open the header
            }
            
            if (ImGui::CollapsingHeader(headerLabel.c_str()))
            {
                // Show column description if available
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
                
                // Show all rows for this column
                for (int row = 0; row < dimensions.rows; row++)
                {
                    displayGridCell(col, row, false);
                }
                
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
        {
            std::reverse(row.begin(), row.end());
        }
    }
    else
    {
        for (int row = 0; row < dimensions.rows / 2; ++row)
        {
            std::swap(lut[row], lut[dimensions.rows - row - 1]);
        }
    }

    selection.clear();
    hasSnappedPixel = false;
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

// ------------------------------------------------------------
// Clamp RGBA values to 0-1 range for display
// ------------------------------------------------------------
ImVec4 LutEditor::clampToDisplayColor(const LUTEntry& entry)
{
    // Clamp values from -25 to 25 range to 0-1 for display
    float r = std::max(0.0f, std::min(1.0f, entry.r));
    float g = std::max(0.0f, std::min(1.0f, entry.g));
    float b = std::max(0.0f, std::min(1.0f, entry.b));
    float a = std::max(0.0f, std::min(1.0f, entry.a));
    
    return ImVec4(r, g, b, a);
}

// ------------------------------------------------------------
// Show pixel grid window
// ------------------------------------------------------------
void LutEditor::showPixelGrid()
{
    // Create window with no move flag to prevent dragging conflicts
    ImGuiWindowFlags windowFlags = ImGuiWindowFlags_None;
    ImGui::Begin("Pixel Grid", &showPixelGridWindow, windowFlags);
    
    ImGui::Text("Visual representation of LUT (%d x %d). Values are clamped to 0-1 for display.", dimensions.rows, dimensions.cols);
    ImGui::Separator();
    
    // Copy/Paste controls
    
    if (ImGui::Button("Copy") || (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_C)))
    {
        copySelection();
    }
    ImGui::SameLine();
    
    if (ImGui::Button("Clear Selection") || ImGui::IsKeyPressed(ImGuiKey_Escape))
    {
        clearSelection();
    }
    ImGui::SameLine();
    
    // Selection info
    if (selection.hasSelection)
    {
        ImGui::Text("Selection: %zu pixels", selection.getPixelCount());
    }
    else
    {
        ImGui::Text("Selection: None");
    }
    
    // Instructions
    if (ImGui::CollapsingHeader("Instructions"))
    {
	ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Left click + drag: Select rectangle");
    ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Ctrl + left click: Toggle individual pixels");
    ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Middle click: Scroll to pixel in editor window");
    ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Right click: Paste scratch pixel color");
    ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Ctrl+C: Copy selection");
    ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Ctrl+V: Paste at mouse position");
    ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "Esc: Clear selection");
    }
    
    
    // Add toggle for showing/hiding alpha channel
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
    float fitCellSize = std::min(
        (windowSize.x) / totalCols,
        (windowSize.y) / dimensions.rows
    );
    float cellSize = std::min(70.0f, std::max(0.25f, fitCellSize * gridZoom));
    ImVec2 gridSize = ImVec2(totalCols * cellSize + (showDebugColumn ? 10.0f : 0.0f), dimensions.rows * cellSize);

    ImGui::BeginChild("PixelGridCanvas", ImVec2(0, 0), false, ImGuiWindowFlags_HorizontalScrollbar);
    ImVec2 canvasPos = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("pixel_grid_canvas", gridSize);
    bool isGridHovered = ImGui::IsItemHovered();
    ImDrawList* drawList = ImGui::GetWindowDrawList();
    const ImVec2 clipMin = drawList->GetClipRectMin();
    const ImVec2 clipMax = drawList->GetClipRectMax();
    const int firstVisibleRow = std::max(0, std::min(dimensions.rows,
        static_cast<int>(std::floor((clipMin.y - canvasPos.y) / cellSize))));
    const int lastVisibleRow = std::max(0, std::min(dimensions.rows,
        static_cast<int>(std::ceil((clipMax.y - canvasPos.y) / cellSize))));

    // Handle mouse input for selection - only when hovering over the main grid
    static bool isDragging = false;
    static PixelPosition dragStart;
    
    // Handle Ctrl+V for paste at mouse position
    if (isGridHovered && ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_V))
    {
        LOG_INFO("Ctrl+V detected - attempting to paste from system clipboard");
        
        ImVec2 mousePos = ImGui::GetMousePos();
        
        // Convert mouse position to grid coordinates, adjusting for the debug column
        float offsetX = showDebugColumn ? cellSize + 10.0f : 0.0f;
        int mouseRow = (int)((mousePos.y - canvasPos.y) / cellSize);
        int mouseCol = (int)((mousePos.x - canvasPos.x - offsetX) / cellSize);
        
        LOG_INFO("Mouse position: (" + std::to_string(mouseRow) + ", " + std::to_string(mouseCol) + ")");
        
        // Clamp to grid bounds and paste
        if (mouseRow >= 0 && mouseRow < dimensions.rows && 
            mouseCol >= 0 && mouseCol < dimensions.cols)
        {
            LOG_INFO("Pasting at valid position");
            pasteSelection(mouseRow, mouseCol);
        }
        else
        {
            LOG_WARNING("Mouse position out of bounds for paste");
        }
    }
    
    // Draw the pixel grid
    float gridXOffset = 0.0f;
    if (showDebugColumn && !debugColumn.empty())
    {
        const int numDebugRows = std::min({dimensions.rows, static_cast<int>(debugColumn.size()), 8});

        for (int row = firstVisibleRow; row < std::min(lastVisibleRow, numDebugRows); row++)
        {
            const LUTEntry& entry = debugColumn[row];
            ImVec4 color = clampToDisplayColor(entry);
            
            ImVec2 cellPos = ImVec2(canvasPos.x, canvasPos.y + row * cellSize);
            ImVec2 cellEnd = ImVec2(cellPos.x + cellSize, cellPos.y + cellSize);
            
            ImU32 cellColor = ImGui::ColorConvertFloat4ToU32(ImVec4(color.x, color.y, color.z, 1.0f));
            drawList->AddRectFilled(cellPos, cellEnd, cellColor);
            drawList->AddRect(cellPos, cellEnd, IM_COL32(128, 128, 128, 255));
        }
        
        gridXOffset = cellSize + 10.0f; // Offset the main grid by one column width plus a small margin
    }
    
    const int firstVisibleCol = std::max(0, std::min(dimensions.cols,
        static_cast<int>(std::floor((clipMin.x - canvasPos.x - gridXOffset) / cellSize))));
    const int lastVisibleCol = std::max(0, std::min(dimensions.cols,
        static_cast<int>(std::ceil((clipMax.x - canvasPos.x - gridXOffset) / cellSize))));

    if (cellSize < 1.0f)
    {
        const int sampleStride = std::max({
            1,
            static_cast<int>(std::ceil(1.0f / cellSize)),
            (dimensions.rows + 255) / 256,
            (dimensions.cols + 255) / 256
        });
        const int firstSampleRow = firstVisibleRow / sampleStride * sampleStride;
        const int firstSampleCol = firstVisibleCol / sampleStride * sampleStride;

        for (int row = firstSampleRow; row < lastVisibleRow; row += sampleStride)
        {
            for (int col = firstSampleCol; col < lastVisibleCol; col += sampleStride)
            {
                LUTEntry average;
                average.r = average.g = average.b = average.a = 0.0f;
                const int endRow = std::min(dimensions.rows, row + sampleStride);
                const int endCol = std::min(dimensions.cols, col + sampleStride);
                int sampleCount = 0;
                for (int sampleRow = row; sampleRow < endRow; ++sampleRow)
                {
                    for (int sampleCol = col; sampleCol < endCol; ++sampleCol)
                    {
                        const LUTEntry& sample = lut[sampleRow][sampleCol];
                        average.r += sample.r;
                        average.g += sample.g;
                        average.b += sample.b;
                        average.a += sample.a;
                        ++sampleCount;
                    }
                }

                const float inverseCount = 1.0f / sampleCount;
                average.r *= inverseCount;
                average.g *= inverseCount;
                average.b *= inverseCount;
                average.a *= inverseCount;
                ImVec4 color = clampToDisplayColor(average);
                if (!showAlpha)
                {
                    color.w = 1.0f;
                }

                const ImVec2 cellPos(
                    canvasPos.x + col * cellSize + gridXOffset,
                    canvasPos.y + row * cellSize);
                const ImVec2 cellEnd(
                    canvasPos.x + endCol * cellSize + gridXOffset,
                    canvasPos.y + endRow * cellSize);
                drawList->AddRectFilled(
                    cellPos, cellEnd, ImGui::ColorConvertFloat4ToU32(color));
            }
        }
    }
    else
    {
        for (int row = firstVisibleRow; row < lastVisibleRow; row++)
        {
            for (int col = firstVisibleCol; col < lastVisibleCol; col++)
            {
                const LUTEntry& entry = lut[row][col];
                ImVec4 color = clampToDisplayColor(entry);

                ImVec2 cellPos(
                    canvasPos.x + col * cellSize + gridXOffset,
                    canvasPos.y + row * cellSize);
                ImVec2 cellEnd(cellPos.x + cellSize, cellPos.y + cellSize);

                ImU32 cellColor = ImGui::ColorConvertFloat4ToU32(
                    ImVec4(color.x, color.y, color.z, 1.0f));
                drawList->AddRectFilled(cellPos, cellEnd, cellColor);

                if (showAlpha && color.w < 1.0f)
                {
                    int checkerSize = std::max(2, static_cast<int>(cellSize / 8));
                    for (int y = 0; y < cellSize; y += checkerSize)
                    {
                        for (int x = 0; x < cellSize; x += checkerSize)
                        {
                            bool isWhite = ((x / checkerSize) + (y / checkerSize)) % 2 == 0;
                            ImU32 checkerColor = isWhite
                                ? IM_COL32(255, 255, 255, 255)
                                : IM_COL32(200, 200, 200, 255);
                            ImVec2 checkerPos(cellPos.x + x, cellPos.y + y);
                            ImVec2 checkerEnd(
                                std::min(cellPos.x + x + checkerSize, cellEnd.x),
                                std::min(cellPos.y + y + checkerSize, cellEnd.y));
                            drawList->AddRectFilled(checkerPos, checkerEnd, checkerColor);
                        }
                    }

                    ImU32 alphaColor = ImGui::ColorConvertFloat4ToU32(color);
                    drawList->AddRectFilled(cellPos, cellEnd, alphaColor);
                }

                drawList->AddRect(cellPos, cellEnd, IM_COL32(128, 128, 128, 255));
            }
        }
    }
    
    // Handle mouse interaction only when hovering over the grid
    if (isGridHovered)
    {
        ImVec2 mousePos = ImGui::GetMousePos();
        
        // Convert mouse position to grid coordinates, adjusting for the debug column
        float offsetX = showDebugColumn ? cellSize + 10.0f : 0.0f;
        int mouseRow = (int)((mousePos.y - canvasPos.y) / cellSize);
        int mouseCol = (int)((mousePos.x - canvasPos.x - offsetX) / cellSize);
        
        // Ensure we're within grid bounds
        if (mouseRow >= 0 && mouseRow < dimensions.rows && 
            mouseCol >= 0 && mouseCol < dimensions.cols)
        {
            const LUTEntry& entry = lut[mouseRow][mouseCol];
            
            // Show tooltip with exact values
            ImGui::SetTooltip(
                "Row %d, Col %d\n"
                "R: %.3f\n"
                "G: %.3f\n"
                "B: %.3f\n"
                "A: %.3f",
                mouseRow + 1, mouseCol + 1,
                entry.r, entry.g, entry.b, entry.a
            );

            // Hotkey for pasting scratch pixel
            if (ImGui::IsMouseDown(ImGuiMouseButton_Right))
            {
                setPixelValue(mouseRow, mouseCol, scratchPixel, "Paste Scratch Pixel");
            }
            
            // Left mouse button - selection
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
            {
                if (!ImGui::GetIO().KeyCtrl)
                {
                    // Start new rectangular selection
                    selection.clear();
                    selection.start = PixelPosition(mouseRow, mouseCol);
                    selection.end = PixelPosition(mouseRow, mouseCol);
                    selection.isRectangular = true;
                    selection.hasSelection = true;
                    isDragging = true;
                    dragStart = PixelPosition(mouseRow, mouseCol);
                }
                else
                {
                    // Ctrl+click for individual pixel selection
                    if (!selection.hasSelection)
                    {
                        selection.clear();
                        selection.isRectangular = false;
                        selection.hasSelection = true;
                    }
                    
                    if (selection.isRectangular)
                    {
                        // Convert rectangular to individual pixel selection
                        auto pixels = selection.getAllPixels();
                        selection.pixels = pixels;
                        selection.isRectangular = false;
                    }
                    
                    // Toggle pixel in selection
                    PixelPosition clickedPixel(mouseRow, mouseCol);
                    auto it = std::find(selection.pixels.begin(), selection.pixels.end(), clickedPixel);
                    if (it != selection.pixels.end())
                    {
                        selection.pixels.erase(it);
                    }
                    else
                    {
                        selection.pixels.push_back(clickedPixel);
                    }
                    
                    if (selection.pixels.empty())
                    {
                        selection.hasSelection = false;
                    }
                }
            }
            
            
            // Middle mouse button - snap to pixel in LUT editor
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle))
            {
                LOG_INFO("Middle click detected - snapping to pixel (" + std::to_string(mouseRow) + ", " + std::to_string(mouseCol) + ")");
                snappedPixel = PixelPosition(mouseRow, mouseCol);
                hasSnappedPixel = true;
                
                // Show notification
                ImGui::OpenPopup("SnapNotification");
            }
        }
        
        // Handle drag selection
        if (isDragging && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
        {
            // Convert mouse position to grid coordinates, adjusting for the debug column
            float offsetX = showDebugColumn ? cellSize + 10.0f : 0.0f;
            int dragMouseRow = (int)((mousePos.y - canvasPos.y) / cellSize);
            int dragMouseCol = (int)((mousePos.x - canvasPos.x - offsetX) / cellSize);
            
            // Clamp to grid bounds
            dragMouseRow = std::max(0, std::min(dragMouseRow, dimensions.rows - 1));
            dragMouseCol = std::max(0, std::min(dragMouseCol, dimensions.cols - 1));
            
            // Update selection end
            selection.end = PixelPosition(dragMouseRow, dragMouseCol);
        }
    }
    
    // Stop dragging when mouse is released
    if (isDragging && ImGui::IsMouseReleased(ImGuiMouseButton_Left))
    {
        isDragging = false;
    }
    
    // Draw selection overlay
    drawSelectionOverlay(drawList, canvasPos, cellSize);
    
    ImGui::EndChild();
    ImGui::End();
}

// ------------------------------------------------------------
// Selection contains method
// ------------------------------------------------------------
bool LutEditor::Selection::contains(int row, int col) const
{
    if (!hasSelection) return false;
    
    if (isRectangular)
    {
        int minRow = std::min(start.row, end.row);
        int maxRow = std::max(start.row, end.row);
        int minCol = std::min(start.col, end.col);
        int maxCol = std::max(start.col, end.col);
        
        return row >= minRow && row <= maxRow && col >= minCol && col <= maxCol;
    }
    else
    {
        for (const auto& pixel : pixels)
        {
            if (pixel.row == row && pixel.col == col)
                return true;
        }
        return false;
    }
}

std::size_t LutEditor::Selection::getPixelCount() const
{
    if (!hasSelection)
    {
        return 0;
    }
    if (!isRectangular)
    {
        return pixels.size();
    }

    const int rowCount = std::abs(end.row - start.row) + 1;
    const int columnCount = std::abs(end.col - start.col) + 1;
    return static_cast<std::size_t>(rowCount) * static_cast<std::size_t>(columnCount);
}

// ------------------------------------------------------------
// Get all pixels in selection
// ------------------------------------------------------------
std::vector<LutEditor::PixelPosition> LutEditor::Selection::getAllPixels() const
{
    std::vector<PixelPosition> result;
    
    if (!hasSelection) return result;
    
    if (isRectangular)
    {
        int minRow = std::min(start.row, end.row);
        int maxRow = std::max(start.row, end.row);
        int minCol = std::min(start.col, end.col);
        int maxCol = std::max(start.col, end.col);
        
        for (int row = minRow; row <= maxRow; row++)
        {
            for (int col = minCol; col <= maxCol; col++)
            {
                result.emplace_back(row, col);
            }
        }
    }
    else
    {
        result = pixels;
    }
    
    return result;
}

// ------------------------------------------------------------
// Copy selection to clipboard
// ------------------------------------------------------------
void LutEditor::copySelection()
{
    if (!selection.hasSelection || !exrLoaded)
    {
        LOG_WARNING("No selection to copy or no data loaded");
        return;
    }
    
    auto selectedPixels = selection.getAllPixels();
    if (selectedPixels.empty())
    {
        LOG_WARNING("Selection is empty");
        return;
    }
    
    LOG_INFO("Copying " + std::to_string(selectedPixels.size()) + " pixels to system clipboard");
    
    // Copy directly to system clipboard
    bool success = copyToSystemClipboard();
    if (success)
    {
        LOG_INFO("Successfully copied selection to system clipboard for cross-instance support");
    }
    else
    {
        LOG_ERROR("Failed to copy selection to system clipboard");
    }
}

// ------------------------------------------------------------
// Paste selection from clipboard
// ------------------------------------------------------------
void LutEditor::pasteSelection(int targetRow, int targetCol)
{
    if (!exrLoaded)
    {
        LOG_WARNING("No data loaded for pasting");
        return;
    }
    
    LOG_INFO("Attempting to paste from system clipboard at position (" + 
             std::to_string(targetRow) + ", " + std::to_string(targetCol) + ")");
    
    // Paste directly from system clipboard with target position
    if (!OpenClipboard(nullptr))
    {
        LOG_WARNING("Failed to open system clipboard");
        return;
    }
    
    HANDLE hData = GetClipboardData(CF_TEXT);
    if (!hData)
    {
        CloseClipboard();
        LOG_WARNING("No text data in system clipboard");
        return;
    }
    
    char* pData = static_cast<char*>(GlobalLock(hData));
    if (!pData)
    {
        CloseClipboard();
        LOG_WARNING("Failed to lock clipboard data");
        return;
    }
    
    std::string clipboardText(pData);
    GlobalUnlock(hData);
    CloseClipboard();
    
    // Check if this is our custom clipboard format
    const std::string header = "PAYDEX_LUT_CLIPBOARD:";
    if (clipboardText.substr(0, header.length()) != header)
    {
        LOG_WARNING("Clipboard does not contain LUT data");
        return;
    }
    
    // Extract JSON data
    std::string jsonString = clipboardText.substr(header.length());
    
    try
    {
        nlohmann::json clipboardJson = nlohmann::json::parse(jsonString);
        
        int width = clipboardJson["width"];
        int height = clipboardJson["height"];
        int pastedCount = 0;
        
        // Collect all changes for undo recording
        std::vector<std::pair<PixelPosition, std::pair<LUTEntry, LUTEntry>>> changes;
        
        for (const auto& pixelJson : clipboardJson["pixels"])
        {
            int relativeRow = pixelJson["relativeRow"];
            int relativeCol = pixelJson["relativeCol"];
            int destRow = targetRow + relativeRow;
            int destCol = targetCol + relativeCol;
            
            // Check bounds
            if (destRow >= 0 && destRow < dimensions.rows && 
                destCol >= 0 && destCol < dimensions.cols)
            {
                // Record old value for undo
                LUTEntry oldValue = lut[destRow][destCol];
                
                // Create new value
                LUTEntry newValue;
                newValue.r = pixelJson["r"];
                newValue.g = pixelJson["g"];
                newValue.b = pixelJson["b"];
                newValue.a = pixelJson["a"];
                
                // Apply the change
                lut[destRow][destCol] = newValue;
                
                // Record the change for undo
                changes.emplace_back(
                    PixelPosition(destRow, destCol),
                    std::make_pair(oldValue, newValue)
                );
                
                pastedCount++;
            }
        }
        
        // Record all changes as a single undo action
        if (!changes.empty())
        {
            recordMultiPixelChange(changes, "Paste " + std::to_string(pastedCount) + " pixels");
        }
        
        LOG_INFO("Pasted " + std::to_string(pastedCount) + " pixels from system clipboard (" + 
                 std::to_string(width) + "x" + std::to_string(height) + ")");
    }
    catch (const std::exception& e)
    {
        LOG_WARNING("Failed to parse clipboard data: " + std::string(e.what()));
    }
}

// ------------------------------------------------------------
// Clear current selection
// ------------------------------------------------------------
void LutEditor::clearSelection()
{
    selection.clear();
}


// ------------------------------------------------------------
// Draw selection overlay on pixel grid
// ------------------------------------------------------------
void LutEditor::drawSelectionOverlay(ImDrawList* drawList, ImVec2 canvasPos, float cellSize)
{
    if (!selection.hasSelection) return;

    float gridXOffset = showDebugColumn ? cellSize + 10.0f : 0.0f;

    if (selection.isRectangular)
    {
        const int firstRow = std::min(selection.start.row, selection.end.row);
        const int lastRow = std::max(selection.start.row, selection.end.row);
        const int firstCol = std::min(selection.start.col, selection.end.col);
        const int lastCol = std::max(selection.start.col, selection.end.col);
        if (firstRow < 0 || lastRow >= dimensions.rows || firstCol < 0 || lastCol >= dimensions.cols)
            return;

        const ImVec2 selectionMin(
            canvasPos.x + firstCol * cellSize + gridXOffset,
            canvasPos.y + firstRow * cellSize);
        const ImVec2 selectionMax(
            canvasPos.x + (lastCol + 1) * cellSize + gridXOffset,
            canvasPos.y + (lastRow + 1) * cellSize);
        drawList->AddRectFilled(selectionMin, selectionMax, IM_COL32(255, 255, 0, 50));
        drawList->AddRect(selectionMin, selectionMax, IM_COL32(255, 255, 0, 255), 0.0f, 0, 3.0f);
        return;
    }

    const ImVec2 clipMin = drawList->GetClipRectMin();
    const ImVec2 clipMax = drawList->GetClipRectMax();
    for (const PixelPosition& pixel : selection.pixels)
    {
        if (pixel.row < 0 || pixel.row >= dimensions.rows ||
            pixel.col < 0 || pixel.col >= dimensions.cols)
        {
            continue;
        }

        const ImVec2 cellMin(
            canvasPos.x + pixel.col * cellSize + gridXOffset,
            canvasPos.y + pixel.row * cellSize);
        const ImVec2 cellMax(cellMin.x + cellSize, cellMin.y + cellSize);
        if (cellMax.x < clipMin.x || cellMin.x > clipMax.x ||
            cellMax.y < clipMin.y || cellMin.y > clipMax.y)
        {
            continue;
        }

        drawList->AddRectFilled(cellMin, cellMax, IM_COL32(255, 255, 0, 50));
        drawList->AddRect(cellMin, cellMax, IM_COL32(255, 255, 0, 255), 0.0f, 0, 3.0f);
    }
}

#ifdef _WIN32
// ------------------------------------------------------------
// Check if system clipboard has our data
// ------------------------------------------------------------
bool LutEditor::hasSystemClipboardData()
{
    if (!OpenClipboard(nullptr))
    {
        return false;
    }
    
    HANDLE hData = GetClipboardData(CF_TEXT);
    if (!hData)
    {
        CloseClipboard();
        return false;
    }
    
    char* pData = static_cast<char*>(GlobalLock(hData));
    if (!pData)
    {
        CloseClipboard();
        return false;
    }
    
    std::string clipboardText(pData);
    GlobalUnlock(hData);
    CloseClipboard();
    
    // Check if this is our custom clipboard format
    const std::string header = "PAYDEX_LUT_CLIPBOARD:";
    return clipboardText.substr(0, header.length()) == header;
}

// ------------------------------------------------------------
// Copy selection directly to system clipboard
// ------------------------------------------------------------
bool LutEditor::copyToSystemClipboard()
{
    if (!selection.hasSelection || !exrLoaded)
    {
        LOG_WARNING("No selection to copy or no data loaded");
        return false;
    }
    
    auto selectedPixels = selection.getAllPixels();
    if (selectedPixels.empty())
    {
        LOG_WARNING("Selection is empty");
        return false;
    }
    
    // Find bounding box of selection
    int minRow = selectedPixels[0].row;
    int maxRow = selectedPixels[0].row;
    int minCol = selectedPixels[0].col;
    int maxCol = selectedPixels[0].col;
    
    for (const auto& pixel : selectedPixels)
    {
        minRow = std::min(minRow, pixel.row);
        maxRow = std::max(maxRow, pixel.row);
        minCol = std::min(minCol, pixel.col);
        maxCol = std::max(maxCol, pixel.col);
    }
    
    int width = maxCol - minCol + 1;
    int height = maxRow - minRow + 1;
    
    // Serialize clipboard data to JSON
    nlohmann::json clipboardJson;
    clipboardJson["width"] = width;
    clipboardJson["height"] = height;
    clipboardJson["pixels"] = nlohmann::json::array();
    
    // Copy pixel data with relative positions
    for (const auto& pixel : selectedPixels)
    {
        if (pixel.row >= 0 && pixel.row < dimensions.rows && 
            pixel.col >= 0 && pixel.col < dimensions.cols)
        {
            nlohmann::json pixelJson;
            pixelJson["relativeRow"] = pixel.row - minRow;
            pixelJson["relativeCol"] = pixel.col - minCol;
            pixelJson["r"] = lut[pixel.row][pixel.col].r;
            pixelJson["g"] = lut[pixel.row][pixel.col].g;
            pixelJson["b"] = lut[pixel.row][pixel.col].b;
            pixelJson["a"] = lut[pixel.row][pixel.col].a;
            clipboardJson["pixels"].push_back(pixelJson);
        }
    }
    
    std::string jsonString = clipboardJson.dump();
    
    // Add a custom header to identify our clipboard format
    std::string clipboardData = "PAYDEX_LUT_CLIPBOARD:" + jsonString;
    
    // Copy to Windows clipboard
    if (OpenClipboard(nullptr))
    {
        EmptyClipboard();
        
        HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, clipboardData.size() + 1);
        if (hMem)
        {
            char* pMem = static_cast<char*>(GlobalLock(hMem));
            if (pMem)
            {
                strcpy(pMem, clipboardData.c_str());
                GlobalUnlock(hMem);
                SetClipboardData(CF_TEXT, hMem);
            }
        }
        
        CloseClipboard();
        LOG_INFO("Copied " + std::to_string(selectedPixels.size()) + " pixels to system clipboard (" + 
                 std::to_string(width) + "x" + std::to_string(height) + ")");
        return true;
    }
    else
    {
        LOG_WARNING("Failed to open system clipboard");
        return false;
    }
}

#else
// Non-Windows platforms - placeholder implementations
bool LutEditor::hasSystemClipboardData() { return false; }
bool LutEditor::copyToSystemClipboard() { return false; }
bool LutEditor::pasteFromSystemClipboard() { return false; }
#endif

// ------------------------------------------------------------
// Load mapping for specific type
// ------------------------------------------------------------
void LutEditor::loadMappingForType(MappingType type)
{
    switch (type)
    {
        case MappingType::Material:
            loadMappings(IDR_MAPPINGS_8X23);
            break;
        case MappingType::Cape:
            loadMappings(IDR_MAPPINGS_5X16);
            break;
        case MappingType::Pattern:
            loadMappings(IDR_MAPPINGS_1X3);
            break;
        case MappingType::Unknown:
            generateUnknownMapping();
            break;
    }
}

// ------------------------------------------------------------
// Generate unknown mapping (generic -25 to 25 sliders)
// ------------------------------------------------------------
void LutEditor::generateUnknownMapping()
{
    columnMappings.clear();
    
    // Generate mappings for all columns in the current LUT
    for (int col = 1; col <= dimensions.cols; col++)
    {
        ColumnMapping colMapping;
        colMapping.name = "Column " + std::to_string(col);
        colMapping.description = "Generic column with -25 to 25 range";
        
        // Create generic channel mappings for R, G, B, A
        const char* channels[4] = {"R", "G", "B", "A"};
        for (int c = 0; c < 4; c++)
        {
            ChannelMapping chMapping;
            chMapping.type = "slider";
            chMapping.min = -25.0f;
            chMapping.max = 25.0f;
            chMapping.description = std::string(channels[c]) + " channel (-25 to 25)";
            
            colMapping.channels[channels[c]] = chMapping;
        }
        
        columnMappings[col] = colMapping;
    }
    
    mappingsLoaded = true;
    LOG_INFO("Generated unknown mapping for " + std::to_string(dimensions.cols) + " columns");
}

// ------------------------------------------------------------
// Undo/Redo System Implementation
// ------------------------------------------------------------

// Push an undo action to the stack
void LutEditor::pushUndoAction(std::shared_ptr<UndoRedoAction> action)
{
    LOG_INFO("DEBUG: pushUndoAction called - desc=" + action->description + 
             ", type=" + std::to_string(static_cast<int>(action->actionType)) + 
             ", pixelChanges=" + std::to_string(action->pixelChanges.size()));
    
    // Clear redo stack when a new action is performed
    redoStack.clear();
    
    // Add to undo stack
    undoStack.push_back(action);
    currentAssetHasEdits = true;
    
    // Limit undo history to prevent memory issues
    while (undoStack.size() > MAX_UNDO_HISTORY)
    {
        undoStack.pop_front();
    }
    
    LOG_INFO("DEBUG: Undo action successfully added to stack - total actions=" + std::to_string(undoStack.size()));
    LOG_INFO("Undo action recorded: " + action->description);
}

// Perform undo operation
void LutEditor::undo()
{
    if (undoStack.empty())
    {
        LOG_WARNING("No actions to undo");
        return;
    }
    
    auto action = undoStack.back();
    undoStack.pop_back();
    
    LOG_INFO("Undoing: " + action->description);
    
    switch (action->actionType)
    {
        case UndoRedoAction::Type::PixelChange:
        case UndoRedoAction::Type::MultiPixelChange:
        {
            // Restore old pixel values
            for (const auto& pixelData : action->pixelChanges)
            {
                if (pixelData.row >= 0 && pixelData.row < dimensions.rows &&
                    pixelData.col >= 0 && pixelData.col < dimensions.cols)
                {
                    lut[pixelData.row][pixelData.col] = pixelData.oldValue;
                }
            }
            break;
        }
        case UndoRedoAction::Type::GridResize:
        {
            // Restore old grid dimensions and data
            dimensions = action->oldDimensions;
            lut = action->oldGrid;
            break;
        }
        case UndoRedoAction::Type::GridFlip:
        {
            flipTexture(action->flipHorizontal);
            break;
        }
    }
    
    // Move action to redo stack
    redoStack.push_back(action);
    
    // Limit redo history
    while (redoStack.size() > MAX_UNDO_HISTORY)
    {
        redoStack.pop_front();
    }
}

// Perform redo operation
void LutEditor::redo()
{
    if (redoStack.empty())
    {
        LOG_WARNING("No actions to redo");
        return;
    }
    
    auto action = redoStack.back();
    redoStack.pop_back();
    
    LOG_INFO("Redoing: " + action->description);
    
    switch (action->actionType)
    {
        case UndoRedoAction::Type::PixelChange:
        case UndoRedoAction::Type::MultiPixelChange:
        {
            // Apply new pixel values
            for (const auto& pixelData : action->pixelChanges)
            {
                if (pixelData.row >= 0 && pixelData.row < dimensions.rows &&
                    pixelData.col >= 0 && pixelData.col < dimensions.cols)
                {
                    lut[pixelData.row][pixelData.col] = pixelData.newValue;
                }
            }
            break;
        }
        case UndoRedoAction::Type::GridResize:
        {
            dimensions = action->newDimensions;
            lut.assign(
                static_cast<size_t>(dimensions.rows),
                std::vector<LUTEntry>(static_cast<size_t>(dimensions.cols)));
            break;
        }
        case UndoRedoAction::Type::GridFlip:
        {
            flipTexture(action->flipHorizontal);
            break;
        }
    }
    
    // Move action back to undo stack
    undoStack.push_back(action);
}

// Clear all undo/redo history
void LutEditor::clearUndoHistory()
{
    undoStack.clear();
    redoStack.clear();
    LOG_INFO("Undo/Redo history cleared");
}

// Record a single pixel change
void LutEditor::recordPixelChange(int row, int col, const LUTEntry& oldValue, const LUTEntry& newValue, const std::string& description)
{
    LOG_INFO("DEBUG: recordPixelChange called - row=" + std::to_string(row) + 
             ", col=" + std::to_string(col) + ", desc=" + description);
    LOG_INFO("DEBUG: oldValue - r=" + std::to_string(oldValue.r) + ", g=" + std::to_string(oldValue.g) + 
             ", b=" + std::to_string(oldValue.b) + ", a=" + std::to_string(oldValue.a));
    LOG_INFO("DEBUG: newValue - r=" + std::to_string(newValue.r) + ", g=" + std::to_string(newValue.g) + 
             ", b=" + std::to_string(newValue.b) + ", a=" + std::to_string(newValue.a));
    
    auto action = std::make_shared<UndoRedoAction>(UndoRedoAction::Type::PixelChange, description);
    
    UndoRedoAction::PixelData pixelData;
    pixelData.row = row;
    pixelData.col = col;
    pixelData.oldValue = oldValue;
    pixelData.newValue = newValue;
    
    action->pixelChanges.push_back(pixelData);
    
    LOG_INFO("DEBUG: Created undo action with 1 pixel change - calling pushUndoAction");
    pushUndoAction(action);
    LOG_INFO("DEBUG: recordPixelChange completed");
}

// Record multiple pixel changes (e.g., from paste operation)
void LutEditor::recordMultiPixelChange(const std::vector<std::pair<PixelPosition, std::pair<LUTEntry, LUTEntry>>>& changes, const std::string& description)
{
    if (changes.empty()) return;
    
    auto action = std::make_shared<UndoRedoAction>(UndoRedoAction::Type::MultiPixelChange, description);
    
    for (const auto& change : changes)
    {
        UndoRedoAction::PixelData pixelData;
        pixelData.row = change.first.row;
        pixelData.col = change.first.col;
        pixelData.oldValue = change.second.first;   // old value
        pixelData.newValue = change.second.second;  // new value
        
        action->pixelChanges.push_back(pixelData);
    }
    
    pushUndoAction(action);
}

// Record grid resize operation
void LutEditor::recordGridResize(const LUTDimensions& oldDims, const LUTGrid& oldGrid, const std::string& description)
{
    auto action = std::make_shared<UndoRedoAction>(UndoRedoAction::Type::GridResize, description);
    
    action->oldDimensions = oldDims;
    action->newDimensions = dimensions;  // Current dimensions
    action->oldGrid = oldGrid;
    
    pushUndoAction(action);
}

// Set pixel value with undo recording
void LutEditor::setPixelValue(int row, int col, const LUTEntry& newValue, const std::string& description)
{
    LOG_INFO("DEBUG: setPixelValue called - row=" + std::to_string(row) + 
             ", col=" + std::to_string(col) + ", desc=" + description);
    
    if (row < 0 || row >= dimensions.rows || col < 0 || col >= dimensions.cols)
    {
        LOG_WARNING("Attempted to set pixel value out of bounds: (" + std::to_string(row) + ", " + std::to_string(col) + ")");
        return;
    }
    
    LUTEntry oldValue = lut[row][col];
    
    LOG_INFO("DEBUG: oldValue - r=" + std::to_string(oldValue.r) + ", g=" + std::to_string(oldValue.g) + 
             ", b=" + std::to_string(oldValue.b) + ", a=" + std::to_string(oldValue.a));
    LOG_INFO("DEBUG: newValue - r=" + std::to_string(newValue.r) + ", g=" + std::to_string(newValue.g) + 
             ", b=" + std::to_string(newValue.b) + ", a=" + std::to_string(newValue.a));
    
    // Only record if the value actually changed
    if (oldValue.r != newValue.r || oldValue.g != newValue.g || 
        oldValue.b != newValue.b || oldValue.a != newValue.a)
    {
        LOG_INFO("DEBUG: Pixel value changed - recording undo");
        recordPixelChange(row, col, oldValue, newValue, description);
        lut[row][col] = newValue;
        LOG_INFO("DEBUG: Pixel value updated and undo recorded");
    }
    else
    {
        LOG_INFO("DEBUG: Pixel value unchanged - no undo recorded");
    }
}

// Set individual channel value with undo recording
void LutEditor::setPixelChannel(int row, int col, int channel, float newValue, const std::string& description)
{
    LOG_INFO("DEBUG: setPixelChannel called - row=" + std::to_string(row) + 
             ", col=" + std::to_string(col) + ", channel=" + std::to_string(channel) + 
             ", newValue=" + std::to_string(newValue) + ", desc=" + description);
    
    if (row < 0 || row >= dimensions.rows || col < 0 || col >= dimensions.cols)
    {
        LOG_WARNING("Attempted to set pixel channel out of bounds: (" + std::to_string(row) + ", " + std::to_string(col) + ")");
        return;
    }
    
    if (channel < 0 || channel > 3)
    {
        LOG_WARNING("Invalid channel index: " + std::to_string(channel));
        return;
    }
    
    LUTEntry oldValue = lut[row][col];
    LUTEntry newEntry = oldValue;
    
    LOG_INFO("DEBUG: oldValue - r=" + std::to_string(oldValue.r) + ", g=" + std::to_string(oldValue.g) + 
             ", b=" + std::to_string(oldValue.b) + ", a=" + std::to_string(oldValue.a));
    
    // Set the specific channel
    switch (channel)
    {
        case 0: newEntry.r = newValue; break;
        case 1: newEntry.g = newValue; break;
        case 2: newEntry.b = newValue; break;
        case 3: newEntry.a = newValue; break;
    }
    
    // Only record if the value actually changed
    float* oldChannelValue = nullptr;
    switch (channel)
    {
        case 0: oldChannelValue = &oldValue.r; break;
        case 1: oldChannelValue = &oldValue.g; break;
        case 2: oldChannelValue = &oldValue.b; break;
        case 3: oldChannelValue = &oldValue.a; break;
    }
    
    if (oldChannelValue && *oldChannelValue != newValue)
    {
        LOG_INFO("DEBUG: Value changed from " + std::to_string(*oldChannelValue) + " to " + std::to_string(newValue) + " - recording undo");
        recordPixelChange(row, col, oldValue, newEntry, description);
        lut[row][col] = newEntry;
        LOG_INFO("DEBUG: Pixel value updated and undo recorded");
    }
    else
    {
        LOG_INFO("DEBUG: Value unchanged - no undo recorded");
    }
}

// Show undo/redo controls in UI
void LutEditor::showUndoRedoControls()
{
    ImGui::Text("Undo/Redo:");
    
    // Undo button
    if (ImGui::Button("Undo") || (ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_Z) && !ImGui::GetIO().KeyShift))
    {
        undo();
    }
    
    if (!canUndo())
    {
        ImGui::SameLine();
        ImGui::TextDisabled("(No actions to undo)");
    }
    else
    {
        ImGui::SameLine();
        ImGui::Text("(%zu actions)", undoStack.size());
        
        // Show tooltip with last action
        if (ImGui::IsItemHovered() && !undoStack.empty())
        {
            ImGui::SetTooltip("Last action: %s", undoStack.back()->description.c_str());
        }
    }
    
    ImGui::SameLine();
    
    // Redo button
    if (ImGui::Button("Redo") || (ImGui::GetIO().KeyCtrl && ImGui::GetIO().KeyShift && ImGui::IsKeyPressed(ImGuiKey_Z)))
    {
        redo();
    }
    
    if (!canRedo())
    {
        ImGui::SameLine();
        ImGui::TextDisabled("(No actions to redo)");
    }
    else
    {
        ImGui::SameLine();
        ImGui::Text("(%zu actions)", redoStack.size());
        
        // Show tooltip with next action
        if (ImGui::IsItemHovered() && !redoStack.empty())
        {
            ImGui::SetTooltip("Next action: %s", redoStack.back()->description.c_str());
        }
    }
    
    ImGui::SameLine();
    
    // Clear history button
    if (ImGui::Button("Clear History"))
    {
        clearUndoHistory();
    }
    
    ImGui::Separator();
}

std::string LutEditor::getExecutableDir()
{
    char buffer[MAX_PATH];
    GetModuleFileNameA(nullptr, buffer, MAX_PATH);
    return std::filesystem::path(buffer).parent_path().string();
}

// ------------------------------------------------------------
// Bulk conversion methods
// ------------------------------------------------------------

bool LutEditor::bulkConvertToEXR(const std::string& folderPath)
{
    if (folderPath.empty())
    {
        LOG_ERROR("No folder selected for bulk conversion");
        return false;
    }

    try
    {
        namespace fs = std::filesystem;
        
        // Check if folder exists
        if (!fs::exists(folderPath) || !fs::is_directory(folderPath))
        {
            LOG_ERROR("Folder does not exist or is not a directory: " + folderPath);
            return false;
        }

        int convertedCount = 0;
        int errorCount = 0;

        // Iterate through all files in the folder
        for (const auto& entry : fs::directory_iterator(folderPath))
        {
            if (entry.is_regular_file())
            {
                std::string filePath = entry.path().string();
                std::string extension = entry.path().extension().string();
                
                // Convert to lowercase for comparison
                std::transform(extension.begin(), extension.end(), extension.begin(), ::tolower);
                
                // Only process DDS files
                if (extension == ".dds")
                {
                    LOG_INFO("Processing DDS file: " + filePath);
                    
                    // Load the DDS file
                    LUTGrid tempLut;
                    LUTDimensions tempDims;
                    
                    if (DdsReader::load(filePath, tempLut, tempDims))
                    {
                        // Create output path with .exr extension
                        fs::path outputPath = entry.path();
                        outputPath.replace_extension(".exr");
                        
                        // Save as EXR
                        if (ExrWriter::save(outputPath.string(), tempLut, tempDims))
                        {
                            LOG_INFO("Successfully converted to EXR: " + outputPath.string());
                            convertedCount++;
                        }
                        else
                        {
                            LOG_ERROR("Failed to save EXR: " + outputPath.string());
                            errorCount++;
                        }
                    }
                    else
                    {
                        LOG_ERROR("Failed to load DDS: " + filePath);
                        errorCount++;
                    }
                }
            }
        }

        LOG_INFO("Bulk conversion completed: " + std::to_string(convertedCount) + 
                 " files converted, " + std::to_string(errorCount) + " errors");
        return convertedCount > 0;
    }
    catch (const std::exception& e)
    {
    LOG_ERROR("Bulk conversion failed: " + std::string(e.what()));
    return false;
  }
}

// ------------------------------------------------------------
// Row Preset System Implementation
// ------------------------------------------------------------

// Save a row as a preset
void LutEditor::saveRowAsPreset(int row)
{
    if (row < 0 || row >= dimensions.rows)
    {
        LOG_WARNING("Invalid row number for saving preset: " + std::to_string(row));
        return;
    }

    std::string presetNameStr(newPresetName.data());
    if (presetNameStr.empty())
    {
        LOG_WARNING("Cannot save preset with empty name");
        return;
    }

    // Check if preset name already exists
    if (rowPresets.find(presetNameStr) != rowPresets.end())
    {
        LOG_WARNING("Preset name already exists: " + presetNameStr);
        return;
    }

    if (!exrLoaded) {
        LOG_WARNING("No LUT loaded for preset save: " + presetNameStr);
        return;
    }

    // Copy the row data
    std::vector<LUTEntry> rowData;
    for (int col = 0; col < dimensions.cols; col++)
    {
        rowData.push_back(lut[row][col]);
    }

    // Create and save the preset
    RowPreset preset(presetNameStr, rowData);
    rowPresets[presetNameStr] = preset;

    LOG_INFO("Saved row " + std::to_string(row + 1) + " as preset: " + presetNameStr);
    
    // Save presets to file
    savePresets();
    
    // Clear the preset name for next use
    newPresetName.fill('\0');
}

// Apply a preset to a target row
void LutEditor::applyPresetToRow(int targetRow, const std::string& presetName)
{
    if (targetRow < 0 || targetRow >= dimensions.rows)
    {
        LOG_WARNING("Invalid target row number: " + std::to_string(targetRow));
        return;
    }

    if (rowPresets.find(presetName) == rowPresets.end())
    {
        LOG_WARNING("Preset not found: " + presetName);
        return;
    }

    const RowPreset& preset = rowPresets[presetName];
    
    // Collect changes for undo recording
    std::vector<std::pair<PixelPosition, std::pair<LUTEntry, LUTEntry>>> changes;
    
    for (int col = 0; col < dimensions.cols && col < preset.rowData.size(); col++)
    {
        LUTEntry oldValue = lut[targetRow][col];
        LUTEntry newValue = preset.rowData[col];
        
        if (oldValue.r != newValue.r || oldValue.g != newValue.g || 
            oldValue.b != newValue.b || oldValue.a != newValue.a)
        {
            changes.emplace_back(
                PixelPosition(targetRow, col),
                std::make_pair(oldValue, newValue)
            );
            lut[targetRow][col] = newValue;
        }
    }

    // Record the change as a single undo action
    if (!changes.empty())
    {
        recordMultiPixelChange(changes, "Apply preset '" + presetName + "' to row " + std::to_string(targetRow + 1));
    }

    LOG_INFO("Applied preset '" + presetName + "' to row " + std::to_string(targetRow + 1));
}

// Load presets from file
void LutEditor::loadPresets()
{
    std::string presetsPath = WindowConfig::getRowPresetsConfigFilePath();
    std::ifstream file(presetsPath);
    
    if (!file.is_open())
    {
        LOG_INFO("No presets file found at: " + presetsPath);
        return;
    }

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
                for (const auto& entryJson : presetData["rowData"])
                {
                    LUTEntry entry;
                    entry.r = entryJson.value("r", 0.0f);
                    entry.g = entryJson.value("g", 0.0f);
                    entry.b = entryJson.value("b", 0.0f);
                    entry.a = entryJson.value("a", 0.0f);
                    preset.rowData.push_back(entry);
                }
            }
            
            rowPresets[presetName] = preset;
        }
        
        LOG_INFO("Loaded " + std::to_string(rowPresets.size()) + " row presets");
    }
    catch (const std::exception& e)
    {
        LOG_ERROR("Failed to load presets: " + std::string(e.what()));
        rowPresets.clear();
    }
}

// Save presets to file
void LutEditor::savePresets()
{
    std::string presetsPath = WindowConfig::getRowPresetsConfigFilePath();
    std::ofstream file(presetsPath);
    
    if (!file.is_open())
    {
        LOG_ERROR("Failed to open presets file for writing: " + presetsPath);
        return;
    }

    try
    {
        nlohmann::json j;
        
        for (const auto& [presetName, preset] : rowPresets)
        {
            nlohmann::json presetJson;
            presetJson["timestamp"] = preset.timestamp;
            
            nlohmann::json rowDataJson = nlohmann::json::array();
            for (const auto& entry : preset.rowData)
            {
                nlohmann::json entryJson;
                entryJson["r"] = entry.r;
                entryJson["g"] = entry.g;
                entryJson["b"] = entry.b;
                entryJson["a"] = entry.a;
                rowDataJson.push_back(entryJson);
            }
            presetJson["rowData"] = rowDataJson;
            
            j[presetName] = presetJson;
        }
        
        file << j.dump(2);
        LOG_INFO("Saved " + std::to_string(rowPresets.size()) + " row presets to: " + presetsPath);
    }
    catch (const std::exception& e)
    {
        LOG_ERROR("Failed to save presets: " + std::string(e.what()));
    }
}

// Delete a preset
void LutEditor::deletePreset(const std::string& presetName)
{
    if (rowPresets.find(presetName) != rowPresets.end())
    {
        rowPresets.erase(presetName);
        savePresets();
        LOG_INFO("Deleted preset: " + presetName);
    }
    else
    {
        LOG_WARNING("Cannot delete preset - not found: " + presetName);
    }
}

// Show presets window UI
void LutEditor::showPresetsWindowUI()
{
    if (!showPresetsWindow)
        return;

    ImGui::Begin("Row Presets", &showPresetsWindow);

    ImGui::Text("Row Preset Management");
    ImGui::Separator();

    // Save current row as preset
    ImGui::Text("Save Current Row as Preset:");
    static int saveRowNum = 1;
    ImGui::SetNextItemWidth(100);
    ImGui::InputInt("Row##SaveRow", &saveRowNum, 1, 1);
    saveRowNum = std::max(1, std::min(saveRowNum, dimensions.rows));

    ImGui::InputText("Preset Name##NewPreset", newPresetName.data(), newPresetName.size());

    if (ImGui::Button("Save Preset") && strlen(newPresetName.data()) > 0)
    {
        saveRowAsPreset(saveRowNum - 1); // Convert to 0-based index
    }

    ImGui::Separator();

    // Apply preset to row
    ImGui::Text("Apply Preset to Row:");
    static int applyRowNum = 1;
    ImGui::SetNextItemWidth(100);
    ImGui::InputInt("Row##ApplyRow", &applyRowNum, 1, 1);
    applyRowNum = std::max(1, std::min(applyRowNum, dimensions.rows));

    // Get preset names and sort them alphabetically for display
    std::vector<std::string> sortedPresetNames;
    for (const auto& pair : rowPresets)
    {
        sortedPresetNames.push_back(pair.first);
    }
    std::sort(sortedPresetNames.begin(), sortedPresetNames.end());

    if (ImGui::BeginCombo("Select Preset##PresetCombo", selectedPreset.empty() ? "Select a preset..." : selectedPreset.c_str()))
    {
        for (const auto& presetName : sortedPresetNames)
        {
            bool isSelected = (selectedPreset == presetName);
            if (ImGui::Selectable(presetName.c_str(), isSelected))
            {
                selectedPreset = presetName;
            }
            if (isSelected)
                ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }

    if (ImGui::Button("Apply Preset") && !selectedPreset.empty())
    {
        applyPresetToRow(applyRowNum - 1, selectedPreset); // Convert to 0-based index
    }

    ImGui::Separator();

    // List of existing presets
    ImGui::Text("Existing Presets (%zu):", rowPresets.size());

    if (rowPresets.empty())
    {
        ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "No presets saved yet");
    }
    else
    {
        for (const auto& presetName : sortedPresetNames)
        {
            ImGui::PushID(presetName.c_str());
            const auto& preset = rowPresets.at(presetName); // Use the sorted name to get the data

            ImGui::Text("%s", presetName.c_str());
            if (!preset.timestamp.empty())
            {
                ImGui::SameLine();
                ImGui::TextColored(ImVec4(0.7f, 0.7f, 0.7f, 1.0f), "(%s)", preset.timestamp.c_str());
            }

            ImGui::SameLine();
            if (ImGui::SmallButton("Delete"))
            {
                deletePreset(presetName);
            }

            ImGui::PopID();
        }
    }

    ImGui::End();
}

bool LutEditor::bulkConvertToDDS(const std::string& folderPath)
{
    if (folderPath.empty())
    {
        LOG_ERROR("No folder selected for bulk conversion");
        return false;
    }

    try
    {
        namespace fs = std::filesystem;
        
        // Check if folder exists
        if (!fs::exists(folderPath) || !fs::is_directory(folderPath))
        {
            LOG_ERROR("Folder does not exist or is not a directory: " + folderPath);
            return false;
        }

        int convertedCount = 0;
        int errorCount = 0;

        // Iterate through all files in the folder
        for (const auto& entry : fs::directory_iterator(folderPath))
        {
            if (entry.is_regular_file())
            {
                std::string filePath = entry.path().string();
                std::string extension = entry.path().extension().string();
                
                // Convert to lowercase for comparison
                std::transform(extension.begin(), extension.end(), extension.begin(), ::tolower);
                
                // Only process EXR files
                if (extension == ".exr")
                {
                    LOG_INFO("Processing EXR file: " + filePath);
                    
                    // Load the EXR file
                    LUTGrid tempLut;
                    LUTDimensions tempDims;
                    
                    if (ExrLoader::load(filePath, tempLut, tempDims))
                    {
                        // Create output path with .dds extension
                        fs::path outputPath = entry.path();
                        outputPath.replace_extension(".dds");
                        
                        // Save as DDS
                        if (DdsWriter::save(outputPath.string(), tempLut, tempDims))
                        {
                            LOG_INFO("Successfully converted to DDS: " + outputPath.string());
                            convertedCount++;
                        }
                        else
                        {
                            LOG_ERROR("Failed to save DDS: " + outputPath.string());
                            errorCount++;
                        }
                    }
                    else
                    {
                        LOG_ERROR("Failed to load EXR: " + filePath);
                        errorCount++;
                    }
                }
            }
        }

        LOG_INFO("Bulk conversion completed: " + std::to_string(convertedCount) + 
                 " files converted, " + std::to_string(errorCount) + " errors");
        return convertedCount > 0;
    }
    catch (const std::exception& e)
    {
        LOG_ERROR("Bulk conversion failed: " + std::string(e.what()));
        return false;
    }
}

// ------------------------------------------------------------
// Temporary debug LUT functionality
// ------------------------------------------------------------
bool LutEditor::replaceFileWithDebugLut()
{
    if (currentExrPath.empty())
    {
        LOG_WARNING("No file is currently loaded. Cannot replace the file on the filesystem.");
        return false;
    }

    // Load the debug EXR from the embedded resource
    std::vector<char> exrData = loadResource(IDR_DEBUGSHINE_EXR);
    if (exrData.empty())
    {
        LOG_ERROR("Failed to load debugshine.exr from resources.");
        return false;
    }

    // Load the full debug LUT from the memory buffer
    LUTGrid debugLut;
    LUTDimensions debugDims;
    if (!ExrLoader::loadFromMemory(exrData, debugLut, debugDims))
    {
        LOG_ERROR("Failed to parse debug LUT from memory resource.");
        return false;
    }

    // Create a new temporary LUT grid with the dimensions of the current LUT
    LUTGrid tempLut;
    tempLut.resize(dimensions.rows);
    for (int row = 0; row < dimensions.rows; row++)
    {
        tempLut[row].resize(dimensions.cols, LUTEntry{0.0f, 0.0f, 0.0f, 0.0f});
    }

    // Copy and truncate the debug data to the temporary LUT
    for (int row = 0; row < dimensions.rows; row++)
    {
        for (int col = 0; col < dimensions.cols; col++)
        {
            if (row < debugDims.rows && col < debugDims.cols)
            {
                tempLut[row][col] = debugLut[row][col];
            }
        }
    }
    
    // Determine the save format from the current file's extension
    size_t lastDot = currentExrPath.find_last_of('.');
    if (lastDot == std::string::npos)
    {
        LOG_ERROR("Original file has no extension, cannot determine save format");
        return false;
    }
    
    std::string extension = currentExrPath.substr(lastDot + 1);
    std::transform(extension.begin(), extension.end(), extension.begin(), ::tolower);
    
    bool success = false;
    if (extension == "exr")
    {
        success = ExrWriter::save(currentExrPath, tempLut, dimensions);
    }
    else if (extension == "dds")
    {
        success = DdsWriter::save(currentExrPath, tempLut, dimensions);
    }
    else
    {
        LOG_ERROR("Unsupported file extension for saving debug LUT: " + extension);
        return false;
    }

    if (success)
    {
        LOG_INFO("Successfully replaced file with debug LUT: " + currentExrPath);
    }
    else
    {
        LOG_ERROR("Failed to replace file with debug LUT: " + currentExrPath);
    }
    return success;
}

std::string LutEditor::getCurrentFileName() const
{
    if (currentExrPath.empty())
    {
        return "";
    }
    size_t lastSlash = currentExrPath.find_last_of("/\\");
    if (lastSlash != std::string::npos)
    {
        return currentExrPath.substr(lastSlash + 1);
    }
    return currentExrPath;
}

float LutEditor::getFontSize() const
{
    return fontSize;
}

std::vector<char> LutEditor::loadResource(int resourceId) 
{
    HRSRC hRes = FindResource(NULL, MAKEINTRESOURCE(resourceId), RT_RCDATA);
    if (hRes == NULL) {
        LOG_ERROR("Could not find resource with ID: " + std::to_string(resourceId));
        return {};
    }
    HGLOBAL hResLoad = LoadResource(NULL, hRes);
    if (hResLoad == NULL) {
        LOG_ERROR("Could not load resource with ID: " + std::to_string(resourceId));
        return {};
    }
    
    void* pResData = LockResource(hResLoad);
    DWORD dwSize = SizeofResource(NULL, hRes);

    const char* pData = static_cast<const char*>(pResData);
    return std::vector<char>(pData, pData + dwSize);
}