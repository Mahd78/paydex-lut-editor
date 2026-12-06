#include "FileDialog.h"

#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <cstring>
#include <sstream>

namespace
{
int CALLBACK BrowseCallbackProc(HWND hwnd, UINT uMsg, LPARAM, LPARAM lpData)
{
    if (uMsg == BFFM_INITIALIZED && lpData != 0)
    {
        SendMessageA(hwnd, BFFM_SETSELECTIONA, TRUE, lpData);
    }
    return 0;
}
}

std::string FileDialog::openFile(
    const std::string& title,
    const std::vector<Filter>& filters,
    const std::string& defaultPath)
{
    OPENFILENAMEA ofn;
    char szFile[1024] = { 0 };

    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = GetActiveWindow();
    ofn.lpstrFile = szFile;
    ofn.nMaxFile = sizeof(szFile);

    std::string filterStr = buildFilterString(filters);
    if (!filterStr.empty())
    {
        ofn.lpstrFilter = filterStr.c_str();
        ofn.nFilterIndex = 1;
    }

    if (!defaultPath.empty())
        ofn.lpstrInitialDir = defaultPath.c_str();

    ofn.lpstrTitle = title.c_str();
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;

    if (GetOpenFileNameA(&ofn) == TRUE)
        return std::string(szFile);

    return "";
}

std::string FileDialog::saveFile(
    const std::string& title,
    const std::vector<Filter>& filters,
    const std::string& defaultPath,
    const std::string& defaultName)
{
    OPENFILENAMEA ofn;
    char szFile[1024] = { 0 };

    if (!defaultName.empty())
        strncpy_s(szFile, defaultName.c_str(), sizeof(szFile) - 1);

    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = GetActiveWindow();
    ofn.lpstrFile = szFile;
    ofn.nMaxFile = sizeof(szFile);

    std::string filterStr = buildFilterString(filters);
    if (!filterStr.empty())
    {
        ofn.lpstrFilter = filterStr.c_str();
        ofn.nFilterIndex = 1;
    }

    std::string defExt;
    if (!filters.empty())
    {
        const size_t dot = filters[0].extension.find_last_of('.');
        if (dot != std::string::npos)
        {
            defExt = filters[0].extension.substr(dot + 1);
            const size_t semi = defExt.find(';');
            if (semi != std::string::npos)
                defExt.resize(semi);
            if (defExt != "*")
                ofn.lpstrDefExt = defExt.c_str();
        }
    }

    if (!defaultPath.empty())
        ofn.lpstrInitialDir = defaultPath.c_str();

    ofn.lpstrTitle = title.c_str();
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_OVERWRITEPROMPT | OFN_NOCHANGEDIR;

    if (GetSaveFileNameA(&ofn) == TRUE)
        return std::string(szFile);

    return "";
}

std::string FileDialog::buildFilterString(const std::vector<Filter>& filters)
{
    if (filters.empty())
        return "All Files\0*.*\0\0";

    std::ostringstream oss;
    for (const auto& filter : filters)
        oss << filter.name << '\0' << filter.extension << '\0';

    oss << "All Files\0*.*\0";
    oss << '\0';
    return oss.str();
}

std::string FileDialog::selectFolder(
    const std::string& title,
    const std::string& defaultPath)
{
    BROWSEINFOA bi;
    char szDisplayName[MAX_PATH]{};
    char szPath[MAX_PATH]{};

    ZeroMemory(&bi, sizeof(bi));
    bi.hwndOwner = GetActiveWindow();
    bi.pszDisplayName = szDisplayName;
    bi.lpszTitle = title.c_str();
    bi.ulFlags = BIF_RETURNONLYFSDIRS | BIF_NEWDIALOGSTYLE;

    if (!defaultPath.empty())
    {
        bi.lpfn = BrowseCallbackProc;
        bi.lParam = reinterpret_cast<LPARAM>(defaultPath.c_str());
    }

    LPITEMIDLIST pidl = SHBrowseForFolderA(&bi);
    if (pidl != nullptr)
    {
        std::string result;
        if (SHGetPathFromIDListA(pidl, szPath))
            result = std::string(szPath);

        IMalloc* imalloc = nullptr;
        if (SUCCEEDED(SHGetMalloc(&imalloc)))
        {
            imalloc->Free(pidl);
            imalloc->Release();
        }
        return result;
    }
    return "";
}

#else
#include <iostream>

std::string FileDialog::openFile(const std::string&, const std::vector<Filter>&, const std::string&) { return ""; }
std::string FileDialog::saveFile(const std::string&, const std::vector<Filter>&, const std::string&, const std::string&) { return ""; }
std::string FileDialog::selectFolder(const std::string&, const std::string&) { return ""; }
std::string FileDialog::buildFilterString(const std::vector<Filter>&) { return ""; }
#endif
