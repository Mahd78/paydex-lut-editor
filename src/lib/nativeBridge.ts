import { invoke } from '@tauri-apps/api/core';
import { GameAssetItem } from '../types/lut';

export interface TauriArchiveEntry {
  archiveName: string;
  archivePath: string;
  fileHash: string;
  typeHash: string;
  typeName: string;
  offset: number;
  size: number;
  gpuOffset: number;
  gpuSize: number;
  streamOffset: number;
  streamSize: number;
  isPatch: boolean;
}

export interface TauriGameDataScanResult {
  dataDir: string;
  archiveCount: number;
  patchCount: number;
  archives: string[];
  entries: TauriArchiveEntry[];
}

export const HD2_FRIENDLY_CATALOG: GameAssetItem[] = [
  {
    id: 'hd2-b01-tactical',
    friendlyName: 'B-01 Tactical (Default Helldiver Armor)',
    subtitle: 'Standard Issue Medium Armor · 8-Zone ID Mask + Gold Trim',
    category: 'armor',
    unitHash: 'e0a48d0be9a7453f',
    lutHash: 'b01_tactical_lut_8x23',
    previewModel: 'trooper',
    swatchPrimary: '#242930',
    swatchSecondary: '#F5C518',
    source: 'preset',
  },
  {
    id: 'hd2-dp40-hero',
    friendlyName: 'DP-40 Hero of the Federation',
    subtitle: 'Ceremonial Medium Armor · 50% Lethal Survival',
    category: 'armor',
    unitHash: '4d91a0328c14b801',
    lutHash: 'dp40_hero_lut_8x23',
    previewModel: 'trooper',
    swatchPrimary: '#D9D6CC',
    swatchSecondary: '#EAB308',
    source: 'preset',
  },
  {
    id: 'hd2-sc30-trailblazer',
    friendlyName: 'SC-30 Trailblazer Scout',
    subtitle: 'Light Recon Suit · Hooded Cloaking Panels',
    category: 'armor',
    unitHash: '7a203e99f180c205',
    lutHash: 'sc30_scout_lut_8x23',
    previewModel: 'trooper',
    swatchPrimary: '#3E4A36',
    swatchSecondary: '#786B51',
    source: 'preset',
  },
  {
    id: 'hd2-fs05-marksman',
    friendlyName: 'FS-05 Marksman Heavy Armor',
    subtitle: 'Heavy Blast-Resistant Cuirass & Pauldrons',
    category: 'armor',
    unitHash: '91bc308f24d10e4a',
    lutHash: 'fs05_marksman_lut_8x23',
    previewModel: 'trooper',
    swatchPrimary: '#1F2329',
    swatchSecondary: '#B91C1C',
    source: 'preset',
  },
  {
    id: 'hd2-tr117-alpha',
    friendlyName: 'TR-117 Alpha Commander',
    subtitle: 'Med-Kit Medium Armor · Forest Emerald Finish',
    category: 'armor',
    unitHash: '2f8b70e5913c442d',
    lutHash: 'tr117_alpha_lut_8x23',
    previewModel: 'trooper',
    swatchPrimary: '#166534',
    swatchSecondary: '#F1F5F9',
    source: 'preset',
  },
  {
    id: 'hd2-b01-helmet',
    friendlyName: 'B-01 Tactical Helmet',
    subtitle: 'Standard Visor Helmet with Chin Guard',
    category: 'helmet',
    unitHash: '61d8e01f44b29310',
    lutHash: 'b01_helmet_lut_8x23',
    previewModel: 'trooper',
    swatchPrimary: '#242930',
    swatchSecondary: '#F5C518',
    source: 'preset',
  },
  {
    id: 'hd2-steel-veteran-helmet',
    friendlyName: 'SA-12 Servo Assisted Helmet',
    subtitle: 'Steeled Veterans Rangefinder Helmet',
    category: 'helmet',
    unitHash: 'c209f11a4d3081bc',
    lutHash: 'sa12_helmet_lut_8x23',
    previewModel: 'trooper',
    swatchPrimary: '#333840',
    swatchSecondary: '#EA580C',
    source: 'preset',
  },
  {
    id: 'hd2-cape-foesmasher',
    friendlyName: 'Foesmasher (Standard Cape)',
    subtitle: 'Full-length Tactical Cape · 5x16 Decal LUT',
    category: 'cape',
    unitHash: '31fa08c4e1297704',
    lutHash: 'cape_foesmasher_5x16',
    previewModel: 'trooper',
    swatchPrimary: '#181B20',
    swatchSecondary: '#F5C518',
    source: 'preset',
  },
  {
    id: 'hd2-cape-creek',
    friendlyName: 'Fallen Hero’s Vengeance (Malevelon Creek)',
    subtitle: 'Commemorative Split-Color Cape',
    category: 'cape',
    unitHash: '84aa203fb102c95e',
    lutHash: 'cape_creek_5x16',
    previewModel: 'trooper',
    swatchPrimary: '#1F242B',
    swatchSecondary: '#E11D48',
    source: 'preset',
  },
  {
    id: 'hd2-ar23-liberator',
    friendlyName: 'AR-23 Liberator Assault Rifle',
    subtitle: 'Primary Bullpup Carbine · Optic & Tactical Light',
    category: 'weapon',
    unitHash: '5c83b120e4a97d11',
    lutHash: 'ar23_liberator_lut',
    previewModel: 'rifle',
    swatchPrimary: '#2B3038',
    swatchSecondary: '#F5C518',
    source: 'preset',
  },
  {
    id: 'hd2-r36-eruptor',
    friendlyName: 'R-36 Eruptor Bolt-Action Rifle',
    subtitle: 'Heavy Jet-Assisted Shrapnel Rifle',
    category: 'weapon',
    unitHash: 'a7091e4b8c3200fd',
    lutHash: 'r36_eruptor_lut',
    previewModel: 'rifle',
    swatchPrimary: '#4D5542',
    swatchSecondary: '#A89460',
    source: 'preset',
  },
  {
    id: 'hd2-las98-quasar',
    friendlyName: 'LAS-99 Quasar Cannon',
    subtitle: 'Heavy Anti-Armor Energy Support Weapon',
    category: 'weapon',
    unitHash: 'f1920e4422ac781b',
    lutHash: 'las99_quasar_lut',
    previewModel: 'rifle',
    swatchPrimary: '#EAB308',
    swatchSecondary: '#334155',
    source: 'preset',
  },
];

export function isTauriDesktop(): boolean {
  return (
    typeof window !== 'undefined' &&
    Boolean((window as unknown as { __TAURI_INTERNALS__?: unknown }).__TAURI_INTERNALS__)
  );
}

export function base64ToUint8Array(b64: string): Uint8Array {
  if (!b64) return new Uint8Array(0);
  const bin = atob(b64);
  const len = bin.length;
  const bytes = new Uint8Array(len);
  for (let i = 0; i < len; i++) {
    bytes[i] = bin.charCodeAt(i);
  }
  return bytes;
}

export function uint8ArrayToBase64(bytes: Uint8Array): string {
  let bin = '';
  const chunk = 0x8000;
  for (let i = 0; i < bytes.length; i += chunk) {
    bin += String.fromCharCode(...bytes.subarray(i, i + chunk));
  }
  return btoa(bin);
}

export async function detectHd2DataFolder(): Promise<string | null> {
  if (!isTauriDesktop()) return null;
  try {
    return await invoke<string | null>('detect_hd2_data_dir');
  } catch {
    return null;
  }
}

export async function pickFolderNative(title?: string): Promise<string | null> {
  if (!isTauriDesktop()) return null;
  return await invoke<string | null>('pick_folder_dialog', { title });
}

export async function pickOpenFileNative(
  title: string,
  filterName: string,
  extensions: string[]
): Promise<string | null> {
  if (!isTauriDesktop()) return null;
  return await invoke<string | null>('pick_open_file_dialog', {
    title,
    filterName,
    extensions,
  });
}

export async function readBinaryFileNative(path: string): Promise<Uint8Array> {
  const b64 = await invoke<string>('read_binary_file', { path });
  return base64ToUint8Array(b64);
}

export async function scanHd2DataDirNative(dataDir: string): Promise<TauriGameDataScanResult> {
  return await invoke<TauriGameDataScanResult>('scan_hd2_data_dir', { dataDir });
}

export async function extractStingrayResourceNative(
  archivePath: string,
  offset: number,
  size: number,
  gpuOffset = 0,
  gpuSize = 0,
  streamOffset = 0,
  streamSize = 0
): Promise<{ main: Uint8Array; gpu: Uint8Array; stream: Uint8Array }> {
  const res = await invoke<{ mainB64: string; gpuB64: string; streamB64: string }>(
    'extract_stingray_resource',
    {
      archivePath,
      offset,
      size,
      gpuOffset,
      gpuSize,
      streamOffset,
      streamSize,
    }
  );
  return {
    main: base64ToUint8Array(res.mainB64),
    gpu: base64ToUint8Array(res.gpuB64),
    stream: base64ToUint8Array(res.streamB64),
  };
}

export async function writePatchTriadNative(
  targetDir: string,
  baseName: string,
  main: Uint8Array,
  gpu: Uint8Array,
  stream: Uint8Array
): Promise<string[]> {
  return await invoke<string[]>('write_patch_triad', {
    input: {
      targetDir,
      baseName,
      mainB64: uint8ArrayToBase64(main),
      gpuB64: uint8ArrayToBase64(gpu),
      streamB64: uint8ArrayToBase64(stream),
    },
  });
}

export function mergeDiskEntriesIntoCatalog(scan: TauriGameDataScanResult): GameAssetItem[] {
  const entryByHash = new Map<string, TauriArchiveEntry>();
  for (const e of scan.entries) {
    entryByHash.set(e.fileHash.toLowerCase(), e);
  }

  const enrichedPresets = HD2_FRIENDLY_CATALOG.map((item) => {
    const match = entryByHash.get(item.unitHash.toLowerCase());
    if (!match) return item;
    return {
      ...item,
      source: 'disk' as const,
      archiveName: match.archiveName,
      archivePath: match.archivePath,
      offset: match.offset,
      size: match.size,
      gpuOffset: match.gpuOffset,
      gpuSize: match.gpuSize,
      streamOffset: match.streamOffset,
      streamSize: match.streamSize,
      typeName: match.typeName,
    };
  });

  const sortedEntries = [...scan.entries].sort((a, b) => Number(b.isPatch) - Number(a.isPatch));
  const diskItems: GameAssetItem[] = sortedEntries
    .filter((e) => e.isPatch || e.typeName === 'unit' || e.typeName === 'mesh' || e.typeName === 'texture' || e.typeName === 'animation')
    .slice(0, 400)
    .map((e, idx) => ({
      id: `disk-${e.archiveName}-${e.fileHash}-${idx}`,
      friendlyName: e.isPatch
        ? `Modded ${e.typeName.toUpperCase()} (${e.fileHash.slice(0, 10)}...)`
        : `HD2 ${e.typeName.toUpperCase()} #${e.fileHash.slice(0, 10)}`,
      subtitle: `${e.archiveName} · ${Math.max(1, Math.round(e.size / 1024))} KB${e.gpuSize > 0 ? ` + ${Math.round(e.gpuSize / 1024)} KB GPU` : ''}`,
      category: e.typeName === 'texture' ? 'weapon' : e.isPatch ? 'archive' : 'armor',
      unitHash: e.fileHash,
      lutHash: e.fileHash,
      previewModel: e.typeName === 'texture' ? 'calibration' : 'trooper',
      swatchPrimary: e.isPatch ? '#F5C518' : '#334155',
      swatchSecondary: e.isPatch ? '#22D3EE' : '#64748B',
      source: 'disk',
      archiveName: e.archiveName,
      archivePath: e.archivePath,
      offset: e.offset,
      size: e.size,
      gpuOffset: e.gpuOffset,
      gpuSize: e.gpuSize,
      streamOffset: e.streamOffset,
      streamSize: e.streamSize,
      typeName: e.typeName,
    }));

  return [...enrichedPresets, ...diskItems];
}
