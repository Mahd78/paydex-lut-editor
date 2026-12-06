import React, { useMemo, useRef, useState } from 'react';
import {
  Download,
  Film,
  FolderPlus,
  Pause,
  Play,
  Plus,
  RotateCcw,
  Trash2,
} from 'lucide-react';
import { AnimationClipData, BoneId, Keyframe, LUTGrid, PoseMap, TextureAsset } from '../types/lut';
import { ALL_BONE_IDS, BONE_LABELS, POSE_PRESETS } from '../lib/defaultProject';
import { encodeStingrayAnimation } from '../lib/stingrayEngine';
import { Viewport3D } from './Viewport3D';

interface AnimationStudioProps {
  animations: AnimationClipData[];
  activeAnimId: string;
  onSelectAnim: (id: string) => void;
  onUpdateAnim: (clip: AnimationClipData) => void;
  onAddAnim: (clip: AnimationClipData) => void;
  onDeleteAnim: (id: string) => void;
  lut: LUTGrid;
  textures: TextureAsset[];
  onCommitAnimToMod: () => void;
  onNotify: (msg: string) => void;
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

export const AnimationStudio: React.FC<AnimationStudioProps> = ({
  animations,
  activeAnimId,
  onSelectAnim,
  onUpdateAnim,
  onAddAnim,
  onDeleteAnim,
  lut,
  textures,
  onCommitAnimToMod,
  onNotify,
}) => {
  const activeClip = useMemo(
    () => animations.find((a) => a.id === activeAnimId) ?? animations[0] ?? null,
    [animations, activeAnimId]
  );

  const [isPlaying, setIsPlaying] = useState(false);
  const [playbackTime, setPlaybackTime] = useState(0);
  const [playbackSpeed, setPlaybackSpeed] = useState(1);
  const [selectedBone, setSelectedBone] = useState<BoneId>('rightUpperArm');
  const [selectedKfId, setSelectedKfId] = useState<string | null>(null);
  const glbExportFnRef = useRef<(() => Promise<Uint8Array>) | null>(null);

  const activeKeyframe = useMemo(() => {
    if (!activeClip || activeClip.keyframes.length === 0) return null;
    if (selectedKfId) {
      const found = activeClip.keyframes.find((k) => k.id === selectedKfId);
      if (found) return found;
    }
    return [...activeClip.keyframes].sort((a, b) => Math.abs(a.time - playbackTime) - Math.abs(b.time - playbackTime))[0];
  }, [activeClip, selectedKfId, playbackTime]);

  const activeBoneRotation: [number, number, number] = activeKeyframe?.pose[selectedBone]?.rotation ?? [0, 0, 0];

  const updateBoneRotation = (axisIdx: 0 | 1 | 2, deg: number) => {
    if (!activeClip || !activeKeyframe) return;
    const prevPose: PoseMap = activeKeyframe.pose;
    const curBone = prevPose[selectedBone] ?? { rotation: [0, 0, 0] };
    const nextRot: [number, number, number] = [...curBone.rotation] as [number, number, number];
    nextRot[axisIdx] = deg;

    const nextKeyframes = activeClip.keyframes.map((k) =>
      k.id === activeKeyframe.id
        ? { ...k, pose: { ...prevPose, [selectedBone]: { ...curBone, rotation: nextRot } } }
        : k
    );
    onUpdateAnim({ ...activeClip, keyframes: nextKeyframes });
  };

  const applyPosePreset = (presetName: string) => {
    if (!activeClip || !activeKeyframe) return;
    const presetPose = POSE_PRESETS[presetName];
    if (!presetPose) return;
    const nextKeyframes = activeClip.keyframes.map((k) =>
      k.id === activeKeyframe.id ? { ...k, pose: structuredClone(presetPose) } : k
    );
    onUpdateAnim({ ...activeClip, keyframes: nextKeyframes });
    onNotify(`Applied "${presetName}" to keyframe at ${activeKeyframe.time.toFixed(2)}s`);
  };

  const addKeyframeAtCurrentTime = () => {
    if (!activeClip) return;
    const nextKf: Keyframe = {
      id: `kf-${Date.now()}`,
      time: Number(playbackTime.toFixed(2)),
      pose: activeKeyframe ? structuredClone(activeKeyframe.pose) : {},
    };
    const nextList = [...activeClip.keyframes, nextKf].sort((a, b) => a.time - b.time);
    onUpdateAnim({ ...activeClip, keyframes: nextList });
    setSelectedKfId(nextKf.id);
    onNotify(`Added keyframe at ${nextKf.time.toFixed(2)}s`);
  };

  const removeActiveKeyframe = () => {
    if (!activeClip || !activeKeyframe || activeClip.keyframes.length <= 1) return;
    const nextList = activeClip.keyframes.filter((k) => k.id !== activeKeyframe.id);
    onUpdateAnim({ ...activeClip, keyframes: nextList });
    setSelectedKfId(nextList[0]?.id ?? null);
  };

  const createNewClip = () => {
    const id = `anim-${Date.now()}`;
    onAddAnim({
      id,
      name: `Custom Gesture ${animations.length + 1}`,
      category: 'custom',
      duration: 2.0,
      fps: 30,
      loop: true,
      interpolation: 'smooth',
      keyframes: [
        { id: `${id}-0`, time: 0, pose: structuredClone(POSE_PRESETS['Idle At Ease']) },
        { id: `${id}-1`, time: 1.0, pose: structuredClone(POSE_PRESETS['Super Earth Salute']) },
        { id: `${id}-2`, time: 2.0, pose: structuredClone(POSE_PRESETS['Idle At Ease']) },
      ],
    });
  };

  return (
    <div className="h-full min-h-0 grid grid-cols-1 lg:grid-cols-12 gap-3 p-3 overflow-hidden">
      {/* LEFT: CLIPS & POSE PRESETS */}
      <aside className="lg:col-span-3 flex flex-col min-h-0 bg-[#12161F] border border-white/10 rounded-lg overflow-hidden">
        <div className="px-3.5 py-2.5 border-b border-white/10 flex items-center justify-between gap-2">
          <div className="flex items-center gap-2">
            <Film className="w-4 h-4 text-[#F5C518]" />
            <h2 className="font-display text-sm font-bold uppercase tracking-wider text-white">Poses & Emotes</h2>
          </div>
          <button
            onClick={createNewClip}
            className="flex items-center gap-1 px-2.5 py-1 rounded bg-[#F5C518] text-[#0B0D12] text-xs font-bold cursor-pointer"
          >
            <Plus className="w-3.5 h-3.5" /> New
          </button>
        </div>

        <div className="flex-1 min-h-0 overflow-y-auto p-2.5 space-y-2">
          {animations.map((clip) => {
            const active = clip.id === activeClip?.id;
            return (
              <div
                key={clip.id}
                className={`p-2 rounded border flex items-center justify-between gap-2 ${
                  active ? 'bg-[#F5C518]/10 border-[#F5C518]' : 'bg-[#0D1017] border-white/10 hover:border-white/25'
                }`}
              >
                <button
                  onClick={() => {
                    onSelectAnim(clip.id);
                    setPlaybackTime(0);
                    setSelectedKfId(clip.keyframes[0]?.id ?? null);
                  }}
                  className="flex-1 text-left min-w-0 cursor-pointer"
                >
                  <div className="text-xs font-semibold text-white truncate">{clip.name}</div>
                  <div className="text-[11px] font-mono tabular-nums text-[#94A3B8]">
                    {clip.duration.toFixed(1)}s · {clip.keyframes.length} keyframes
                  </div>
                </button>
                {animations.length > 1 && (
                  <button
                    onClick={() => onDeleteAnim(clip.id)}
                    aria-label={`Delete ${clip.name}`}
                    className="p-1 text-[#64748B] hover:text-rose-400 cursor-pointer"
                  >
                    <Trash2 className="w-3.5 h-3.5" />
                  </button>
                )}
              </div>
            );
          })}

          <div className="pt-2 border-t border-white/10 space-y-1.5">
            <div className="text-[11px] font-semibold uppercase tracking-wider text-[#94A3B8]">
              One-Click Pose Presets
            </div>
            <div className="grid grid-cols-1 gap-1.5">
              {Object.keys(POSE_PRESETS).map((presetName) => (
                <button
                  key={presetName}
                  onClick={() => applyPosePreset(presetName)}
                  className="px-2.5 py-1.5 rounded bg-[#0D1017] hover:bg-[#1A202E] border border-white/10 text-left text-xs text-white cursor-pointer"
                >
                  {presetName}
                </button>
              ))}
            </div>
          </div>
        </div>

        <div className="p-2.5 border-t border-white/10 space-y-1.5">
          <button
            onClick={onCommitAnimToMod}
            className="w-full py-2 px-3 rounded bg-[#1A202E] hover:bg-[#232b3d] border border-white/10 text-xs font-semibold text-[#F5C518] flex items-center justify-center gap-1.5 cursor-pointer"
          >
            <FolderPlus className="w-3.5 h-3.5" /> Commit Animation to Mod Pack
          </button>
        </div>
      </aside>

      {/* CENTER: 3D RIG + TIMELINE */}
      <div className="lg:col-span-6 flex flex-col min-h-0 gap-3">
        <div className="flex-1 min-h-[380px]">
          <Viewport3D
            lut={lut}
            textures={textures}
            modelType="trooper"
            activeAnimation={activeClip}
            activePose={isPlaying ? undefined : activeKeyframe?.pose}
            isPlaying={isPlaying}
            playbackTime={playbackTime}
            playbackSpeed={playbackSpeed}
            onPlaybackTick={(t) => setPlaybackTime(t)}
            selectedBone={selectedBone}
            onSelectBone={(b) => setSelectedBone(b)}
            onRegisterGlbExport={(fn) => {
              glbExportFnRef.current = fn;
            }}
            onNotify={onNotify}
          />
        </div>

        {activeClip && (
          <div className="shrink-0 bg-[#12161F] border border-white/10 rounded-lg p-3 space-y-2.5 text-xs">
            <div className="flex flex-wrap items-center justify-between gap-2">
              <div className="flex items-center gap-2">
                <button
                  onClick={() => setIsPlaying((p) => !p)}
                  className="px-3 py-1.5 rounded bg-[#F5C518] hover:bg-[#eab308] text-[#0B0D12] font-bold flex items-center gap-1.5 cursor-pointer"
                >
                  {isPlaying ? <Pause className="w-3.5 h-3.5" /> : <Play className="w-3.5 h-3.5" />}
                  {isPlaying ? 'Pause' : 'Play'}
                </button>
                <span className="font-mono tabular-nums text-[#CBD5E1]">
                  {playbackTime.toFixed(2)}s / {activeClip.duration.toFixed(2)}s
                </span>
              </div>

              <div className="flex items-center gap-2">
                <select
                  value={playbackSpeed}
                  onChange={(e) => setPlaybackSpeed(Number(e.target.value))}
                  className="bg-[#0D1017] border border-white/10 rounded px-2 py-1 text-white"
                >
                  <option value={0.5}>0.5×</option>
                  <option value={1}>1.0×</option>
                  <option value={1.5}>1.5×</option>
                </select>
                <button
                  onClick={addKeyframeAtCurrentTime}
                  className="px-2.5 py-1 rounded bg-[#1A202E] hover:bg-[#232b3d] border border-white/10 text-white cursor-pointer"
                >
                  + Keyframe
                </button>
                <button
                  onClick={removeActiveKeyframe}
                  disabled={activeClip.keyframes.length <= 1}
                  className="px-2.5 py-1 rounded bg-[#1A202E] border border-white/10 text-rose-400 disabled:opacity-40 cursor-pointer"
                >
                  Remove KF
                </button>
              </div>
            </div>

            <input
              type="range"
              min={0}
              max={activeClip.duration}
              step={0.02}
              value={playbackTime}
              onChange={(e) => {
                setIsPlaying(false);
                setPlaybackTime(Number(e.target.value));
              }}
              className="w-full accent-[#F5C518] cursor-pointer"
            />

            <div className="flex flex-wrap gap-1.5">
              {activeClip.keyframes.map((kf, idx) => (
                <button
                  key={kf.id}
                  onClick={() => {
                    setIsPlaying(false);
                    setSelectedKfId(kf.id);
                    setPlaybackTime(kf.time);
                  }}
                  className={`px-2 py-1 rounded font-mono tabular-nums text-[11px] border cursor-pointer ${
                    activeKeyframe?.id === kf.id
                      ? 'bg-[#F5C518]/15 border-[#F5C518] text-white'
                      : 'bg-[#0D1017] border-white/10 text-[#94A3B8]'
                  }`}
                >
                  KF #{idx + 1} ({kf.time.toFixed(2)}s)
                </button>
              ))}
            </div>
          </div>
        )}
      </div>

      {/* RIGHT: BONE ROTATION INSPECTOR & EXPORT */}
      <aside className="lg:col-span-3 flex flex-col min-h-0 bg-[#12161F] border border-white/10 rounded-lg overflow-hidden">
        <div className="px-3.5 py-2.5 border-b border-white/10 flex items-center justify-between">
          <h2 className="font-display text-sm font-bold uppercase tracking-wider text-white">Bone Inspector</h2>
          <button
            onClick={() => {
              updateBoneRotation(0, 0);
              updateBoneRotation(1, 0);
              updateBoneRotation(2, 0);
            }}
            className="text-[11px] text-[#94A3B8] hover:text-white flex items-center gap-1 cursor-pointer"
          >
            <RotateCcw className="w-3 h-3" /> Zero
          </button>
        </div>

        <div className="flex-1 min-h-0 overflow-y-auto p-3.5 space-y-4 text-xs">
          <div>
            <label className="block text-[11px] font-semibold uppercase tracking-wider text-[#94A3B8] mb-1.5">
              Selected Joint / Bone
            </label>
            <select
              value={selectedBone}
              onChange={(e) => setSelectedBone(e.target.value as BoneId)}
              className="w-full bg-[#0D1017] border border-white/10 rounded px-2.5 py-1.5 text-white"
            >
              {ALL_BONE_IDS.map((b) => (
                <option key={b} value={b}>
                  {BONE_LABELS[b]}
                </option>
              ))}
            </select>
          </div>

          {(['X Pitch', 'Y Yaw', 'Z Roll'] as const).map((label, idx) => {
            const axis = idx as 0 | 1 | 2;
            const val = activeBoneRotation[axis] ?? 0;
            return (
              <div key={label}>
                <div className="flex justify-between mb-1">
                  <span className="text-[#CBD5E1]">{label}</span>
                  <span className="font-mono tabular-nums text-[#F5C518]">{val.toFixed(0)}°</span>
                </div>
                <input
                  type="range"
                  min={-180}
                  max={180}
                  step={1}
                  value={val}
                  onChange={(e) => updateBoneRotation(axis, Number(e.target.value))}
                  className="w-full accent-[#F5C518] cursor-pointer"
                />
              </div>
            );
          })}

          {activeClip && (
            <div className="space-y-2 border-t border-white/10 pt-3">
              <div className="text-[11px] font-semibold uppercase tracking-wider text-[#94A3B8]">
                Export Animation
              </div>
              <button
                onClick={() => {
                  const stga = encodeStingrayAnimation(activeClip);
                  triggerDownload(stga, `${activeClip.name.toLowerCase().replace(/\s+/g, '_')}.animation`);
                  onNotify(`Exported ${activeClip.name} as Stingray .animation`);
                }}
                className="w-full py-2 px-3 rounded bg-[#F5C518] hover:bg-[#eab308] text-[#0B0D12] font-bold flex items-center justify-center gap-1.5 cursor-pointer"
              >
                <Download className="w-3.5 h-3.5" /> Export Stingray (.animation)
              </button>
              <button
                onClick={async () => {
                  if (!glbExportFnRef.current) return;
                  const glb = await glbExportFnRef.current();
                  triggerDownload(glb, `${activeClip.name.toLowerCase().replace(/\s+/g, '_')}.glb`);
                  onNotify(`Exported 3D rigged character .GLB`);
                }}
                className="w-full py-2 px-3 rounded bg-[#1A202E] hover:bg-[#232b3d] border border-white/10 text-white font-medium flex items-center justify-center gap-1.5 cursor-pointer"
              >
                <Download className="w-3.5 h-3.5 text-[#38BDF8]" /> Export Rigged .GLB
              </button>
            </div>
          )}
        </div>
      </aside>
    </div>
  );
};
