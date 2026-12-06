export type MappingType = 'material' | 'cape' | 'pattern';
export type ChannelControlType = 'slider' | 'dropdown' | 'disabled';

export interface ChannelMapping {
  type: ChannelControlType;
  min?: number;
  max?: number;
  options?: Record<string, string>;
  description: string;
}

export interface ColumnMapping {
  name: string;
  description: string;
  channels: {
    R: ChannelMapping;
    G: ChannelMapping;
    B: ChannelMapping;
    A: ChannelMapping;
  };
}

export type MappingSchema = Record<number, ColumnMapping>;

export interface LUTEntry {
  r: number;
  g: number;
  b: number;
  a: number;
}

export interface LUTDimensions {
  rows: number;
  cols: number;
}

export type LUTGrid = LUTEntry[][];

export interface PixelPosition {
  row: number;
  col: number;
}

export interface RowPreset {
  name: string;
  entries: LUTEntry[];
}

export interface MaterialPreset {
  id: string;
  name: string;
  previewHex: string;
  col1: LUTEntry;
  col8: LUTEntry;
  col11: LUTEntry;
  col13: LUTEntry;
  col14: LUTEntry;
  col22: LUTEntry;
}

export type TextureCategory = 'idmask' | 'armor' | 'normal' | 'cape' | 'weapon' | 'pattern' | 'custom';

export interface TextureAsset {
  id: string;
  name: string;
  category: TextureCategory;
  width: number;
  height: number;
  data: Uint8ClampedArray;
  format: 'DDS-RGBA8' | 'DDS-BC7' | 'DDS-BC1' | 'PNG' | 'EXR';
  updatedAt: number;
  modFileId?: string;
}

export type BoneId =
  | 'pelvis'
  | 'spine'
  | 'chest'
  | 'head'
  | 'capeRoot'
  | 'leftShoulder'
  | 'leftUpperArm'
  | 'leftForearm'
  | 'leftHand'
  | 'rightShoulder'
  | 'rightUpperArm'
  | 'rightForearm'
  | 'rightHand'
  | 'weaponMount'
  | 'leftThigh'
  | 'leftCalf'
  | 'rightThigh'
  | 'rightCalf';

export interface BoneTransform {
  rotation: [number, number, number]; // degrees X, Y, Z
  position?: [number, number, number]; // optional offset (used for pelvis height/lean)
}

export type PoseMap = Partial<Record<BoneId, BoneTransform>>;

export interface Keyframe {
  id: string;
  time: number; // seconds
  pose: PoseMap;
}

export type AnimationCategory = 'emote' | 'victory' | 'combat' | 'gesture' | 'custom';

export interface AnimationClipData {
  id: string;
  name: string;
  category: AnimationCategory;
  duration: number; // seconds
  fps: number;
  loop: boolean;
  interpolation: 'linear' | 'smooth';
  keyframes: Keyframe[];
}

export type ModFileKind =
  | 'lut-exr'
  | 'lut-dds'
  | 'texture-dds'
  | 'texture-png'
  | 'animation'
  | 'mesh'
  | 'manifest'
  | 'unknown';

export interface ModArchiveFile {
  id: string;
  path: string;
  name: string;
  kind: ModFileKind;
  bytes: Uint8Array;
  size: number;
  modified: boolean;
  meta?: string;
}

export interface ModManifest {
  name: string;
  author: string;
  version: string;
  description: string;
  targetPatchIndex: number;
  baseArchiveHash: string;
}

export type PreviewModelType = 'trooper' | 'rifle' | 'calibration' | 'custom';

export type ShaderDebugMode =
  | 'full'
  | 'isolate-zone'
  | 'id-mask-1'
  | 'id-mask-2'
  | 'roughness'
  | 'metallic';

export type GameAssetCategory = 'armor' | 'helmet' | 'cape' | 'weapon' | 'archive';

export interface GameAssetItem {
  id: string;
  friendlyName: string;
  subtitle: string;
  category: GameAssetCategory;
  unitHash: string;
  lutHash: string;
  textureHash?: string;
  previewModel: PreviewModelType;
  swatchPrimary: string;
  swatchSecondary: string;
  source: 'preset' | 'disk';
  archiveName?: string;
  archivePath?: string;
  offset?: number;
  size?: number;
  gpuOffset?: number;
  gpuSize?: number;
  streamOffset?: number;
  streamSize?: number;
  typeName?: string;
}

export interface ExternalLoadedModelPayload {
  name: string;
  bytes: Uint8Array;
}
