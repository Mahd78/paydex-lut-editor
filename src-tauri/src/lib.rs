use base64::{engine::general_purpose::STANDARD as B64, Engine as _};
use flate2::read::ZlibDecoder;
use serde::{Deserialize, Serialize};
use std::fs::{self, File};
use std::io::{Read, Seek, SeekFrom};
use std::path::{Path, PathBuf};
use tauri_plugin_dialog::DialogExt;

#[derive(Serialize)]
#[serde(rename_all = "camelCase")]
pub struct ArchiveEntryInfo {
    pub archive_name: String,
    pub archive_path: String,
    pub file_hash: String,
    pub type_hash: String,
    pub type_name: String,
    pub offset: u64,
    pub size: u64,
    pub gpu_offset: u64,
    pub gpu_size: u64,
    pub stream_offset: u64,
    pub stream_size: u64,
    pub is_patch: bool,
}

#[derive(Serialize)]
#[serde(rename_all = "camelCase")]
pub struct GameDataScanResult {
    pub data_dir: String,
    pub archive_count: usize,
    pub patch_count: usize,
    pub archives: Vec<String>,
    pub entries: Vec<ArchiveEntryInfo>,
}

#[derive(Deserialize)]
#[serde(rename_all = "camelCase")]
pub struct PatchTriadWriteInput {
    pub target_dir: String,
    pub base_name: String,
    pub main_b64: String,
    pub gpu_b64: String,
    pub stream_b64: String,
}

#[derive(Serialize)]
#[serde(rename_all = "camelCase")]
pub struct ExtractedStingrayPayload {
    pub main_b64: String,
    pub gpu_b64: String,
    pub stream_b64: String,
}

const KNOWN_STINGRAY_TYPES: &[(&str, &str)] = &[
    ("cd4238c6a0c69e32", "texture"),
    ("e0a48d0be9a7453f", "unit"),
    ("a14e8dfa2cd117e2", "animation"),
    ("eac0b497876adedf", "material"),
    ("b7d72d34a1994e31", "mesh"),
    ("2a690fd348fe9ac5", "bones"),
    ("9efe0a916aae7880", "state_machine"),
    ("e5f5f5848636d719", "lua"),
    ("99736b13c4f8f53f", "wwise_bank"),
    ("504b5523b82d1234", "stingray_package"),
];

fn lookup_stingray_type(type_hex: &str) -> &'static str {
    for &(known_hex, name) in KNOWN_STINGRAY_TYPES {
        if known_hex == type_hex {
            return name;
        }
    }
    "binary"
}

fn read_u32_le(buf: &[u8], off: usize) -> u32 {
    if off + 4 > buf.len() {
        return 0;
    }
    u32::from_le_bytes([buf[off], buf[off + 1], buf[off + 2], buf[off + 3]])
}

fn read_u64_le(buf: &[u8], off: usize) -> u64 {
    if off + 8 > buf.len() {
        return 0;
    }
    u64::from_le_bytes([
        buf[off],
        buf[off + 1],
        buf[off + 2],
        buf[off + 3],
        buf[off + 4],
        buf[off + 5],
        buf[off + 6],
        buf[off + 7],
    ])
}

fn is_known_type_u64(val: u64) -> bool {
    let hex = format!("{val:016x}");
    KNOWN_STINGRAY_TYPES.iter().any(|&(k, _)| k == hex)
}

fn read_prefix_bytes(path: &Path, max_len: usize) -> Result<Vec<u8>, String> {
    let mut file = File::open(path).map_err(|e| format!("Failed opening {}: {e}", path.display()))?;
    let meta = file.metadata().map_err(|e| e.to_string())?;
    let to_read = (meta.len() as usize).min(max_len);
    let mut buf = vec![0u8; to_read];
    let n = file.read(&mut buf).map_err(|e| e.to_string())?;
    buf.truncate(n);
    Ok(buf)
}

fn read_range_from_file(path: &Path, offset: u64, size: u64) -> Result<Vec<u8>, String> {
    if size == 0 {
        return Ok(Vec::new());
    }
    let max_resource = 64 * 1024 * 1024u64;
    if size > max_resource {
        return Err(format!("Resource slice exceeds 64 MB limit ({size} bytes)"));
    }
    let mut file = File::open(path).map_err(|e| format!("Failed opening {}: {e}", path.display()))?;
    let total_len = file.metadata().map_err(|e| e.to_string())?.len();
    if offset >= total_len {
        return Ok(Vec::new());
    }
    let available = (total_len - offset).min(size) as usize;
    file.seek(SeekFrom::Start(offset))
        .map_err(|e| format!("Seek failed in {}: {e}", path.display()))?;
    let mut out = vec![0u8; available];
    file.read_exact(&mut out)
        .map_err(|e| format!("Read failed in {}: {e}", path.display()))?;
    Ok(out)
}

/// Parses real Helldivers 2 `0xF0000011` TOC records (80-byte FileEntry),
/// `PDX1` triad archives, and zlib-packed Stingray TOC headers.
fn parse_hd2_toc_records(
    archive_name: &str,
    archive_path: &Path,
    bytes: &[u8],
    is_patch: bool,
) -> Vec<ArchiveEntryInfo> {
    let mut results = Vec::new();
    let archive_path_str = archive_path.to_string_lossy().to_string();

    // 1) Paydex Studio custom PDX1 triad archive
    if bytes.len() >= 12 && &bytes[0..4] == b"PDX1" {
        let count = read_u32_le(bytes, 4) as usize;
        let mut cursor = 8usize;
        for _ in 0..count.min(4096) {
            if cursor + 2 > bytes.len() {
                break;
            }
            let path_len = u16::from_le_bytes([bytes[cursor], bytes[cursor + 1]]) as usize;
            cursor += 2;
            if cursor + path_len + 13 > bytes.len() {
                break;
            }
            let path_str = String::from_utf8_lossy(&bytes[cursor..cursor + path_len]).to_string();
            cursor += path_len;
            let _kind = bytes[cursor];
            cursor += 1;
            let payload_len = read_u32_le(bytes, cursor) as u64;
            cursor += 4;
            let gpu_len = read_u32_le(bytes, cursor) as u64;
            cursor += 4;
            let stream_len = read_u32_le(bytes, cursor) as u64;
            cursor += 4;

            results.push(ArchiveEntryInfo {
                archive_name: archive_name.to_string(),
                archive_path: archive_path_str.clone(),
                file_hash: path_str,
                type_hash: "pdx1".to_string(),
                type_name: "mod_entry".to_string(),
                offset: cursor as u64,
                size: payload_len,
                gpu_offset: cursor as u64 + payload_len,
                gpu_size: gpu_len,
                stream_offset: cursor as u64 + payload_len + gpu_len,
                stream_size: stream_len,
                is_patch,
            });
            cursor = cursor.saturating_add(payload_len as usize + gpu_len as usize + stream_len as usize);
        }
        return results;
    }

    // 2) Real Helldivers 2 Stingray Archive (Magic 0xF0000011)
    if bytes.len() >= 96 && read_u32_le(bytes, 0) == 0xF000_0011 {
        let num_files = read_u32_le(bytes, 8) as usize;
        let num_types = read_u32_le(bytes, 4) as usize;

        // Detect TOC stride: HD2 FileEntry records are 80 bytes (sometimes 64 or 72 depending on patch).
        let candidates = [0x40usize, 0x38, 0x30, 0x28, 0x48, 0x50];
        let mut table_start: Option<(usize, usize)> = None;

        for &base_off in &candidates {
            if base_off + 80 <= bytes.len() {
                let t0 = read_u64_le(bytes, base_off + 8);
                if is_known_type_u64(t0) {
                    table_start = Some((base_off, 80));
                    break;
                }
            }
        }

        // Also check after TypeInfo array (32 bytes * num_types + header)
        if table_start.is_none() && num_types < 64 {
            for header_sz in [0x38usize, 0x40, 0x48, 0x30] {
                for type_sz in [24usize, 32, 16] {
                    let probe = header_sz + num_types * type_sz;
                    if probe + 80 <= bytes.len() {
                        let t0 = read_u64_le(bytes, probe + 8);
                        if is_known_type_u64(t0) {
                            table_start = Some((probe, 80));
                            break;
                        }
                    }
                }
                if table_start.is_some() {
                    break;
                }
            }
        }

        // Brute-scan first 32 KB for aligned 80-byte FileEntry pattern if header layout differs
        if table_start.is_none() {
            let scan_limit = bytes.len().saturating_sub(160).min(32 * 1024);
            let mut off = 16usize;
            while off < scan_limit {
                let t0 = read_u64_le(bytes, off + 8);
                let t1 = read_u64_le(bytes, off + 88);
                if is_known_type_u64(t0) && is_known_type_u64(t1) {
                    table_start = Some((off, 80));
                    break;
                }
                off += 4;
            }
        }

        if let Some((start_off, entry_stride)) = table_start {
            let max_entries = num_files.min((bytes.len().saturating_sub(start_off)) / entry_stride).min(4096);
            for i in 0..max_entries {
                let e = start_off + i * entry_stride;
                let file_id = read_u64_le(bytes, e);
                let type_id = read_u64_le(bytes, e + 8);
                let data_offset = read_u64_le(bytes, e + 16);
                let stream_offset = read_u64_le(bytes, e + 24);
                let gpu_offset = read_u64_le(bytes, e + 32);
                let data_size = read_u32_le(bytes, e + 56) as u64;
                let stream_size = read_u32_le(bytes, e + 60) as u64;
                let gpu_size = read_u32_le(bytes, e + 64) as u64;

                let type_hex = format!("{type_id:016x}");
                let type_name = lookup_stingray_type(&type_hex);
                results.push(ArchiveEntryInfo {
                    archive_name: archive_name.to_string(),
                    archive_path: archive_path_str.clone(),
                    file_hash: format!("{file_id:016x}"),
                    type_hash: type_hex,
                    type_name: type_name.to_string(),
                    offset: data_offset,
                    size: data_size,
                    gpu_offset,
                    gpu_size,
                    stream_offset,
                    stream_size,
                    is_patch,
                });
            }
            if !results.is_empty() {
                return results;
            }
        }
    }

    // 3) Zlib-compressed Stingray package header fallback
    if bytes.len() >= 16 && bytes[0] == 0x78 && (bytes[1] == 0x9C || bytes[1] == 0xDA || bytes[1] == 0x01) {
        let mut decoder = ZlibDecoder::new(bytes);
        let mut out = Vec::new();
        if decoder.read_to_end(&mut out).is_ok() && out.len() >= 32 {
            let entry_count = (read_u32_le(&out, 4) as usize).min(2048);
            let mut cursor = 8usize;
            for _ in 0..entry_count {
                if cursor + 16 > out.len() {
                    break;
                }
                let type_id = read_u64_le(&out, cursor);
                let file_id = read_u64_le(&out, cursor + 8);
                let type_hex = format!("{type_id:016x}");
                results.push(ArchiveEntryInfo {
                    archive_name: archive_name.to_string(),
                    archive_path: archive_path_str.clone(),
                    file_hash: format!("{file_id:016x}"),
                    type_hash: type_hex.clone(),
                    type_name: lookup_stingray_type(&type_hex).to_string(),
                    offset: 0,
                    size: 0,
                    gpu_offset: 0,
                    gpu_size: 0,
                    stream_offset: 0,
                    stream_size: 0,
                    is_patch,
                });
                cursor += 16;
            }
        }
    }

    results
}

#[tauri::command]
fn detect_hd2_data_dir() -> Option<String> {
    let candidates = [
        r"C:\Program Files (x86)\Steam\steamapps\common\Helldivers 2\data",
        r"D:\SteamLibrary\steamapps\common\Helldivers 2\data",
        r"E:\SteamLibrary\steamapps\common\Helldivers 2\data",
        r"F:\SteamLibrary\steamapps\common\Helldivers 2\data",
        r"G:\SteamLibrary\steamapps\common\Helldivers 2\data",
    ];
    for c in candidates {
        if Path::new(c).is_dir() {
            return Some(c.to_string());
        }
    }
    None
}

#[tauri::command]
fn scan_hd2_data_dir(data_dir: String) -> Result<GameDataScanResult, String> {
    let root = PathBuf::from(&data_dir);
    if !root.is_dir() {
        return Err(format!("Directory does not exist: {data_dir}"));
    }

    let mut archives = Vec::new();
    let mut entries = Vec::new();
    let mut patch_count = 0usize;

    let read_dir = fs::read_dir(&root).map_err(|e| format!("Failed reading folder: {e}"))?;
    let mut file_paths: Vec<PathBuf> = read_dir
        .filter_map(|e| e.ok().map(|ent| ent.path()))
        .filter(|p| p.is_file())
        .collect();
    file_paths.sort();

    for path in file_paths {
        let name = path
            .file_name()
            .and_then(|s| s.to_str())
            .unwrap_or_default()
            .to_string();

        // Skip secondary triad files when enumerating primary archives
        if name.ends_with(".gpu_resources") || name.ends_with(".stream") || name.ends_with(".bak") {
            continue;
        }
        let is_patch = name.contains(".patch_");
        let is_hash_archive = name.len() == 16 && name.chars().all(|c| c.is_ascii_hexdigit());
        if !is_patch && !is_hash_archive {
            continue;
        }

        if is_patch {
            patch_count += 1;
        }
        archives.push(name.clone());

        // Read first 2 MB header TOC slice cleanly without reading multi-GB archive bodies
        if let Ok(prefix) = read_prefix_bytes(&path, 2 * 1024 * 1024) {
            let mut parsed = parse_hd2_toc_records(&name, &path, &prefix, is_patch);
            if parsed.len() > 256 {
                parsed.truncate(256);
            }
            entries.extend(parsed);
        }

        if entries.len() >= 1500 {
            break;
        }
    }

    Ok(GameDataScanResult {
        data_dir,
        archive_count: archives.len(),
        patch_count,
        archives,
        entries,
    })
}

#[tauri::command]
fn extract_stingray_resource(
    archive_path: String,
    offset: u64,
    size: u64,
    gpu_offset: u64,
    gpu_size: u64,
    stream_offset: u64,
    stream_size: u64,
) -> Result<ExtractedStingrayPayload, String> {
    let base = PathBuf::from(&archive_path);
    if !base.is_file() {
        return Err(format!("Archive does not exist: {archive_path}"));
    }

    let main_bytes = read_range_from_file(&base, offset, size)?;
    let gpu_path = PathBuf::from(format!("{archive_path}.gpu_resources"));
    let gpu_bytes = if gpu_size > 0 && gpu_path.is_file() {
        read_range_from_file(&gpu_path, gpu_offset, gpu_size).unwrap_or_default()
    } else {
        Vec::new()
    };

    let stream_path = PathBuf::from(format!("{archive_path}.stream"));
    let stream_bytes = if stream_size > 0 && stream_path.is_file() {
        read_range_from_file(&stream_path, stream_offset, stream_size).unwrap_or_default()
    } else {
        Vec::new()
    };

    Ok(ExtractedStingrayPayload {
        main_b64: B64.encode(&main_bytes),
        gpu_b64: B64.encode(&gpu_bytes),
        stream_b64: B64.encode(&stream_bytes),
    })
}

#[tauri::command]
fn read_binary_file(path: String) -> Result<String, String> {
    let p = PathBuf::from(&path);
    let meta = fs::metadata(&p).map_err(|e| format!("Failed reading metadata for {path}: {e}"))?;
    if meta.len() > 128 * 1024 * 1024 {
        return Err("File exceeds 128 MB direct read limit; extract individual TOC slice instead.".to_string());
    }
    let bytes = fs::read(&p).map_err(|e| format!("Failed reading file {path}: {e}"))?;
    Ok(B64.encode(bytes))
}

#[tauri::command]
fn write_patch_triad(input: PatchTriadWriteInput) -> Result<Vec<String>, String> {
    let dir = PathBuf::from(&input.target_dir);
    fs::create_dir_all(&dir).map_err(|e| format!("Cannot create folder {}: {e}", dir.display()))?;

    let main_bytes = B64.decode(&input.main_b64).map_err(|e| format!("Invalid main_b64: {e}"))?;
    let gpu_bytes = B64.decode(&input.gpu_b64).map_err(|e| format!("Invalid gpu_b64: {e}"))?;
    let stream_bytes = B64.decode(&input.stream_b64).map_err(|e| format!("Invalid stream_b64: {e}"))?;

    let main_path = dir.join(format!("{}.patch_0", input.base_name));
    let gpu_path = dir.join(format!("{}.patch_0.gpu_resources", input.base_name));
    let stream_path = dir.join(format!("{}.patch_0.stream", input.base_name));

    fs::write(&main_path, main_bytes).map_err(|e| format!("Write failed: {e}"))?;
    fs::write(&gpu_path, gpu_bytes).map_err(|e| format!("Write failed: {e}"))?;
    fs::write(&stream_path, stream_bytes).map_err(|e| format!("Write failed: {e}"))?;

    Ok(vec![
        main_path.to_string_lossy().to_string(),
        gpu_path.to_string_lossy().to_string(),
        stream_path.to_string_lossy().to_string(),
    ])
}

#[tauri::command]
async fn pick_folder_dialog(app: tauri::AppHandle, title: Option<String>) -> Result<Option<String>, String> {
    let result = app
        .dialog()
        .file()
        .set_title(title.unwrap_or_else(|| "Select Helldivers 2 Data Folder".to_string()))
        .blocking_pick_folder();
    Ok(result.map(|p| p.to_string()))
}

#[tauri::command]
async fn pick_open_file_dialog(
    app: tauri::AppHandle,
    title: Option<String>,
    filter_name: Option<String>,
    extensions: Option<Vec<String>>,
) -> Result<Option<String>, String> {
    let mut builder = app
        .dialog()
        .file()
        .set_title(title.unwrap_or_else(|| "Open File".to_string()));
    if let Some(exts) = extensions {
        let refs: Vec<&str> = exts.iter().map(|s| s.as_str()).collect();
        builder = builder.add_filter(filter_name.unwrap_or_else(|| "Supported Files".to_string()), &refs);
    }
    let result = builder.blocking_pick_file();
    Ok(result.map(|p| p.to_string()))
}

#[cfg_attr(mobile, tauri::mobile_entry_point)]
pub fn run() {
    tauri::Builder::default()
        .plugin(tauri_plugin_dialog::init())
        .invoke_handler(tauri::generate_handler![
            detect_hd2_data_dir,
            scan_hd2_data_dir,
            extract_stingray_resource,
            read_binary_file,
            write_patch_triad,
            pick_folder_dialog,
            pick_open_file_dialog
        ])
        .run(tauri::generate_context!())
        .expect("error while running Paydex Studio");
}
