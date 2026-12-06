import * as texDecoder from 'tex-decoder';
import {
  AnimationClipData,
  LUTDimensions,
  LUTEntry,
  LUTGrid,
  MaterialPreset,
  ModArchiveFile,
  ModManifest,
} from '../types/lut';
import { parseDds, encodeDdsFloat32 } from './ddsCodec';
import { parseExr } from './exrCodec';
import { ALL_BONE_IDS } from './defaultProject';

const DDS_MAGIC = 0x20534444;
const FOURCC_DXT1 = 0x31545844;
const FOURCC_DXT3 = 0x33545844;
const FOURCC_DXT5 = 0x35545844;
const FOURCC_DX10 = 0x30315844;

export const MATERIAL_PRESETS: MaterialPreset[] = [
  {
    id: 'hd2-gold',
    name: 'Helldiver Gold',
    previewHex: '#F5C518',
    col1: { r: 0.96, g: 0.77, b: 0.09, a: 1.0 },
    col8: { r: 0.85, g: 0.85, b: 0.85, a: 0.85 },
    col11: { r: 0.28, g: 0.0, b: 0.0, a: 0.0 },
    col13: { r: 1.0, g: 0.9, b: 0.45, a: 0.45 },
    col14: { r: 0.0, g: 0.0, b: 0.0, a: 0.0 },
    col22: { r: 0.0, g: 0.0, b: 0.0, a: -1.0 },
  },
  {
    id: 'matte-polymer',
    name: 'Matte Armor Polymer',
    previewHex: '#2C323B',
    col1: { r: 0.17, g: 0.2, b: 0.23, a: 0.0 },
    col8: { r: 0.1, g: 0.1, b: 0.1, a: 0.1 },
    col11: { r: 0.62, g: 0.0, b: 0.0, a: 0.0 },
    col13: { r: 0.3, g: 0.33, b: 0.36, a: 0.2 },
    col14: { r: 0.0, g: 0.0, b: 0.0, a: 0.0 },
    col22: { r: 0.0, g: 0.0, b: 0.0, a: -1.0 },
  },
  {
    id: 'brushed-titanium',
    name: 'Brushed Titanium',
    previewHex: '#8E9BAE',
    col1: { r: 0.56, g: 0.61, b: 0.68, a: 1.0 },
    col8: { r: 0.88, g: 0.88, b: 0.88, a: 0.88 },
    col11: { r: 0.34, g: 0.0, b: 0.0, a: 0.0 },
    col13: { r: 0.85, g: 0.9, b: 0.95, a: 0.35 },
    col14: { r: 0.0, g: 0.0, b: 0.0, a: 0.0 },
    col22: { r: 0.0, g: 0.0, b: 0.0, a: -1.0 },
  },
  {
    id: 'tactical-undersuit',
    name: 'Tactical Undersuit',
    previewHex: '#181A1F',
    col1: { r: 0.09, g: 0.1, b: 0.12, a: 0.0 },
    col8: { r: 0.0, g: 0.0, b: 0.0, a: 0.0 },
    col11: { r: 0.85, g: 0.0, b: 0.0, a: 0.0 },
    col13: { r: 0.15, g: 0.16, b: 0.18, a: 0.0 },
    col14: { r: 0.0, g: 0.0, b: 0.0, a: 0.0 },
    col22: { r: 0.0, g: 0.0, b: 0.0, a: -1.0 },
  },
  {
    id: 'cyan-visor',
    name: 'Glowing Cyan Visor',
    previewHex: '#22D3EE',
    col1: { r: 0.13, g: 0.83, b: 0.93, a: 0.0 },
    col8: { r: 0.25, g: 0.25, b: 0.25, a: 0.25 },
    col11: { r: 0.12, g: 0.0, b: 0.0, a: 0.0 },
    col13: { r: 0.5, g: 0.95, b: 1.0, a: 0.2 },
    col14: { r: 0.032, g: 0.0, b: 0.0, a: 0.0 },
    col22: { r: 0.0, g: 0.0, b: 0.0, a: -1.0 },
  },
  {
    id: 'crimson-shock',
    name: 'Crimson Shockplate',
    previewHex: '#C73829',
    col1: { r: 0.78, g: 0.22, b: 0.16, a: 1.0 },
    col8: { r: 0.45, g: 0.45, b: 0.45, a: 0.45 },
    col11: { r: 0.34, g: 0.0, b: 0.0, a: 0.0 },
    col13: { r: 0.95, g: 0.68, b: 0.2, a: 0.45 },
    col14: { r: 0.0, g: 0.0, b: 0.0, a: 0.0 },
    col22: { r: 0.0, g: 0.0, b: 0.0, a: -1.0 },
  },
  {
    id: 'mirror-chrome',
    name: 'Mirror Chrome',
    previewHex: '#E8EEF5',
    col1: { r: 0.91, g: 0.93, b: 0.96, a: 1.0 },
    col8: { r: 1.0, g: 1.0, b: 1.0, a: 1.0 },
    col11: { r: 0.08, g: 0.0, b: 0.0, a: 0.0 },
    col13: { r: 1.0, g: 1.0, b: 1.0, a: 0.2 },
    col14: { r: 0.0, g: 0.0, b: 0.0, a: 0.0 },
    col22: { r: 0.0, g: 0.0, b: 0.0, a: -1.0 },
  },
  {
    id: 'plasma-green',
    name: 'Plasma Green Glow',
    previewHex: '#22C55E',
    col1: { r: 0.13, g: 0.77, b: 0.37, a: 0.0 },
    col8: { r: 0.15, g: 0.15, b: 0.15, a: 0.15 },
    col11: { r: 0.22, g: 0.0, b: 0.0, a: 0.0 },
    col13: { r: 0.5, g: 1.0, b: 0.65, a: 0.2 },
    col14: { r: 0.04, g: 0.0, b: 0.0, a: 0.0 },
    col22: { r: 0.0, g: 0.0, b: 0.0, a: -1.0 },
  },
];

function hexToRgbTuple(hex: string): [number, number, number] {
  const clean = hex.replace('#', '');
  if (clean.length !== 6) return [0.25, 0.28, 0.32];
  return [
    parseInt(clean.slice(0, 2), 16) / 255,
    parseInt(clean.slice(2, 4), 16) / 255,
    parseInt(clean.slice(4, 6), 16) / 255,
  ];
}

function makeLutRow(
  primaryHex: string,
  opts?: {
    metalness?: number;
    roughness?: number;
    emissive?: number;
    bump?: number;
    edgeWear?: boolean;
    edgeHex?: string;
    rimSupport?: boolean;
  }
): LUTEntry[] {
  const row: LUTEntry[] = Array.from({ length: 23 }, () => ({ r: 0, g: 0, b: 0, a: 0 }));
  const [r, g, b] = hexToRgbTuple(primaryHex);
  const metal = opts?.metalness ?? 0.25;
  const rough = opts?.roughness ?? 0.42;
  const emissive = opts?.emissive ?? 0;
  const [er, eg, eb] = opts?.edgeHex ? hexToRgbTuple(opts.edgeHex) : [Math.min(1, r + 0.18), Math.min(1, g + 0.18), Math.min(1, b + 0.18)];

  row[0] = {
    r,
    g,
    b,
    a: opts?.edgeWear ? 1.0 : opts?.rimSupport ? 2.0 : 0.0,
  };
  row[1] = { r: opts?.bump ?? 2, g: 0.72, b: 0, a: 0 };
  row[7] = { r: metal, g: metal, b: metal, a: metal };
  row[10] = { r: rough, g: 0, b: opts?.rimSupport ? 0.35 : 0, a: 0 };
  row[12] = { r: er, g: eg, b: eb, a: opts?.edgeWear ? 0.45 : 0 };
  row[13] = { r: emissive, g: 0, b: 0, a: 0 };
  row[21] = { r: 220, g: 1, b: 1, a: -1 };
  row[22] = { r: 1, g: 0.25, b: 0.15, a: 0 };
  return row;
}

/**
 * Generates an authentic 8x23 Helldivers 2 Material LUT tailored to each armor, helmet, cape, or weapon.
 */
export function getPresetLutForCatalogAsset(assetId: string): LUTGrid {
  switch (assetId) {
    case 'hd2-dp40-hero': // Ivory / Gold Ceremonial
      return [
        makeLutRow('#D9D6CC', { metalness: 0.35, roughness: 0.34, bump: 2, edgeWear: true, edgeHex: '#EAB308' }),
        makeLutRow('#EAB308', { metalness: 0.92, roughness: 0.24, bump: 14, edgeWear: true, edgeHex: '#FEF08A' }),
        makeLutRow('#1E2229', { metalness: 0.05, roughness: 0.84, bump: 18 }),
        makeLutRow('#FACC15', { metalness: 0.7, roughness: 0.14, emissive: 0.018 }),
        makeLutRow('#B89535', { metalness: 0.88, roughness: 0.28, bump: 14 }),
        makeLutRow('#F5C518', { metalness: 0.2, roughness: 0.2, emissive: 0.042 }),
        makeLutRow('#8F1D1D', { metalness: 0.06, roughness: 0.82, bump: 16 }),
        makeLutRow('#EAB308', { metalness: 0.8, roughness: 0.3, bump: 14 }),
      ];
    case 'hd2-sc30-trailblazer': // Scout Olive & Coyote Tan
      return [
        makeLutRow('#3E4A36', { metalness: 0.12, roughness: 0.58, bump: 18 }),
        makeLutRow('#786B51', { metalness: 0.08, roughness: 0.68, bump: 16 }),
        makeLutRow('#232620', { metalness: 0.04, roughness: 0.88, bump: 18 }),
        makeLutRow('#22D3EE', { metalness: 0.25, roughness: 0.12, emissive: 0.032 }),
        makeLutRow('#57534E', { metalness: 0.55, roughness: 0.45, bump: 14 }),
        makeLutRow('#38BDF8', { metalness: 0.15, roughness: 0.2, emissive: 0.036 }),
        makeLutRow('#4A4535', { metalness: 0.05, roughness: 0.84, bump: 16 }),
        makeLutRow('#A1916D', { metalness: 0.12, roughness: 0.6, bump: 15 }),
      ];
    case 'hd2-fs05-marksman': // Heavy Marksman Charcoal & Crimson
      return [
        makeLutRow('#1F2329', { metalness: 0.52, roughness: 0.44, bump: 14, edgeWear: true, edgeHex: '#64748B' }),
        makeLutRow('#B91C1C', { metalness: 0.42, roughness: 0.36, bump: 2 }),
        makeLutRow('#14161A', { metalness: 0.05, roughness: 0.85, bump: 18 }),
        makeLutRow('#F87171', { metalness: 0.2, roughness: 0.15, emissive: 0.03 }),
        makeLutRow('#475569', { metalness: 0.82, roughness: 0.32, bump: 14 }),
        makeLutRow('#EF4444', { metalness: 0.15, roughness: 0.2, emissive: 0.038 }),
        makeLutRow('#2A1C1E', { metalness: 0.05, roughness: 0.82, bump: 16 }),
        makeLutRow('#DC2626', { metalness: 0.35, roughness: 0.42, bump: 15 }),
      ];
    case 'hd2-tr117-alpha': // Med-Kit Emerald & White
      return [
        makeLutRow('#166534', { metalness: 0.32, roughness: 0.36, bump: 2 }),
        makeLutRow('#F1F5F9', { metalness: 0.22, roughness: 0.32, bump: 2 }),
        makeLutRow('#1E293B', { metalness: 0.06, roughness: 0.84, bump: 18 }),
        makeLutRow('#4ADE80', { metalness: 0.25, roughness: 0.12, emissive: 0.028 }),
        makeLutRow('#64748B', { metalness: 0.8, roughness: 0.3, bump: 14 }),
        makeLutRow('#22C55E', { metalness: 0.15, roughness: 0.2, emissive: 0.04 }),
        makeLutRow('#14532D', { metalness: 0.05, roughness: 0.82, bump: 16 }),
        makeLutRow('#DC2626', { metalness: 0.2, roughness: 0.35, bump: 2 }),
      ];
    case 'hd2-steel-veteran-helmet': // Steeled Veterans Burnt Orange & Titanium
      return [
        makeLutRow('#333840', { metalness: 0.72, roughness: 0.36, bump: 14, edgeWear: true, edgeHex: '#94A3B8' }),
        makeLutRow('#EA580C', { metalness: 0.38, roughness: 0.4, bump: 2 }),
        makeLutRow('#1C1F24', { metalness: 0.05, roughness: 0.85, bump: 18 }),
        makeLutRow('#F59E0B', { metalness: 0.3, roughness: 0.14, emissive: 0.028 }),
        makeLutRow('#94A3B8', { metalness: 0.9, roughness: 0.25, bump: 14 }),
        makeLutRow('#FB923C', { metalness: 0.2, roughness: 0.2, emissive: 0.036 }),
        makeLutRow('#27272A', { metalness: 0.05, roughness: 0.82, bump: 16 }),
        makeLutRow('#EA580C', { metalness: 0.45, roughness: 0.38, bump: 15 }),
      ];
    case 'hd2-cape-creek': // Malevelon Creek Split Crimson/Charcoal
      return [
        makeLutRow('#1F242B', { metalness: 0.35, roughness: 0.38, bump: 23 }),
        makeLutRow('#E11D48', { metalness: 0.25, roughness: 0.45, bump: 16 }),
        makeLutRow('#17191E', { metalness: 0.05, roughness: 0.86, bump: 18 }),
        makeLutRow('#38BDF8', { metalness: 0.2, roughness: 0.15, emissive: 0.025 }),
        makeLutRow('#64748B', { metalness: 0.8, roughness: 0.32, bump: 14 }),
        makeLutRow('#F5C518', { metalness: 0.15, roughness: 0.2, emissive: 0.035 }),
        makeLutRow('#181B20', { metalness: 0.05, roughness: 0.84, bump: 16 }),
        makeLutRow('#DC2626', { metalness: 0.2, roughness: 0.5, bump: 16 }),
      ];
    case 'hd2-r36-eruptor': // Olive / Khaki Heavy Bolt Rifle
      return [
        makeLutRow('#4D5542', { metalness: 0.45, roughness: 0.42, bump: 14, edgeWear: true, edgeHex: '#9CA3AF' }),
        makeLutRow('#A89460', { metalness: 0.25, roughness: 0.5, bump: 2 }),
        makeLutRow('#1E2024', { metalness: 0.08, roughness: 0.8, bump: 18 }),
        makeLutRow('#38BDF8', { metalness: 0.3, roughness: 0.1, emissive: 0.03 }),
        makeLutRow('#525866', { metalness: 0.86, roughness: 0.3, bump: 14 }),
        makeLutRow('#FACC15', { metalness: 0.2, roughness: 0.2, emissive: 0.032 }),
        makeLutRow('#27272A', { metalness: 0.05, roughness: 0.82, bump: 16 }),
        makeLutRow('#D97706', { metalness: 0.4, roughness: 0.4, bump: 14 }),
      ];
    case 'hd2-las98-quasar': // Yellow / Plasma Cyan Energy Support Cannon
      return [
        makeLutRow('#EAB308', { metalness: 0.52, roughness: 0.32, bump: 2 }),
        makeLutRow('#334155', { metalness: 0.72, roughness: 0.34, bump: 14 }),
        makeLutRow('#181B20', { metalness: 0.08, roughness: 0.8, bump: 18 }),
        makeLutRow('#22D3EE', { metalness: 0.3, roughness: 0.08, emissive: 0.05 }),
        makeLutRow('#94A3B8', { metalness: 0.9, roughness: 0.22, bump: 14 }),
        makeLutRow('#06B6D4', { metalness: 0.2, roughness: 0.12, emissive: 0.058 }),
        makeLutRow('#1E293B', { metalness: 0.06, roughness: 0.8, bump: 16 }),
        makeLutRow('#FACC15', { metalness: 0.5, roughness: 0.3, bump: 14 }),
      ];
    case 'hd2-ar23-liberator': // Liberator Carbine Steel & Gold
      return [
        makeLutRow('#2B3038', { metalness: 0.62, roughness: 0.38, bump: 14 }),
        makeLutRow('#F5C518', { metalness: 0.45, roughness: 0.35, bump: 2 }),
        makeLutRow('#17191E', { metalness: 0.06, roughness: 0.84, bump: 18 }),
        makeLutRow('#22D3EE', { metalness: 0.25, roughness: 0.1, emissive: 0.03 }),
        makeLutRow('#64748B', { metalness: 0.88, roughness: 0.28, bump: 14 }),
        makeLutRow('#38BDF8', { metalness: 0.15, roughness: 0.2, emissive: 0.036 }),
        makeLutRow('#181B20', { metalness: 0.05, roughness: 0.82, bump: 16 }),
        makeLutRow('#F5C518', { metalness: 0.35, roughness: 0.4, bump: 2 }),
      ];
    default: // B-01 Tactical & B-01 Helmet & Foesmasher
      return [
        makeLutRow('#242930', { metalness: 0.36, roughness: 0.38, bump: 23 }),
        makeLutRow('#F5C518', { metalness: 0.72, roughness: 0.28, bump: 2 }),
        makeLutRow('#17191E', { metalness: 0.04, roughness: 0.86, bump: 18 }),
        makeLutRow('#22D3EE', { metalness: 0.25, roughness: 0.12, emissive: 0.024 }),
        makeLutRow('#7C8594', { metalness: 0.85, roughness: 0.3, bump: 14 }),
        makeLutRow('#F5C518', { metalness: 0.15, roughness: 0.18, emissive: 0.032 }),
        makeLutRow('#181B20', { metalness: 0.04, roughness: 0.84, bump: 16 }),
        makeLutRow('#C73829', { metalness: 0.2, roughness: 0.5, bump: 16 }),
      ];
  }
}

export function encodeDdsRgba8(width: number, height: number, rgba: Uint8ClampedArray): Uint8Array {
  const headerSize = 128;
  const out = new Uint8Array(headerSize + width * height * 4);
  const view = new DataView(out.buffer);

  view.setUint32(0, DDS_MAGIC, true);
  view.setUint32(4, 124, true);
  view.setUint32(8, 0x1 | 0x2 | 0x4 | 0x1000 | 0x8, true);
  view.setUint32(12, height, true);
  view.setUint32(16, width, true);
  view.setUint32(20, width * 4, true);
  view.setUint32(28, 1, true);

  // Pixel format: DDPF_RGB | DDPF_ALPHAPIXELS (0x41)
  view.setUint32(76, 32, true);
  view.setUint32(80, 0x41, true);
  view.setUint32(88, 32, true);
  view.setUint32(92, 0x000000ff, true);
  view.setUint32(96, 0x0000ff00, true);
  view.setUint32(100, 0x00ff0000, true);
  view.setUint32(104, 0xff000000, true);
  view.setUint32(108, 0x1000, true);

  out.set(rgba.subarray(0, width * height * 4), headerSize);
  return out;
}

/**
 * Reconstructs a valid DX10 DDS container from a Helldivers 2 Stingray .texture asset (main header + gpu/stream mip data)
 */
export function stingrayTextureToDds(mainBytes: Uint8Array, gpuBytes: Uint8Array, streamBytes: Uint8Array): Uint8Array | null {
  const payload = gpuBytes.length > 0 ? gpuBytes : streamBytes.length > 0 ? streamBytes : null;
  if (mainBytes.length >= 128 && new DataView(mainBytes.buffer, mainBytes.byteOffset, 4).getUint32(0, true) === DDS_MAGIC) {
    return mainBytes;
  }

  // Parse Stingray texture header (~64-128 bytes) to extract dimensions + DXGI format
  let width = 0;
  let height = 0;
  let dxgiFormat = 98; // BC7_UNORM fallback

  if (mainBytes.length >= 48) {
    const view = new DataView(mainBytes.buffer, mainBytes.byteOffset, mainBytes.byteLength);
    // Probe common Stingray header offsets for width/height (powers of 2 or LUT sizes like 23x8)
    for (let off = 8; off <= Math.min(96, mainBytes.length - 8); off += 4) {
      const w = view.getUint16(off, true);
      const h = view.getUint16(off + 2, true);
      const isPow2 = (v: number) => v >= 64 && v <= 4096 && (v & (v - 1)) === 0;
      const isLut = (w === 23 && h === 8) || (w === 16 && h === 5) || (w === 3 && h === 1);
      if ((isPow2(w) && isPow2(h)) || isLut) {
        width = w;
        height = h;
        break;
      }
    }
    const fmtHint = mainBytes.length >= 24 ? view.getUint32(16, true) : 0;
    if (fmtHint === 71 || fmtHint === 72) dxgiFormat = fmtHint; // BC1
    else if (fmtHint === 77 || fmtHint === 78) dxgiFormat = fmtHint; // BC3
    else if (fmtHint === 83) dxgiFormat = 83; // BC5
    else if (fmtHint === 2) dxgiFormat = 2; // R32G32B32A32F
  }

  if (!payload || payload.length === 0) return null;

  // Infer square BC7/BC1 dimensions from byte size if header probe did not find dimensions
  if (width === 0 || height === 0) {
    const len = payload.length;
    const candidates = [2048, 1024, 512, 256, 128, 64];
    for (const dim of candidates) {
      if (len >= dim * dim) {
        width = dim;
        height = dim;
        dxgiFormat = 98; // BC7 (1 byte/pixel)
        break;
      }
      if (len >= (dim * dim) / 2) {
        width = dim;
        height = dim;
        dxgiFormat = 71; // BC1 (0.5 byte/pixel)
        break;
      }
    }
    if (width === 0) {
      width = 256;
      height = 256;
    }
  }

  const out = new Uint8Array(148 + payload.length);
  const view = new DataView(out.buffer);
  view.setUint32(0, DDS_MAGIC, true);
  view.setUint32(4, 124, true);
  view.setUint32(8, 0x1 | 0x2 | 0x4 | 0x1000 | 0x80000, true);
  view.setUint32(12, height, true);
  view.setUint32(16, width, true);
  view.setUint32(20, payload.length, true);
  view.setUint32(28, 1, true);
  view.setUint32(76, 32, true);
  view.setUint32(80, 0x4, true);
  view.setUint32(84, FOURCC_DX10, true);
  view.setUint32(108, 0x1000, true);
  view.setUint32(128, dxgiFormat, true);
  view.setUint32(132, 3, true);
  view.setUint32(140, 1, true);
  out.set(payload, 148);
  return out;
}

export function parseDdsToRgba(buffer: ArrayBuffer): {
  width: number;
  height: number;
  data: Uint8ClampedArray;
  formatLabel: 'DDS-RGBA8' | 'DDS-BC7' | 'DDS-BC1';
} {
  if (buffer.byteLength < 128) {
    throw new Error('DDS file too small.');
  }
  const view = new DataView(buffer);
  if (view.getUint32(0, true) !== DDS_MAGIC) {
    throw new Error('Missing DDS magic bytes.');
  }
  const height = view.getUint32(12, true);
  const width = view.getUint32(16, true);
  const pfFlags = view.getUint32(80, true);
  const fourCC = view.getUint32(84, true);

  let dataOffset = 128;
  let dxgiFormat = 0;

  if ((pfFlags & 0x4) !== 0 && fourCC === FOURCC_DX10) {
    dxgiFormat = view.getUint32(128, true);
    dataOffset = 148;
  }

  const rawPayload = new Uint8Array(buffer, dataOffset);

  // Compressed formats via tex-decoder
  if (fourCC === FOURCC_DXT1 || dxgiFormat === 70 || dxgiFormat === 71 || dxgiFormat === 72) {
    const decoded = texDecoder.decodeBC1(rawPayload, width, height);
    return { width, height, data: new Uint8ClampedArray(decoded), formatLabel: 'DDS-BC1' };
  }
  if (fourCC === FOURCC_DXT3 || dxgiFormat === 73 || dxgiFormat === 74 || dxgiFormat === 75) {
    const decoded = texDecoder.decodeBC2(rawPayload, width, height);
    return { width, height, data: new Uint8ClampedArray(decoded), formatLabel: 'DDS-BC7' };
  }
  if (fourCC === FOURCC_DXT5 || dxgiFormat === 76 || dxgiFormat === 77 || dxgiFormat === 78) {
    const decoded = texDecoder.decodeBC3(rawPayload, width, height);
    return { width, height, data: new Uint8ClampedArray(decoded), formatLabel: 'DDS-BC7' };
  }
  if (dxgiFormat === 97 || dxgiFormat === 98 || dxgiFormat === 99) {
    const decoded = texDecoder.decodeBC7(rawPayload, width, height);
    return { width, height, data: new Uint8ClampedArray(decoded), formatLabel: 'DDS-BC7' };
  }
  if (dxgiFormat === 82 || dxgiFormat === 83 || dxgiFormat === 84) {
    const decoded = texDecoder.decodeBC5(rawPayload, width, height);
    return { width, height, data: new Uint8ClampedArray(decoded), formatLabel: 'DDS-BC7' };
  }

  // Uncompressed RGBA8 / BGRA8 fallback
  const rgba = new Uint8ClampedArray(width * height * 4);
  const rMask = view.getUint32(92, true);
  const isBgra = rMask === 0x00ff0000 || dxgiFormat === 87;
  for (let i = 0; i < width * height; i++) {
    const off = i * 4;
    if (off + 3 >= rawPayload.length) break;
    const c0 = rawPayload[off];
    const c1 = rawPayload[off + 1];
    const c2 = rawPayload[off + 2];
    const c3 = rawPayload[off + 3];
    rgba[off] = isBgra ? c2 : c0;
    rgba[off + 1] = c1;
    rgba[off + 2] = isBgra ? c0 : c2;
    rgba[off + 3] = c3;
  }
  return { width, height, data: rgba, formatLabel: 'DDS-RGBA8' };
}

export function encodeStingrayAnimation(clip: AnimationClipData): Uint8Array {
  const enc = new TextEncoder();
  const nameBytes = enc.encode(clip.name);
  const numFrames = clip.keyframes.length;
  const boneCount = ALL_BONE_IDS.length;
  const headerSize = 20 + nameBytes.length;
  const frameSize = 4 + boneCount * 24;
  const out = new Uint8Array(headerSize + numFrames * frameSize);
  const view = new DataView(out.buffer);

  out.set([0x53, 0x54, 0x47, 0x41], 0); // "STGA"
  view.setUint16(4, nameBytes.length, true);
  out.set(nameBytes, 6);
  let off = 6 + nameBytes.length;
  view.setFloat32(off, clip.duration, true);
  off += 4;
  view.setUint16(off, clip.fps, true);
  off += 2;
  out[off++] = clip.loop ? 1 : 0;
  out[off++] = clip.interpolation === 'smooth' ? 1 : 0;
  view.setUint32(off, numFrames, true);
  off += 4;
  view.setUint16(off, boneCount, true);
  off += 2;

  for (const kf of clip.keyframes) {
    view.setFloat32(off, kf.time, true);
    off += 4;
    for (const bone of ALL_BONE_IDS) {
      const tr = kf.pose[bone];
      const rot = tr?.rotation ?? [0, 0, 0];
      const pos = tr?.position ?? [0, 0, 0];
      view.setFloat32(off, rot[0], true);
      view.setFloat32(off + 4, rot[1], true);
      view.setFloat32(off + 8, rot[2], true);
      view.setFloat32(off + 12, pos[0], true);
      view.setFloat32(off + 16, pos[1], true);
      view.setFloat32(off + 20, pos[2], true);
      off += 24;
    }
  }
  return out;
}

export function parseStingrayAnimation(bytes: Uint8Array): AnimationClipData | null {
  if (bytes.length < 20 || bytes[0] !== 0x53 || bytes[1] !== 0x54 || bytes[2] !== 0x47 || bytes[3] !== 0x41) {
    return null;
  }
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const nameLen = view.getUint16(4, true);
  const name = new TextDecoder().decode(bytes.subarray(6, 6 + nameLen));
  let off = 6 + nameLen;
  const duration = view.getFloat32(off, true);
  off += 4;
  const fps = view.getUint16(off, true);
  off += 2;
  const loop = bytes[off++] === 1;
  const interpolation = bytes[off++] === 1 ? 'smooth' : 'linear';
  const numFrames = view.getUint32(off, true);
  off += 4;
  const boneCount = view.getUint16(off, true);
  off += 2;

  const keyframes = [];
  for (let i = 0; i < numFrames; i++) {
    if (off + 4 > bytes.length) break;
    const time = view.getFloat32(off, true);
    off += 4;
    const pose: AnimationClipData['keyframes'][0]['pose'] = {};
    for (let b = 0; b < boneCount; b++) {
      if (off + 24 > bytes.length) break;
      const rx = view.getFloat32(off, true);
      const ry = view.getFloat32(off + 4, true);
      const rz = view.getFloat32(off + 8, true);
      const px = view.getFloat32(off + 12, true);
      const py = view.getFloat32(off + 16, true);
      const pz = view.getFloat32(off + 20, true);
      off += 24;
      const boneId = ALL_BONE_IDS[b];
      if (boneId && (rx !== 0 || ry !== 0 || rz !== 0 || px !== 0 || py !== 0 || pz !== 0)) {
        pose[boneId] = { rotation: [rx, ry, rz], position: [px, py, pz] };
      }
    }
    keyframes.push({ id: `kf-${Date.now()}-${i}`, time, pose });
  }

  return {
    id: `anim-stga-${Date.now()}`,
    name,
    category: 'custom',
    duration,
    fps,
    loop,
    interpolation,
    keyframes,
  };
}

export function compileStingrayPatchTriad(
  manifest: ModManifest,
  files: ModArchiveFile[]
): { main: Uint8Array; gpu: Uint8Array; stream: Uint8Array; baseName: string } {
  const enc = new TextEncoder();
  const mainChunks: Uint8Array[] = [];
  const gpuChunks: Uint8Array[] = [];
  const streamChunks: Uint8Array[] = [];

  const header = new Uint8Array(8);
  header.set([0x50, 0x44, 0x58, 0x31], 0); // "PDX1"
  new DataView(header.buffer).setUint32(4, files.length, true);
  mainChunks.push(header);

  const kindByteMap: Record<ModArchiveFile['kind'], number> = {
    'lut-exr': 1,
    'lut-dds': 2,
    'texture-dds': 3,
    'texture-png': 4,
    animation: 5,
    mesh: 6,
    manifest: 7,
    unknown: 0,
  };

  for (const f of files) {
    const pathBytes = enc.encode(f.path);
    const meta = new Uint8Array(2 + pathBytes.length + 1 + 12);
    const mv = new DataView(meta.buffer);
    mv.setUint16(0, pathBytes.length, true);
    meta.set(pathBytes, 2);
    meta[2 + pathBytes.length] = kindByteMap[f.kind] ?? 0;

    let mainPayload: Uint8Array = f.bytes;
    let gpuPayload: Uint8Array = new Uint8Array(0);
    const streamPayload: Uint8Array = new Uint8Array(0);

    if (f.kind === 'texture-dds' && f.bytes.length > 148) {
      mainPayload = f.bytes.subarray(0, 148);
      gpuPayload = f.bytes.subarray(148);
    }

    mv.setUint32(3 + pathBytes.length, mainPayload.length, true);
    mv.setUint32(7 + pathBytes.length, gpuPayload.length, true);
    mv.setUint32(11 + pathBytes.length, streamPayload.length, true);

    mainChunks.push(meta, mainPayload);
    if (gpuPayload.length > 0) gpuChunks.push(gpuPayload);
    if (streamPayload.length > 0) streamChunks.push(streamPayload);
  }

  const concat = (arr: Uint8Array[]) => {
    const total = arr.reduce((s, c) => s + c.length, 0);
    const res = new Uint8Array(total);
    let p = 0;
    for (const c of arr) {
      res.set(c, p);
      p += c.length;
    }
    return res;
  };

  return {
    main: concat(mainChunks),
    gpu: concat(gpuChunks),
    stream: concat(streamChunks),
    baseName: manifest.baseArchiveHash || '9ba626afa44a3aa3',
  };
}

export function parseStingrayPatchTriad(
  mainBytes: Uint8Array,
  gpuBytes?: Uint8Array,
  _streamBytes?: Uint8Array
): ModArchiveFile[] {
  if (mainBytes.length < 8) {
    throw new Error('Archive file too small.');
  }
  const magic = String.fromCharCode(mainBytes[0], mainBytes[1], mainBytes[2], mainBytes[3]);
  const files: ModArchiveFile[] = [];

  if (magic === 'PDX1') {
    const dv = new DataView(mainBytes.buffer, mainBytes.byteOffset, mainBytes.byteLength);
    const count = dv.getUint32(4, true);
    let off = 8;
    let gpuOff = 0;

    const byteKindMap: Record<number, ModArchiveFile['kind']> = {
      1: 'lut-exr',
      2: 'lut-dds',
      3: 'texture-dds',
      4: 'texture-png',
      5: 'animation',
      6: 'mesh',
      7: 'manifest',
    };

    for (let i = 0; i < count && off + 2 <= mainBytes.length; i++) {
      const pathLen = dv.getUint16(off, true);
      off += 2;
      const path = new TextDecoder().decode(mainBytes.subarray(off, off + pathLen));
      off += pathLen;
      const kindByte = mainBytes[off++];
      const mainLen = dv.getUint32(off, true);
      const gpuLen = dv.getUint32(off + 4, true);
      off += 12;

      const mainSlice = mainBytes.subarray(off, off + mainLen);
      off += mainLen;

      let combined = mainSlice;
      if (gpuLen > 0 && gpuBytes && gpuOff + gpuLen <= gpuBytes.length) {
        const gpuSlice = gpuBytes.subarray(gpuOff, gpuOff + gpuLen);
        gpuOff += gpuLen;
        combined = new Uint8Array(mainSlice.length + gpuSlice.length);
        combined.set(mainSlice, 0);
        combined.set(gpuSlice, mainSlice.length);
      }

      files.push({
        id: `pdx-${i}-${Date.now()}`,
        path,
        name: path.split('/').pop() || path,
        kind: byteKindMap[kindByte] ?? 'unknown',
        bytes: new Uint8Array(combined),
        size: combined.length,
        modified: false,
        meta: 'Stingray Triad Entry',
      });
    }
    return files;
  }

  // Raw Helldivers 2 0xF0000011 archive inspection
  const dv = new DataView(mainBytes.buffer, mainBytes.byteOffset, mainBytes.byteLength);
  if (dv.getUint32(0, true) === 0xf0000011) {
    const numFiles = Math.min(dv.getUint32(8, true), 512);
    let off = 0x40;
    for (let i = 0; i < numFiles && off + 80 <= mainBytes.length; i++) {
      const lo = dv.getUint32(off, true);
      const hi = dv.getUint32(off + 4, true);
      const hashHex = (BigInt(hi) << 32n | BigInt(lo)).toString(16).padStart(16, '0');
      const dataOff = Number(dv.getBigUint64(off + 16, true));
      const dataSize = dv.getUint32(off + 56, true);
      const slice =
        dataSize > 0 && dataOff + dataSize <= mainBytes.length
          ? mainBytes.subarray(dataOff, dataOff + dataSize)
          : new Uint8Array(0);

      files.push({
        id: `hd2-${i}-${hashHex}`,
        path: `stingray/${hashHex}.bin`,
        name: `${hashHex}.bin`,
        kind: 'unknown',
        bytes: new Uint8Array(slice),
        size: slice.length,
        modified: false,
        meta: `HD2 TOC Entry (${dataSize} B)`,
      });
      off += 80;
    }
    return files;
  }

  // Try raw EXR or DDS directly if dropped as single file
  try {
    const exr = parseExr(mainBytes.slice().buffer);
    files.push({
      id: `raw-exr-${Date.now()}`,
      path: 'luts/extracted_lut.exr',
      name: 'extracted_lut.exr',
      kind: 'lut-exr',
      bytes: mainBytes,
      size: mainBytes.length,
      modified: false,
      meta: `${exr.dimensions.rows}x${exr.dimensions.cols} EXR`,
    });
    return files;
  } catch {
    // not EXR
  }

  try {
    const dds = parseDds(mainBytes.slice().buffer);
    files.push({
      id: `raw-dds-${Date.now()}`,
      path: 'luts/extracted_lut.dds',
      name: 'extracted_lut.dds',
      kind: 'lut-dds',
      bytes: mainBytes,
      size: mainBytes.length,
      modified: false,
      meta: `${dds.dimensions.rows}x${dds.dimensions.cols} DDS`,
    });
    return files;
  } catch {
    // not DDS
  }

  throw new Error('Unrecognized .patch_0 format. Provide a Paydex PDX1 triad or 0xF0000011 Stingray patch.');
}

export function batchRecolorLutFiles(
  files: ModArchiveFile[],
  hueShiftDeg: number,
  saturationMult: number,
  brightnessMult: number
): ModArchiveFile[] {
  const rad = (hueShiftDeg * Math.PI) / 180;
  const cosA = Math.cos(rad);
  const sinA = Math.sin(rad);

  const transformRgb = (r: number, g: number, b: number): [number, number, number] => {
    // Simple luminance-preserving YIQ hue rotation + sat/brightness scale
    const y = 0.299 * r + 0.587 * g + 0.114 * b;
    const i = 0.596 * r - 0.274 * g - 0.322 * b;
    const q = 0.211 * r - 0.523 * g + 0.312 * b;
    const ni = (i * cosA - q * sinA) * saturationMult;
    const nq = (i * sinA + q * cosA) * saturationMult;
    const ny = y * brightnessMult;
    return [
      Math.max(0, Math.min(1, ny + 0.956 * ni + 0.621 * nq)),
      Math.max(0, Math.min(1, ny - 0.272 * ni - 0.647 * nq)),
      Math.max(0, Math.min(1, ny - 1.106 * ni + 1.703 * nq)),
    ];
  };

  return files.map((file) => {
    if (file.kind !== 'lut-dds' && file.kind !== 'lut-exr') return file;
    try {
      const parsed =
        file.kind === 'lut-dds'
          ? parseDds(file.bytes.slice().buffer)
          : parseExr(file.bytes.slice().buffer);
      const updatedGrid: LUTGrid = parsed.lut.map((row) =>
        row.map((cell, idx) => {
          if (idx === 0 || idx === 2 || idx === 5 || idx === 6 || idx === 12) {
            const [nr, ng, nb] = transformRgb(cell.r, cell.g, cell.b);
            return { ...cell, r: nr, g: ng, b: nb };
          }
          return cell;
        })
      );
      const dims: LUTDimensions = parsed.dimensions;
      const outBytes = encodeDdsFloat32(updatedGrid, dims);
      return {
        ...file,
        kind: 'lut-dds',
        bytes: outBytes,
        size: outBytes.length,
        modified: true,
        meta: `${dims.rows}x${dims.cols} Recolored`,
      };
    } catch {
      return file;
    }
  });
}
