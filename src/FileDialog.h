#pragma once

#include <string>
#include <vector>

class FileDialog
{
public:
    struct Filter
    {
        std::string name;        // Display name like "EXR Files"
        std::string extension;   // Extension like "*.exr"
    };

    // Open file dialog
    static std::string openFile(
        const std::string& title = "Open File",
        const std::vector<Filter>& filters = {},
        const std::string& defaultPath = ""
    );

    // Save file dialog
    static std::string saveFile(
        const std::string& title = "Save File",
        const std::vector<Filter>& filters = {},
        const std::string& defaultPath = "",
        const std::string& defaultName = ""
    );

    // Select folder dialog
    static std::string selectFolder(
        const std::string& title = "Select Folder",
        const std::string& defaultPath = ""
    );

private:
    static std::string buildFilterString(const std::vector<Filter>& filters);
};
