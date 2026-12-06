#pragma once

#include "LutTypes.h"
#include "UpdateChecker.h"
#include <string>
#include <vector>
#include <cstddef>
#include <cstdint>
#include <map>
#include <array>
#include <deque>
#include <memory>
#include <ctime>
#include <unordered_map>
#include <ctime>
#include <optional>
#include <vector>
#include <algorithm>

// Forward declaration for ImGui types
struct ImVec4;
struct ImVec2;
struct ImDrawList;

struct ChannelMapping
{
    std::string type;  // "slider", "dropdown", "disabled"
    float min = 0.0f;
    float max = 1.0f;
    std::map<std::string, std::string> options;  // for dropdown
    std::string description;
};

struct ColumnMapping
{
    std::string name;
    std::string description;
    std::map<std::string, ChannelMapping> channels;  // R, G, B, A
};

class LutEditor
{
public:
    LutEditor();
    ~LutEditor();

    bool loadEXR(const std::string& path);
    bool loadDDS(const std::string& path);
    bool loadImage(const std::string& path);
    bool createNewLUT(int rows, int cols);
    bool saveDDS(const std::string& path);
    bool saveEXR(const std::string& path);
    bool savePNG(const std::string& path);
    bool saveTGA(const std::string& path);
    void draw();
    
    // Quick save functionality (CTRL+S)
    bool quickSave();
    
    // Drag and drop support
    bool handleDroppedFile(const std::string& filePath);

    // Bulk conversion functionality
    bool bulkConvertToEXR(const std::string& folderPath);
    bool bulkConvertToDDS(const std::string& folderPath);

    // New function to replace the current file with a debug LUT
    bool replaceFileWithDebugLut();

    // Helper to get exe location
    std::string getExecutableDir();

    // Get file name for window name
    std::string getCurrentFileName() const;

    float getFontSize() const;

    bool showPixelGridWindow = true;  // Show pixel grid by default
    bool showOptionsWindowFlag = true;    // Show options window by default
    bool showScratchPixelWindow = false; // Scratch pixel window
    bool showPresetsWindow = true;
    bool showModBrowserWindow = false;

private:
    LUTGrid lut;
    LUTDimensions dimensions;

    // Mapping data
    std::map<int, ColumnMapping> columnMappings;
    std::vector<LUTEntry> debugColumn;
    
    // Selection and clipboard system
    struct PixelPosition
    {
        int row, col;
        PixelPosition(int r = -1, int c = -1) : row(r), col(c) {}
        bool isValid() const { return row >= 0 && col >= 0; }
        bool operator==(const PixelPosition& other) const { return row == other.row && col == other.col; }
    };

    struct Selection
    {
        PixelPosition start, end;  // For rectangular selection
        std::vector<PixelPosition> pixels;  // For arbitrary selection
        bool isRectangular = true;
        bool hasSelection = false;
        
        void clear() { 
            start = PixelPosition(); 
            end = PixelPosition(); 
            pixels.clear(); 
            hasSelection = false; 
            isRectangular = true;
        }
        
        bool contains(int row, int col) const;
        std::size_t getPixelCount() const;
        std::vector<PixelPosition> getAllPixels() const;
    } selection;

    // System clipboard functions
    bool copyToSystemClipboard();
    bool hasSystemClipboardData();

    // Load per-channel, per-pixel mappings
    void loadMappings(int resourceId);
    void loadDebugShineData();

    // UI helpers
    void showGrid();
    void showControls();
    void showOptionsWindow();  // Options window
    void showPixelGrid();  // New pixel grid window for visual aid
    void showScratchPixelWindowUI(); // Scratch pixel window
    void showModBrowserWindowUI();
    bool scanModAssets(const std::string& folderPath);
    bool exportCurrentModAssetCopy(const std::string& outputRoot);
    bool exportModAssetCopy(const std::string& sourcePath, const LUTGrid& pixels,
                            const LUTDimensions& assetDimensions, const std::string& outputRoot);
    bool exportModFolderCopy(const std::string& outputParent);
    bool isModAssetPath(const std::string& path) const;
    bool isFileWithinRoot(const std::string& path, const std::string& root) const;
    void preserveActiveModAssetEdits();
    void restoreModAssetEditsForCurrentFile();
    bool setLoadedTexture(const std::string& path, LUTGrid&& loadedPixels,
                          const LUTDimensions& loadedDimensions, bool isImage,
                          bool ddsQuickSaveCompatible);
    void flipTexture(bool horizontal);
    void flipTextureWithUndo(bool horizontal);
    bool isColorColumn(int columnNum) const;
    bool isColorRow(int rowNum) const;
    
    // Helper functions for pixel grid
    ImVec4 clampToDisplayColor(const LUTEntry& entry);

    // Selection and clipboard functions
    void copySelection();
    void pasteSelection(int targetRow, int targetCol);
    void clearSelection();
    void drawSelectionOverlay(ImDrawList* drawList, ImVec2 canvasPos, float cellSize);
    
    // File paths
    std::string currentExrPath;

    // Mapping type selection
    enum class MappingType
    {
        Material = 0,
        Cape = 1,
        Pattern = 2,
        Unknown = 3
    };
    
    // UI state
    bool exrLoaded = false;
    bool imageLoaded = false;
    bool currentDdsQuickSaveCompatible = false;
    float fontSize;
    bool mappingsLoaded = false;
    bool groupByRows = true;  // Toggle between row and column grouping
    MappingType currentMappingType = MappingType::Material;  // Default to Material
    bool showDebugColumn = false; // New member for debug column toggle
    
    // Scratch Pixel
    LUTEntry scratchPixel;

    // Export filename
    std::array<char, 256> exportFilename;
    void updateExportFilename();
    
    // Helper functions for mapping types
    void loadMappingForType(MappingType type);
    void generateUnknownMapping();

    // Undo/Redo system
    struct UndoRedoAction
    {
        enum class Type
        {
            PixelChange,        // Single pixel value change
            MultiPixelChange,   // Multiple pixels changed (e.g., paste operation)
            GridResize,         // Grid dimensions changed
            GridFlip            // Reversible horizontal or vertical texture flip
        };
        
        Type actionType;
        std::string description;
        
        // For pixel changes
        struct PixelData
        {
            int row, col;
            LUTEntry oldValue;
            LUTEntry newValue;
        };
        std::vector<PixelData> pixelChanges;
        
        // For grid resize
        LUTDimensions oldDimensions;
        LUTDimensions newDimensions;
        LUTGrid oldGrid;  // Store the entire old grid for resize operations
        bool flipHorizontal = true;
        
        UndoRedoAction(Type type, const std::string& desc) 
            : actionType(type), description(desc) {}
    };

    struct ModAssetEditState
    {
        std::string sourcePath;
        std::string sourceRoot;
        LUTGrid pixels;
        LUTDimensions dimensions;
        std::deque<std::shared_ptr<UndoRedoAction>> undo;
        std::deque<std::shared_ptr<UndoRedoAction>> redo;
    };
    
    std::deque<std::shared_ptr<UndoRedoAction>> undoStack;
    std::deque<std::shared_ptr<UndoRedoAction>> redoStack;
    std::unordered_map<std::string, ModAssetEditState> modAssetEdits;
    bool currentAssetHasEdits = false;
    std::string activeModRootPath;
    static const size_t MAX_UNDO_HISTORY = 100;  // Limit undo history to prevent memory issues
    
    // Undo/Redo methods
    void pushUndoAction(std::shared_ptr<UndoRedoAction> action);
    void undo();
    void redo();
    bool canUndo() const { return !undoStack.empty(); }
    bool canRedo() const { return !redoStack.empty(); }
    void clearUndoHistory();
    
    // Helper methods for creating undo actions
    void recordPixelChange(int row, int col, const LUTEntry& oldValue, const LUTEntry& newValue, const std::string& description = "Pixel Change");
    void recordMultiPixelChange(const std::vector<std::pair<PixelPosition, std::pair<LUTEntry, LUTEntry>>>& changes, const std::string& description = "Multi-Pixel Change");
    void recordGridResize(const LUTDimensions& oldDims, const LUTGrid& oldGrid, const std::string& description = "Grid Resize");
    
    // Wrapper methods that record undo actions
    void setPixelValue(int row, int col, const LUTEntry& newValue, const std::string& description = "Pixel Change");
    void setPixelChannel(int row, int col, int channel, float newValue, const std::string& description = "Channel Change");
    
    // UI wrapper methods that record undo actions
    bool drawChannelControlWithUndo(const std::string& label, float& value, const ChannelMapping& mapping, int row, int col, int channel);
    bool drawColorPickerControlWithUndo(const std::string& label, LUTEntry& entry, const ColumnMapping& colMapping, int row, int col);
    
    // UI for undo/redo
    void showUndoRedoControls();

    // Row preset system
    struct RowPreset
    {
        std::string name;
        std::vector<LUTEntry> rowData;
        std::string timestamp;
        
        RowPreset() = default;
        RowPreset(const std::string& presetName, const std::vector<LUTEntry>& data)
            : name(presetName), rowData(data)
        {
            // Set timestamp to current time
            time_t now = time(nullptr);
            timestamp = std::ctime(&now);
            if (!timestamp.empty() && timestamp.back() == '\n') {
                timestamp.pop_back();
            }
        }
    };

    // Row preset management
    std::unordered_map<std::string, RowPreset> rowPresets;
    std::array<char, 256> newPresetName;
    std::string selectedPreset;

    // Middle-click snap functionality
    PixelPosition snappedPixel;
    bool hasSnappedPixel = false;

    // Row preset methods
    void saveRowAsPreset(int row);
    void applyPresetToRow(int targetRow, const std::string& presetName);
    void loadPresets();
    void savePresets();
    void showPresetsWindowUI();
    void deletePreset(const std::string& presetName);

    void displayGridCell(int outerIndex, int innerIndex, bool isRowGrouping);

    std::string droppedFilePath;
    bool showConfirmationModal = false;
    std::string modRootPath;
    std::vector<std::string> modAssetPaths;
    std::array<char, 256> modAssetSearch;
    std::string modExportStatus;
    bool modExportStatusIsError = false;
    
    std::vector<char> loadResource(int resourceId);
    
    UpdateChecker updateChecker_;
    bool showUpdatePopup_;
    bool updateNotificationShown_; 
};