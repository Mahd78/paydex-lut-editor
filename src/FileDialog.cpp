#include "FileDialog.h"

#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <iostream>
#include <sstream>

std::string FileDialog::openFile(
    const std::string& title,
    const std::vector<Filter>& filters,
    const std::string& defaultPath)
{
    OPENFILENAMEA ofn;
    char szFile[260] = { 0 };
    
    // Initialize OPENFILENAME
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = GetActiveWindow();
    ofn.lpstrFile = szFile;
    ofn.nMaxFile = sizeof(szFile);
    
    // Build filter string
    std::string filterStr = buildFilterString(filters);
    if (!filterStr.empty())
    {
        ofn.lpstrFilter = filterStr.c_str();
        ofn.nFilterIndex = 1;
    }
    
    ofn.lpstrFileTitle = NULL;
    ofn.nMaxFileTitle = 0;
    
    // Set initial directory if provided
    if (!defaultPath.empty())
    {
        ofn.lpstrInitialDir = defaultPath.c_str();
    }
    
    ofn.lpstrTitle = title.c_str();
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;
    
    // Display the Open dialog box
    if (GetOpenFileNameA(&ofn) == TRUE)
    {
        return std::string(szFile);
    }
    
    return ""; // User cancelled or error occurred
}

std::string FileDialog::saveFile(
    const std::string& title,
    const std::vector<Filter>& filters,
    const std::string& defaultPath,
    const std::string& defaultName)
{
    OPENFILENAMEA ofn;
    char szFile[260] = { 0 };
    
    // Set default filename if provided
    if (!defaultName.empty())
    {
        strncpy_s(szFile, defaultName.c_str(), sizeof(szFile) - 1);
    }
    
    // Initialize OPENFILENAME
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = GetActiveWindow();
    ofn.lpstrFile = szFile;
    ofn.nMaxFile = sizeof(szFile);
    
    // Build filter string
    std::string filterStr = buildFilterString(filters);
    if (!filterStr.empty())
    {
        ofn.lpstrFilter = filterStr.c_str();
        ofn.nFilterIndex = 1;
    }
    
    ofn.lpstrFileTitle = NULL;
    ofn.nMaxFileTitle = 0;
    
    // Set initial directory if provided
    if (!defaultPath.empty())
    {
        ofn.lpstrInitialDir = defaultPath.c_str();
    }
    
    ofn.lpstrTitle = title.c_str();
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;
    
    // Display the Save dialog box
    if (GetSaveFileNameA(&ofn) == TRUE)
    {
        return std::string(szFile);
    }
    
    return ""; // User cancelled or error occurred
}

std::string FileDialog::buildFilterString(const std::vector<Filter>& filters)
{
    if (filters.empty())
    {
        return "All Files\0*.*\0\0";
    }
    
    std::ostringstream oss;
    
    // Add each filter
    for (const auto& filter : filters)
    {
        oss << filter.name << '\0' << filter.extension << '\0';
    }
    
    // Add "All Files" option
    oss << "All Files\0*.*\0";
    
    // Add final null terminator
    oss << '\0';
    
    return oss.str();
}

#else
// Non-Windows implementation (fallback)
#include <iostream>

std::string FileDialog::openFile(
    const std::string& title,
    const std::vector<Filter>& filters,
    const std::string& defaultPath)
{
    std::cerr << "File dialogs not implemented for this platform" << std::endl;
    return "";
}

std::string FileDialog::saveFile(
    const std::string& title,
    const std::vector<Filter>& filters,
    const std::string& defaultPath,
    const std::string& defaultName)
{
    std::cerr << "File dialogs not implemented for this platform" << std::endl;
    return "";
}

std::string FileDialog::buildFilterString(const std::vector<Filter>& filters)
{
    return "";
}

#endif
