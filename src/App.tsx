import React, { useCallback, useEffect, useState } from 'react';
import {
  Archive,
  Film,
  Image as ImageIcon,
  Layers,
  Package,
  Palette,
  Save,
  Upload,
} from 'lucide-react';
import { zipSync, unzipSync } from 'fflate';
import {
  AnimationClipData,
  ExternalLoadedModelPayload,
  GameAssetItem,
  LUTDimensions,
  LUTEntry,
  LUTGrid,
  MappingType,
  ModArchiveFile,
  ModManifest,
  PreviewModelType,
  RowPreset,
  TextureAsset,
} from './types/lut';
import {
  createDefaultAnimations,
  createDefaultLut8x23,
  createDefaultModFiles,
  createDefaultModManifest,
} from './lib/defaultProject';
import { generateProceduralTextures } from './lib/textureGenerators';
import { encodeDdsFloat32, parseDds } from './lib/ddsCodec';
import { encodeExr, parseExr } from './lib/exrCodec';
import {
  batchRecolorLutFiles,
  compileStingrayPatchTriad,
  encodeDdsRgba8,
  encodeStingrayAnimation,
  getPresetLutForCatalogAsset,
  parseDdsToRgba,
  parseStingrayAnimation,
  parseStingrayPatchTriad,
  stingrayTextureToDds,
} from './lib/stingrayEngine';
import {
  HD2_FRIENDLY_CATALOG,
  detectHd2DataFolder,
  extractStingrayResourceNative,
  isTauriDesktop,
  mergeDiskEntriesIntoCatalog,
  pickFolderNative,
  scanHd2DataDirNative,
  writePatchTriadNative,
} from './lib/nativeBridge';
import { LutStudio } from './components/LutStudio';
import { TextureStudio } from './components/TextureStudio';
import { AnimationStudio } from './components/AnimationStudio';
import { ModPackageManager } from './components/ModPackageManager';
import { ArmoryBrowserModal } from './components/ArmoryBrowserModal';

type WorkspaceTab = 'lut' | 'textures' | 'animations' | 'modpack';

interface HistoryChange {
  row: number;
  col: number;
  oldValue: LUTEntry;
  newValue: LUTEntry;
}

interface HistoryCommand {
  description: string;
  changes: HistoryChange[];
}

function triggerDownload(bytes: Uint8Array, filename: string) {
  const blob = new Blob([new Uint8Array(bytes)], { type: 'application/octet-stream' });
  const url = URL.createObjectURL(blob);
  const a = document.createElement('a');
  a.href = url;
  a.download = filename;
  a.click();
  URL.revokeObjectURL(url);
}

const PRESETS_STORAGE_KEY = 'paydex_row_presets_v1';

export function App() {
  const [activeTab, setActiveTab] = useState<WorkspaceTab>('lut');

  const [lut, setLut] = useState<LUTGrid>(() => createDefaultLut8x23());
  const [dimensions, setDimensions] = useState<LUTDimensions>({ rows: 8, cols: 23 });
  const [currentFileName, setCurrentFileName] = useState<string>('b01_tactical_lut.exr');
  const [currentFormat, setCurrentFormat] = useState<'exr' | 'dds'>('exr');
  const [mappingType, setMappingType] = useState<MappingType>('material');
  const [fontSize, setFontSize] = useState<number>(13);

  const [undoStack, setUndoStack] = useState<HistoryCommand[]>([]);
  const [redoStack, setRedoStack] = useState<HistoryCommand[]>([]);

  const [rowPresets, setRowPresets] = useState<Record<string, RowPreset>>(() => {
    try {
      const saved = localStorage.getItem(PRESETS_STORAGE_KEY);
      return saved ? JSON.parse(saved) : {};
    } catch {
      return {};
    }
  });

  const [textures, setTextures] = useState<TextureAsset[]>(() => generateProceduralTextures());
  const [activeTextureId, setActiveTextureId] = useState<string>('tex-id-mask-1');

  const [animations, setAnimations] = useState<AnimationClipData[]>(() => createDefaultAnimations());
  const [activeAnimId, setActiveAnimId] = useState<string>('anim-salute');

  const [modManifest, setModManifest] = useState<ModManifest>(() => createDefaultModManifest());
  const [modFiles, setModFiles] = useState<ModArchiveFile[]>(() => createDefaultModFiles());
  const [activeModLutFileId, setActiveModLutFileId] = useState<string | null>(null);

  const [previewModel, setPreviewModel] = useState<PreviewModelType>('trooper');
  const [activeZoneRow, setActiveZoneRow] = useState<number>(0);

  const [armoryOpen, setArmoryOpen] = useState<boolean>(false);
  const [gameDataDir, setGameDataDir] = useState<string | null>(null);
  const [catalogItems, setCatalogItems] = useState<GameAssetItem[]>(() => HD2_FRIENDLY_CATALOG);
  const [activeCatalogAsset, setActiveCatalogAsset] = useState<GameAssetItem | null>(HD2_FRIENDLY_CATALOG[0]);
  const [externalModel, setExternalModel] = useState<ExternalLoadedModelPayload | null>(null);

  const [toastMsg, setToastMsg] = useState<string | null>(null);
  const [democracyBanner, setDemocracyBanner] = useState<boolean>(false);
  const [isDraggingOver, setIsDraggingOver] = useState<boolean>(false);
  const [pendingDropLut, setPendingDropLut] = useState<{
    lut: LUTGrid;
    dims: LUTDimensions;
    fileName: string;
    format: 'exr' | 'dds';
  } | null>(null);

  const notify = useCallback((msg: string) => {
    setToastMsg(msg);
    setTimeout(() => {
      setToastMsg((cur) => (cur === msg ? null : cur));
    }, 3200);
  }, []);

  useEffect(() => {
    if (!isTauriDesktop()) return;
    let cancelled = false;
    detectHd2DataFolder().then(async (foundDir) => {
      if (!foundDir || cancelled) return;
      setGameDataDir(foundDir);
      try {
        const scan = await scanHd2DataDirNative(foundDir);
        if (cancelled) return;
        setCatalogItems(mergeDiskEntriesIntoCatalog(scan));
        notify(`Connected Helldivers 2 Data (${scan.archiveCount} archives, ${scan.patchCount} patches)`);
      } catch {
        // user can rescan manually
      }
    });
    return () => {
      cancelled = true;
    };
  }, [notify]);

  const cloneGrid = (grid: LUTGrid): LUTGrid => grid.map((row) => row.map((cell) => ({ ...cell })));

  const handleSetPixelChannel = useCallback(
    (row: number, col: number, ch: 0 | 1 | 2 | 3, val: number, desc?: string) => {
      setLut((prev) => {
        if (!prev[row] || !prev[row][col]) return prev;
        const oldVal = { ...prev[row][col] };
        const newVal = { ...oldVal };
        if (ch === 0) newVal.r = val;
        if (ch === 1) newVal.g = val;
        if (ch === 2) newVal.b = val;
        if (ch === 3) newVal.a = val;

        const next = cloneGrid(prev);
        next[row][col] = newVal;
        setUndoStack((u) => [...u.slice(-99), { description: desc || `Edit (${row + 1},${col + 1})`, changes: [{ row, col, oldValue: oldVal, newValue: newVal }] }]);
        setRedoStack([]);
        return next;
      });
    },
    []
  );

  const handleSetPixelValue = useCallback(
    (row: number, col: number, val: LUTEntry, desc?: string) => {
      setLut((prev) => {
        if (!prev[row] || !prev[row][col]) return prev;
        const oldVal = { ...prev[row][col] };
        const next = cloneGrid(prev);
        next[row][col] = { ...val };
        setUndoStack((u) => [...u.slice(-99), { description: desc || `Set (${row + 1},${col + 1})`, changes: [{ row, col, oldValue: oldVal, newValue: { ...val } }] }]);
        setRedoStack([]);
        return next;
      });
    },
    []
  );

  const handleMultiPixelChange = useCallback((changes: HistoryChange[], desc: string) => {
    if (changes.length === 0) return;
    setLut((prev) => {
      const next = cloneGrid(prev);
      for (const ch of changes) {
        if (next[ch.row] && next[ch.row][ch.col]) {
          next[ch.row][ch.col] = { ...ch.newValue };
        }
      }
      return next;
    });
    setUndoStack((u) => [...u.slice(-99), { description: desc, changes }]);
    setRedoStack([]);
  }, []);

  const handleUndo = useCallback(() => {
    setUndoStack((prev) => {
      if (prev.length === 0) return prev;
      const cmd = prev[prev.length - 1];
      setLut((cur) => {
        const next = cloneGrid(cur);
        for (const ch of cmd.changes) {
          if (next[ch.row] && next[ch.row][ch.col]) {
            next[ch.row][ch.col] = { ...ch.oldValue };
          }
        }
        return next;
      });
      setRedoStack((r) => [...r, cmd]);
      return prev.slice(0, -1);
    });
  }, []);

  const handleRedo = useCallback(() => {
    setRedoStack((prev) => {
      if (prev.length === 0) return prev;
      const cmd = prev[prev.length - 1];
      setLut((cur) => {
        const next = cloneGrid(cur);
        for (const ch of cmd.changes) {
          if (next[ch.row] && next[ch.row][ch.col]) {
            next[ch.row][ch.col] = { ...ch.newValue };
          }
        }
        return next;
      });
      setUndoStack((u) => [...u, cmd]);
      return prev.slice(0, -1);
    });
  }, []);

  const handleLoadLutData = useCallback(
    (newLut: LUTGrid, dims: LUTDimensions, fileName: string, format: 'exr' | 'dds') => {
      setLut(cloneGrid(newLut));
      setDimensions(dims);
      setCurrentFileName(fileName);
      setCurrentFormat(format);
      setUndoStack([]);
      setRedoStack([]);
      if (dims.cols === 16) setMappingType('cape');
      else if (dims.cols === 3) setMappingType('pattern');
      else setMappingType('material');
      notify(`Loaded ${fileName} (${dims.rows}×${dims.cols})`);
    },
    [notify]
  );

  const handleCreateNewLut = useCallback(
    (rows: number, cols: number) => {
      const empty: LUTGrid = Array.from({ length: rows }, () =>
        Array.from({ length: cols }, () => ({ r: 0, g: 0, b: 0, a: 0 }))
      );
      handleLoadLutData(empty, { rows, cols }, `new_lut_${rows}x${cols}.${currentFormat}`, currentFormat);
    },
    [currentFormat, handleLoadLutData]
  );

  const handleQuickSave = useCallback(() => {
    const bytes = currentFormat === 'dds' ? encodeDdsFloat32(lut, dimensions) : encodeExr(lut, dimensions, 'half');
    triggerDownload(bytes, currentFileName);
    if (Math.random() < 0.01) {
      setDemocracyBanner(true);
      setTimeout(() => setDemocracyBanner(false), 3000);
    } else {
      notify(`Saved ${currentFileName}`);
    }
  }, [currentFileName, currentFormat, dimensions, lut, notify]);

  const handleSelectGameAsset = useCallback(
    async (item: GameAssetItem) => {
      setActiveCatalogAsset(item);
      setExternalModel(null);
      setPreviewModel(item.previewModel);

      if (item.source === 'preset' || !item.id.startsWith('disk-')) {
        const presetLut = getPresetLutForCatalogAsset(item.id);
        setLut(cloneGrid(presetLut));
        setDimensions({ rows: 8, cols: 23 });
        setCurrentFileName(`${item.lutHash}.exr`);
        setCurrentFormat('exr');
        setMappingType(item.category === 'cape' ? 'cape' : 'material');
        setUndoStack([]);
        setRedoStack([]);
        notify(`Loaded "${item.friendlyName}" in 3D Viewport`);
        return;
      }

      if (item.archivePath && item.size && item.size > 0 && isTauriDesktop()) {
        try {
          const payload = await extractStingrayResourceNative(
            item.archivePath,
            item.offset ?? 0,
            item.size,
            item.gpuOffset ?? 0,
            item.gpuSize ?? 0,
            item.streamOffset ?? 0,
            item.streamSize ?? 0
          );

          if (item.typeName === 'texture' && (payload.gpu.length > 0 || payload.stream.length > 0 || payload.main.length > 0)) {
            try {
              const ddsBytes = stingrayTextureToDds(payload.main, payload.gpu, payload.stream);
              if (!ddsBytes) {
                throw new Error('Archive entry has no mip payload in .gpu_resources or .stream');
              }
              try {
                const decoded = parseDdsToRgba(ddsBytes.buffer.slice(ddsBytes.byteOffset, ddsBytes.byteOffset + ddsBytes.byteLength) as ArrayBuffer);
                const tex: TextureAsset = {
                  id: `tex-hd2-${item.unitHash}`,
                  name: `${item.unitHash}.dds`,
                  category: 'custom',
                  width: decoded.width,
                  height: decoded.height,
                  data: decoded.data,
                  format: decoded.formatLabel,
                  updatedAt: Date.now(),
                };
                setTextures((prev) => [tex, ...prev.filter((t) => t.id !== tex.id)]);
                setActiveTextureId(tex.id);
                setActiveTab('textures');
                notify(`Extracted texture ${item.unitHash}.dds (${decoded.width}×${decoded.height} ${decoded.formatLabel})`);
                return;
              } catch {
                const parsedLut = parseDds(ddsBytes.buffer.slice(ddsBytes.byteOffset, ddsBytes.byteOffset + ddsBytes.byteLength) as ArrayBuffer);
                handleLoadLutData(parsedLut.lut, parsedLut.dimensions, `${item.unitHash}.dds`, 'dds');
                notify(`Extracted float LUT ${item.unitHash}.dds (${parsedLut.dimensions.rows}×${parsedLut.dimensions.cols})`);
                return;
              }
            } catch (texErr) {
              notify(`Could not decode ${item.unitHash}: ${texErr instanceof Error ? texErr.message : String(texErr)}`);
              return;
            }
          }

          if (item.typeName === 'animation' && payload.main.length > 0) {
            const parsedAnim = parseStingrayAnimation(payload.main);
            if (parsedAnim) {
              setAnimations((prev) => [...prev, parsedAnim]);
              setActiveAnimId(parsedAnim.id);
              setActiveTab('animations');
              notify(`Loaded animation "${parsedAnim.name}" from ${item.archiveName}`);
              return;
            }
          }

          notify(`Inspected ${item.typeName ?? 'resource'} ${item.unitHash} (${Math.max(1, Math.round(payload.main.length / 1024))} KB) in ${item.archiveName}`);
        } catch (err) {
          notify(`Extraction failed for ${item.unitHash}: ${err instanceof Error ? err.message : String(err)}`);
        }
      } else {
        notify(`Selected "${item.friendlyName}" (${item.unitHash})`);
      }
    },
    [handleLoadLutData, notify]
  );

  const handleExternalModelLoaded = useCallback((payload: ExternalLoadedModelPayload) => {
    setExternalModel(payload);
    setPreviewModel('custom');
  }, []);

  const handleSavePreset = useCallback(
    (row: number, name: string) => {
      if (!lut[row]) return;
      const next = { ...rowPresets, [name]: { name, entries: lut[row].map((e) => ({ ...e })) } };
      setRowPresets(next);
      try {
        localStorage.setItem(PRESETS_STORAGE_KEY, JSON.stringify(next));
      } catch {
        // ignore storage quota
      }
      notify(`Saved Row Preset "${name}"`);
    },
    [lut, rowPresets, notify]
  );

  const handleApplyPreset = useCallback(
    (targetRow: number, presetName: string) => {
      const preset = rowPresets[presetName];
      if (!preset || !lut[targetRow]) return;
      const changes: HistoryChange[] = [];
      for (let c = 0; c < Math.min(lut[targetRow].length, preset.entries.length); c++) {
        changes.push({ row: targetRow, col: c, oldValue: { ...lut[targetRow][c] }, newValue: { ...preset.entries[c] } });
      }
      handleMultiPixelChange(changes, `Apply preset "${presetName}" to Row ${targetRow + 1}`);
      notify(`Applied "${presetName}" to Row ${targetRow + 1}`);
    },
    [handleMultiPixelChange, lut, notify, rowPresets]
  );

  const handleDeletePreset = useCallback(
    (name: string) => {
      const next = { ...rowPresets };
      delete next[name];
      setRowPresets(next);
      try {
        localStorage.setItem(PRESETS_STORAGE_KEY, JSON.stringify(next));
      } catch {
        // ignore
      }
    },
    [rowPresets]
  );

  const handleUpdateTexture = useCallback((updated: TextureAsset) => {
    setTextures((prev) => prev.map((t) => (t.id === updated.id ? updated : t)));
  }, []);

  const handleAddTexture = useCallback((added: TextureAsset) => {
    setTextures((prev) => [...prev, added]);
    setActiveTextureId(added.id);
  }, []);

  const handleDeleteTexture = useCallback(
    (id: string) => {
      setTextures((prev) => {
        const filtered = prev.filter((t) => t.id !== id);
        if (activeTextureId === id && filtered[0]) setActiveTextureId(filtered[0].id);
        return filtered;
      });
    },
    [activeTextureId]
  );

  const handleLoadLutFromTexture = useCallback(
    (newLut: LUTGrid, dims: LUTDimensions, name: string) => {
      handleLoadLutData(newLut, dims, name, 'exr');
      setActiveTab('lut');
    },
    [handleLoadLutData]
  );

  const handleUpdateAnim = useCallback((clip: AnimationClipData) => {
    setAnimations((prev) => prev.map((a) => (a.id === clip.id ? clip : a)));
  }, []);

  const handleAddAnim = useCallback((clip: AnimationClipData) => {
    setAnimations((prev) => [...prev, clip]);
    setActiveAnimId(clip.id);
  }, []);

  const handleDeleteAnim = useCallback(
    (id: string) => {
      setAnimations((prev) => {
        const filtered = prev.filter((a) => a.id !== id);
        if (activeAnimId === id) setActiveAnimId(filtered[0]?.id ?? '');
        return filtered;
      });
    },
    [activeAnimId]
  );

  const handleCommitStudioToMod = useCallback(
    (target: 'lut' | 'textures' | 'animations') => {
      if (target === 'lut') {
        const bytes = currentFormat === 'dds' ? encodeDdsFloat32(lut, dimensions) : encodeExr(lut, dimensions, 'half');
        setModFiles((prev) => {
          if (activeModLutFileId && prev.some((f) => f.id === activeModLutFileId)) {
            return prev.map((f) =>
              f.id === activeModLutFileId
                ? { ...f, bytes, size: bytes.length, modified: true, meta: `${dimensions.rows}x${dimensions.cols}` }
                : f
            );
          }
          const newId = `mod-lut-${Date.now()}`;
          setActiveModLutFileId(newId);
          return [
            ...prev,
            {
              id: newId,
              path: `luts/${currentFileName}`,
              name: currentFileName,
              kind: currentFormat === 'dds' ? 'lut-dds' : 'lut-exr',
              bytes,
              size: bytes.length,
              modified: true,
              meta: `${dimensions.rows}x${dimensions.cols}`,
            },
          ];
        });
        notify(`Committed ${currentFileName} into Mod Pack`);
      } else if (target === 'textures') {
        setModFiles((prev) => {
          const next = [...prev];
          for (const tex of textures) {
            const ddsName = tex.name.replace(/\.(png|jpg|jpeg|webp)$/i, '.dds');
            const targetPath = `textures/${ddsName}`;
            const bytes = encodeDdsRgba8(tex.width, tex.height, tex.data);
            const idx = next.findIndex((f) => f.id === tex.modFileId || f.path === targetPath);
            if (idx >= 0) {
              next[idx] = { ...next[idx], bytes, size: bytes.length, modified: true };
            } else {
              next.push({
                id: `mod-tex-${tex.id}`,
                path: targetPath,
                name: ddsName,
                kind: 'texture-dds',
                bytes,
                size: bytes.length,
                modified: true,
              });
            }
          }
          return next;
        });
        notify(`Committed ${textures.length} textures into Mod Pack`);
      } else {
        const activeAnim = animations.find((a) => a.id === activeAnimId) ?? animations[0];
        if (!activeAnim) return;
        const stga = encodeStingrayAnimation(activeAnim);
        const safeName = `${activeAnim.name.toLowerCase().replace(/\s+/g, '_')}.animation`;
        setModFiles((prev) => {
          const targetPath = `animations/${safeName}`;
          const idx = prev.findIndex((f) => f.path === targetPath);
          if (idx >= 0) {
            return prev.map((f, i) => (i === idx ? { ...f, bytes: stga, size: stga.length, modified: true } : f));
          }
          return [
            ...prev,
            {
              id: `mod-anim-${Date.now()}`,
              path: targetPath,
              name: safeName,
              kind: 'animation',
              bytes: stga,
              size: stga.length,
              modified: true,
            },
          ];
        });
        notify(`Committed emote "${activeAnim.name}" into Mod Pack`);
      }
    },
    [activeAnimId, activeModLutFileId, animations, currentFileName, currentFormat, dimensions, lut, notify, textures]
  );

  const handleOpenModFileInLutStudio = useCallback(
    (file: ModArchiveFile) => {
      try {
        const res = file.kind === 'lut-dds' ? parseDds(file.bytes.slice().buffer) : parseExr(file.bytes.slice().buffer);
        handleLoadLutData(res.lut, res.dimensions, file.name, file.kind === 'lut-dds' ? 'dds' : 'exr');
        setActiveModLutFileId(file.id);
        setActiveTab('lut');
      } catch (err) {
        notify(`Could not open LUT: ${err instanceof Error ? err.message : String(err)}`);
      }
    },
    [handleLoadLutData, notify]
  );

  const handleOpenModFileInTextureForge = useCallback(
    (file: ModArchiveFile) => {
      if (file.kind === 'texture-dds') {
        try {
          const decoded = parseDdsToRgba(file.bytes.slice().buffer);
          const texAsset: TextureAsset = {
            id: `tex-mod-${file.id}`,
            name: file.name,
            category: 'armor',
            width: decoded.width,
            height: decoded.height,
            data: decoded.data,
            format: decoded.formatLabel,
            updatedAt: Date.now(),
            modFileId: file.id,
          };
          setTextures((prev) => [texAsset, ...prev.filter((t) => t.id !== texAsset.id)]);
          setActiveTextureId(texAsset.id);
          setActiveTab('textures');
        } catch (err) {
          notify(`DDS decode failed: ${err instanceof Error ? err.message : String(err)}`);
        }
      } else {
        const url = URL.createObjectURL(new Blob([new Uint8Array(file.bytes)]));
        const img = new Image();
        img.onload = () => {
          const c = document.createElement('canvas');
          c.width = img.width;
          c.height = img.height;
          const ctx = c.getContext('2d')!;
          ctx.drawImage(img, 0, 0);
          const d = ctx.getImageData(0, 0, img.width, img.height);
          const texAsset: TextureAsset = {
            id: `tex-mod-${file.id}`,
            name: file.name,
            category: 'custom',
            width: img.width,
            height: img.height,
            data: new Uint8ClampedArray(d.data),
            format: 'PNG',
            updatedAt: Date.now(),
            modFileId: file.id,
          };
          setTextures((prev) => [texAsset, ...prev.filter((t) => t.id !== texAsset.id)]);
          setActiveTextureId(texAsset.id);
          setActiveTab('textures');
          URL.revokeObjectURL(url);
        };
        img.src = url;
      }
    },
    [notify]
  );

  const handleOpenModFileInAnimationStudio = useCallback(
    (file: ModArchiveFile) => {
      const parsed = parseStingrayAnimation(file.bytes);
      if (!parsed) {
        notify('Invalid Stingray animation file.');
        return;
      }
      setAnimations((prev) => [...prev, parsed]);
      setActiveAnimId(parsed.id);
      setActiveTab('animations');
    },
    [notify]
  );

  const handleBatchRecolorModLuts = useCallback(
    (hue: number, sat: number, bri: number) => {
      setModFiles((prev) => batchRecolorLutFiles(prev, hue, sat, bri));
      notify('Recolored all LUT files inside Mod Pack');
    },
    [notify]
  );

  const buildEffectiveModFiles = useCallback((): ModArchiveFile[] => {
    if (modFiles.length > 0) return modFiles;
    const lutBytes = currentFormat === 'dds' ? encodeDdsFloat32(lut, dimensions) : encodeExr(lut, dimensions, 'half');
    return [
      {
        id: 'auto-lut',
        path: `luts/${currentFileName}`,
        name: currentFileName,
        kind: currentFormat === 'dds' ? 'lut-dds' : 'lut-exr',
        bytes: lutBytes,
        size: lutBytes.length,
        modified: true,
      },
    ];
  }, [currentFileName, currentFormat, dimensions, lut, modFiles]);

  const handleExportModZip = useCallback(() => {
    const filesToPack = buildEffectiveModFiles();
    const map: Record<string, Uint8Array> = {
      'manifest.json': new TextEncoder().encode(JSON.stringify(modManifest, null, 2)),
    };
    filesToPack.forEach((f) => {
      map[f.path] = f.bytes;
    });
    const zipped = zipSync(map);
    const slug = modManifest.name.toLowerCase().replace(/[^a-z0-9]+/g, '-');
    triggerDownload(zipped, `${slug}.zip`);
    notify(`Exported ${slug}.zip (${filesToPack.length} files)`);
  }, [buildEffectiveModFiles, modManifest, notify]);

  const handleExportPatchTriad = useCallback(async () => {
    const filesToPack = buildEffectiveModFiles();
    const compiled = compileStingrayPatchTriad(modManifest, filesToPack);
    if (isTauriDesktop()) {
      try {
        const targetDir =
          gameDataDir ||
          (await pickFolderNative('Choose Helldivers 2 data/ or output folder for .patch_0'));
        if (targetDir) {
          await writePatchTriadNative(targetDir, compiled.baseName, compiled.main, compiled.gpu, compiled.stream);
          notify(`Wrote ${compiled.baseName}.patch_0 triad directly to ${targetDir}`);
          return;
        }
      } catch (err) {
        notify(`Native patch write failed: ${err instanceof Error ? err.message : String(err)}`);
      }
    }
    const zipBytes = zipSync({
      [`${compiled.baseName}.patch_0`]: compiled.main,
      [`${compiled.baseName}.patch_0.gpu_resources`]: compiled.gpu,
      [`${compiled.baseName}.patch_0.stream`]: compiled.stream,
    });
    triggerDownload(zipBytes, `${compiled.baseName}_patch_0.zip`);
    notify(`Exported ${compiled.baseName}.patch_0 triad`);
  }, [buildEffectiveModFiles, gameDataDir, modManifest, notify]);

  useEffect(() => {
    const onKeyDown = (e: KeyboardEvent) => {
      const target = e.target as HTMLElement | null;
      const inInput = target && ['INPUT', 'TEXTAREA', 'SELECT'].includes(target.tagName);

      if ((e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 's') {
        e.preventDefault();
        handleQuickSave();
        return;
      }
      if (!inInput && (e.ctrlKey || e.metaKey) && e.key.toLowerCase() === 'z') {
        e.preventDefault();
        if (e.shiftKey) handleRedo();
        else handleUndo();
      }
    };
    window.addEventListener('keydown', onKeyDown);
    return () => window.removeEventListener('keydown', onKeyDown);
  }, [handleQuickSave, handleRedo, handleUndo]);

  const handleGlobalDrop = async (e: React.DragEvent) => {
    e.preventDefault();
    setIsDraggingOver(false);
    const files = Array.from(e.dataTransfer.files);
    if (files.length === 0) return;

    const mainPatch = files.find((f) => /\.patch_\d+$/i.test(f.name));
    if (mainPatch) {
      try {
        const gpuFile = files.find((f) => f.name.endsWith('.gpu_resources'));
        const streamFile = files.find((f) => f.name.endsWith('.stream'));
        const extracted = parseStingrayPatchTriad(
          new Uint8Array(await mainPatch.arrayBuffer()),
          gpuFile ? new Uint8Array(await gpuFile.arrayBuffer()) : undefined,
          streamFile ? new Uint8Array(await streamFile.arrayBuffer()) : undefined
        );
        setModFiles((prev) => [...prev, ...extracted]);
        setActiveTab('modpack');
        notify(`Imported ${extracted.length} items from ${mainPatch.name}`);
      } catch (err) {
        notify(`Patch drop failed: ${err instanceof Error ? err.message : String(err)}`);
      }
      return;
    }

    const first = files[0];
    const lower = first.name.toLowerCase();
    try {
      if (lower.endsWith('.glb') || lower.endsWith('.gltf') || lower.endsWith('.fbx') || lower.endsWith('.obj')) {
        const bytes = new Uint8Array(await first.arrayBuffer());
        handleExternalModelLoaded({ name: first.name, bytes });
        setActiveTab('lut');
      } else if (lower.endsWith('.exr')) {
        const res = parseExr(await first.arrayBuffer());
        setPendingDropLut({ lut: res.lut, dims: res.dimensions, fileName: first.name, format: 'exr' });
      } else if (lower.endsWith('.dds')) {
        const buf = await first.arrayBuffer();
        try {
          const res = parseDds(buf);
          setPendingDropLut({ lut: res.lut, dims: res.dimensions, fileName: first.name, format: 'dds' });
        } catch {
          const decoded = parseDdsToRgba(buf);
          const tex: TextureAsset = {
            id: `tex-drop-${Date.now()}`,
            name: first.name,
            category: 'armor',
            width: decoded.width,
            height: decoded.height,
            data: decoded.data,
            format: decoded.formatLabel,
            updatedAt: Date.now(),
          };
          setTextures((prev) => [...prev, tex]);
          setActiveTextureId(tex.id);
          setActiveTab('textures');
        }
      } else if (lower.endsWith('.zip')) {
        const unzipped = unzipSync(new Uint8Array(await first.arrayBuffer()));
        const unpacked: ModArchiveFile[] = Object.entries(unzipped)
          .filter(([p, b]) => b && b.length > 0 && !p.endsWith('/'))
          .map(([p, b], i) => ({
            id: `drop-zip-${Date.now()}-${i}`,
            path: p,
            name: p.split('/').pop() || p,
            kind: p.toLowerCase().endsWith('.exr') ? 'lut-exr' : p.toLowerCase().endsWith('.dds') ? 'texture-dds' : 'unknown',
            bytes: b,
            size: b.length,
            modified: false,
          }));
        setModFiles((prev) => [...prev, ...unpacked]);
        setActiveTab('modpack');
        notify(`Unpacked ${unpacked.length} mod files from ${first.name}`);
      }
    } catch (err) {
      notify(`Could not open ${first.name}: ${err instanceof Error ? err.message : String(err)}`);
    }
  };

  return (
    <div
      className="h-screen w-screen flex flex-col bg-[#0B0D12] text-[#E2E8F0] overflow-hidden"
      onDragOver={(e) => {
        e.preventDefault();
        setIsDraggingOver(true);
      }}
      onDragLeave={(e) => {
        if (e.currentTarget === e.target) setIsDraggingOver(false);
      }}
      onDrop={handleGlobalDrop}
    >
      <header className="shrink-0 h-14 bg-[#10141D] border-b border-white/10 px-4 flex items-center justify-between gap-4">
        <div className="flex items-center gap-2.5 shrink-0">
          <div className="w-7 h-7 rounded bg-[#F5C518] flex items-center justify-center text-[#0B0D12] font-display font-bold text-sm">
            P
          </div>
          <span className="font-display font-bold tracking-wider uppercase text-white text-sm whitespace-nowrap">
            Paydex Studio
          </span>
        </div>

        <nav className="flex items-center gap-1 bg-[#0B0D12] p-1 rounded-lg border border-white/10">
          {[
            { id: 'lut' as const, label: 'Armor & Colors', icon: Palette },
            { id: 'textures' as const, label: 'Textures', icon: ImageIcon },
            { id: 'animations' as const, label: 'Poses & Emotes', icon: Film },
            { id: 'modpack' as const, label: 'Mod Pack', icon: Package },
          ].map((tab) => {
            const Icon = tab.icon;
            const active = activeTab === tab.id;
            return (
              <button
                key={tab.id}
                onClick={() => setActiveTab(tab.id)}
                className={`flex items-center gap-1.5 px-3 py-1.5 rounded text-xs font-semibold whitespace-nowrap shrink-0 transition-colors cursor-pointer ${
                  active ? 'bg-[#F5C518] text-[#0B0D12]' : 'text-[#94A3B8] hover:text-white'
                }`}
              >
                <Icon className="w-3.5 h-3.5" />
                {tab.label}
              </button>
            );
          })}
        </nav>

        <div className="flex items-center gap-2 shrink-0">
          <button
            onClick={handleQuickSave}
            title="Save current LUT (Ctrl+S)"
            className="flex items-center gap-1.5 px-2.5 py-1.5 rounded bg-[#1A202E] hover:bg-[#232b3d] border border-white/10 text-xs font-medium text-white whitespace-nowrap shrink-0 cursor-pointer"
          >
            <Save className="w-3.5 h-3.5 text-[#F5C518]" /> Save LUT
          </button>
          <button
            onClick={handleExportPatchTriad}
            className="flex items-center gap-1.5 px-3 py-1.5 rounded bg-[#F5C518] hover:bg-[#eab308] text-[#0B0D12] text-xs font-bold whitespace-nowrap shrink-0 cursor-pointer"
          >
            <Archive className="w-3.5 h-3.5" /> Export Mod (.patch_0)
          </button>
          <button
            onClick={handleExportModZip}
            title="Export mod as .zip"
            className="flex items-center gap-1 px-2.5 py-1.5 rounded bg-[#1A202E] hover:bg-[#232b3d] border border-white/10 text-xs text-[#CBD5E1] whitespace-nowrap shrink-0 cursor-pointer"
          >
            <Layers className="w-3.5 h-3.5 text-[#38BDF8]" /> .zip
          </button>
        </div>
      </header>

      <main className="flex-1 min-h-0 overflow-hidden">
        {activeTab === 'lut' && (
          <LutStudio
            lut={lut}
            dimensions={dimensions}
            currentFileName={currentFileName}
            currentFormat={currentFormat}
            mappingType={mappingType}
            onMappingTypeChange={setMappingType}
            onSetPixelChannel={handleSetPixelChannel}
            onSetPixelValue={handleSetPixelValue}
            onMultiPixelChange={handleMultiPixelChange}
            onCreateNewLut={handleCreateNewLut}
            onLoadLutData={handleLoadLutData}
            onQuickSave={handleQuickSave}
            canUndo={undoStack.length > 0}
            canRedo={redoStack.length > 0}
            undoCount={undoStack.length}
            redoCount={redoStack.length}
            lastUndoDesc={undoStack[undoStack.length - 1]?.description}
            nextRedoDesc={redoStack[redoStack.length - 1]?.description}
            onUndo={handleUndo}
            onRedo={handleRedo}
            onClearHistory={() => {
              setUndoStack([]);
              setRedoStack([]);
            }}
            rowPresets={rowPresets}
            onSavePreset={handleSavePreset}
            onApplyPreset={handleApplyPreset}
            onDeletePreset={handleDeletePreset}
            textures={textures}
            previewModel={previewModel}
            onPreviewModelChange={setPreviewModel}
            catalogItems={catalogItems}
            gameDataDir={gameDataDir}
            activeCatalogAsset={activeCatalogAsset}
            onSelectGameAsset={handleSelectGameAsset}
            externalModel={externalModel}
            onExternalModelLoaded={handleExternalModelLoaded}
            onOpenArmory={() => setArmoryOpen(true)}
            activeZoneRow={activeZoneRow}
            onSelectZoneRow={setActiveZoneRow}
            fontSize={fontSize}
            onFontSizeChange={setFontSize}
            onNotify={notify}
          />
        )}

        {activeTab === 'textures' && (
          <TextureStudio
            textures={textures}
            activeTextureId={activeTextureId}
            onSelectTexture={setActiveTextureId}
            onUpdateTexture={handleUpdateTexture}
            onAddTexture={handleAddTexture}
            onDeleteTexture={handleDeleteTexture}
            onLoadLutFromTexture={handleLoadLutFromTexture}
            onCommitTexturesToMod={() => handleCommitStudioToMod('textures')}
            onNotify={notify}
          />
        )}

        {activeTab === 'animations' && (
          <AnimationStudio
            animations={animations}
            activeAnimId={activeAnimId}
            onSelectAnim={setActiveAnimId}
            onUpdateAnim={handleUpdateAnim}
            onAddAnim={handleAddAnim}
            onDeleteAnim={handleDeleteAnim}
            lut={lut}
            textures={textures}
            onCommitAnimToMod={() => handleCommitStudioToMod('animations')}
            onNotify={notify}
          />
        )}

        {activeTab === 'modpack' && (
          <ModPackageManager
            manifest={modManifest}
            onUpdateManifest={setModManifest}
            modFiles={modFiles}
            onAddModFiles={(incoming) => setModFiles((prev) => [...prev, ...incoming])}
            onRenameModFile={(id, newPath) => {
              const name = newPath.split('/').pop() || newPath;
              setModFiles((prev) => prev.map((f) => (f.id === id ? { ...f, path: newPath, name, modified: true } : f)));
            }}
            onDeleteModFile={(id) => {
              setModFiles((prev) => prev.filter((f) => f.id !== id));
              if (activeModLutFileId === id) setActiveModLutFileId(null);
            }}
            onOpenFileInLutStudio={handleOpenModFileInLutStudio}
            onOpenFileInTextureForge={handleOpenModFileInTextureForge}
            onOpenFileInAnimationStudio={handleOpenModFileInAnimationStudio}
            onCommitStudioToMod={handleCommitStudioToMod}
            onBatchRecolorModLuts={handleBatchRecolorModLuts}
            onExportZip={handleExportModZip}
            onExportPatchTriad={handleExportPatchTriad}
            onNotify={notify}
          />
        )}
      </main>

      <ArmoryBrowserModal
        isOpen={armoryOpen}
        onClose={() => setArmoryOpen(false)}
        gameDataDir={gameDataDir}
        onGameDataDirChange={setGameDataDir}
        catalogItems={catalogItems}
        onCatalogItemsChange={setCatalogItems}
        activeAssetId={activeCatalogAsset?.id ?? null}
        onSelectGameAsset={handleSelectGameAsset}
        onLoadExternalModel={handleExternalModelLoaded}
        onNotify={notify}
      />

      {isDraggingOver && (
        <div className="fixed inset-0 z-50 bg-[#0B0D12]/90 border-2 border-dashed border-[#F5C518] flex flex-col items-center justify-center pointer-events-none">
          <Upload className="w-12 h-12 text-[#F5C518] mb-3" />
          <p className="font-display text-xl font-bold uppercase tracking-wider text-white">
            Drop .patch_0 / .GLB / .FBX / .OBJ / BC7 .DDS / .EXR / .ZIP
          </p>
        </div>
      )}

      {pendingDropLut && (
        <div className="fixed inset-0 z-50 bg-black/75 flex items-center justify-center p-4">
          <div className="bg-[#12161F] border border-white/15 rounded-lg max-w-md w-full p-5 space-y-4 shadow-2xl">
            <h3 className="font-display text-lg font-bold text-white">Open Dropped LUT File</h3>
            <p className="text-xs text-[#CBD5E1] leading-relaxed">
              Load <span className="font-mono text-[#F5C518]">{pendingDropLut.fileName}</span> (
              {pendingDropLut.dims.rows}×{pendingDropLut.dims.cols}) into Armor & Colors?
            </p>
            <div className="flex justify-end gap-2">
              <button
                onClick={() => setPendingDropLut(null)}
                className="px-3 py-1.5 rounded bg-[#1A202E] hover:bg-[#242c3f] border border-white/10 text-xs text-white cursor-pointer"
              >
                Cancel
              </button>
              <button
                onClick={() => {
                  handleLoadLutData(pendingDropLut.lut, pendingDropLut.dims, pendingDropLut.fileName, pendingDropLut.format);
                  setActiveTab('lut');
                  setPendingDropLut(null);
                }}
                className="px-3 py-1.5 rounded bg-[#F5C518] hover:bg-[#eab308] text-[#0B0D12] text-xs font-bold cursor-pointer"
              >
                Open LUT
              </button>
            </div>
          </div>
        </div>
      )}

      {toastMsg && (
        <div className="fixed bottom-16 left-1/2 -translate-x-1/2 z-40 px-4 py-2 rounded bg-[#1A202E] border border-[#F5C518]/50 text-xs font-medium text-white shadow-xl pointer-events-none">
          {toastMsg}
        </div>
      )}

      {democracyBanner && (
        <div className="fixed bottom-16 right-4 z-50 px-5 py-3 rounded bg-[#F5C518] text-[#0B0D12] font-display text-base font-bold uppercase tracking-wider shadow-2xl">
          For Democracy! ({currentFileName})
        </div>
      )}
    </div>
  );
}

export default App;
