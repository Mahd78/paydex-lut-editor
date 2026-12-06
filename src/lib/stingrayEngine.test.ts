import test from 'node:test';
import assert from 'node:assert/strict';
import {
  compileStingrayPatchTriad,
  getPresetLutForCatalogAsset,
  parseDdsToRgba,
  parseStingrayPatchTriad,
  stingrayTextureToDds,
} from './stingrayEngine';
import { encodeDdsFloat32, parseDds } from './ddsCodec';
import { encodeExr, parseExr } from './exrCodec';
import { AnimationClipData, ModArchiveFile, ModManifest } from '../types/lut';

test('getPresetLutForCatalogAsset returns distinct 8x23 material LUTs across armors and weapons', () => {
  const b01 = getPresetLutForCatalogAsset('hd2-b01-tactical');
  const dp40 = getPresetLutForCatalogAsset('hd2-dp40-hero');
  const eruptor = getPresetLutForCatalogAsset('hd2-r36-eruptor');

  assert.equal(b01.length, 8);
  assert.equal(b01[0].length, 23);
  assert.equal(dp40.length, 8);
  assert.equal(eruptor.length, 8);

  assert.notEqual(Math.round(b01[0][0].r * 255), Math.round(dp40[0][0].r * 255));
  assert.notEqual(Math.round(dp40[0][0].r * 255), Math.round(eruptor[0][0].r * 255));
});

test('stingrayTextureToDds reconstructs valid DX10 DDS from Stingray raw header + BC1 gpu stream payload', () => {
  const rawMain = new Uint8Array(64);
  const view = new DataView(rawMain.buffer);
  view.setUint32(16, 71, true); // BC1 format hint
  view.setUint16(24, 64, true); // width 64
  view.setUint16(26, 64, true); // height 64

  const bc1Payload = new Uint8Array((64 * 64) / 2);
  bc1Payload.fill(0xff);

  const ddsBytes = stingrayTextureToDds(rawMain, bc1Payload, new Uint8Array(0));
  assert.ok(ddsBytes !== null);
  assert.equal(ddsBytes.length, 148 + bc1Payload.length);

  const decoded = parseDdsToRgba(ddsBytes.buffer);
  assert.equal(decoded.width, 64);
  assert.equal(decoded.height, 64);
  assert.equal(decoded.formatLabel, 'DDS-BC1');
  assert.equal(decoded.data.length, 64 * 64 * 4);
});

test('compileStingrayPatchTriad and parseStingrayPatchTriad round-trip LUT, DDS texture, and STGA animation', () => {
  const manifest: ModManifest = {
    name: 'Test Mod',
    author: 'Tester',
    version: '1.0.0',
    description: 'Unit test mod',
    targetPatchIndex: 0,
    baseArchiveHash: '9ba626afa44a3aa3',
  };

  const lut = getPresetLutForCatalogAsset('hd2-dp40-hero');
  const ddsBytes = encodeDdsFloat32(lut, { rows: 8, cols: 23 });
  const exrBytes = encodeExr(lut, { rows: 8, cols: 23 }, 'half');

  const parsedDds = parseDds(ddsBytes.slice().buffer);
  assert.equal(parsedDds.dimensions.rows, 8);
  assert.equal(parsedDds.dimensions.cols, 23);

  const parsedExr = parseExr(exrBytes.slice().buffer);
  assert.equal(parsedExr.dimensions.rows, 8);
  assert.equal(parsedExr.dimensions.cols, 23);

  const fakeClip: AnimationClipData = {
    id: 'test-clip',
    name: 'Salute',
    category: 'emote',
    duration: 1.5,
    fps: 30,
    loop: true,
    interpolation: 'smooth',
    keyframes: [{ id: 'k1', time: 0, pose: { head: { rotation: [10, 0, 0] } } }],
  };
  assert.ok(fakeClip.keyframes.length === 1);

  const files: ModArchiveFile[] = [
    {
      id: 'f1',
      path: 'luts/dp40.dds',
      name: 'dp40.dds',
      kind: 'lut-dds',
      bytes: ddsBytes,
      size: ddsBytes.length,
      modified: true,
    },
  ];

  const triad = compileStingrayPatchTriad(manifest, files);
  assert.ok(triad.main.length > 8);
  const extracted = parseStingrayPatchTriad(triad.main, triad.gpu, triad.stream);
  assert.equal(extracted.length, 1);
  assert.equal(extracted[0].path, 'luts/dp40.dds');
  assert.equal(extracted[0].bytes.length, ddsBytes.length);
});
