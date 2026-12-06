import { unzlibSync } from 'fflate';
import { LUTDimensions, LUTEntry, LUTGrid } from '../types/lut';
import { floatToHalf, halfToFloat } from './halfFloat';

const EXR_MAGIC = 20000630;

function readCString(bytes: Uint8Array, offset: number): { value: string; nextOffset: number } {
  let end = offset;
  while (end < bytes.length && bytes[end] !== 0) {
    end++;
  }
  const dec = new TextDecoder().decode(bytes.subarray(offset, end));
  return { value: dec, nextOffset: end + 1 };
}

interface ExrChannelDef {
  name: string;
  pixelType: number; // 0=UINT, 1=HALF, 2=FLOAT
}

export function parseExr(buffer: ArrayBuffer): { lut: LUTGrid; dimensions: LUTDimensions } {
  const bytes = new Uint8Array(buffer);
  const view = new DataView(buffer);

  if (bytes.length < 16 || view.getUint32(0, true) !== EXR_MAGIC) {
    throw new Error('Invalid OpenEXR file: missing magic header.');
  }

  let offset = 8;
  const channels: ExrChannelDef[] = [];
  let compression = 0;
  let dataWindow = { xMin: 0, yMin: 0, xMax: 0, yMax: 0 };

  while (offset < bytes.length) {
    if (bytes[offset] === 0) {
      offset++;
      break;
    }
    const nameRead = readCString(bytes, offset);
    const typeRead = readCString(bytes, nameRead.nextOffset);
    const size = view.getInt32(typeRead.nextOffset, true);
    const attrStart = typeRead.nextOffset + 4;

    if (nameRead.value === 'channels') {
      let cOff = attrStart;
      const cEnd = attrStart + size;
      while (cOff < cEnd && bytes[cOff] !== 0) {
        const chName = readCString(bytes, cOff);
        const pixelType = view.getInt32(chName.nextOffset, true);
        channels.push({ name: chName.value, pixelType });
        cOff = chName.nextOffset + 16;
      }
    } else if (nameRead.value === 'compression') {
      compression = bytes[attrStart];
    } else if (nameRead.value === 'dataWindow') {
      dataWindow = {
        xMin: view.getInt32(attrStart, true),
        yMin: view.getInt32(attrStart + 4, true),
        xMax: view.getInt32(attrStart + 8, true),
        yMax: view.getInt32(attrStart + 12, true),
      };
    }

    offset = attrStart + size;
  }

  const width = dataWindow.xMax - dataWindow.xMin + 1;
  const height = dataWindow.yMax - dataWindow.yMin + 1;
  if (width <= 0 || height <= 0 || width > 4096 || height > 4096) {
    throw new Error(`Invalid OpenEXR dimensions: ${width}x${height}`);
  }

  if (![0, 2, 3].includes(compression)) {
    throw new Error(`Unsupported EXR compression mode (${compression}). Save uncompressed (NONE) or ZIP.`);
  }

  const sortedChannels = [...channels].sort((a, b) => a.name.localeCompare(b.name));
  const linesPerBlock = compression === 3 ? 16 : 1;
  const numChunks = Math.ceil(height / linesPerBlock);
  const chunkOffsets: number[] = [];
  for (let i = 0; i < numChunks; i++) {
    const low = view.getUint32(offset, true);
    const high = view.getUint32(offset + 4, true);
    chunkOffsets.push(high * 0x100000000 + low);
    offset += 8;
  }

  const grid: LUTGrid = Array.from({ length: height }, () =>
    Array.from({ length: width }, () => ({ r: 0, g: 0, b: 0, a: 1 }))
  );

  for (let c = 0; c < chunkOffsets.length; c++) {
    const cOff = chunkOffsets[c];
    const yStart = view.getInt32(cOff, true) - dataWindow.yMin;
    const packedSize = view.getInt32(cOff + 4, true);
    const rawSlice = bytes.subarray(cOff + 8, cOff + 8 + packedSize);

    let scanData: Uint8Array;
    if (compression === 0) {
      scanData = rawSlice;
    } else {
      const decompressed = unzlibSync(rawSlice);
      const out = new Uint8Array(decompressed.length);
      for (let i = 0; i < decompressed.length; i++) {
        const src = i % 2 === 0 ? i / 2 : Math.ceil(decompressed.length / 2) + Math.floor(i / 2);
        out[i] = decompressed[src];
      }
      for (let i = 1; i < out.length; i++) {
        out[i] = (out[i] + out[i - 1] - 128) & 0xff;
      }
      scanData = out;
    }

    const scanView = new DataView(scanData.buffer, scanData.byteOffset, scanData.byteLength);
    let pOff = 0;
    const rowsInChunk = Math.min(linesPerBlock, height - yStart);

    for (let dy = 0; dy < rowsInChunk; dy++) {
      const row = yStart + dy;
      for (const ch of sortedChannels) {
        const bytePerSample = ch.pixelType === 1 ? 2 : 4;
        for (let x = 0; x < width; x++) {
          let val = 0;
          if (ch.pixelType === 1) {
            val = halfToFloat(scanView.getUint16(pOff, true));
          } else if (ch.pixelType === 2) {
            val = scanView.getFloat32(pOff, true);
          } else {
            val = scanView.getUint32(pOff, true);
          }
          pOff += bytePerSample;

          if (row >= 0 && row < height) {
            const nameUpper = ch.name.toUpperCase();
            if (nameUpper === 'R') grid[row][x].r = val;
            else if (nameUpper === 'G') grid[row][x].g = val;
            else if (nameUpper === 'B') grid[row][x].b = val;
            else if (nameUpper === 'A') grid[row][x].a = val;
          }
        }
      }
    }
  }

  return { lut: grid, dimensions: { rows: height, cols: width } };
}

export function encodeExr(
  lut: LUTGrid,
  dimensions: LUTDimensions,
  precision: 'half' | 'float' = 'half'
): Uint8Array {
  const { rows, cols } = dimensions;
  const pixelType = precision === 'half' ? 1 : 2;
  const bytesPerSample = precision === 'half' ? 2 : 4;
  const enc = new TextEncoder();
  const chunks: Uint8Array[] = [];

  const pushStr = (s: string) => {
    chunks.push(enc.encode(s));
    chunks.push(new Uint8Array([0]));
  };
  const pushInt32 = (v: number) => {
    const b = new Uint8Array(4);
    new DataView(b.buffer).setInt32(0, v, true);
    chunks.push(b);
  };
  const pushFloat = (v: number) => {
    const b = new Uint8Array(4);
    new DataView(b.buffer).setFloat32(0, v, true);
    chunks.push(b);
  };
  const pushAttrHeader = (name: string, type: string, size: number) => {
    pushStr(name);
    pushStr(type);
    pushInt32(size);
  };

  // Magic & Version
  const headerPrefix = new Uint8Array(8);
  const hpv = new DataView(headerPrefix.buffer);
  hpv.setUint32(0, EXR_MAGIC, true);
  hpv.setUint32(4, 2, true);
  chunks.push(headerPrefix);

  // Channels sorted alphabetically: A, B, G, R
  const channelOrder = ['A', 'B', 'G', 'R'];
  const chChunks: Uint8Array[] = [];
  for (const chName of channelOrder) {
    chChunks.push(enc.encode(chName));
    const meta = new Uint8Array(17);
    const mv = new DataView(meta.buffer);
    meta[0] = 0; // null terminator for name
    mv.setInt32(1, pixelType, true);
    meta[5] = 0; // pLinear
    mv.setInt32(9, 1, true); // xSampling
    mv.setInt32(13, 1, true); // ySampling
    chChunks.push(meta);
  }
  chChunks.push(new Uint8Array([0]));
  const chTotalSize = chChunks.reduce((acc, c) => acc + c.length, 0);
  pushAttrHeader('channels', 'chlist', chTotalSize);
  chChunks.forEach((c) => chunks.push(c));

  pushAttrHeader('compression', 'compression', 1);
  chunks.push(new Uint8Array([0])); // NO_COMPRESSION

  pushAttrHeader('dataWindow', 'box2i', 16);
  pushInt32(0);
  pushInt32(0);
  pushInt32(cols - 1);
  pushInt32(rows - 1);

  pushAttrHeader('displayWindow', 'box2i', 16);
  pushInt32(0);
  pushInt32(0);
  pushInt32(cols - 1);
  pushInt32(rows - 1);

  pushAttrHeader('lineOrder', 'lineOrder', 1);
  chunks.push(new Uint8Array([0]));

  pushAttrHeader('pixelAspectRatio', 'float', 4);
  pushFloat(1.0);

  pushAttrHeader('screenWindowCenter', 'v2f', 8);
  pushFloat(0);
  pushFloat(0);

  pushAttrHeader('screenWindowWidth', 'float', 4);
  pushFloat(1.0);

  chunks.push(new Uint8Array([0])); // end header

  const headerLen = chunks.reduce((acc, c) => acc + c.length, 0);
  const offsetTableLen = rows * 8;
  const rowPayloadSize = cols * 4 * bytesPerSample;
  const rowBlockSize = 8 + rowPayloadSize;
  const totalLen = headerLen + offsetTableLen + rows * rowBlockSize;

  const out = new Uint8Array(totalLen);
  const outView = new DataView(out.buffer);
  let cursor = 0;
  for (const c of chunks) {
    out.set(c, cursor);
    cursor += c.length;
  }

  let dataCursor = headerLen + offsetTableLen;
  for (let y = 0; y < rows; y++) {
    outView.setUint32(cursor, dataCursor >>> 0, true);
    outView.setUint32(cursor + 4, Math.floor(dataCursor / 0x100000000), true);
    cursor += 8;

    outView.setInt32(dataCursor, y, true);
    outView.setInt32(dataCursor + 4, rowPayloadSize, true);
    let pOff = dataCursor + 8;

    for (const chName of channelOrder) {
      for (let x = 0; x < cols; x++) {
        const entry: LUTEntry = lut[y]?.[x] ?? { r: 0, g: 0, b: 0, a: 1 };
        const val =
          chName === 'A'
            ? entry.a
            : chName === 'B'
              ? entry.b
              : chName === 'G'
                ? entry.g
                : entry.r;
        if (precision === 'half') {
          outView.setUint16(pOff, floatToHalf(val), true);
        } else {
          outView.setFloat32(pOff, val, true);
        }
        pOff += bytesPerSample;
      }
    }
    dataCursor += rowBlockSize;
  }

  return out;
}
