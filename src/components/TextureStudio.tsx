import React, { useEffect, useMemo, useRef, useState } from 'react';
import {
  Brush,
  Download,
  Eraser,
  FolderPlus,
  Image as ImageIcon,
  Layers,
  Pipette,
  RefreshCw,
  Sliders,
  Sparkles,
  Trash2,
  Upload,
} from 'lucide-react';
import { LUTDimensions, LUTGrid, TextureAsset, TextureCategory } from '../types/lut';
import { encodeDdsRgba8, parseDdsToRgba } from '../lib/stingrayEngine';

interface TextureStudioProps {
  textures: TextureAsset[];
  activeTextureId: string;
  onSelectTexture: (id: string) => void;
  onUpdateTexture: (tex: TextureAsset) => void;
  onAddTexture: (tex: TextureAsset) => void;
  onDeleteTexture: (id: string) => void;
  onLoadLutFromTexture: (lut: LUTGrid, dims: LUTDimensions, name: string) => void;
  onCommitTexturesToMod: () => void;
  onNotify: (msg: string) => void;
}

function clampByte(n: number): number {
  return Math.max(0, Math.min(255, Math.round(n)));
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

export const TextureStudio: React.FC<TextureStudioProps> = ({
  textures,
  activeTextureId,
  onSelectTexture,
  onUpdateTexture,
  onAddTexture,
  onDeleteTexture,
  onLoadLutFromTexture,
  onCommitTexturesToMod,
  onNotify,
}) => {
  const activeTex = useMemo(
    () => textures.find((t) => t.id === activeTextureId) ?? textures[0] ?? null,
    [textures, activeTextureId]
  );

  const canvasRef = useRef<HTMLCanvasElement | null>(null);
  const importInputRef = useRef<HTMLInputElement | null>(null);

  const [tool, setTool] = useState<'brush' | 'eraser' | 'eyedropper'>('brush');
  const [brushColor, setBrushColor] = useState('#F5C518');
  const [brushRadius, setBrushRadius] = useState(8);
  const [hueShift, setHueShift] = useState(0);
  const [saturation, setSaturation] = useState(1);
  const [exposure, setExposure] = useState(0);
  const [contrast, setContrast] = useState(1);
  const [channelMask, setChannelMask] = useState<'rgba' | 'r' | 'g' | 'b' | 'a'>('rgba');
  const [isDrawing, setIsDrawing] = useState(false);

  useEffect(() => {
    const canvas = canvasRef.current;
    if (!canvas || !activeTex) return;
    canvas.width = activeTex.width;
    canvas.height = activeTex.height;
    const ctx = canvas.getContext('2d');
    if (!ctx) return;

    const out = ctx.createImageData(activeTex.width, activeTex.height);
    const src = activeTex.data;
    const dst = out.data;

    for (let i = 0; i < src.length; i += 4) {
      if (channelMask === 'rgba') {
        dst[i] = src[i];
        dst[i + 1] = src[i + 1];
        dst[i + 2] = src[i + 2];
        dst[i + 3] = src[i + 3];
      } else {
        const ch = channelMask === 'r' ? src[i] : channelMask === 'g' ? src[i + 1] : channelMask === 'b' ? src[i + 2] : src[i + 3];
        dst[i] = ch;
        dst[i + 1] = ch;
        dst[i + 2] = ch;
        dst[i + 3] = 255;
      }
    }
    ctx.putImageData(out, 0, 0);
  }, [activeTex, channelMask]);

  const paintAt = (clientX: number, clientY: number) => {
    const canvas = canvasRef.current;
    if (!canvas || !activeTex) return;
    const rect = canvas.getBoundingClientRect();
    const px = Math.floor(((clientX - rect.left) / rect.width) * activeTex.width);
    const py = Math.floor(((clientY - rect.top) / rect.height) * activeTex.height);
    if (px < 0 || py < 0 || px >= activeTex.width || py >= activeTex.height) return;

    if (tool === 'eyedropper') {
      const idx = (py * activeTex.width + px) * 4;
      const toHex = (n: number) => n.toString(16).padStart(2, '0');
      setBrushColor(`#${toHex(activeTex.data[idx])}${toHex(activeTex.data[idx + 1])}${toHex(activeTex.data[idx + 2])}`);
      setTool('brush');
      return;
    }

    const rHex = parseInt(brushColor.slice(1, 3), 16);
    const gHex = parseInt(brushColor.slice(3, 5), 16);
    const bHex = parseInt(brushColor.slice(5, 7), 16);
    const next = new Uint8ClampedArray(activeTex.data);

    for (let dy = -brushRadius; dy <= brushRadius; dy++) {
      for (let dx = -brushRadius; dx <= brushRadius; dx++) {
        if (dx * dx + dy * dy > brushRadius * brushRadius) continue;
        const nx = px + dx;
        const ny = py + dy;
        if (nx < 0 || ny < 0 || nx >= activeTex.width || ny >= activeTex.height) continue;
        const idx = (ny * activeTex.width + nx) * 4;
        if (tool === 'eraser') {
          next[idx] = 24;
          next[idx + 1] = 28;
          next[idx + 2] = 34;
          next[idx + 3] = 255;
        } else {
          next[idx] = rHex;
          next[idx + 1] = gHex;
          next[idx + 2] = bHex;
          next[idx + 3] = 255;
        }
      }
    }

    onUpdateTexture({ ...activeTex, data: next, updatedAt: Date.now() });
  };

  const applyColorAdjustments = () => {
    if (!activeTex) return;
    const rad = (hueShift * Math.PI) / 180;
    const cosA = Math.cos(rad);
    const sinA = Math.sin(rad);
    const expMult = Math.pow(2, exposure);
    const next = new Uint8ClampedArray(activeTex.data.length);

    for (let i = 0; i < activeTex.data.length; i += 4) {
      let r = activeTex.data[i] / 255;
      let g = activeTex.data[i + 1] / 255;
      let b = activeTex.data[i + 2] / 255;

      const y = 0.299 * r + 0.587 * g + 0.114 * b;
      const iqI = 0.596 * r - 0.274 * g - 0.322 * b;
      const iqQ = 0.211 * r - 0.523 * g + 0.312 * b;
      const ni = (iqI * cosA - iqQ * sinA) * saturation;
      const nq = (iqI * sinA + iqQ * cosA) * saturation;

      r = ((y + 0.956 * ni + 0.621 * nq) * expMult - 0.5) * contrast + 0.5;
      g = ((y - 0.272 * ni - 0.647 * nq) * expMult - 0.5) * contrast + 0.5;
      b = ((y - 1.106 * ni + 1.703 * nq) * expMult - 0.5) * contrast + 0.5;

      next[i] = clampByte(r * 255);
      next[i + 1] = clampByte(g * 255);
      next[i + 2] = clampByte(b * 255);
      next[i + 3] = activeTex.data[i + 3];
    }

    onUpdateTexture({ ...activeTex, data: next, updatedAt: Date.now() });
    setHueShift(0);
    setSaturation(1);
    setExposure(0);
    setContrast(1);
    onNotify(`Updated ${activeTex.name}`);
  };

  const handleImportTexture = async (file: File) => {
    try {
      const lower = file.name.toLowerCase();
      if (lower.endsWith('.dds')) {
        const parsed = parseDdsToRgba(await file.arrayBuffer());
        const category: TextureCategory = lower.includes('id_mask')
          ? 'idmask'
          : lower.includes('cape')
            ? 'cape'
            : lower.includes('normal')
              ? 'normal'
              : lower.includes('weapon')
                ? 'weapon'
                : 'armor';
        const created: TextureAsset = {
          id: `tex-${Date.now()}`,
          name: file.name,
          category,
          width: parsed.width,
          height: parsed.height,
          data: parsed.data,
          format: parsed.formatLabel,
          updatedAt: Date.now(),
        };
        onAddTexture(created);
        onNotify(`Loaded ${file.name} (${parsed.width}×${parsed.height} ${parsed.formatLabel})`);
      } else {
        const url = URL.createObjectURL(file);
        const img = new Image();
        img.onload = () => {
          const c = document.createElement('canvas');
          c.width = img.width;
          c.height = img.height;
          const ctx = c.getContext('2d')!;
          ctx.drawImage(img, 0, 0);
          const imgData = ctx.getImageData(0, 0, img.width, img.height);
          const created: TextureAsset = {
            id: `tex-${Date.now()}`,
            name: file.name,
            category: 'custom',
            width: img.width,
            height: img.height,
            data: new Uint8ClampedArray(imgData.data),
            format: 'PNG',
            updatedAt: Date.now(),
          };
          onAddTexture(created);
          URL.revokeObjectURL(url);
          onNotify(`Imported ${file.name} (${img.width}×${img.height})`);
        };
        img.src = url;
      }
    } catch (err) {
      onNotify(`Texture import failed: ${err instanceof Error ? err.message : String(err)}`);
    }
  };

  const generateHexPatternOnActive = () => {
    if (!activeTex) return;
    const next = new Uint8ClampedArray(activeTex.width * activeTex.height * 4);
    for (let y = 0; y < activeTex.height; y++) {
      for (let x = 0; x < activeTex.width; x++) {
        const i = (y * activeTex.width + x) * 4;
        const stripe = ((x + y) % 32 < 12) ? 1 : 0;
        const cell = (Math.floor(x / 16) + Math.floor(y / 16)) % 2;
        const v = stripe ? (cell ? 185 : 130) : (cell ? 64 : 42);
        next[i] = v;
        next[i + 1] = Math.round(v * 0.96);
        next[i + 2] = Math.round(v * 0.85);
        next[i + 3] = 255;
      }
    }
    onUpdateTexture({ ...activeTex, data: next, updatedAt: Date.now() });
    onNotify(`Generated tactical pattern on ${activeTex.name}`);
  };

  const sampleTextureToLut = () => {
    if (!activeTex) return;
    const grid: LUTGrid = [];
    for (let r = 0; r < 8; r++) {
      const sy = Math.floor(((r + 0.5) / 8) * activeTex.height);
      const sx = Math.floor(activeTex.width * 0.5);
      const idx = (sy * activeTex.width + sx) * 4;
      const pr = activeTex.data[idx] / 255;
      const pg = activeTex.data[idx + 1] / 255;
      const pb = activeTex.data[idx + 2] / 255;
      const row = Array.from({ length: 23 }, (_, c) => {
        if (c === 0) return { r: pr, g: pg, b: pb, a: 0 };
        if (c === 7) return { r: 0.25, g: 0.25, b: 0.25, a: 0.25 };
        if (c === 10) return { r: 0.4, g: 0, b: 0, a: 0 };
        if (c === 21) return { r: 0, g: 0, b: 0, a: -1 };
        return { r: 0, g: 0, b: 0, a: 0 };
      });
      grid.push(row);
    }
    onLoadLutFromTexture(grid, { rows: 8, cols: 23 }, `${activeTex.name.replace(/\.[^.]+$/, '')}_lut.exr`);
    onNotify(`Sampled ${activeTex.name} palette into Armor & Colors LUT`);
  };

  return (
    <div className="h-full min-h-0 grid grid-cols-1 lg:grid-cols-12 gap-3 p-3 overflow-hidden">
      <input
        ref={importInputRef}
        type="file"
        accept=".dds,.png,.jpg,.jpeg,.webp"
        className="hidden"
        onChange={(e) => {
          const f = e.target.files?.[0];
          if (f) handleImportTexture(f);
          e.target.value = '';
        }}
      />

      {/* LEFT: TEXTURE SLOTS */}
      <aside className="lg:col-span-3 flex flex-col min-h-0 bg-[#12161F] border border-white/10 rounded-lg overflow-hidden">
        <div className="px-3.5 py-2.5 border-b border-white/10 flex items-center justify-between gap-2">
          <div className="flex items-center gap-2">
            <Layers className="w-4 h-4 text-[#F5C518]" />
            <h2 className="font-display text-sm font-bold uppercase tracking-wider text-white">Textures</h2>
          </div>
          <button
            onClick={() => importInputRef.current?.click()}
            className="flex items-center gap-1 px-2.5 py-1 rounded bg-[#F5C518] text-[#0B0D12] text-xs font-bold cursor-pointer"
          >
            <Upload className="w-3.5 h-3.5" /> Import
          </button>
        </div>

        <div className="flex-1 min-h-0 overflow-y-auto p-2 space-y-1.5">
          {textures.map((t) => {
            const active = activeTex?.id === t.id;
            return (
              <div
                key={t.id}
                className={`flex items-center justify-between gap-2 p-2 rounded border transition-colors ${
                  active ? 'bg-[#F5C518]/10 border-[#F5C518]' : 'bg-[#0D1017] border-white/10 hover:border-white/25'
                }`}
              >
                <button
                  onClick={() => onSelectTexture(t.id)}
                  className="flex-1 text-left min-w-0 cursor-pointer"
                >
                  <div className="text-xs font-semibold text-white truncate">{t.name}</div>
                  <div className="text-[11px] font-mono tabular-nums text-[#94A3B8]">
                    {t.width}×{t.height} · {t.category.toUpperCase()} · {t.format}
                  </div>
                </button>
                {textures.length > 1 && (
                  <button
                    onClick={() => onDeleteTexture(t.id)}
                    aria-label={`Delete ${t.name}`}
                    className="p-1 text-[#64748B] hover:text-rose-400 cursor-pointer"
                  >
                    <Trash2 className="w-3.5 h-3.5" />
                  </button>
                )}
              </div>
            );
          })}
        </div>

        <div className="p-2.5 border-t border-white/10">
          <button
            onClick={onCommitTexturesToMod}
            className="w-full py-2 px-3 rounded bg-[#1A202E] hover:bg-[#232b3d] border border-white/10 text-xs font-semibold text-[#F5C518] flex items-center justify-center gap-1.5 cursor-pointer"
          >
            <FolderPlus className="w-3.5 h-3.5" /> Commit All Textures to Mod Pack
          </button>
        </div>
      </aside>

      {/* CENTER: TEXTURE CANVAS */}
      <div className="lg:col-span-6 flex flex-col min-h-0 bg-[#12161F] border border-white/10 rounded-lg overflow-hidden">
        <div className="px-3.5 py-2 border-b border-white/10 flex flex-wrap items-center justify-between gap-2 text-xs">
          <div className="flex items-center gap-1.5">
            <button
              onClick={() => setTool('brush')}
              className={`px-2.5 py-1 rounded flex items-center gap-1 cursor-pointer ${
                tool === 'brush' ? 'bg-[#F5C518] text-[#0B0D12] font-bold' : 'bg-[#1A202E] text-[#CBD5E1]'
              }`}
            >
              <Brush className="w-3.5 h-3.5" /> Brush
            </button>
            <button
              onClick={() => setTool('eraser')}
              className={`px-2.5 py-1 rounded flex items-center gap-1 cursor-pointer ${
                tool === 'eraser' ? 'bg-[#F5C518] text-[#0B0D12] font-bold' : 'bg-[#1A202E] text-[#CBD5E1]'
              }`}
            >
              <Eraser className="w-3.5 h-3.5" /> Eraser
            </button>
            <button
              onClick={() => setTool('eyedropper')}
              className={`px-2.5 py-1 rounded flex items-center gap-1 cursor-pointer ${
                tool === 'eyedropper' ? 'bg-[#F5C518] text-[#0B0D12] font-bold' : 'bg-[#1A202E] text-[#CBD5E1]'
              }`}
            >
              <Pipette className="w-3.5 h-3.5" /> Pick
            </button>
            <input
              type="color"
              value={brushColor}
              onChange={(e) => setBrushColor(e.target.value)}
              className="w-7 h-6 rounded border border-white/20 bg-transparent cursor-pointer ml-1"
            />
          </div>

          <div className="flex items-center gap-1">
            {(['rgba', 'r', 'g', 'b', 'a'] as const).map((ch) => (
              <button
                key={ch}
                onClick={() => setChannelMask(ch)}
                className={`px-2 py-1 rounded uppercase font-mono text-[11px] cursor-pointer ${
                  channelMask === ch ? 'bg-[#38BDF8] text-[#0B0D12] font-bold' : 'bg-[#1A202E] text-[#94A3B8]'
                }`}
              >
                {ch}
              </button>
            ))}
          </div>
        </div>

        <div className="flex-1 min-h-0 flex items-center justify-center bg-[#090B0F] p-4 overflow-auto">
          {activeTex ? (
            <canvas
              ref={canvasRef}
              onMouseDown={(e) => {
                setIsDrawing(true);
                paintAt(e.clientX, e.clientY);
              }}
              onMouseMove={(e) => isDrawing && paintAt(e.clientX, e.clientY)}
              onMouseUp={() => setIsDrawing(false)}
              onMouseLeave={() => setIsDrawing(false)}
              className="max-w-full max-h-full aspect-square border border-white/15 rounded shadow-2xl cursor-crosshair"
              style={{ imageRendering: 'pixelated', width: '440px', height: '440px' }}
            />
          ) : (
            <div className="text-xs text-[#64748B] flex items-center gap-2">
              <ImageIcon className="w-4 h-4" /> Select or import a texture
            </div>
          )}
        </div>
      </div>

      {/* RIGHT: COLOR GRADING, PATTERNS & EXPORT */}
      <aside className="lg:col-span-3 flex flex-col min-h-0 bg-[#12161F] border border-white/10 rounded-lg overflow-hidden">
        <div className="px-3.5 py-2.5 border-b border-white/10 flex items-center gap-2">
          <Sliders className="w-4 h-4 text-[#F5C518]" />
          <h2 className="font-display text-sm font-bold uppercase tracking-wider text-white">Adjust & Export</h2>
        </div>

        <div className="flex-1 min-h-0 overflow-y-auto p-3.5 space-y-4 text-xs">
          <div>
            <div className="flex justify-between mb-1">
              <span className="text-[#CBD5E1]">Brush Size</span>
              <span className="font-mono tabular-nums text-[#F5C518]">{brushRadius} px</span>
            </div>
            <input
              type="range"
              min={1}
              max={48}
              value={brushRadius}
              onChange={(e) => setBrushRadius(Number(e.target.value))}
              className="w-full accent-[#F5C518]"
            />
          </div>

          <div className="space-y-3 border-t border-white/10 pt-3">
            <div className="text-[11px] font-semibold uppercase tracking-wider text-[#94A3B8]">Color Grading</div>
            <div>
              <div className="flex justify-between mb-1">
                <span>Hue Shift</span>
                <span className="font-mono tabular-nums text-[#F5C518]">{hueShift}°</span>
              </div>
              <input
                type="range"
                min={-180}
                max={180}
                value={hueShift}
                onChange={(e) => setHueShift(Number(e.target.value))}
                className="w-full accent-[#F5C518]"
              />
            </div>
            <div>
              <div className="flex justify-between mb-1">
                <span>Saturation</span>
                <span className="font-mono tabular-nums text-[#F5C518]">{saturation.toFixed(2)}×</span>
              </div>
              <input
                type="range"
                min={0}
                max={2}
                step={0.05}
                value={saturation}
                onChange={(e) => setSaturation(Number(e.target.value))}
                className="w-full accent-[#F5C518]"
              />
            </div>
            <div>
              <div className="flex justify-between mb-1">
                <span>Exposure</span>
                <span className="font-mono tabular-nums text-[#F5C518]">{exposure.toFixed(2)} EV</span>
              </div>
              <input
                type="range"
                min={-1.5}
                max={1.5}
                step={0.05}
                value={exposure}
                onChange={(e) => setExposure(Number(e.target.value))}
                className="w-full accent-[#F5C518]"
              />
            </div>
            <div>
              <div className="flex justify-between mb-1">
                <span>Contrast</span>
                <span className="font-mono tabular-nums text-[#F5C518]">{contrast.toFixed(2)}×</span>
              </div>
              <input
                type="range"
                min={0.3}
                max={2}
                step={0.05}
                value={contrast}
                onChange={(e) => setContrast(Number(e.target.value))}
                className="w-full accent-[#F5C518]"
              />
            </div>
            <button
              onClick={applyColorAdjustments}
              className="w-full py-2 rounded bg-[#F5C518] hover:bg-[#eab308] text-[#0B0D12] font-bold flex items-center justify-center gap-1.5 cursor-pointer"
            >
              <RefreshCw className="w-3.5 h-3.5" /> Apply Grading to Texture
            </button>
          </div>

          <div className="space-y-2 border-t border-white/10 pt-3">
            <button
              onClick={generateHexPatternOnActive}
              className="w-full py-2 px-3 rounded bg-[#1A202E] hover:bg-[#232b3d] border border-white/10 text-white font-medium flex items-center justify-center gap-1.5 cursor-pointer"
            >
              <Sparkles className="w-3.5 h-3.5 text-[#F5C518]" /> Generate Tactical Camo Pattern
            </button>
            <button
              onClick={sampleTextureToLut}
              className="w-full py-2 px-3 rounded bg-[#1A202E] hover:bg-[#232b3d] border border-white/10 text-[#38BDF8] font-medium cursor-pointer"
            >
              Sample Palette to Armor LUT
            </button>
          </div>

          {activeTex && (
            <div className="space-y-2 border-t border-white/10 pt-3">
              <button
                onClick={() => {
                  const ddsBytes = encodeDdsRgba8(activeTex.width, activeTex.height, activeTex.data);
                  triggerDownload(ddsBytes, activeTex.name.replace(/\.(png|jpg|jpeg|webp)$/i, '.dds'));
                  onNotify(`Exported ${activeTex.name} as .DDS`);
                }}
                className="w-full py-2 px-3 rounded bg-[#1A202E] hover:bg-[#232b3d] border border-white/10 text-white font-semibold flex items-center justify-center gap-1.5 cursor-pointer"
              >
                <Download className="w-3.5 h-3.5 text-[#F5C518]" /> Export .DDS
              </button>
              <button
                onClick={() => {
                  const c = canvasRef.current;
                  if (!c) return;
                  c.toBlob((blob) => {
                    if (!blob) return;
                    const url = URL.createObjectURL(blob);
                    const a = document.createElement('a');
                    a.href = url;
                    a.download = activeTex.name.replace(/\.(dds|exr)$/i, '.png');
                    a.click();
                    URL.revokeObjectURL(url);
                  });
                }}
                className="w-full py-2 px-3 rounded bg-[#0D1017] hover:bg-[#1A202E] border border-white/10 text-[#CBD5E1] flex items-center justify-center gap-1.5 cursor-pointer"
              >
                <Download className="w-3.5 h-3.5" /> Export .PNG
              </button>
            </div>
          )}
        </div>
      </aside>
    </div>
  );
};
