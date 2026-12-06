import {
  AnimationClipData,
  BoneId,
  LUTGrid,
  ModArchiveFile,
  ModManifest,
  PoseMap,
} from '../types/lut';
import { getPresetLutForCatalogAsset } from './stingrayEngine';

export const ALL_BONE_IDS: BoneId[] = [
  'pelvis',
  'spine',
  'chest',
  'head',
  'capeRoot',
  'leftShoulder',
  'leftUpperArm',
  'leftForearm',
  'leftHand',
  'rightShoulder',
  'rightUpperArm',
  'rightForearm',
  'rightHand',
  'weaponMount',
  'leftThigh',
  'leftCalf',
  'rightThigh',
  'rightCalf',
];

export const BONE_LABELS: Record<BoneId, string> = {
  pelvis: 'Pelvis / Hips',
  spine: 'Lower Spine',
  chest: 'Upper Chest / Torso',
  head: 'Helmet / Head',
  capeRoot: 'Cape Collar Anchor',
  leftShoulder: 'Left Pauldron',
  leftUpperArm: 'Left Upper Arm',
  leftForearm: 'Left Forearm',
  leftHand: 'Left Glove',
  rightShoulder: 'Right Pauldron',
  rightUpperArm: 'Right Upper Arm',
  rightForearm: 'Right Forearm',
  rightHand: 'Right Glove',
  weaponMount: 'Weapon Grip Mount',
  leftThigh: 'Left Thigh',
  leftCalf: 'Left Shin / Boot',
  rightThigh: 'Right Thigh',
  rightCalf: 'Right Shin / Boot',
};

export const POSE_PRESETS: Record<string, PoseMap> = {
  'Tactical Ready': {
    pelvis: { rotation: [0, 12, 0] },
    spine: { rotation: [4, -6, 0] },
    chest: { rotation: [4, -8, 0] },
    head: { rotation: [-2, 6, 0] },
    capeRoot: { rotation: [10, 0, 0] },
    rightUpperArm: { rotation: [-32, -14, -18] },
    rightForearm: { rotation: [-48, 0, 0] },
    leftUpperArm: { rotation: [-28, 22, 16] },
    leftForearm: { rotation: [-55, 18, 0] },
    leftThigh: { rotation: [-10, 8, 6] },
    leftCalf: { rotation: [14, 0, 0] },
    rightThigh: { rotation: [8, -8, -6] },
    rightCalf: { rotation: [6, 0, 0] },
  },
  'Super Earth Salute': {
    pelvis: { rotation: [0, 0, 0] },
    chest: { rotation: [-4, 0, 0] },
    head: { rotation: [-8, 0, 0] },
    capeRoot: { rotation: [8, 0, 0] },
    rightUpperArm: { rotation: [-110, -25, -45] },
    rightForearm: { rotation: [-85, 20, 0] },
    leftUpperArm: { rotation: [6, 0, 12] },
    leftForearm: { rotation: [-15, 0, 0] },
  },
  'Victory Hug': {
    chest: { rotation: [-8, 0, 0] },
    head: { rotation: [-12, 0, 0] },
    capeRoot: { rotation: [14, 0, 0] },
    leftUpperArm: { rotation: [-45, -45, 72] },
    leftForearm: { rotation: [-18, 0, 0] },
    rightUpperArm: { rotation: [-45, 45, -72] },
    rightForearm: { rotation: [-18, 0, 0] },
  },
  'Idle At Ease': {
    leftUpperArm: { rotation: [4, 0, 10] },
    leftForearm: { rotation: [-14, 0, 0] },
    rightUpperArm: { rotation: [4, 0, -10] },
    rightForearm: { rotation: [-16, 0, 0] },
    capeRoot: { rotation: [6, 0, 0] },
  },
};

export function createDefaultLut8x23(): LUTGrid {
  return getPresetLutForCatalogAsset('hd2-b01-tactical');
}

export function createDefaultAnimations(): AnimationClipData[] {
  return [
    {
      id: 'anim-salute',
      name: 'Super Earth Formal Salute',
      category: 'emote',
      duration: 2.2,
      fps: 30,
      loop: true,
      interpolation: 'smooth',
      keyframes: [
        { id: 's-1', time: 0, pose: POSE_PRESETS['Idle At Ease'] },
        { id: 's-2', time: 0.55, pose: POSE_PRESETS['Super Earth Salute'] },
        { id: 's-3', time: 1.65, pose: POSE_PRESETS['Super Earth Salute'] },
        { id: 's-4', time: 2.2, pose: POSE_PRESETS['Idle At Ease'] },
      ],
    },
    {
      id: 'anim-hug',
      name: 'Liberating Embrace (Victory)',
      category: 'victory',
      duration: 2.6,
      fps: 30,
      loop: true,
      interpolation: 'smooth',
      keyframes: [
        { id: 'h-1', time: 0, pose: POSE_PRESETS['Idle At Ease'] },
        { id: 'h-2', time: 0.7, pose: POSE_PRESETS['Victory Hug'] },
        { id: 'h-3', time: 2.0, pose: POSE_PRESETS['Victory Hug'] },
        { id: 'h-4', time: 2.6, pose: POSE_PRESETS['Idle At Ease'] },
      ],
    },
    {
      id: 'anim-combat',
      name: 'Tactical Rifle Readiness',
      category: 'combat',
      duration: 2.0,
      fps: 30,
      loop: true,
      interpolation: 'smooth',
      keyframes: [
        { id: 'c-1', time: 0, pose: POSE_PRESETS['Tactical Ready'] },
        {
          id: 'c-2',
          time: 1.0,
          pose: {
            ...POSE_PRESETS['Tactical Ready'],
            chest: { rotation: [7, -14, 0] },
            capeRoot: { rotation: [18, 4, 0] },
          },
        },
        { id: 'c-3', time: 2.0, pose: POSE_PRESETS['Tactical Ready'] },
      ],
    },
  ];
}

export function createDefaultModManifest(): ModManifest {
  return {
    name: 'B-01 Sovereign Gold Overhaul',
    author: 'Helldiver Modder',
    version: '1.0.0',
    description: 'Standalone LUT, BC7 texture, and emote package ready for Helldivers 2 data/',
    targetPatchIndex: 0,
    baseArchiveHash: '9ba626afa44a3aa3',
  };
}

export function createDefaultModFiles(): ModArchiveFile[] {
  return [];
}
