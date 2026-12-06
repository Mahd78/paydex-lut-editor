import React, { useRef, useState } from 'react';
import {
  Archive,
  Download,
  Edit3,
  FileCode2,
  FolderPlus,
  Package,
  RefreshCw,
  Trash2,
  Upload,
} from 'lucide-react';
import { unzipSync } from 'fflate';
import { ModArchiveFile, ModManifest } from '../types/lut';
import { parseStingrayPatchTriad } from '../lib/stingrayEngine';

interface ModPackageManagerProps {
  manifest: ModManifest;
  onUpdateManifest: (m: ModManifest) => void;
  modFiles: ModArchiveFile[];
  onAddModFiles: (files: ModArchiveFile[]) => void;
  onRenameModFile: (id: string, newPath: string) => void;
  onDeleteModFile: (id: string) => void;
  onOpenFileInLutStudio: (file: ModArchiveFile) => void;
  onOpenFileInTextureForge: (file: ModArchiveFile) => void;
  onOpenFileInAnimationStudio: (file: ModArchiveFile) => void;
  onCommitStudioToMod: (target: 'lut' | 'textures' | 'animations') => void;
  onBatchRecolorModLuts: (hue: number, sat: number, bri: number) => void;
  onExportZip: () => void;
  onExportPatchTriad: () => void;
  onNotify: (msg: string) => void;
}

export const ModPackageManager: React.FC<ModPackageManagerProps> = ({
  manifest,
  onUpdateManifest,
  modFiles,
  onAddModFiles,
  onRenameModFile,
  onDeleteModFile,
  onOpenFileInLutStudio,
  onOpenFileInTextureForge,
  onOpenFileInAnimationStudio,
  onCommitStudioToMod,
  onBatchRecolorModLuts,
  onExportZip,
  onExportPatchTriad,
  onNotify,
}) => {
  const importInputRef = useRef<HTMLInputElement | null>(null);
  const [editingId, setEditingId] = useState<string | null>(null);
  const [editingPath, setEditingPath] = useState('');
  const [batchHue, setBatchHue] = useState(0);
  const [batchSat, setBatchSat] = useState(1);
  const [batchBri, setBatchBri] = useState(1);

  const handleImportModFiles = async (fileList: FileList) => {
    const files = Array.from(fileList);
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
        onAddModFiles(extracted);
        onNotify(`Extracted ${extracted.length} entries from ${mainPatch.name}`);
      } catch (err) {
        onNotify(`Patch read failed: ${err instanceof Error ? err.message : String(err)}`);
      }
      return;
    }

    const incoming: ModArchiveFile[] = [];
    for (const file of files) {
      const lower = file.name.toLowerCase();
      const bytes = new Uint8Array(await file.arrayBuffer());
      if (lower.endsWith('.zip')) {
        try {
          const unzipped = unzipSync(bytes);
          for (const [entryPath, entryBytes] of Object.entries(unzipped)) {
            if (!entryBytes || entryBytes.length === 0 || entryPath.endsWith('/')) continue;
            const eLower = entryPath.toLowerCase();
            incoming.push({
              id: `zip-${Date.now()}-${entryPath}`,
              path: entryPath,
              name: entryPath.split('/').pop() || entryPath,
              kind: eLower.endsWith('.exr')
                ? 'lut-exr'
                : eLower.endsWith('.dds')
                  ? entryPath.includes('lut')
                    ? 'lut-dds'
                    : 'texture-dds'
                  : eLower.endsWith('.png')
                    ? 'texture-png'
                    : eLower.endsWith('.animation') || eLower.endsWith('.stga')
                      ? 'animation'
                      : 'unknown',
              bytes: entryBytes,
              size: entryBytes.length,
              modified: false,
            });
          }
        } catch (err) {
          onNotify(`ZIP unpack error: ${err instanceof Error ? err.message : String(err)}`);
        }
      } else {
        incoming.push({
          id: `imp-${Date.now()}-${file.name}`,
          path: file.name,
          name: file.name,
          kind: lower.endsWith('.exr')
            ? 'lut-exr'
            : lower.endsWith('.dds')
              ? 'texture-dds'
              : lower.endsWith('.png')
                ? 'texture-png'
                : lower.endsWith('.animation')
                  ? 'animation'
                  : 'unknown',
          bytes,
          size: bytes.length,
          modified: false,
        });
      }
    }
    if (incoming.length > 0) {
      onAddModFiles(incoming);
      onNotify(`Imported ${incoming.length} file(s) into Mod Pack`);
    }
  };

  return (
    <div className="h-full min-h-0 grid grid-cols-1 lg:grid-cols-12 gap-3 p-3 overflow-hidden">
      <input
        ref={importInputRef}
        type="file"
        multiple
        accept=".zip,.patch_0,.gpu_resources,.stream,.exr,.dds,.png,.animation"
        className="hidden"
        onChange={(e) => {
          if (e.target.files) handleImportModFiles(e.target.files);
          e.target.value = '';
        }}
      />

      {/* LEFT: MOD METADATA & COMMIT ACTIONS */}
      <aside className="lg:col-span-4 flex flex-col min-h-0 bg-[#12161F] border border-white/10 rounded-lg overflow-hidden">
        <div className="px-4 py-3 border-b border-white/10 flex items-center justify-between">
          <div className="flex items-center gap-2">
            <Package className="w-4 h-4 text-[#F5C518]" />
            <h2 className="font-display text-sm font-bold uppercase tracking-wider text-white">Mod Metadata</h2>
          </div>
          <button
            onClick={() => importInputRef.current?.click()}
            className="flex items-center gap-1 px-2.5 py-1 rounded bg-[#F5C518] text-[#0B0D12] text-xs font-bold cursor-pointer"
          >
            <Upload className="w-3.5 h-3.5" /> Import Mod
          </button>
        </div>

        <div className="flex-1 min-h-0 overflow-y-auto p-4 space-y-3 text-xs">
          <label className="block space-y-1">
            <span className="text-[#94A3B8]">Mod Name</span>
            <input
              type="text"
              value={manifest.name}
              onChange={(e) => onUpdateManifest({ ...manifest, name: e.target.value })}
              className="w-full bg-[#0D1017] border border-white/10 rounded px-2.5 py-1.5 text-white"
            />
          </label>
          <div className="grid grid-cols-2 gap-2">
            <label className="block space-y-1">
              <span className="text-[#94A3B8]">Author</span>
              <input
                type="text"
                value={manifest.author}
                onChange={(e) => onUpdateManifest({ ...manifest, author: e.target.value })}
                className="w-full bg-[#0D1017] border border-white/10 rounded px-2.5 py-1.5 text-white"
              />
            </label>
            <label className="block space-y-1">
              <span className="text-[#94A3B8]">Version</span>
              <input
                type="text"
                value={manifest.version}
                onChange={(e) => onUpdateManifest({ ...manifest, version: e.target.value })}
                className="w-full bg-[#0D1017] border border-white/10 rounded px-2.5 py-1.5 text-white font-mono"
              />
            </label>
          </div>
          <label className="block space-y-1">
            <span className="text-[#94A3B8]">Base Archive Hash (.patch_0)</span>
            <input
              type="text"
              value={manifest.baseArchiveHash}
              onChange={(e) => onUpdateManifest({ ...manifest, baseArchiveHash: e.target.value })}
              className="w-full bg-[#0D1017] border border-white/10 rounded px-2.5 py-1.5 text-[#F5C518] font-mono"
            />
          </label>

          <div className="pt-2 border-t border-white/10 space-y-1.5">
            <div className="text-[11px] font-semibold uppercase tracking-wider text-[#94A3B8]">
              Commit Active Studio Edits
            </div>
            <div className="grid grid-cols-3 gap-1.5">
              <button
                onClick={() => onCommitStudioToMod('lut')}
                className="py-1.5 px-2 rounded bg-[#1A202E] hover:bg-[#232b3d] border border-white/10 text-white font-medium cursor-pointer"
              >
                + LUT
              </button>
              <button
                onClick={() => onCommitStudioToMod('textures')}
                className="py-1.5 px-2 rounded bg-[#1A202E] hover:bg-[#232b3d] border border-white/10 text-white font-medium cursor-pointer"
              >
                + Textures
              </button>
              <button
                onClick={() => onCommitStudioToMod('animations')}
                className="py-1.5 px-2 rounded bg-[#1A202E] hover:bg-[#232b3d] border border-white/10 text-white font-medium cursor-pointer"
              >
                + Emotes
              </button>
            </div>
          </div>

          <div className="pt-2 border-t border-white/10 space-y-2">
            <div className="text-[11px] font-semibold uppercase tracking-wider text-[#94A3B8]">
              Batch Recolor All Mod LUTs
            </div>
            <div className="flex justify-between">
              <span>Hue Shift</span>
              <span className="font-mono tabular-nums text-[#F5C518]">{batchHue}°</span>
            </div>
            <input
              type="range"
              min={-180}
              max={180}
              value={batchHue}
              onChange={(e) => setBatchHue(Number(e.target.value))}
              className="w-full accent-[#F5C518]"
            />
            <div className="flex justify-between">
              <span>Saturation</span>
              <span className="font-mono tabular-nums text-[#F5C518]">{batchSat.toFixed(2)}×</span>
            </div>
            <input
              type="range"
              min={0}
              max={2}
              step={0.05}
              value={batchSat}
              onChange={(e) => setBatchSat(Number(e.target.value))}
              className="w-full accent-[#F5C518]"
            />
            <div className="flex justify-between">
              <span>Brightness</span>
              <span className="font-mono tabular-nums text-[#F5C518]">{batchBri.toFixed(2)}×</span>
            </div>
            <input
              type="range"
              min={0.2}
              max={2}
              step={0.05}
              value={batchBri}
              onChange={(e) => setBatchBri(Number(e.target.value))}
              className="w-full accent-[#F5C518]"
            />
            <button
              onClick={() => onBatchRecolorModLuts(batchHue, batchSat, batchBri)}
              className="w-full py-1.5 rounded bg-[#1A202E] hover:bg-[#232b3d] border border-white/10 text-[#38BDF8] font-semibold flex items-center justify-center gap-1.5 cursor-pointer"
            >
              <RefreshCw className="w-3.5 h-3.5" /> Recolor Packaged LUTs
            </button>
          </div>
        </div>

        <div className="p-3 border-t border-white/10 grid grid-cols-2 gap-2">
          <button
            onClick={onExportPatchTriad}
            className="py-2 px-3 rounded bg-[#F5C518] hover:bg-[#eab308] text-[#0B0D12] text-xs font-bold flex items-center justify-center gap-1.5 cursor-pointer"
          >
            <Archive className="w-3.5 h-3.5" /> Export .patch_0
          </button>
          <button
            onClick={onExportZip}
            className="py-2 px-3 rounded bg-[#1A202E] hover:bg-[#232b3d] border border-white/10 text-xs font-semibold text-white flex items-center justify-center gap-1.5 cursor-pointer"
          >
            <Download className="w-3.5 h-3.5 text-[#38BDF8]" /> Export .ZIP
          </button>
        </div>
      </aside>

      {/* RIGHT: MOD CONTENTS INSPECTOR */}
      <section className="lg:col-span-8 flex flex-col min-h-0 bg-[#12161F] border border-white/10 rounded-lg overflow-hidden">
        <div className="px-4 py-3 border-b border-white/10 flex items-center justify-between">
          <div className="flex items-center gap-2">
            <FileCode2 className="w-4 h-4 text-[#F5C518]" />
            <h2 className="font-display text-sm font-bold uppercase tracking-wider text-white">
              Mod Contents ({modFiles.length} file{modFiles.length === 1 ? '' : 's'})
            </h2>
          </div>
          <span className="text-xs text-[#94A3B8]">
            Drop or import any existing Helldivers 2 mod (.zip or .patch_0) to adjust its LUTs, textures, or animations
          </span>
        </div>

        <div className="flex-1 min-h-0 overflow-y-auto p-3 space-y-2">
          {modFiles.length === 0 ? (
            <div className="h-full flex flex-col items-center justify-center text-center p-8 border border-dashed border-white/10 rounded-lg">
              <FolderPlus className="w-8 h-8 text-[#F5C518] mb-2" />
              <p className="text-sm font-semibold text-white">Mod Pack is Empty</p>
              <p className="text-xs text-[#94A3B8] max-w-md mt-1">
                Commit your current Armor LUT, Textures, or Emotes from the left panel, or click Import Mod to unpack an existing .zip or .patch_0 archive.
              </p>
            </div>
          ) : (
            modFiles.map((file) => (
              <div
                key={file.id}
                className="p-3 rounded-lg bg-[#0D1017] border border-white/10 flex flex-wrap items-center justify-between gap-3 text-xs"
              >
                <div className="min-w-0 flex-1">
                  {editingId === file.id ? (
                    <div className="flex items-center gap-2">
                      <input
                        type="text"
                        value={editingPath}
                        onChange={(e) => setEditingPath(e.target.value)}
                        className="flex-1 bg-[#12161F] border border-[#F5C518] rounded px-2 py-1 text-white font-mono"
                      />
                      <button
                        onClick={() => {
                          onRenameModFile(file.id, editingPath);
                          setEditingId(null);
                        }}
                        className="px-2 py-1 rounded bg-[#F5C518] text-[#0B0D12] font-bold cursor-pointer"
                      >
                        Save
                      </button>
                    </div>
                  ) : (
                    <>
                      <div className="font-mono font-semibold text-white truncate">{file.path}</div>
                      <div className="text-[11px] font-mono tabular-nums text-[#94A3B8]">
                        {file.kind} · {(file.size / 1024).toFixed(1)} KB {file.meta ? `· ${file.meta}` : ''}
                      </div>
                    </>
                  )}
                </div>

                <div className="flex items-center gap-1.5">
                  {(file.kind === 'lut-exr' || file.kind === 'lut-dds') && (
                    <button
                      onClick={() => onOpenFileInLutStudio(file)}
                      className="px-2.5 py-1 rounded bg-[#F5C518]/15 border border-[#F5C518]/40 text-[#F5C518] font-medium cursor-pointer"
                    >
                      Edit LUT
                    </button>
                  )}
                  {(file.kind === 'texture-dds' || file.kind === 'texture-png') && (
                    <button
                      onClick={() => onOpenFileInTextureForge(file)}
                      className="px-2.5 py-1 rounded bg-[#38BDF8]/15 border border-[#38BDF8]/40 text-[#38BDF8] font-medium cursor-pointer"
                    >
                      Edit Texture
                    </button>
                  )}
                  {file.kind === 'animation' && (
                    <button
                      onClick={() => onOpenFileInAnimationStudio(file)}
                      className="px-2.5 py-1 rounded bg-emerald-500/15 border border-emerald-500/40 text-emerald-300 font-medium cursor-pointer"
                    >
                      Edit Emote
                    </button>
                  )}
                  <button
                    onClick={() => {
                      setEditingId(file.id);
                      setEditingPath(file.path);
                    }}
                    aria-label={`Rename ${file.name}`}
                    className="p-1.5 rounded bg-[#1A202E] text-[#CBD5E1] hover:text-white cursor-pointer"
                  >
                    <Edit3 className="w-3.5 h-3.5" />
                  </button>
                  <button
                    onClick={() => onDeleteModFile(file.id)}
                    aria-label={`Remove ${file.name}`}
                    className="p-1.5 rounded bg-[#1A202E] text-rose-400 hover:bg-rose-500/20 cursor-pointer"
                  >
                    <Trash2 className="w-3.5 h-3.5" />
                  </button>
                </div>
              </div>
            ))
          )}
        </div>
      </section>
    </div>
  );
};
