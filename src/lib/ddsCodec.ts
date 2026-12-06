import { LUTDimensions, LUTEntry, LUTGrid } from '../types/lut';
import { halfToFloat } from './halfFloat';

const DDS_MAGIC = 0x20534444; // "DDS "
const FOURCC_DX10 = 0x30315844; // "DX10"
const DXGI_FORMAT_R32G32B32A32_FLOAT = 2;
const DXGI_FORMAT_R16G16B16A16_FLOAT = 10;
const DXGI_FORMAT_R8G8B8A8_UNORM = 28;
const DXGI_FORMAT_B8G8R8A8_UNORM = 87;

export function parseDds(buffer: ArrayBuffer): { lut: LUTGrid; dimensions: LUTDimensions } {
  if (buffer.byteLength < 128) {
    throw new Error('File too small to be a valid DDS file.');
  }
  const view = new DataView(buffer);
  const magic = view.getUint32(0, true);
  if (magic !== DDS_MAGIC) {
    throw new Error('Invalid DDS file: missing DDS magic bytes.');
  }

  const headerSize = view.getUint32(4, true);
  if (headerSize !== 124) {
    throw new Error(`Invalid DDS header size (${headerSize}), expected 124.`);
  }

  let rows = view.getUint32(12, true); // dwHeight
  let cols = view.getUint32(16, true); // dwWidth
  const pfFlags = view.getUint32(80, true);
  const fourCC = view.getUint32(84, true);

  let dataOffset = 128;
  let dxgiFormat = DXGI_FORMAT_R8G8B8A8_UNORM;

  if ((pfFlags & 0x4) !== 0 && fourCC === FOURCC_DX10) {
    if (buffer.byteLength < 148) {
      throw new Error('Truncated DX10 DDS header.');
    }
    dxgiFormat = view.getUint32(128, true);
    dataOffset = 148;
  }

  // Handle known Paydex C++ writer width/height convention if an 8x23 LUT was exported as height=23, width=8
  if ((rows === 23 && cols === 8) || (rows === 16 && cols === 5) || (rows === 3 && cols === 1)) {
    const tmp = rows;
    rows = cols;
    cols = tmp;
  }

  if (rows <= 0 || cols <= 0 || rows > 2048 || cols > 2048) {
    throw new Error(`Unsupported DDS LUT dimensions: ${cols}x${rows}`);
  }

  const grid: LUTGrid = Array.from({ length: rows }, () =>
    Array.from({ length: cols }, () => ({ r: 0, g: 0, b: 0, a: 1 }))
  );

  let off = dataOffset;
  if (dxgiFormat === DXGI_FORMAT_R32G32B32A32_FLOAT) {
    for (let r = 0; r < rows; r++) {
      for (let c = 0; c < cols; c++) {
        if (off + 16 > buffer.byteLength) break;
        grid[r][c] = {
          r: view.getFloat32(off, true),
          g: view.getFloat32(off + 4, true),
          b: view.getFloat32(off + 8, true),
          a: view.getFloat32(off + 12, true),
        };
        off += 16;
      }
    }
  } else if (dxgiFormat === DXGI_FORMAT_R16G16B16A16_FLOAT) {
    for (let r = 0; r < rows; r++) {
      for (let c = 0; c < cols; c++) {
        if (off + 8 > buffer.byteLength) break;
        grid[r][c] = {
          r: halfToFloat(view.getUint16(off, true)),
          g: halfToFloat(view.getUint16(off + 2, true)),
          b: halfToFloat(view.getUint16(off + 4, true)),
          a: halfToFloat(view.getUint16(off + 6, true)),
        };
        off += 8;
      }
    }
  } else if (dxgiFormat === DXGI_FORMAT_R8G8B8A8_UNORM || dxgiFormat === DXGI_FORMAT_B8G8R8A8_UNORM) {
    const isBgra = dxgiFormat === DXGI_FORMAT_B8G8R8A8_UNORM;
    for (let r = 0; r < rows; r++) {
      for (let c = 0; c < cols; c++) {
        if (off + 4 > buffer.byteLength) break;
        const c0 = view.getUint8(off) / 255;
        const c1 = view.getUint8(off + 1) / 255;
        const c2 = view.getUint8(off + 2) / 255;
        const c3 = view.getUint8(off + 3) / 255;
        grid[r][c] = {
          r: isBgra ? c2 : c0,
          g: c1,
          b: isBgra ? c0 : c2,
          a: c3,
        };
        off += 4;
      }
    }
  } else {
    throw new Error(`Unsupported DXGI LUT format (${dxgiFormat}). Expected RGBA32F, RGBA16F, or RGBA8.`);
  }

  return { lut: grid, dimensions: { rows, cols } };
}

export function encodeDdsFloat32(lut: LUTGrid, dimensions: LUTDimensions): Uint8Array {
  const { rows, cols } = dimensions;
  const pixelBytes = rows * cols * 16;
  const totalBytes = 148 + pixelBytes;
  const out = new Uint8Array(totalBytes);
  const view = new DataView(out.buffer);

  view.setUint32(0, DDS_MAGIC, true);
  view.setUint32(4, 124, true); // dwSize
  view.setUint32(8, 0x1 | 0x2 | 0x4 | 0x1000 | 0x20000, true); // flags
  view.setUint32(12, rows, true); // dwHeight
  view.setUint32(16, cols, true); // dwWidth
  view.setUint32(20, cols * 16, true); // pitch
  view.setUint32(28, 1, true); // mipMapCount

  // DDS_PIXELFORMAT at offset 76
  view.setUint32(76, 32, true);
  view.setUint32(80, 0x4, true); // DDPF_FOURCC
  view.setUint32(84, FOURCC_DX10, true);
  view.setUint32(108, 0x1000 | 0x400000, true); // dwCaps

  // DDS_HEADER_DXT10 at offset 128
  view.setUint32(128, DXGI_FORMAT_R32G32B32A32_FLOAT, true);
  view.setUint32(132, 3, true); // TEXTURE2D
  view.setUint32(136, 0, true);
  view.setUint32(140, 1, true); // arraySize
  view.setUint32(144, 0, true);

  let off = 148;
  for (let r = 0; r < rows; r++) {
    for (let c = 0; c < cols; c++) {
      const entry: LUTEntry = lut[r]?.[c] ?? { r: 0, g: 0, b: 0, a: 1 };
      view.setFloat32(off, Number.isFinite(entry.r) ? entry.r : 0, true);
      view.setFloat32(off + 4, Number.isFinite(entry.g) ? entry.g : 0, true);
      view.setFloat32(off + 8, Number.isFinite(entry.b) ? entry.b : 0, true);
      view.setFloat32(off + 12, Number.isFinite(entry.a) ? entry.a : 1, true);
      off += 16;
    }
  }

  return out;
}
