#include "ProjectManager.h"
#include "DdsReader.h"
#include "DdsWriter.h"
#include "ExrLoader.h"
#include "ExrWriter.h"
#include "Logger.h"
#include "WicImageCodec.h"
#include "WindowConfig.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <nlohmann/json.hpp>

#ifdef _WIN32
#include <windows.h>
#undef min
#undef max
#endif

namespace
{
std::string getStudioSettingsPath()
{
    return (std::filesystem::path(WindowConfig::getConfigDirPath()) / "studio_settings.json").string();
}

#ifdef _WIN32
bool runProcessWait(const std::string& commandLine)
{
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;
    PROCESS_INFORMATION pi{};

    std::string mutableCmd = commandLine;
    if (!CreateProcessA(nullptr, mutableCmd.data(), nullptr, nullptr, FALSE,
                        CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi))
    {
        return false;
    }

    WaitForSingleObject(pi.hProcess, 120000);
    DWORD exitCode = 1;
    GetExitCodeProcess(pi.hProcess, &exitCode);
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return exitCode == 0;
}
#endif

nlohmann::json serializeGrid(const LUTGrid& grid)
{
    nlohmann::json rows = nlohmann::json::array();
    for (const auto& row : grid)
    {
        nlohmann::json cols = nlohmann::json::array();
        for (const auto& p : row)
            cols.push_back({p.r, p.g, p.b, p.a});
        rows.push_back(std::move(cols));
    }
    return rows;
}

LUTGrid deserializeGrid(const nlohmann::json& j, LUTDimensions& outDims)
{
    LUTGrid grid;
    if (!j.is_array())
        return grid;

    outDims.rows = static_cast<int>(j.size());
    outDims.cols = outDims.rows > 0 && j[0].is_array() ? static_cast<int>(j[0].size()) : 0;
    grid.resize(outDims.rows);
    for (int r = 0; r < outDims.rows; ++r)
    {
        grid[r].resize(outDims.cols);
        for (int c = 0; c < outDims.cols; ++c)
        {
            if (j[r][c].is_array() && j[r][c].size() == 4)
            {
                grid[r][c] = {
                    j[r][c][0].get<float>(),
                    j[r][c][1].get<float>(),
                    j[r][c][2].get<float>(),
                    j[r][c][3].get<float>()
                };
            }
        }
    }
    return grid;
}
} // namespace

std::string ProjectManager::detectDefaultHelldivers2Dir()
{
    const char* candidates[] = {
        "C:\\Program Files (x86)\\Steam\\steamapps\\common\\Helldivers 2",
        "C:\\Program Files\\Steam\\steamapps\\common\\Helldivers 2",
        "D:\\SteamLibrary\\steamapps\\common\\Helldivers 2",
        "E:\\SteamLibrary\\steamapps\\common\\Helldivers 2"
    };
    std::error_code ec;
    for (const char* path : candidates)
    {
        if (std::filesystem::is_directory(std::filesystem::path(path) / "data", ec))
            return path;
    }
    return {};
}

StudioGlobalSettings ProjectManager::loadGlobalSettings()
{
    StudioGlobalSettings s;
    std::ifstream file(getStudioSettingsPath());
    if (file.is_open())
    {
        try
        {
            nlohmann::json j;
            file >> j;
            s.lastHelldivers2Dir = j.value("lastHelldivers2Dir", "");
            s.lastProjectPath = j.value("lastProjectPath", "");
            if (j.contains("recentProjects") && j["recentProjects"].is_array())
                s.recentProjects = j["recentProjects"].get<std::vector<std::string>>();
        }
        catch (...) {}
    }
    if (s.lastHelldivers2Dir.empty())
        s.lastHelldivers2Dir = detectDefaultHelldivers2Dir();
    return s;
}

void ProjectManager::saveGlobalSettings(const StudioGlobalSettings& settings)
{
    try
    {
        nlohmann::json j;
        j["lastHelldivers2Dir"] = settings.lastHelldivers2Dir;
        j["lastProjectPath"] = settings.lastProjectPath;
        j["recentProjects"] = settings.recentProjects;
        std::ofstream file(getStudioSettingsPath());
        if (file.is_open())
            file << j.dump(2);
    }
    catch (const std::exception& e)
    {
        LOG_ERROR("Failed to save studio settings: " + std::string(e.what()));
    }
}

bool ProjectManager::saveProject(const StudioProject& project, const std::string& filePath)
{
    try
    {
        nlohmann::json j;
        j["schema"] = 1;
        j["projectName"] = project.projectName;
        j["author"] = project.author;
        j["version"] = project.version;
        j["description"] = project.description;
        j["helldivers2Dir"] = project.helldivers2Dir;
        j["activeVariantIndex"] = project.activeVariantIndex;
        j["activeItemIndex"] = project.activeItemIndex;

        nlohmann::json variantsJson = nlohmann::json::array();
        for (const auto& v : project.variants)
        {
            nlohmann::json vj;
            vj["name"] = v.name;
            vj["description"] = v.description;
            vj["groupName"] = v.groupName;
            vj["previewPngPath"] = v.previewPngPath;
            nlohmann::json itemsJson = nlohmann::json::array();
            for (const auto& item : v.items)
            {
                nlohmann::json ij;
                ij["itemId"] = item.itemId;
                ij["displayName"] = item.displayName;
                ij["category"] = static_cast<int>(item.category);
                ij["role"] = static_cast<int>(item.role);
                ij["targetTextureHash"] = item.targetTextureHash;
                ij["externalTexturePath"] = item.externalTexturePath;
                ij["rows"] = item.dimensions.rows;
                ij["cols"] = item.dimensions.cols;
                ij["dirty"] = item.dirty;
                if (static_cast<uint64_t>(item.dimensions.rows) * item.dimensions.cols <= 65536)
                    ij["pixels"] = serializeGrid(item.pixels);
                itemsJson.push_back(std::move(ij));
            }
            vj["items"] = std::move(itemsJson);
            variantsJson.push_back(std::move(vj));
        }
        j["variants"] = std::move(variantsJson);

        nlohmann::json squadJson = nlohmann::json::array();
        for (const auto& slot : project.showcaseSquad)
        {
            squadJson.push_back({
                {"enabled", slot.enabled},
                {"label", slot.label},
                {"variantIndex", slot.variantIndex},
                {"itemIndex", slot.itemIndex},
                {"position", slot.position},
                {"yawDegrees", slot.yawDegrees},
                {"scale", slot.scale}
            });
        }
        j["showcaseSquad"] = std::move(squadJson);

        std::ofstream out(filePath);
        if (!out.is_open()) return false;
        out << j.dump(2);
        return !out.fail();
    }
    catch (const std::exception& e)
    {
        LOG_ERROR("Failed to save project: " + std::string(e.what()));
        return false;
    }
}

bool ProjectManager::loadProject(const std::string& filePath, StudioProject& outProject)
{
    std::ifstream in(filePath);
    if (!in.is_open()) return false;

    try
    {
        nlohmann::json j;
        in >> j;

        StudioProject loaded;
        loaded.projectFilePath = filePath;
        loaded.projectName = j.value("projectName", "Untitled LUT Mod");
        loaded.author = j.value("author", "Helldiver");
        loaded.version = j.value("version", "1.0.0");
        loaded.description = j.value("description", "");
        loaded.helldivers2Dir = j.value("helldivers2Dir", "");
        loaded.activeVariantIndex = j.value("activeVariantIndex", 0);
        loaded.activeItemIndex = j.value("activeItemIndex", -1);

        if (j.contains("variants") && j["variants"].is_array())
        {
            for (const auto& vj : j["variants"])
            {
                ModVariantOption v;
                v.name = vj.value("name", "Default");
                v.description = vj.value("description", "");
                v.groupName = vj.value("groupName", "Color Variants");
                v.previewPngPath = vj.value("previewPngPath", "");

                if (vj.contains("items") && vj["items"].is_array())
                {
                    for (const auto& ij : vj["items"])
                    {
                        ProjectItemEdit item;
                        item.itemId = ij.value("itemId", "");
                        item.displayName = ij.value("displayName", "Item");
                        item.category = static_cast<AssetCategory>(ij.value("category", 0));
                        item.role = static_cast<StudioTextureRole>(ij.value("role", 0));
                        item.targetTextureHash = ij.value("targetTextureHash", uint64_t{0});
                        item.externalTexturePath = ij.value("externalTexturePath", "");
                        item.dimensions.rows = ij.value("rows", 8);
                        item.dimensions.cols = ij.value("cols", 23);
                        item.dirty = ij.value("dirty", false);
                        if (ij.contains("pixels"))
                        {
                            LUTDimensions parsedDims;
                            item.pixels = deserializeGrid(ij["pixels"], parsedDims);
                            if (parsedDims.rows > 0 && parsedDims.cols > 0)
                                item.dimensions = parsedDims;
                        }
                        else if (!item.externalTexturePath.empty())
                        {
                            ExrLoader::load(item.externalTexturePath, item.pixels, item.dimensions);
                        }
                        v.items.push_back(std::move(item));
                    }
                }
                loaded.variants.push_back(std::move(v));
            }
        }

        if (j.contains("showcaseSquad") && j["showcaseSquad"].is_array())
        {
            for (size_t i = 0; i < 4 && i < j["showcaseSquad"].size(); ++i)
            {
                const auto& sj = j["showcaseSquad"][i];
                auto& dst = loaded.showcaseSquad[i];
                dst.enabled = sj.value("enabled", false);
                dst.label = sj.value("label", "Helldiver");
                dst.variantIndex = sj.value("variantIndex", 0);
                dst.itemIndex = sj.value("itemIndex", 0);
                dst.yawDegrees = sj.value("yawDegrees", 0.0f);
                dst.scale = sj.value("scale", 1.0f);
                if (sj.contains("position") && sj["position"].is_array() && sj["position"].size() == 3)
                {
                    for (size_t k = 0; k < 3; ++k)
                        dst.position[k] = sj["position"][k].get<float>();
                }
            }
        }
        outProject = std::move(loaded);
        return true;
    }
    catch (const std::exception& e)
    {
        LOG_ERROR("Failed to load project: " + std::string(e.what()));
        return false;
    }
}

bool ProjectManager::buildModPackage(const StudioProject& project,
                                     StingrayArchive& archive,
                                     const std::string& outputZipPath,
                                     std::string& outStatus)
{
    if (project.variants.empty())
    {
        outStatus = "No variants in project to package.";
        return false;
    }
    if (outputZipPath.find('"') != std::string::npos)
    {
        outStatus = "Invalid output zip path.";
        return false;
    }

    std::error_code ec;
    const std::filesystem::path stagingDir =
        std::filesystem::temp_directory_path(ec) / "PaydexLutStudio_BuildStage";
    std::filesystem::remove_all(stagingDir, ec);
    std::filesystem::create_directories(stagingDir, ec);
    if (ec)
    {
        outStatus = "Failed to create staging directory: " + ec.message();
        return false;
    }

    nlohmann::json manifest;
    manifest["Name"] = project.projectName;
    manifest["Author"] = project.author;
    manifest["Version"] = project.version;
    manifest["Description"] = project.description;
    manifest["Options"] = nlohmann::json::array();

    for (size_t vi = 0; vi < project.variants.size(); ++vi)
    {
        const auto& variant = project.variants[vi];
        std::string safeFolder = "variant_" + std::to_string(vi);
        const std::filesystem::path variantDir =
            project.variants.size() == 1 ? stagingDir : (stagingDir / safeFolder);
        std::filesystem::create_directories(variantDir, ec);

        std::vector<StingrayTextureOverride> overrides;
        for (size_t ii = 0; ii < variant.items.size(); ++ii)
        {
            const auto& item = variant.items[ii];
            if (item.pixels.empty()) continue;

            const std::filesystem::path looseDir = variantDir / "loose_textures";
            std::filesystem::create_directories(looseDir, ec);
            const std::string baseName = "item_" + std::to_string(ii) + "_" + std::to_string(item.targetTextureHash);
            DdsWriter::save((looseDir / (baseName + ".dds")).string(), item.pixels, item.dimensions);
            ExrWriter::save((looseDir / (baseName + ".exr")).string(), item.pixels, item.dimensions);
            if (item.targetTextureHash != 0)
                overrides.push_back({item.targetTextureHash, item.pixels, item.dimensions});
        }

        std::string patchStatus;
        if (!overrides.empty() && archive.isMounted())
            archive.buildPatchBundle(variantDir.string(), overrides, patchStatus);

        if (project.variants.size() > 1)
        {
            nlohmann::json opt;
            opt["Name"] = variant.name;
            opt["Description"] = variant.description;
            opt["Group"] = variant.groupName;
            opt["Include"] = {safeFolder};
            if (!variant.previewPngPath.empty() && std::filesystem::exists(variant.previewPngPath, ec))
            {
                const std::filesystem::path dstIcon = variantDir / "preview.png";
                std::filesystem::copy_file(variant.previewPngPath, dstIcon,
                                           std::filesystem::copy_options::overwrite_existing, ec);
                opt["Image"] = safeFolder + "/preview.png";
            }
            manifest["Options"].push_back(std::move(opt));
        }
    }

    {
        std::ofstream mf(stagingDir / "manifest.json");
        mf << manifest.dump(2);
    }

#ifdef _WIN32
    std::filesystem::remove(outputZipPath, ec);
    const std::string cmd = "tar.exe -a -cf \"" + outputZipPath + "\" -C \"" + stagingDir.string() + "\" .";
    if (!runProcessWait(cmd))
    {
        outStatus = "Staged mod files at " + stagingDir.string() + ", but tar.exe failed to create zip archive.";
        return false;
    }
    std::filesystem::remove_all(stagingDir, ec);
    outStatus = "Built mod archive: " + outputZipPath;
    return true;
#else
    outStatus = "Staged mod directory at " + stagingDir.string();
    return true;
#endif
}

bool ProjectManager::importExistingMod(const std::string& path,
                                       StingrayArchive& archive,
                                       StudioProject& inOutProject,
                                       std::string& outStatus)
{
    if (path.find('"') != std::string::npos)
    {
        outStatus = "Invalid archive path.";
        return false;
    }

    std::error_code ec;
    std::string ext = std::filesystem::path(path).extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });

    std::filesystem::path inspectRoot = path;
    std::filesystem::path tempExtractDir;

    if (ext == ".zip" || ext == ".7z")
    {
#ifdef _WIN32
        tempExtractDir = std::filesystem::temp_directory_path(ec) / "PaydexLutStudio_Import";
        std::filesystem::remove_all(tempExtractDir, ec);
        std::filesystem::create_directories(tempExtractDir, ec);
        const std::string cmd = "tar.exe -xf \"" + path + "\" -C \"" + tempExtractDir.string() + "\"";
        if (!runProcessWait(cmd))
        {
            outStatus = "Could not extract archive: " + path;
            return false;
        }
        inspectRoot = tempExtractDir;
#else
        outStatus = "Archive extraction requires external unzip/7z integration on this OS.";
        return false;
#endif
    }

    ModVariantOption importedVariant;
    importedVariant.name = std::filesystem::path(path).stem().string();
    importedVariant.description = "Imported from " + std::filesystem::path(path).filename().string();

    auto importLooseFile = [&](const std::filesystem::path& p) {
        std::string lowerName = p.filename().string();
        std::transform(lowerName.begin(), lowerName.end(), lowerName.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (lowerName == "preview.png" || lowerName == "icon.png")
            return;

        std::string fext = p.extension().string();
        std::transform(fext.begin(), fext.end(), fext.begin(),
                       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        ProjectItemEdit item;
        item.itemId = p.filename().string();
        item.displayName = p.stem().string();
        item.externalTexturePath = p.string();
        item.dirty = true;

        bool loaded = false;
        if (fext == ".dds") loaded = DdsReader::load(p.string(), item.pixels, item.dimensions);
        else if (fext == ".exr") loaded = ExrLoader::load(p.string(), item.pixels, item.dimensions);
        else if (fext == ".png" || fext == ".tga") loaded = WicImageCodec::load(p.string(), item.pixels, item.dimensions);

        if (loaded)
        {
            if (item.dimensions.rows == 5 && item.dimensions.cols == 16) item.role = StudioTextureRole::CapeLut;
            else if (item.dimensions.rows == 1 && item.dimensions.cols == 3) item.role = StudioTextureRole::PatternLut;
            else if (item.dimensions.rows == 8 && item.dimensions.cols == 23) item.role = StudioTextureRole::MaterialLut;
            else item.role = StudioTextureRole::DecalSheet;
            importedVariant.items.push_back(std::move(item));
        }
    };

    if (std::filesystem::is_regular_file(inspectRoot, ec))
    {
        if (inspectRoot.filename().string().find(".patch_") != std::string::npos)
        {
            std::vector<StingrayTextureOverride> extracted;
            std::string patchErr;
            if (archive.importPatchFile(inspectRoot.string(), extracted, patchErr))
            {
                for (auto& ov : extracted)
                {
                    ProjectItemEdit item;
                    item.itemId = std::to_string(ov.textureHash);
                    item.displayName = "Patch_" + item.itemId;
                    item.targetTextureHash = ov.textureHash;
                    item.pixels = std::move(ov.pixels);
                    item.dimensions = ov.dimensions;
                    item.dirty = true;
                    importedVariant.items.push_back(std::move(item));
                }
            }
            else
            {
                outStatus = patchErr;
                return false;
            }
        }
        else
        {
            importLooseFile(inspectRoot);
        }
    }
    else if (std::filesystem::is_directory(inspectRoot, ec))
    {
        for (const auto& entry : std::filesystem::recursive_directory_iterator(inspectRoot, ec))
        {
            if (!entry.is_regular_file(ec)) continue;
            const std::string fname = entry.path().filename().string();
            if (fname.find(".patch_") != std::string::npos)
            {
                std::vector<StingrayTextureOverride> extracted;
                std::string patchErr;
                if (archive.importPatchFile(entry.path().string(), extracted, patchErr))
                {
                    for (auto& ov : extracted)
                    {
                        ProjectItemEdit item;
                        item.itemId = std::to_string(ov.textureHash);
                        item.displayName = fname + "_" + item.itemId;
                        item.targetTextureHash = ov.textureHash;
                        item.pixels = std::move(ov.pixels);
                        item.dimensions = ov.dimensions;
                        item.dirty = true;
                        importedVariant.items.push_back(std::move(item));
                    }
                }
            }
            else
            {
                importLooseFile(entry.path());
            }
        }
    }

    if (!tempExtractDir.empty())
        std::filesystem::remove_all(tempExtractDir, ec);

    if (importedVariant.items.empty())
    {
        outStatus = "No editable LUT textures or decoded patches found in " + path;
        return false;
    }

    inOutProject.variants.push_back(std::move(importedVariant));
    inOutProject.activeVariantIndex = static_cast<int>(inOutProject.variants.size()) - 1;
    inOutProject.activeItemIndex = 0;
    outStatus = "Imported " + std::to_string(inOutProject.variants.back().items.size()) +
                " editable texture(s) into variant '" + inOutProject.variants.back().name + "'.";
    return true;
}
