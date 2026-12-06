import React, { useMemo, useRef, useState } from 'react';
import {
  CheckCircle2,
  ClipboardCopy,
  Download,
  Eye,
  FolderOpen,
  Grid,
  Layers,
  Palette,
  Plus,
  Redo2,
  RotateCcw,
  Save,
  Search,
  Sliders,
  Sparkles,
  Trash2,
  Undo2,
} from 'lucide-react';
import { zipSync } from 'fflate';
import {
  ChannelMapping,
  ColumnMapping,
  ExternalLoadedModelPayload,
  GameAssetCategory,
  GameAssetItem,
  LUTDimensions,
  LUTEntry,
  LUTGrid,
  MappingSchema,
  MappingType,
  MaterialPreset,
  PixelPosition,
  PreviewModelType,
  RowPreset,
  ShaderDebugMode,
  TextureAsset,
} from '../types/lut';
import {
  DEBUG_SHINE_DATA,
  MAPPINGS_8X23,
  ROW_ZONE_LABELS_8X23,
  getMappingsForType,
  isColorColumn,
} from '../data/mappings';
import { encodeDdsFloat32, parseDds } from '../lib/ddsCodec';
import { encodeExr, parseExr } from '../lib/exrCodec';
import { MATERIAL_PRESETS, getPresetLutForCatalogAsset } from '../lib/stingrayEngine';
import { Viewport3D } from './Viewport3D';

interface LutStudioProps {
  lut: LUTGrid;
  dimensions: LUTDimensions;
  currentFileName: string;
  currentFormat: 'exr' | 'dds';
  mappingType: MappingType;
  onMappingTypeChange: (type: MappingType) => void;
  onSetPixelChannel: (row: number, col: number, ch: 0 | 1 | 2 | 3, val: number, desc?: string) => void;
  onSetPixelValue: (row: number, col: number, val: LUTEntry, desc?: string) => void;
  onMultiPixelChange: (
    changes: { row: number; col: number; oldValue: LUTEntry; newValue: LUTEntry }[],
    desc: string
  ) => void;
  onCreateNewLut: (rows: number, cols: number) => void;
  onLoadLutData: (lut: LUTGrid, dims: LUTDimensions, fileName: string, format: 'exr' | 'dds') => void;
  onQuickSave: () => void;
  canUndo: boolean;
  canRedo: boolean;
  undoCount: number;
  redoCount: number;
  lastUndoDesc?: string;
  nextRedoDesc?: string;
  onUndo: () => void;
  onRedo: () => void;
  onClearHistory: () => void;
  rowPresets: Record<string, RowPreset>;
  onSavePreset: (row: number, name: string) => void;
  onApplyPreset: (targetRow: number, presetName: string) => void;
  onDeletePreset: (name: string) => void;
  textures: TextureAsset[];
  previewModel: PreviewModelType;
  onPreviewModelChange: (m: PreviewModelType) => void;
  catalogItems: GameAssetItem[];
  gameDataDir: string | null;
  activeCatalogAsset?: GameAssetItem | null;
  onSelectGameAsset: (item: GameAssetItem) => void;
  externalModel?: ExternalLoadedModelPayload | null;
  onExternalModelLoaded?: (payload: ExternalLoadedModelPayload) => void;
  onOpenArmory?: () => void;
  activeZoneRow: number;
  onSelectZoneRow: (row: number) => void;
  fontSize: number;
  onFontSizeChange: (size: number) => void;
  onNotify: (msg: string) => void;
}

const FRIENDLY_ZONE_NAMES = [
  { name: 'Primary Plates', hint: 'Main chest, helmet shell & greaves' },
  { name: 'Trim & Shoulders', hint: 'Shoulders, crests & decorative trim' },
  { name: 'Undersuit', hint: 'Tactical sleeves, trousers & pouches' },
  { name: 'Visor & Optics', hint: 'Helmet visor glass & rifle scopes' },
  { name: 'Hardware', hint: 'Belt buckles, barrel & backpack frame' },
  { name: 'Glow Strips', hint: 'Chest LEDs, status lights & coils' },
  { name: 'Cape Fabric', hint: 'Full-length flowing cape weave' },
  { name: 'Accents & Wear', hint: 'Forearm markings & weathered edges' },
];

function clamp01(v: number): number {
  return Math.max(0, Math.min(1, Number.isFinite(v) ? v : 0));
}

function rgbToHex(r: number, g: number, b: number): string {
  const toHex = (n: number) =>
    Math.round(clamp01(n) * 255)
      .toString(16)
      .padStart(2, '0');
  return `#${toHex(r)}${toHex(g)}${toHex(b)}`;
}

function hexToRgb(hex: string): [number, number, number] {
  const clean = hex.replace('#', '');
  if (clean.length !== 6) return [0, 0, 0];
  return [
    parseInt(clean.slice(0, 2), 16) / 255,
    parseInt(clean.slice(2, 4), 16) / 255,
    parseInt(clean.slice(4, 6), 16) / 255,
  ];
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

export const LutStudio: React.FC<LutStudioProps> = ({
  lut,
  dimensions,
  currentFileName,
  currentFormat,
  mappingType,
  onMappingTypeChange,
  onSetPixelChannel,
  onSetPixelValue,
  onMultiPixelChange,
  onCreateNewLut,
  onLoadLutData,
  onQuickSave,
  canUndo,
  canRedo,
  undoCount,
  redoCount,
  lastUndoDesc,
  nextRedoDesc,
  onUndo,
  onRedo,
  onClearHistory,
  rowPresets,
  onSavePreset,
  onApplyPreset,
  onDeletePreset,
  textures,
  previewModel,
  onPreviewModelChange,
  catalogItems,
  gameDataDir,
  activeCatalogAsset,
  onSelectGameAsset,
  externalModel,
  onExternalModelLoaded,
  onOpenArmory,
  activeZoneRow,
  onSelectZoneRow,
  fontSize,
  onFontSizeChange,
  onNotify,
}) => {
  const [editorMode, setEditorMode] = useState<'visual' | 'advanced'>('visual');
  const [armoryCategory, setArmoryCategory] = useState<'all' | GameAssetCategory>('all');
  const [armoryQuery, setArmoryQuery] = useState('');
  const [highlightZone, setHighlightZone] = useState(false);
  const [shaderDebugMode, setShaderDebugMode] = useState<ShaderDebugMode>('full');

  const [groupByRows, setGroupByRows] = useState(true);
  const [expandedGroups, setExpandedGroups] = useState<Record<number, boolean>>({ 0: true });
  const [snappedPixel, setSnappedPixel] = useState<PixelPosition | null>(null);
  const [showAlpha, setShowAlpha] = useState(false);
  const [showDebugColumn, setShowDebugColumn] = useState(false);
  const [show3DViewport, setShow3DViewport] = useState(true);
  const [showPixelGrid, setShowPixelGrid] = useState(true);
  const [showPresetsPanel, setShowPresetsPanel] = useState(true);
  const [showScratchPanel, setShowScratchPanel] = useState(true);
  const [showGridInstructions, setShowGridInstructions] = useState(false);

  const [selectionStart, setSelectionStart] = useState<PixelPosition | null>(null);
  const [selectionEnd, setSelectionEnd] = useState<PixelPosition | null>(null);
  const [customSelection, setCustomSelection] = useState<PixelPosition[]>([]);
  const [isRectangular, setIsRectangular] = useState(true);
  const [isDraggingSelect, setIsDraggingSelect] = useState(false);
  const [isRightPainting, setIsRightPainting] = useState(false);
  const [hoveredPixel, setHoveredPixel] = useState<PixelPosition | null>(null);
  const [internalClipboard, setInternalClipboard] = useState<string>('');
  const [scratchPixel, setScratchPixel] = useState<LUTEntry>({ r: 0.9, g: 0.68, b: 0.2, a: 1.0 });

  const [saveRowNum, setSaveRowNum] = useState(1);
  const [applyRowNum, setApplyRowNum] = useState(1);
  const [newPresetName, setNewPresetName] = useState('');
  const [selectedPreset, setSelectedPreset] = useState('');

  const [showNewLutModal, setShowNewLutModal] = useState(false);
  const [newRowsInput, setNewRowsInput] = useState(8);
  const [newColsInput, setNewColsInput] = useState(23);
  const [showDebugConfirmModal, setShowDebugConfirmModal] = useState(false);

  const exrInputRef = useRef<HTMLInputElement | null>(null);
  const ddsInputRef = useRef<HTMLInputElement | null>(null);
  const anyLutInputRef = useRef<HTMLInputElement | null>(null);
  const bulkToExrInputRef = useRef<HTMLInputElement | null>(null);
  const bulkToDdsInputRef = useRef<HTMLInputElement | null>(null);
  const cellRefs = useRef<Record<string, HTMLDivElement | null>>({});

  const filteredCatalog = useMemo(() => {
    const q = armoryQuery.trim().toLowerCase();
    return catalogItems.filter((item) => {
      if (armoryCategory !== 'all' && item.category !== armoryCategory) return false;
      if (q) {
        return (
          item.friendlyName.toLowerCase().includes(q) ||
          item.subtitle.toLowerCase().includes(q) ||
          item.unitHash.toLowerCase().includes(q)
        );
      }
      return true;
    });
  }, [armoryCategory, armoryQuery, catalogItems]);

  const schema: MappingSchema = useMemo(
    () => getMappingsForType(mappingType, dimensions.cols),
    [mappingType, dimensions.cols]
  );

  const safeRowIdx = Math.max(0, Math.min(dimensions.rows - 1, activeZoneRow));
  const activeRow = lut[safeRowIdx] ?? [];

  const bumpOptions = useMemo(() => {
    const ch = MAPPINGS_8X23[2]?.channels.R.options ?? {};
    return Object.entries(ch);
  }, []);

  const applyMaterialPresetToZone = (preset: MaterialPreset) => {
    const row = lut[safeRowIdx];
    if (!row) return;
    const changes: { row: number; col: number; oldValue: LUTEntry; newValue: LUTEntry }[] = [];
    const targetCols: [number, LUTEntry][] = [
      [0, preset.col1],
      [7, preset.col8],
      [10, preset.col11],
      [12, preset.col13],
      [13, preset.col14],
      [21, preset.col22],
    ];
    for (const [colIdx, nextVal] of targetCols) {
      if (colIdx < row.length) {
        changes.push({ row: safeRowIdx, col: colIdx, oldValue: { ...row[colIdx] }, newValue: { ...nextVal } });
      }
    }
    onMultiPixelChange(changes, `Apply "${preset.name}" to ${FRIENDLY_ZONE_NAMES[safeRowIdx]?.name ?? `Zone ${safeRowIdx + 1}`}`);
    onNotify(`Applied "${preset.name}" to ${FRIENDLY_ZONE_NAMES[safeRowIdx]?.name ?? `Zone ${safeRowIdx + 1}`}`);
  };

  const resetActiveArmorLook = () => {
    const baseGrid = getPresetLutForCatalogAsset(activeCatalogAsset?.id ?? 'hd2-b01-tactical');
    const changes: { row: number; col: number; oldValue: LUTEntry; newValue: LUTEntry }[] = [];
    for (let r = 0; r < Math.min(baseGrid.length, lut.length); r++) {
      for (let c = 0; c < Math.min(baseGrid[r].length, lut[r].length); c++) {
        changes.push({ row: r, col: c, oldValue: { ...lut[r][c] }, newValue: { ...baseGrid[r][c] } });
      }
    }
    onMultiPixelChange(changes, 'Reset armor look to default');
    onNotify(`Reset "${activeCatalogAsset?.friendlyName ?? currentFileName}" to default finish`);
  };

  const handleZonePrimaryColor = (hex: string) => {
    const [r, g, b] = hexToRgb(hex);
    const old = activeRow[0] ?? { r: 0.25, g: 0.25, b: 0.25, a: 0 };
    onSetPixelValue(safeRowIdx, 0, { ...old, r, g, b }, `Paint ${FRIENDLY_ZONE_NAMES[safeRowIdx]?.name ?? 'Zone'} ${hex}`);
  };

  const handleZoneRoughness = (rough01: number) => {
    onSetPixelChannel(safeRowIdx, 10, 0, rough01, 'Adjust matte / gloss');
  };

  const handleZoneMetalness = (metal01: number) => {
    const old = activeRow[7] ?? { r: 0, g: 0, b: 0, a: 0 };
    onSetPixelValue(
      safeRowIdx,
      7,
      { r: metal01, g: metal01, b: metal01, a: metal01 },
      'Adjust metalness'
    );
    if (old.r !== metal01) {
      // synced across mask 3 channels
    }
  };

  const handleZoneEmissive = (glow0to6: number) => {
    const cur1 = activeRow[0] ?? { r: 0.2, g: 0.2, b: 0.2, a: 0 };
    const changes: { row: number; col: number; oldValue: LUTEntry; newValue: LUTEntry }[] = [];
    if (glow0to6 > 0 && Math.round(cur1.a) === 1) {
      changes.push({ row: safeRowIdx, col: 0, oldValue: { ...cur1 }, newValue: { ...cur1, a: 0 } });
    }
    const cur14 = activeRow[13] ?? { r: 0, g: 0, b: 0, a: 0 };
    changes.push({ row: safeRowIdx, col: 13, oldValue: { ...cur14 }, newValue: { ...cur14, r: glow0to6 } });
    onMultiPixelChange(changes, 'Adjust glow strength');
  };

  const handleZoneEdgeWear = (enabled: boolean) => {
    const cur1 = activeRow[0] ?? { r: 0.25, g: 0.25, b: 0.25, a: 0 };
    const cur13 = activeRow[12] ?? { r: 0.9, g: 0.75, b: 0.25, a: 0 };
    const changes: { row: number; col: number; oldValue: LUTEntry; newValue: LUTEntry }[] = [
      { row: safeRowIdx, col: 0, oldValue: { ...cur1 }, newValue: { ...cur1, a: enabled ? 1.0 : 0.0 } },
      { row: safeRowIdx, col: 12, oldValue: { ...cur13 }, newValue: { ...cur13, a: enabled ? Math.max(0.45, cur13.a) : 0.0 } },
    ];
    onMultiPixelChange(changes, enabled ? 'Enable edge wear' : 'Disable edge wear');
  };

  const handleZoneCamo = (enabled: boolean) => {
    const cur1 = activeRow[0] ?? { r: 0.25, g: 0.25, b: 0.25, a: 0 };
    const cur17 = activeRow[16] ?? { r: 0.28, g: 0.34, b: 0.22, a: 0 };
    const cur18 = activeRow[17] ?? { r: 0.14, g: 0.16, b: 0.12, a: 0 };
    const cur22 = activeRow[21] ?? { r: 220, g: 1, b: 1, a: -1 };
    const changes: { row: number; col: number; oldValue: LUTEntry; newValue: LUTEntry }[] = [
      { row: safeRowIdx, col: 0, oldValue: { ...cur1 }, newValue: { ...cur1, a: enabled ? 2.0 : 0.0 } },
      { row: safeRowIdx, col: 16, oldValue: { ...cur17 }, newValue: enabled ? { r: 0.28, g: 0.35, b: 0.2, a: 0 } : cur17 },
      { row: safeRowIdx, col: 17, oldValue: { ...cur18 }, newValue: enabled ? { r: 0.14, g: 0.16, b: 0.12, a: 0 } : cur18 },
      { row: safeRowIdx, col: 21, oldValue: { ...cur22 }, newValue: { r: 240, g: 1, b: 1.5, a: enabled ? 1 : -1 } },
    ];
    onMultiPixelChange(changes, enabled ? 'Enable camo pattern' : 'Disable camo pattern');
  };

  const isSelected = (row: number, col: number): boolean => {
    if (isRectangular) {
      if (!selectionStart || !selectionEnd) return false;
      const minR = Math.min(selectionStart.row, selectionEnd.row);
      const maxR = Math.max(selectionStart.row, selectionEnd.row);
      const minC = Math.min(selectionStart.col, selectionEnd.col);
      const maxC = Math.max(selectionStart.col, selectionEnd.col);
      return row >= minR && row <= maxR && col >= minC && col <= maxC;
    }
    return customSelection.some((p) => p.row === row && p.col === col);
  };

  const handleOpenAnyLut = async (file: File) => {
    try {
      const buf = await file.arrayBuffer();
      const lower = file.name.toLowerCase();
      if (lower.endsWith('.exr')) {
        const res = parseExr(buf);
        onLoadLutData(res.lut, res.dimensions, file.name, 'exr');
      } else if (lower.endsWith('.dds')) {
        const res = parseDds(buf);
        onLoadLutData(res.lut, res.dimensions, file.name, 'dds');
      } else {
        onNotify('Unsupported file type. Select a .EXR or .DDS LUT file.');
      }
    } catch (err) {
      onNotify(`Load failed: ${err instanceof Error ? err.message : String(err)}`);
    }
  };

  const handleOpenExr = async (file: File) => {
    try {
      const res = parseExr(await file.arrayBuffer());
      onLoadLutData(res.lut, res.dimensions, file.name, 'exr');
    } catch (err) {
      onNotify(`EXR error: ${err instanceof Error ? err.message : String(err)}`);
    }
  };

  const handleOpenDds = async (file: File) => {
    try {
      const res = parseDds(await file.arrayBuffer());
      onLoadLutData(res.lut, res.dimensions, file.name, 'dds');
    } catch (err) {
      onNotify(`DDS error: ${err instanceof Error ? err.message : String(err)}`);
    }
  };

  const handleBulkConvert = async (files: FileList, targetFormat: 'exr' | 'dds') => {
    const outZip: Record<string, Uint8Array> = {};
    let count = 0;
    for (const file of Array.from(files)) {
      try {
        const buf = await file.arrayBuffer();
        const parsed = file.name.toLowerCase().endsWith('.exr') ? parseExr(buf) : parseDds(buf);
        const outName = file.name.replace(/\.(exr|dds)$/i, `.${targetFormat}`);
        outZip[outName] =
          targetFormat === 'dds'
            ? encodeDdsFloat32(parsed.lut, parsed.dimensions)
            : encodeExr(parsed.lut, parsed.dimensions, 'half');
        count++;
      } catch {
        // skip invalid file
      }
    }
    if (count === 0) {
      onNotify('No valid LUT files converted.');
      return;
    }
    triggerDownload(zipSync(outZip), `converted_luts_${targetFormat}.zip`);
    onNotify(`Converted ${count} LUT files to ${targetFormat.toUpperCase()}`);
  };

  const handlePixelClick = (row: number, col: number, ctrl: boolean, shift: boolean) => {
    setSnappedPixel({ row, col });
    onSelectZoneRow(row);
    setExpandedGroups((prev) => ({ ...prev, [groupByRows ? row : col]: true }));

    if (ctrl) {
      setIsRectangular(false);
      setCustomSelection((prev) => {
        const exists = prev.some((p) => p.row === row && p.col === col);
        return exists ? prev.filter((p) => !(p.row === row && p.col === col)) : [...prev, { row, col }];
      });
    } else if (shift && selectionStart) {
      setIsRectangular(true);
      setSelectionEnd({ row, col });
    } else {
      setIsRectangular(true);
      setSelectionStart({ row, col });
      setSelectionEnd({ row, col });
      setCustomSelection([]);
    }

    const key = groupByRows ? `row-${row}-${col}` : `col-${col}-${row}`;
    setTimeout(() => cellRefs.current[key]?.scrollIntoView({ behavior: 'smooth', block: 'nearest' }), 40);
  };

  const handleCopySelection = () => {
    const coords: PixelPosition[] = [];
    for (let r = 0; r < dimensions.rows; r++) {
      for (let c = 0; c < dimensions.cols; c++) {
        if (isSelected(r, c)) coords.push({ row: r, col: c });
      }
    }
    if (coords.length === 0) return;

    const minR = Math.min(...coords.map((p) => p.row));
    const maxR = Math.max(...coords.map((p) => p.row));
    const minC = Math.min(...coords.map((p) => p.col));
    const maxC = Math.max(...coords.map((p) => p.col));

    const rowsText: string[] = [];
    for (let r = minR; r <= maxR; r++) {
      const cells: string[] = [];
      for (let c = minC; c <= maxC; c++) {
        if (isSelected(r, c)) {
          const e = lut[r][c];
          cells.push(`(${e.r.toFixed(4)},${e.g.toFixed(4)},${e.b.toFixed(4)},${e.a.toFixed(4)})`);
        } else {
          cells.push('');
        }
      }
      rowsText.push(cells.join('\t'));
    }
    const text = rowsText.join('\n');
    setInternalClipboard(text);
    navigator.clipboard?.writeText(text).catch(() => {});
    onNotify(`Copied ${coords.length} pixel(s)`);
  };

  const handlePasteSelection = () => {
    if (!internalClipboard || !selectionStart) return;
    const lines = internalClipboard.split('\n');
    const changes: { row: number; col: number; oldValue: LUTEntry; newValue: LUTEntry }[] = [];
    lines.forEach((line, rOff) => {
      line.split('\t').forEach((cellStr, cOff) => {
        const m = cellStr.match(/\(([-\d.]+),([-\d.]+),([-\d.]+),([-\d.]+)\)/);
        if (!m) return;
        const r = selectionStart.row + rOff;
        const c = selectionStart.col + cOff;
        if (r < dimensions.rows && c < dimensions.cols) {
          changes.push({
            row: r,
            col: c,
            oldValue: { ...lut[r][c] },
            newValue: { r: parseFloat(m[1]), g: parseFloat(m[2]), b: parseFloat(m[3]), a: parseFloat(m[4]) },
          });
        }
      });
    });
    if (changes.length > 0) {
      onMultiPixelChange(changes, `Paste ${changes.length} pixels`);
      onNotify(`Pasted ${changes.length} pixel(s)`);
    }
  };

  const applyDebugShine = () => {
    const changes: { row: number; col: number; oldValue: LUTEntry; newValue: LUTEntry }[] = [];
    for (let r = 0; r < dimensions.rows; r++) {
      const dbg = DEBUG_SHINE_DATA[r % DEBUG_SHINE_DATA.length];
      for (let c = 0; c < dimensions.cols; c++) {
        const oldVal = lut[r][c];
        let nextVal: LUTEntry = { r: 0, g: 0, b: 0, a: 0 };
        if (c === 0) nextVal = { ...dbg, a: 0 };
        else if (c === 10) nextVal = { r: 0.4, g: 0, b: 0, a: 0 };
        else if (c === 21) nextVal = { r: 0, g: 0, b: 0, a: -1 };
        changes.push({ row: r, col: c, oldValue: { ...oldVal }, newValue: nextVal });
      }
    }
    onMultiPixelChange(changes, 'Color-Code Parts (Debug Zone Shine)');
    setShowDebugConfirmModal(false);
    onNotify('Applied Color-Code Parts to 3D armor');
  };

  const renderChannelControl = (row: number, colIdx: number, chKey: 'R' | 'G' | 'B' | 'A', mapping: ChannelMapping, value: number) => {
    const chIdx = chKey === 'R' ? 0 : chKey === 'G' ? 1 : chKey === 'B' ? 2 : 3;
    if (mapping.type === 'disabled') {
      return (
        <div key={chKey} className="flex items-center justify-between text-[11px] text-[#64748B] py-1">
          <span className="font-mono w-5">{chKey}</span>
          <span>Disabled</span>
        </div>
      );
    }
    if (mapping.type === 'dropdown' && mapping.options) {
      const strVal = String(Math.round(value));
      return (
        <div key={chKey} className="flex items-center gap-2 py-0.5">
          <span className="font-mono text-[11px] font-bold w-4 text-[#F5C518]">{chKey}</span>
          <select
            value={mapping.options[strVal] ? strVal : Object.keys(mapping.options)[0]}
            onChange={(e) => onSetPixelChannel(row, colIdx, chIdx, parseFloat(e.target.value), `Row ${row + 1} Col ${colIdx + 1} ${chKey}`)}
            className="flex-1 bg-[#0D1017] border border-white/10 rounded px-2 py-1 text-xs text-white focus:border-[#F5C518] focus:outline-none"
          >
            {Object.entries(mapping.options).map(([k, label]) => (
              <option key={k} value={k}>
                {k}: {label}
              </option>
            ))}
          </select>
        </div>
      );
    }
    const min = mapping.min ?? 0;
    const max = mapping.max ?? 1;
    const step = max - min <= 0.1 ? 0.001 : max - min <= 2 ? 0.01 : 0.1;
    return (
      <div key={chKey} className="flex items-center gap-2 py-0.5">
        <span
          className={`font-mono text-[11px] font-bold w-4 ${
            chKey === 'R' ? 'text-rose-400' : chKey === 'G' ? 'text-emerald-400' : chKey === 'B' ? 'text-sky-400' : 'text-slate-300'
          }`}
        >
          {chKey}
        </span>
        <input
          type="range"
          min={min}
          max={max}
          step={step}
          value={Math.max(min, Math.min(max, value))}
          onChange={(e) => onSetPixelChannel(row, colIdx, chIdx, parseFloat(e.target.value), `Row ${row + 1} Col ${colIdx + 1} ${chKey}`)}
          className="flex-1 accent-[#F5C518] cursor-pointer h-1.5"
        />
        <input
          type="number"
          step={step}
          value={Number.isFinite(value) ? Number(value.toFixed(4)) : 0}
          onChange={(e) => onSetPixelChannel(row, colIdx, chIdx, parseFloat(e.target.value) || 0, `Row ${row + 1} Col ${colIdx + 1} ${chKey}`)}
          className="w-16 bg-[#0D1017] border border-white/10 rounded px-1.5 py-0.5 font-mono tabular-nums text-[11px] text-white text-right"
        />
      </div>
    );
  };

  const renderSemanticCell = (row: number, colIdx: number) => {
    const col1Based = colIdx + 1;
    const colMeta: ColumnMapping | undefined = schema[col1Based];
    if (!showDebugColumn && colMeta?.name === 'Unknown') return null;

    const entry = lut[row]?.[colIdx] ?? { r: 0, g: 0, b: 0, a: 0 };
    const isSnapped = snappedPixel?.row === row && snappedPixel?.col === colIdx;
    const isColorCol = isColorColumn(col1Based, mappingType);
    const cellKey = groupByRows ? `row-${row}-${colIdx}` : `col-${colIdx}-${row}`;

    return (
      <div
        key={cellKey}
        ref={(el) => {
          cellRefs.current[cellKey] = el;
        }}
        className={`rounded border p-2.5 transition-colors ${
          isSnapped ? 'border-[#F5C518] bg-[#F5C518]/5' : 'border-white/10 bg-[#141923]'
        }`}
      >
        <div className="flex items-center justify-between gap-2 mb-1.5">
          <div className="min-w-0">
            <span className="text-xs font-semibold text-white">
              {groupByRows ? `Col ${col1Based}` : `Row ${row + 1}`} — {colMeta?.name ?? `Column ${col1Based}`}
            </span>
          </div>
          {isColorCol && (
            <input
              type="color"
              value={rgbToHex(entry.r, entry.g, entry.b)}
              onChange={(e) => {
                const [r, g, b] = hexToRgb(e.target.value);
                onSetPixelValue(row, colIdx, { ...entry, r, g, b }, `Color pick Row ${row + 1} Col ${col1Based}`);
              }}
              className="w-6 h-5 rounded border border-white/20 bg-transparent cursor-pointer"
            />
          )}
        </div>
        {renderChannelControl(row, colIdx, 'R', colMeta?.channels.R ?? { type: 'slider', min: -25, max: 25, description: '' }, entry.r)}
        {renderChannelControl(row, colIdx, 'G', colMeta?.channels.G ?? { type: 'slider', min: -25, max: 25, description: '' }, entry.g)}
        {renderChannelControl(row, colIdx, 'B', colMeta?.channels.B ?? { type: 'slider', min: -25, max: 25, description: '' }, entry.b)}
        {renderChannelControl(row, colIdx, 'A', colMeta?.channels.A ?? { type: 'slider', min: -25, max: 25, description: '' }, entry.a)}
      </div>
    );
  };

  const zoneCol1 = activeRow[0] ?? { r: 0.25, g: 0.28, b: 0.32, a: 0 };
  const zoneCol2 = activeRow[1] ?? { r: 23, g: 0.72, b: 0, a: 0 };
  const zoneCol8 = activeRow[7] ?? { r: 0.25, g: 0.25, b: 0.25, a: 0.25 };
  const zoneCol11 = activeRow[10] ?? { r: 0.4, g: 0, b: 0, a: 0 };
  const zoneCol13 = activeRow[12] ?? { r: 0.9, g: 0.75, b: 0.25, a: 0 };
  const zoneCol14 = activeRow[13] ?? { r: 0, g: 0, b: 0, a: 0 };
  const zoneCol22 = activeRow[21] ?? { r: 0, g: 0, b: 0, a: -1 };

  const activeZoneHex = rgbToHex(zoneCol1.r, zoneCol1.g, zoneCol1.b);
  const activeRoughness = clamp01(zoneCol11.r > 1 ? zoneCol11.r / 10 : zoneCol11.r);
  const activeMetalness = clamp01((zoneCol8.r + zoneCol8.g + zoneCol8.b + zoneCol8.a) * 0.25);
  const activeEmissive = Math.max(0, Math.min(0.06, zoneCol14.r));
  const activeBumpIdx = String(Math.max(0, Math.min(25, Math.round(zoneCol2.r))));
  const edgeWearEnabled = Math.round(zoneCol1.a) === 1;
  const camoEnabled = zoneCol22.a >= 0 && Math.abs(zoneCol1.a) > 0.5;
  const activeZoneMeta = FRIENDLY_ZONE_NAMES[safeRowIdx] ?? {
    name: `Zone ${safeRowIdx + 1}`,
    hint: 'Custom LUT Material Zone',
  };

  return (
    <div className="flex flex-col h-full min-h-0" style={{ fontSize: `${fontSize}px` }}>
      <input
        ref={anyLutInputRef}
        type="file"
        accept=".exr,.dds"
        className="hidden"
        onChange={(e) => e.target.files?.[0] && handleOpenAnyLut(e.target.files[0])}
      />
      <input
        ref={exrInputRef}
        type="file"
        accept=".exr"
        className="hidden"
        onChange={(e) => e.target.files?.[0] && handleOpenExr(e.target.files[0])}
      />
      <input
        ref={ddsInputRef}
        type="file"
        accept=".dds"
        className="hidden"
        onChange={(e) => e.target.files?.[0] && handleOpenDds(e.target.files[0])}
      />
      <input
        ref={bulkToExrInputRef}
        type="file"
        accept=".dds"
        multiple
        className="hidden"
        onChange={(e) => e.target.files && handleBulkConvert(e.target.files, 'exr')}
      />
      <input
        ref={bulkToDdsInputRef}
        type="file"
        accept=".exr"
        multiple
        className="hidden"
        onChange={(e) => e.target.files && handleBulkConvert(e.target.files, 'dds')}
      />

      {editorMode === 'advanced' && (
        <div className="shrink-0 bg-[#12161F] border-b border-white/10 px-3 py-2 flex flex-wrap items-center justify-between gap-2">
          <div className="flex items-center gap-2 flex-wrap">
            <button
              onClick={() => setEditorMode('visual')}
              className="flex items-center gap-1.5 px-2.5 py-1.5 rounded text-xs font-semibold bg-[#F5C518] text-[#0B0D12] hover:bg-[#eab308] cursor-pointer"
            >
              <Sparkles className="w-3.5 h-3.5" /> Back to Visual Studio
            </button>
            <button
              onClick={() => anyLutInputRef.current?.click()}
              className="px-2.5 py-1.5 rounded bg-[#1A202E] hover:bg-[#242c3f] border border-white/10 text-xs text-white cursor-pointer"
            >
              Open .EXR / .DDS
            </button>
            <button
              onClick={onQuickSave}
              className="px-2.5 py-1.5 rounded bg-[#1A202E] hover:bg-[#242c3f] border border-white/10 text-xs text-[#F5C518] font-medium cursor-pointer"
            >
              Quick Save ({currentFormat.toUpperCase()})
            </button>
            <button
              onClick={() => triggerDownload(encodeExr(lut, dimensions, 'half'), currentFileName.replace(/\.(exr|dds)$/i, '.exr'))}
              className="px-2.5 py-1.5 rounded bg-[#1A202E] hover:bg-[#242c3f] border border-white/10 text-xs text-white cursor-pointer"
            >
              Save .EXR
            </button>
            <button
              onClick={() => triggerDownload(encodeDdsFloat32(lut, dimensions), currentFileName.replace(/\.(exr|dds)$/i, '.dds'))}
              className="px-2.5 py-1.5 rounded bg-[#1A202E] hover:bg-[#242c3f] border border-white/10 text-xs text-white cursor-pointer"
            >
              Save .DDS
            </button>
            <button
              onClick={() => setShowNewLutModal(true)}
              className="px-2.5 py-1.5 rounded bg-[#1A202E] hover:bg-[#242c3f] border border-white/10 text-xs text-white cursor-pointer"
            >
              New LUT
            </button>
            <button
              onClick={() => bulkToDdsInputRef.current?.click()}
              className="px-2 py-1.5 rounded bg-[#1A202E] hover:bg-[#242c3f] border border-white/10 text-[11px] text-[#94A3B8] hover:text-white cursor-pointer"
            >
              Bulk EXR → DDS
            </button>
            <button
              onClick={() => bulkToExrInputRef.current?.click()}
              className="px-2 py-1.5 rounded bg-[#1A202E] hover:bg-[#242c3f] border border-white/10 text-[11px] text-[#94A3B8] hover:text-white cursor-pointer"
            >
              Bulk DDS → EXR
            </button>
          </div>
          <div className="flex items-center gap-2 text-xs">
            <select
              value={mappingType}
              onChange={(e) => onMappingTypeChange(e.target.value as MappingType)}
              className="bg-[#0D1017] border border-white/10 rounded px-2 py-1 text-white"
            >
              <option value="material">8×23 Material</option>
              <option value="cape">5×16 Cape</option>
              <option value="pattern">1×3 Pattern</option>
            </select>
            <button
              onClick={onUndo}
              disabled={!canUndo}
              title={lastUndoDesc}
              className="px-2 py-1 rounded bg-[#1A202E] border border-white/10 disabled:opacity-40 cursor-pointer"
            >
              Undo ({undoCount})
            </button>
            <button
              onClick={onRedo}
              disabled={!canRedo}
              title={nextRedoDesc}
              className="px-2 py-1 rounded bg-[#1A202E] border border-white/10 disabled:opacity-40 cursor-pointer"
            >
              Redo ({redoCount})
            </button>
          </div>
        </div>
      )}

      {editorMode === 'visual' ? (
        <div className="flex-1 min-h-0 grid grid-cols-1 xl:grid-cols-12 gap-3 p-3 overflow-hidden">
          {/* LEFT: 1. PICK ARMOR / GEAR */}
          <aside className="xl:col-span-3 flex flex-col min-h-0 bg-[#12161F] border border-white/10 rounded-lg overflow-hidden">
            <div className="px-3.5 py-2.5 border-b border-white/10 flex items-center justify-between gap-2">
              <div className="flex items-center gap-2 min-w-0">
                <Palette className="w-4 h-4 text-[#F5C518] shrink-0" />
                <h2 className="font-display text-sm font-bold uppercase tracking-wider text-white truncate">
                  1. Pick Armor / Gear
                </h2>
              </div>
              {onOpenArmory && (
                <button
                  onClick={onOpenArmory}
                  className="flex items-center gap-1 px-2 py-1 rounded text-[11px] font-medium bg-[#1A202E] hover:bg-[#232b3d] border border-white/10 text-[#CBD5E1] cursor-pointer shrink-0 whitespace-nowrap"
                >
                  <FolderOpen className="w-3 h-3 text-[#F5C518]" />
                  {gameDataDir ? 'Game Connected' : 'Game Folder'}
                </button>
              )}
            </div>

            <div className="p-2.5 border-b border-white/10 space-y-2 shrink-0">
              <div className="relative">
                <Search className="w-3.5 h-3.5 text-[#64748B] absolute left-2.5 top-2.5" />
                <input
                  type="text"
                  aria-label="Search armor or weapon"
                  value={armoryQuery}
                  onChange={(e) => setArmoryQuery(e.target.value)}
                  placeholder="Search armor, helmet, weapon..."
                  className="w-full bg-[#0D1017] border border-white/10 rounded pl-8 pr-2.5 py-1.5 text-xs text-white placeholder-[#64748B] focus:border-[#F5C518] focus:outline-none"
                />
              </div>
              <div className="flex flex-wrap gap-1">
                {(
                  [
                    { id: 'all', label: 'All' },
                    { id: 'armor', label: 'Armor' },
                    { id: 'helmet', label: 'Helmets' },
                    { id: 'cape', label: 'Capes' },
                    { id: 'weapon', label: 'Weapons' },
                  ] as const
                ).map((cat) => (
                  <button
                    key={cat.id}
                    onClick={() => setArmoryCategory(cat.id)}
                    className={`px-2 py-1 rounded text-[11px] font-medium cursor-pointer transition-colors ${
                      armoryCategory === cat.id
                        ? 'bg-[#F5C518] text-[#0B0D12] font-bold'
                        : 'bg-[#1A202E] text-[#94A3B8] hover:text-white'
                    }`}
                  >
                    {cat.label}
                  </button>
                ))}
              </div>
            </div>

            <div className="flex-1 min-h-0 overflow-y-auto p-2 space-y-1.5">
              {filteredCatalog.map((item) => {
                const isActive = activeCatalogAsset?.id === item.id;
                return (
                  <button
                    key={item.id}
                    onClick={() => onSelectGameAsset(item)}
                    className={`w-full text-left flex items-center gap-2.5 p-2 rounded border transition-colors cursor-pointer ${
                      isActive
                        ? 'bg-[#F5C518]/10 border-[#F5C518] text-white'
                        : 'bg-[#0E1219] border-white/5 hover:border-white/20 text-[#CBD5E1]'
                    }`}
                  >
                    <div className="w-6 h-6 rounded shrink-0 border border-white/20 overflow-hidden flex flex-col">
                      <div className="h-3.5 w-full" style={{ backgroundColor: item.swatchPrimary }} />
                      <div className="h-2.5 w-full" style={{ backgroundColor: item.swatchSecondary }} />
                    </div>
                    <div className="min-w-0 flex-1">
                      <div className="text-xs font-semibold text-white truncate">{item.friendlyName}</div>
                      <div className="text-[11px] text-[#94A3B8] truncate">{item.subtitle}</div>
                    </div>
                  </button>
                );
              })}
            </div>
          </aside>

          {/* CENTER: 3D VIEWPORT */}
          <div className="xl:col-span-6 min-h-[460px] flex flex-col">
            <Viewport3D
              lut={lut}
              textures={textures}
              modelType={previewModel}
              onModelTypeChange={onPreviewModelChange}
              activeCatalogAsset={activeCatalogAsset}
              externalModel={externalModel}
              onExternalModelLoaded={onExternalModelLoaded}
              onOpenArmory={onOpenArmory}
              activeZoneRow={safeRowIdx}
              highlightActiveZone={highlightZone}
              onSelectZoneRow={(z) => onSelectZoneRow(z)}
              shaderDebugMode={shaderDebugMode}
              onShaderDebugModeChange={setShaderDebugMode}
              onNotify={onNotify}
            />
          </div>

          {/* RIGHT: 2. MATERIAL STYLE */}
          <aside className="xl:col-span-3 flex flex-col min-h-0 bg-[#12161F] border border-white/10 rounded-lg overflow-hidden">
            <div className="px-3.5 py-2 border-b border-white/10 space-y-1.5 shrink-0">
              <div className="flex items-center justify-between gap-2">
                <h2 className="font-display text-sm font-bold uppercase tracking-wider text-white whitespace-nowrap">
                  2. Material Style
                </h2>
                <button
                  onClick={() => setEditorMode('advanced')}
                  className="px-2 py-1 rounded text-[11px] font-medium bg-[#1A202E] hover:bg-[#232b3d] border border-white/10 text-[#38BDF8] cursor-pointer whitespace-nowrap"
                >
                  8×23 Grid
                </button>
              </div>
              <div className="flex items-center justify-between gap-1.5">
                <div className="flex items-center gap-1">
                  <button
                    onClick={onUndo}
                    disabled={!canUndo}
                    title={lastUndoDesc || 'Undo'}
                    className="flex items-center gap-1 px-2 py-1 rounded bg-[#1A202E] border border-white/10 text-[11px] text-white disabled:opacity-35 cursor-pointer"
                  >
                    <Undo2 className="w-3 h-3" /> Undo
                  </button>
                  <button
                    onClick={onRedo}
                    disabled={!canRedo}
                    title={nextRedoDesc || 'Redo'}
                    className="flex items-center gap-1 px-2 py-1 rounded bg-[#1A202E] border border-white/10 text-[11px] text-white disabled:opacity-35 cursor-pointer"
                  >
                    <Redo2 className="w-3 h-3" /> Redo
                  </button>
                </div>
                <button
                  onClick={() => anyLutInputRef.current?.click()}
                  className="px-2 py-1 rounded bg-[#1A202E] hover:bg-[#232b3d] border border-white/10 text-[11px] text-[#CBD5E1] cursor-pointer whitespace-nowrap"
                >
                  Open .EXR / .DDS
                </button>
              </div>
            </div>

            <div className="p-3 border-b border-white/10 space-y-2 shrink-0">
              <div className="flex items-center justify-between">
                <span className="text-[11px] font-semibold uppercase tracking-wider text-[#94A3B8]">
                  Armor Part
                </span>
                <button
                  onClick={() => setHighlightZone((h) => !h)}
                  className={`flex items-center gap-1 px-2 py-0.5 rounded text-[11px] border cursor-pointer transition-colors ${
                    highlightZone
                      ? 'bg-[#F5C518] text-[#0B0D12] border-[#F5C518] font-bold'
                      : 'bg-[#1A202E] text-[#94A3B8] border-white/10'
                  }`}
                >
                  <Eye className="w-3 h-3" /> Highlight
                </button>
              </div>
              <div className="grid grid-cols-2 gap-1.5">
                {Array.from({ length: Math.min(8, dimensions.rows) }, (_, idx) => {
                  const rowData = lut[idx];
                  const col1 = rowData?.[0] ?? { r: 0.25, g: 0.28, b: 0.32, a: 0 };
                  const swatch = rgbToHex(col1.r, col1.g, col1.b);
                  const zMeta = FRIENDLY_ZONE_NAMES[idx] ?? { name: `Zone ${idx + 1}`, hint: '' };
                  const active = idx === safeRowIdx;
                  return (
                    <button
                      key={idx}
                      onClick={() => onSelectZoneRow(idx)}
                      title={zMeta.hint}
                      className={`flex items-center gap-2 px-2 py-1.5 rounded border text-left transition-colors cursor-pointer ${
                        active
                          ? 'bg-[#F5C518]/10 border-[#F5C518] text-white'
                          : 'bg-[#0D1017] border-white/10 text-[#CBD5E1] hover:border-white/25'
                      }`}
                    >
                      <span
                        className="w-3.5 h-3.5 rounded-sm border border-white/30 shrink-0"
                        style={{ backgroundColor: swatch }}
                      />
                      <span className="text-[11px] font-medium truncate">{zMeta.name}</span>
                    </button>
                  );
                })}
              </div>
            </div>

            <div className="flex-1 min-h-0 overflow-y-auto p-3 space-y-3.5">
              <div className="bg-[#0D1017] border border-white/10 rounded p-2.5 flex items-center justify-between gap-2">
                <div className="min-w-0">
                  <div className="text-xs font-semibold text-white truncate">{activeZoneMeta.name} Color</div>
                  <div className="text-[11px] text-[#64748B]">Click swatch to paint</div>
                </div>
                <label className="flex items-center gap-2 cursor-pointer shrink-0">
                  <span className="font-mono tabular-nums text-[11px] text-[#94A3B8] uppercase">{activeZoneHex}</span>
                  <input
                    type="color"
                    aria-label={activeZoneHex}
                    value={activeZoneHex}
                    onChange={(e) => handleZonePrimaryColor(e.target.value)}
                    className="w-8 h-7 rounded border border-white/20 bg-transparent cursor-pointer"
                  />
                </label>
              </div>

              <div>
                <div className="text-[11px] font-semibold uppercase tracking-wider text-[#94A3B8] mb-1.5">
                  Quick Finish Presets
                </div>
                <div className="grid grid-cols-2 gap-1.5">
                  {MATERIAL_PRESETS.map((preset) => (
                    <button
                      key={preset.id}
                      onClick={() => applyMaterialPresetToZone(preset)}
                      className="flex items-center gap-2 px-2 py-1.5 rounded bg-[#0D1017] hover:bg-[#1A202E] border border-white/10 text-left cursor-pointer transition-colors"
                    >
                      <span
                        className="w-3.5 h-3.5 rounded-sm shrink-0 border border-white/25"
                        style={{ backgroundColor: preset.previewHex }}
                      />
                      <span className="text-[11px] text-white truncate">{preset.name}</span>
                    </button>
                  ))}
                </div>
              </div>

              <div className="space-y-3 pt-1">
                <div>
                  <div className="flex justify-between text-xs mb-1">
                    <span className="text-[#CBD5E1]">Matte / Glossy</span>
                    <span className="text-[#F5C518] font-medium">
                      {activeRoughness < 0.22 ? 'Mirror' : activeRoughness < 0.45 ? 'Satin' : 'Matte'}
                    </span>
                  </div>
                  <input
                    type="range"
                    min={0.05}
                    max={0.98}
                    step={0.01}
                    value={activeRoughness}
                    onChange={(e) => handleZoneRoughness(parseFloat(e.target.value))}
                    className="w-full accent-[#F5C518] cursor-pointer h-1.5"
                  />
                </div>

                <div>
                  <div className="flex justify-between text-xs mb-1">
                    <span className="text-[#CBD5E1]">Metalness</span>
                    <span className="font-mono tabular-nums text-[#F5C518]">{Math.round(activeMetalness * 100)}%</span>
                  </div>
                  <input
                    type="range"
                    min={0}
                    max={1}
                    step={0.01}
                    value={activeMetalness}
                    onChange={(e) => handleZoneMetalness(parseFloat(e.target.value))}
                    className="w-full accent-[#F5C518] cursor-pointer h-1.5"
                  />
                </div>

                <div>
                  <div className="flex justify-between text-xs mb-1">
                    <span className="text-[#CBD5E1]">Visor / Strip Glow</span>
                    <span className="font-mono tabular-nums text-[#38BDF8]">
                      {activeEmissive === 0 ? 'Off' : activeEmissive.toFixed(3)}
                    </span>
                  </div>
                  <input
                    type="range"
                    min={0}
                    max={0.06}
                    step={0.002}
                    value={activeEmissive}
                    onChange={(e) => handleZoneEmissive(parseFloat(e.target.value))}
                    className="w-full accent-[#38BDF8] cursor-pointer h-1.5"
                  />
                </div>

                <div>
                  <label className="block text-xs text-[#CBD5E1] mb-1">Surface Texture</label>
                  <select
                    value={activeBumpIdx}
                    onChange={(e) => onSetPixelChannel(safeRowIdx, 1, 0, parseInt(e.target.value, 10), 'Change surface texture')}
                    className="w-full bg-[#0D1017] border border-white/10 rounded px-2.5 py-1.5 text-xs text-white focus:border-[#F5C518] focus:outline-none"
                  >
                    {bumpOptions.map(([k, label]) => (
                      <option key={k} value={k}>
                        {label}
                      </option>
                    ))}
                  </select>
                </div>

                <div className="grid grid-cols-2 gap-2">
                  <button
                    onClick={() => handleZoneEdgeWear(!edgeWearEnabled)}
                    className={`p-2 rounded border text-left cursor-pointer transition-colors ${
                      edgeWearEnabled
                        ? 'bg-[#F5C518]/10 border-[#F5C518] text-white'
                        : 'bg-[#0D1017] border-white/10 text-[#94A3B8]'
                    }`}
                  >
                    <div className="text-[11px] font-semibold">Edge Wear</div>
                    <div className="text-[10px] opacity-80">{edgeWearEnabled ? 'On' : 'Off'}</div>
                  </button>

                  <button
                    onClick={() => handleZoneCamo(!camoEnabled)}
                    className={`p-2 rounded border text-left cursor-pointer transition-colors ${
                      camoEnabled
                        ? 'bg-[#F5C518]/10 border-[#F5C518] text-white'
                        : 'bg-[#0D1017] border-white/10 text-[#94A3B8]'
                    }`}
                  >
                    <div className="text-[11px] font-semibold">Camo Stripes</div>
                    <div className="text-[10px] opacity-80">{camoEnabled ? 'On' : 'Off'}</div>
                  </button>
                </div>

                {edgeWearEnabled && (
                  <div className="flex items-center justify-between bg-[#0D1017] border border-white/10 rounded px-2.5 py-1.5">
                    <span className="text-[11px] text-[#CBD5E1]">Edge Wear Color</span>
                    <input
                      type="color"
                      value={rgbToHex(zoneCol13.r, zoneCol13.g, zoneCol13.b)}
                      onChange={(e) => {
                        const [r, g, b] = hexToRgb(e.target.value);
                        onSetPixelValue(safeRowIdx, 12, { ...zoneCol13, r, g, b, a: Math.max(0.45, zoneCol13.a) }, 'Edge wear color');
                      }}
                      className="w-7 h-5 rounded border border-white/20 bg-transparent cursor-pointer"
                    />
                  </div>
                )}

                <div className="pt-1 flex flex-col gap-1.5">
                  <button
                    onClick={() => setShowDebugConfirmModal(true)}
                    className="w-full py-1.5 px-3 rounded bg-[#1A202E] hover:bg-[#232b3d] border border-white/10 text-xs text-[#F5C518] font-medium cursor-pointer"
                  >
                    Color-Code Parts (Find Part Zones)
                  </button>
                  <button
                    onClick={resetActiveArmorLook}
                    className="w-full py-1.5 px-3 rounded bg-[#0D1017] hover:bg-[#1A202E] border border-white/10 text-xs text-[#94A3B8] hover:text-white flex items-center justify-center gap-1.5 cursor-pointer"
                  >
                    <RotateCcw className="w-3.5 h-3.5" /> Reset Armor Colors
                  </button>
                </div>
              </div>
            </div>
          </aside>
        </div>
      ) : (
        /* ADVANCED PIXEL MATRIX MODE */
        <div className="flex-1 min-h-0 grid grid-cols-1 xl:grid-cols-12 gap-3 p-3 overflow-hidden">
          <div className="xl:col-span-6 flex flex-col min-h-0 bg-[#12161F] border border-white/10 rounded-lg overflow-hidden">
            <div className="px-3 py-2 border-b border-white/10 flex flex-wrap items-center justify-between gap-2 text-xs">
              <div className="flex items-center gap-2">
                <Sliders className="w-4 h-4 text-[#F5C518]" />
                <span className="font-semibold text-white">
                  Semantics Editor ({dimensions.rows}×{dimensions.cols})
                </span>
              </div>
              <div className="flex items-center gap-2">
                <button
                  onClick={() => setGroupByRows((g) => !g)}
                  className="px-2 py-1 rounded bg-[#1A202E] border border-white/10 text-white cursor-pointer"
                >
                  {groupByRows ? 'Group: By Row' : 'Group: By Column'}
                </button>
                <label className="flex items-center gap-1 text-[#94A3B8] cursor-pointer">
                  <input type="checkbox" checked={showDebugColumn} onChange={(e) => setShowDebugColumn(e.target.checked)} />
                  Unknown Cols
                </label>
                <input
                  type="range"
                  min={11}
                  max={16}
                  value={fontSize}
                  onChange={(e) => onFontSizeChange(Number(e.target.value))}
                  title="Editor Font Size"
                  className="w-16 accent-[#F5C518]"
                />
              </div>
            </div>

            <div className="flex-1 min-h-0 overflow-y-auto p-3 space-y-2.5">
              {groupByRows
                ? Array.from({ length: dimensions.rows }, (_, r) => {
                    const expanded = expandedGroups[r] ?? r === safeRowIdx;
                    return (
                      <div key={r} className="border border-white/10 rounded-lg bg-[#0E1219] overflow-hidden">
                        <button
                          onClick={() => {
                            onSelectZoneRow(r);
                            setExpandedGroups((p) => ({ ...p, [r]: !expanded }));
                          }}
                          className="w-full px-3 py-2 flex items-center justify-between text-xs font-semibold text-white bg-[#171C28] cursor-pointer"
                        >
                          <span>{ROW_ZONE_LABELS_8X23[r] ?? `Row ${r + 1}`}</span>
                          <span className="text-[#F5C518]">{expanded ? '▼' : '▶'}</span>
                        </button>
                        {expanded && (
                          <div className="p-2.5 grid grid-cols-1 md:grid-cols-2 gap-2">
                            {Array.from({ length: dimensions.cols }, (__, c) => renderSemanticCell(r, c))}
                          </div>
                        )}
                      </div>
                    );
                  })
                : Array.from({ length: dimensions.cols }, (_, c) => {
                    const col1 = c + 1;
                    const meta = schema[col1];
                    if (!showDebugColumn && meta?.name === 'Unknown') return null;
                    const expanded = expandedGroups[c] ?? c === 0;
                    return (
                      <div key={c} className="border border-white/10 rounded-lg bg-[#0E1219] overflow-hidden">
                        <button
                          onClick={() => setExpandedGroups((p) => ({ ...p, [c]: !expanded }))}
                          className="w-full px-3 py-2 flex items-center justify-between text-xs font-semibold text-white bg-[#171C28] cursor-pointer"
                        >
                          <span>Col {col1} — {meta?.name ?? `Column ${col1}`}</span>
                          <span className="text-[#F5C518]">{expanded ? '▼' : '▶'}</span>
                        </button>
                        {expanded && (
                          <div className="p-2.5 grid grid-cols-1 md:grid-cols-2 gap-2">
                            {Array.from({ length: dimensions.rows }, (__, r) => renderSemanticCell(r, c))}
                          </div>
                        )}
                      </div>
                    );
                  })}
            </div>
          </div>

          <div className="xl:col-span-6 flex flex-col min-h-0 gap-3 overflow-y-auto">
            {show3DViewport && (
              <div className="h-[340px] shrink-0">
                <Viewport3D
                  lut={lut}
                  textures={textures}
                  modelType={previewModel}
                  onModelTypeChange={onPreviewModelChange}
                  activeCatalogAsset={activeCatalogAsset}
                  externalModel={externalModel}
                  onExternalModelLoaded={onExternalModelLoaded}
                  activeZoneRow={safeRowIdx}
                  highlightActiveZone={highlightZone}
                  onSelectZoneRow={(z) => onSelectZoneRow(z)}
                  shaderDebugMode={shaderDebugMode}
                  onShaderDebugModeChange={setShaderDebugMode}
                  onNotify={onNotify}
                />
              </div>
            )}

            <div className="bg-[#12161F] border border-white/10 rounded-lg p-3 space-y-2">
              <div className="flex flex-wrap items-center justify-between gap-2 text-xs">
                <div className="flex items-center gap-2">
                  <Grid className="w-4 h-4 text-[#F5C518]" />
                  <span className="font-semibold text-white">Pixel Grid</span>
                  <button
                    onClick={() => setShowGridInstructions((v) => !v)}
                    className="text-[11px] text-[#38BDF8] hover:underline cursor-pointer"
                  >
                    {showGridInstructions ? 'Hide Help' : 'Help'}
                  </button>
                </div>
                <div className="flex flex-wrap items-center gap-2">
                  <button
                    onClick={() => setShow3DViewport((v) => !v)}
                    className="px-2 py-1 rounded bg-[#1A202E] border border-white/10 text-[11px] cursor-pointer"
                  >
                    {show3DViewport ? 'Hide 3D' : 'Show 3D'}
                  </button>
                  <button
                    onClick={() => setShowPixelGrid((v) => !v)}
                    className="px-2 py-1 rounded bg-[#1A202E] border border-white/10 text-[11px] cursor-pointer"
                  >
                    {showPixelGrid ? 'Hide Grid' : 'Show Grid'}
                  </button>
                  <label className="flex items-center gap-1 text-[11px] text-[#94A3B8] cursor-pointer">
                    <input type="checkbox" checked={showAlpha} onChange={(e) => setShowAlpha(e.target.checked)} />
                    Alpha
                  </label>
                  <button
                    onClick={handleCopySelection}
                    className="flex items-center gap-1 px-2 py-1 rounded bg-[#1A202E] border border-white/10 text-[11px] cursor-pointer"
                  >
                    <ClipboardCopy className="w-3 h-3" /> Copy
                  </button>
                  <button
                    onClick={handlePasteSelection}
                    className="px-2 py-1 rounded bg-[#1A202E] border border-white/10 text-[11px] cursor-pointer"
                  >
                    Paste
                  </button>
                  <button
                    onClick={() => setShowDebugConfirmModal(true)}
                    className="px-2 py-1 rounded bg-[#1A202E] border border-white/10 text-[11px] text-[#F5C518] cursor-pointer"
                  >
                    Debug LUT
                  </button>
                </div>
              </div>

              {showGridInstructions && (
                <p className="text-[11px] text-[#94A3B8] bg-[#0D1017] p-2 rounded border border-white/10">
                  Left-click any cell to snap the Semantics Editor. Drag or Shift-click for rectangular selection, Ctrl-click for multi-select, and Right-click/drag to paint the Scratch Pixel onto cells.
                </p>
              )}

              {showPixelGrid && (
                <div
                  className="overflow-x-auto pb-1 select-none"
                  onMouseUp={() => {
                    setIsDraggingSelect(false);
                    setIsRightPainting(false);
                  }}
                >
                  <div className="inline-grid gap-1" style={{ gridTemplateColumns: `repeat(${dimensions.cols}, minmax(22px, 1fr))` }}>
                    {lut.map((rowArr, r) =>
                      rowArr.map((cell, c) => {
                        const sel = isSelected(r, c);
                        const bg = showAlpha
                          ? `rgba(${Math.round(clamp01(cell.r) * 255)}, ${Math.round(clamp01(cell.g) * 255)}, ${Math.round(clamp01(cell.b) * 255)}, ${clamp01(cell.a)})`
                          : rgbToHex(cell.r, cell.g, cell.b);
                        return (
                          <div
                            key={`${r}-${c}`}
                            onContextMenu={(e) => {
                              e.preventDefault();
                              setIsRightPainting(true);
                              onSetPixelValue(r, c, { ...scratchPixel }, `Paint scratch (${r + 1},${c + 1})`);
                            }}
                            onMouseDown={(e) => {
                              if (e.button === 2) return;
                              setIsDraggingSelect(true);
                              handlePixelClick(r, c, e.ctrlKey || e.metaKey, e.shiftKey);
                            }}
                            onMouseEnter={() => {
                              setHoveredPixel({ row: r, col: c });
                              if (isDraggingSelect) setSelectionEnd({ row: r, col: c });
                              if (isRightPainting) onSetPixelValue(r, c, { ...scratchPixel }, `Brush (${r + 1},${c + 1})`);
                            }}
                            style={{ backgroundColor: bg }}
                            className={`w-6 h-6 rounded-sm border cursor-pointer ${
                              sel ? 'border-[#F5C518] ring-1 ring-[#F5C518]' : 'border-white/15'
                            }`}
                            title={`Row ${r + 1} Col ${c + 1}: (${cell.r.toFixed(2)}, ${cell.g.toFixed(2)}, ${cell.b.toFixed(2)}, ${cell.a.toFixed(2)})`}
                          />
                        );
                      })
                    )}
                  </div>
                  {hoveredPixel && (
                    <div className="mt-1.5 text-[11px] font-mono tabular-nums text-[#94A3B8]">
                      Row {hoveredPixel.row + 1}, Col {hoveredPixel.col + 1} · {schema[hoveredPixel.col + 1]?.name ?? 'Cell'}
                    </div>
                  )}
                </div>
              )}
            </div>

            <div className="grid grid-cols-1 md:grid-cols-2 gap-3">
              {/* Row Presets */}
              <div className="bg-[#12161F] border border-white/10 rounded-lg p-3 space-y-2 text-xs">
                <div className="flex items-center justify-between">
                  <span className="font-semibold text-white flex items-center gap-1.5">
                    <Layers className="w-3.5 h-3.5 text-[#F5C518]" /> Row Presets
                  </span>
                  <button
                    onClick={() => setShowPresetsPanel((p) => !p)}
                    className="text-[11px] text-[#94A3B8] cursor-pointer"
                  >
                    {showPresetsPanel ? 'Collapse' : 'Expand'}
                  </button>
                </div>
                {showPresetsPanel && (
                  <div className="space-y-2">
                    <div className="flex gap-1.5">
                      <input
                        type="number"
                        min={1}
                        max={dimensions.rows}
                        value={saveRowNum}
                        onChange={(e) => setSaveRowNum(Number(e.target.value))}
                        className="w-14 bg-[#0D1017] border border-white/10 rounded px-2 py-1 text-white"
                      />
                      <input
                        type="text"
                        value={newPresetName}
                        onChange={(e) => setNewPresetName(e.target.value)}
                        placeholder="Preset name..."
                        className="flex-1 bg-[#0D1017] border border-white/10 rounded px-2 py-1 text-white"
                      />
                      <button
                        onClick={() => {
                          if (!newPresetName.trim()) return;
                          onSavePreset(saveRowNum - 1, newPresetName.trim());
                          setSelectedPreset(newPresetName.trim());
                          setNewPresetName('');
                        }}
                        className="px-2.5 py-1 rounded bg-[#F5C518] text-[#0B0D12] font-bold cursor-pointer"
                      >
                        <Save className="w-3.5 h-3.5" />
                      </button>
                    </div>
                    <div className="flex gap-1.5">
                      <select
                        value={selectedPreset}
                        onChange={(e) => setSelectedPreset(e.target.value)}
                        className="flex-1 bg-[#0D1017] border border-white/10 rounded px-2 py-1 text-white"
                      >
                        <option value="">Select preset...</option>
                        {Object.keys(rowPresets).map((k) => (
                          <option key={k} value={k}>
                            {k}
                          </option>
                        ))}
                      </select>
                      <input
                        type="number"
                        min={1}
                        max={dimensions.rows}
                        value={applyRowNum}
                        onChange={(e) => setApplyRowNum(Number(e.target.value))}
                        className="w-14 bg-[#0D1017] border border-white/10 rounded px-2 py-1 text-white"
                      />
                      <button
                        onClick={() => selectedPreset && onApplyPreset(applyRowNum - 1, selectedPreset)}
                        className="px-2 py-1 rounded bg-[#1A202E] border border-white/10 text-white cursor-pointer"
                      >
                        <CheckCircle2 className="w-3.5 h-3.5 text-emerald-400" />
                      </button>
                      <button
                        onClick={() => selectedPreset && onDeletePreset(selectedPreset)}
                        className="px-2 py-1 rounded bg-[#1A202E] border border-white/10 text-rose-400 cursor-pointer"
                      >
                        <Trash2 className="w-3.5 h-3.5" />
                      </button>
                    </div>
                  </div>
                )}
              </div>

              {/* Scratch Pixel */}
              <div className="bg-[#12161F] border border-white/10 rounded-lg p-3 space-y-2 text-xs">
                <div className="flex items-center justify-between">
                  <span className="font-semibold text-white">Scratch Pixel Brush</span>
                  <button
                    onClick={() => setShowScratchPanel((p) => !p)}
                    className="text-[11px] text-[#94A3B8] cursor-pointer"
                  >
                    {showScratchPanel ? 'Collapse' : 'Expand'}
                  </button>
                </div>
                {showScratchPanel && (
                  <div className="space-y-2">
                    <div className="flex items-center gap-2">
                      <input
                        type="color"
                        value={rgbToHex(scratchPixel.r, scratchPixel.g, scratchPixel.b)}
                        onChange={(e) => {
                          const [r, g, b] = hexToRgb(e.target.value);
                          setScratchPixel((p) => ({ ...p, r, g, b }));
                        }}
                        className="w-10 h-7 rounded border border-white/20 bg-transparent cursor-pointer"
                      />
                      <span className="font-mono tabular-nums text-[11px] text-[#94A3B8]">
                        ({scratchPixel.r.toFixed(2)}, {scratchPixel.g.toFixed(2)}, {scratchPixel.b.toFixed(2)}, {scratchPixel.a.toFixed(2)})
                      </span>
                    </div>
                    <div className="flex gap-2">
                      <button
                        onClick={() => {
                          const changes: { row: number; col: number; oldValue: LUTEntry; newValue: LUTEntry }[] = [];
                          for (let r = 0; r < dimensions.rows; r++) {
                            for (let c = 0; c < dimensions.cols; c++) {
                              if (isSelected(r, c)) {
                                changes.push({ row: r, col: c, oldValue: { ...lut[r][c] }, newValue: { ...scratchPixel } });
                              }
                            }
                          }
                          if (changes.length > 0) onMultiPixelChange(changes, 'Apply Scratch Pixel');
                        }}
                        className="flex-1 py-1 rounded bg-[#F5C518] text-[#0B0D12] font-bold cursor-pointer"
                      >
                        Apply to Selection
                      </button>
                      <button
                        onClick={onClearHistory}
                        className="px-2 py-1 rounded bg-[#1A202E] border border-white/10 text-[#94A3B8] cursor-pointer"
                      >
                        Clear History
                      </button>
                    </div>
                  </div>
                )}
              </div>
            </div>
          </div>
        </div>
      )}

      {showNewLutModal && (
        <div className="fixed inset-0 z-50 bg-black/75 flex items-center justify-center p-4">
          <div className="bg-[#12161F] border border-white/15 rounded-lg max-w-sm w-full p-5 space-y-4">
            <h3 className="font-display text-base font-bold text-white">Create New LUT</h3>
            <div className="grid grid-cols-2 gap-3 text-xs">
              <label className="space-y-1">
                <span className="text-[#94A3B8]">Rows</span>
                <input
                  type="number"
                  min={1}
                  max={64}
                  value={newRowsInput}
                  onChange={(e) => setNewRowsInput(Number(e.target.value))}
                  className="w-full bg-[#0D1017] border border-white/10 rounded px-2 py-1.5 text-white"
                />
              </label>
              <label className="space-y-1">
                <span className="text-[#94A3B8]">Columns</span>
                <input
                  type="number"
                  min={1}
                  max={64}
                  value={newColsInput}
                  onChange={(e) => setNewColsInput(Number(e.target.value))}
                  className="w-full bg-[#0D1017] border border-white/10 rounded px-2 py-1.5 text-white"
                />
              </label>
            </div>
            <div className="flex justify-end gap-2 text-xs">
              <button onClick={() => setShowNewLutModal(false)} className="px-3 py-1.5 rounded bg-[#1A202E] text-white cursor-pointer">
                Cancel
              </button>
              <button
                onClick={() => {
                  onCreateNewLut(newRowsInput, newColsInput);
                  setShowNewLutModal(false);
                }}
                className="px-3 py-1.5 rounded bg-[#F5C518] text-[#0B0D12] font-bold cursor-pointer"
              >
                <Plus className="w-3.5 h-3.5 inline mr-1" /> Create
              </button>
            </div>
          </div>
        </div>
      )}

      {showDebugConfirmModal && (
        <div className="fixed inset-0 z-50 bg-black/75 flex items-center justify-center p-4">
          <div className="bg-[#12161F] border border-white/15 rounded-lg max-w-md w-full p-5 space-y-4">
            <h3 className="font-display text-base font-bold text-white">Color-Code All 8 Armor Zones?</h3>
            <p className="text-xs text-[#CBD5E1] leading-relaxed">
              This assigns distinct high-contrast colors (Red, Green, Blue, White, Magenta, Emerald, Cyan, Yellow) to all 8 LUT rows so you can visually spot exactly which armor pieces belong to each row. You can undo anytime.
            </p>
            <div className="flex justify-end gap-2 text-xs">
              <button
                onClick={() => setShowDebugConfirmModal(false)}
                className="px-3 py-1.5 rounded bg-[#1A202E] text-white cursor-pointer"
              >
                Cancel
              </button>
              <button
                onClick={applyDebugShine}
                className="px-3 py-1.5 rounded bg-[#F5C518] text-[#0B0D12] font-bold cursor-pointer"
              >
                Apply Color-Code
              </button>
            </div>
          </div>
        </div>
      )}

      {/* Hidden unused icon ref suppression */}
      <Download className="hidden" />
    </div>
  );
};
