import React, { useMemo, useRef, useState } from 'react';
import { FolderOpen, HardDrive, Search, Sparkles, Upload, X } from 'lucide-react';
import { ExternalLoadedModelPayload, GameAssetCategory, GameAssetItem } from '../types/lut';
import {
  detectHd2DataFolder,
  isTauriDesktop,
  mergeDiskEntriesIntoCatalog,
  pickFolderNative,
  scanHd2DataDirNative,
} from '../lib/nativeBridge';

interface ArmoryBrowserModalProps {
  isOpen: boolean;
  onClose: () => void;
  gameDataDir: string | null;
  onGameDataDirChange: (dir: string | null) => void;
  catalogItems: GameAssetItem[];
  onCatalogItemsChange: (items: GameAssetItem[]) => void;
  activeAssetId: string | null;
  onSelectGameAsset: (item: GameAssetItem) => void;
  onLoadExternalModel: (payload: ExternalLoadedModelPayload) => void;
  onNotify: (msg: string) => void;
}

export const ArmoryBrowserModal: React.FC<ArmoryBrowserModalProps> = ({
  isOpen,
  onClose,
  gameDataDir,
  onGameDataDirChange,
  catalogItems,
  onCatalogItemsChange,
  activeAssetId,
  onSelectGameAsset,
  onLoadExternalModel,
  onNotify,
}) => {
  const [query, setQuery] = useState('');
  const [category, setCategory] = useState<'all' | GameAssetCategory>('all');
  const [scanning, setScanning] = useState(false);
  const modelInputRef = useRef<HTMLInputElement | null>(null);
  const folderFallbackRef = useRef<HTMLInputElement | null>(null);

  const filtered = useMemo(() => {
    const q = query.trim().toLowerCase();
    return catalogItems.filter((item) => {
      if (category !== 'all' && item.category !== category) return false;
      if (q) {
        return (
          item.friendlyName.toLowerCase().includes(q) ||
          item.subtitle.toLowerCase().includes(q) ||
          item.unitHash.toLowerCase().includes(q)
        );
      }
      return true;
    });
  }, [catalogItems, category, query]);

  if (!isOpen) return null;

  const handleScanFolder = async (folderPath?: string) => {
    setScanning(true);
    try {
      if (isTauriDesktop()) {
        const target =
          folderPath ||
          (await pickFolderNative('Locate Helldivers 2 Data Folder')) ||
          (await detectHd2DataFolder());
        if (!target) {
          onNotify('No folder selected.');
          return;
        }
        const scan = await scanHd2DataDirNative(target);
        onGameDataDirChange(scan.dataDir);
        onCatalogItemsChange(mergeDiskEntriesIntoCatalog(scan));
        onNotify(`Scanned ${scan.archiveCount} archives (${scan.patchCount} patch files) in Helldivers 2 data`);
      } else {
        folderFallbackRef.current?.click();
      }
    } catch (err) {
      onNotify(`Scan failed: ${err instanceof Error ? err.message : String(err)}`);
    } finally {
      setScanning(false);
    }
  };

  return (
    <div className="fixed inset-0 z-50 bg-black/80 flex items-center justify-center p-4">
      <input
        ref={modelInputRef}
        type="file"
        accept=".glb,.gltf,.fbx,.obj"
        className="hidden"
        onChange={async (e) => {
          const f = e.target.files?.[0];
          if (!f) return;
          const bytes = new Uint8Array(await f.arrayBuffer());
          onLoadExternalModel({ name: f.name, bytes });
          onClose();
          e.target.value = '';
        }}
      />
      <input
        ref={folderFallbackRef}
        type="file"
        webkitdirectory=""
        className="hidden"
        onChange={(e) => {
          const files = Array.from(e.target.files || []);
          if (files.length === 0) return;
          const relPath = (files[0] as File & { webkitRelativePath?: string }).webkitRelativePath || '';
          const folderName = relPath.split('/')[0] || 'Helldivers 2/data';
          const patchFiles = files.filter((f) => f.name.includes('.patch_'));
          onGameDataDirChange(folderName);
          onNotify(`Detected ${files.length} files (${patchFiles.length} patch files) in ${folderName}`);
          e.target.value = '';
        }}
      />

      <div className="bg-[#12161F] border border-white/15 rounded-xl max-w-4xl w-full max-h-[85vh] flex flex-col overflow-hidden shadow-2xl">
        <div className="px-5 py-3.5 border-b border-white/10 flex items-center justify-between gap-3">
          <div>
            <h2 className="font-display text-base font-bold uppercase tracking-wider text-white">
              Helldivers 2 Armory & Game Folder Browser
            </h2>
            <p className="text-xs text-[#94A3B8]">
              {gameDataDir ? `Connected: ${gameDataDir}` : 'Browse armor presets, connect Helldivers 2 data/, or import .GLB / .FBX / .OBJ meshes'}
            </p>
          </div>
          <button
            onClick={onClose}
            aria-label="Close Armory Browser"
            className="p-1.5 rounded bg-[#1A202E] text-[#CBD5E1] hover:text-white cursor-pointer"
          >
            <X className="w-4 h-4" />
          </button>
        </div>

        <div className="px-5 py-3 border-b border-white/10 flex flex-wrap items-center justify-between gap-2 bg-[#0E1219]">
          <div className="flex items-center gap-2 flex-1 min-w-[220px]">
            <div className="relative flex-1">
              <Search className="w-3.5 h-3.5 text-[#64748B] absolute left-2.5 top-2.5" />
              <input
                type="text"
                value={query}
                onChange={(e) => setQuery(e.target.value)}
                placeholder="Search armor name or Stingray hash..."
                className="w-full bg-[#12161F] border border-white/10 rounded pl-8 pr-3 py-1.5 text-xs text-white"
              />
            </div>
            <select
              value={category}
              onChange={(e) => setCategory(e.target.value as 'all' | GameAssetCategory)}
              className="bg-[#12161F] border border-white/10 rounded px-2.5 py-1.5 text-xs text-white"
            >
              <option value="all">All Categories</option>
              <option value="armor">Armor</option>
              <option value="helmet">Helmets</option>
              <option value="cape">Capes</option>
              <option value="weapon">Weapons</option>
              <option value="archive">Mod Archives</option>
            </select>
          </div>

          <div className="flex items-center gap-2">
            <button
              onClick={() => handleScanFolder()}
              disabled={scanning}
              className="flex items-center gap-1.5 px-3 py-1.5 rounded bg-[#F5C518] hover:bg-[#eab308] text-[#0B0D12] text-xs font-bold cursor-pointer disabled:opacity-50"
            >
              {isTauriDesktop() ? <HardDrive className="w-3.5 h-3.5" /> : <FolderOpen className="w-3.5 h-3.5" />}
              {scanning ? 'Scanning...' : 'Locate Game Data Folder'}
            </button>
            <button
              onClick={() => modelInputRef.current?.click()}
              className="flex items-center gap-1.5 px-3 py-1.5 rounded bg-[#1A202E] hover:bg-[#232b3d] border border-white/10 text-xs text-white cursor-pointer"
            >
              <Upload className="w-3.5 h-3.5 text-[#38BDF8]" /> Import .GLB / .FBX / .OBJ
            </button>
          </div>
        </div>

        <div className="flex-1 min-h-0 overflow-y-auto p-5 grid grid-cols-1 md:grid-cols-2 lg:grid-cols-3 gap-2.5">
          {filtered.map((item) => {
            const active = item.id === activeAssetId;
            return (
              <button
                key={item.id}
                onClick={() => {
                  onSelectGameAsset(item);
                  onClose();
                }}
                className={`p-3 rounded-lg border text-left transition-colors cursor-pointer ${
                  active
                    ? 'bg-[#F5C518]/10 border-[#F5C518]'
                    : 'bg-[#0D1017] border-white/10 hover:border-white/25'
                }`}
              >
                <div className="flex items-center justify-between gap-2 mb-1">
                  <span className="text-xs font-semibold text-white truncate">{item.friendlyName}</span>
                  {item.source === 'disk' && (
                    <Sparkles className="w-3.5 h-3.5 text-[#F5C518] shrink-0" />
                  )}
                </div>
                <p className="text-[11px] text-[#94A3B8] truncate">{item.subtitle}</p>
              </button>
            );
          })}
        </div>
      </div>
    </div>
  );
};
