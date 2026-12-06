import React, { useEffect, useRef, useState } from 'react';
import * as THREE from 'three';
import { OrbitControls } from 'three/examples/jsm/controls/OrbitControls.js';
import { RoomEnvironment } from 'three/examples/jsm/environments/RoomEnvironment.js';
import { GLTFLoader } from 'three/examples/jsm/loaders/GLTFLoader.js';
import { FBXLoader } from 'three/examples/jsm/loaders/FBXLoader.js';
import { OBJLoader } from 'three/examples/jsm/loaders/OBJLoader.js';
import { GLTFExporter } from 'three/examples/jsm/exporters/GLTFExporter.js';
import {
  AnimationClipData,
  BoneId,
  ExternalLoadedModelPayload,
  GameAssetItem,
  LUTGrid,
  PoseMap,
  PreviewModelType,
  ShaderDebugMode,
  TextureAsset,
} from '../types/lut';
import { ALL_BONE_IDS } from '../lib/defaultProject';

interface Viewport3DProps {
  lut: LUTGrid;
  textures: TextureAsset[];
  modelType: PreviewModelType;
  onModelTypeChange?: (type: PreviewModelType) => void;
  activeCatalogAsset?: GameAssetItem | null;
  externalModel?: ExternalLoadedModelPayload | null;
  onExternalModelLoaded?: (payload: ExternalLoadedModelPayload) => void;
  onOpenArmory?: () => void;
  activeZoneRow?: number;
  highlightActiveZone?: boolean;
  onSelectZoneRow?: (rowIndex: number) => void;
  shaderDebugMode?: ShaderDebugMode;
  onShaderDebugModeChange?: (mode: ShaderDebugMode) => void;
  activePose?: PoseMap;
  activeAnimation?: AnimationClipData | null;
  isPlaying?: boolean;
  playbackTime?: number;
  playbackSpeed?: number;
  onPlaybackTick?: (time: number) => void;
  selectedBone?: BoneId | null;
  onSelectBone?: (bone: BoneId) => void;
  compact?: boolean;
  onRegisterGlbExport?: (exporterFn: () => Promise<Uint8Array>) => void;
  onNotify?: (msg: string) => void;
}

interface Hd2ShaderUniforms {
  uLutTex: { value: THREE.DataTexture };
  uLutCols: { value: number };
  uLutRows: { value: number };
  uIdMask1: { value: THREE.Texture };
  uIdMask2: { value: THREE.Texture };
  uUseIdMask: { value: number };
  uZoneIndex: { value: number };
  uSelectedZone: { value: number };
  uHighlightZone: { value: number };
  uDebugMode: { value: number };
}

const _qA = new THREE.Quaternion();
const _qB = new THREE.Quaternion();
const _eA = new THREE.Euler();
const _eB = new THREE.Euler();
const _vA = new THREE.Vector3();
const _vB = new THREE.Vector3();

function detectSoftwareGl(): boolean {
  try {
    const canvas = document.createElement('canvas');
    const gl = canvas.getContext('webgl2');
    if (!gl) return true;
    const ext = gl.getExtension('WEBGL_debug_renderer_info');
    const param = ext ? ext.UNMASKED_RENDERER_WEBGL : gl.RENDERER;
    const gpu = String(gl.getParameter(param));
    gl.getExtension('WEBGL_lose_context')?.loseContext();
    return /SwiftShader|llvmpipe|softpipe|Software|Basic Render/i.test(gpu);
  } catch {
    return true;
  }
}

function samplePoseAtTime(clip: AnimationClipData, t: number): PoseMap {
  if (!clip.keyframes.length) return {};
  const sorted = [...clip.keyframes].sort((a, b) => a.time - b.time);
  const clampedT = clip.loop && clip.duration > 0 ? t % clip.duration : Math.min(t, clip.duration);

  if (clampedT <= sorted[0].time) return sorted[0].pose;
  if (clampedT >= sorted[sorted.length - 1].time) return sorted[sorted.length - 1].pose;

  let k0 = sorted[0];
  let k1 = sorted[sorted.length - 1];
  for (let i = 0; i < sorted.length - 1; i++) {
    if (clampedT >= sorted[i].time && clampedT <= sorted[i + 1].time) {
      k0 = sorted[i];
      k1 = sorted[i + 1];
      break;
    }
  }

  const span = Math.max(0.0001, k1.time - k0.time);
  let alpha = (clampedT - k0.time) / span;
  if (clip.interpolation === 'smooth') {
    alpha = alpha * alpha * (3 - 2 * alpha);
  }

  const result: PoseMap = {};
  for (const boneId of ALL_BONE_IDS) {
    const p0 = k0.pose[boneId];
    const p1 = k1.pose[boneId];
    if (!p0 && !p1) continue;
    const r0 = p0?.rotation ?? [0, 0, 0];
    const r1 = p1?.rotation ?? r0;

    _eA.set(THREE.MathUtils.degToRad(r0[0]), THREE.MathUtils.degToRad(r0[1]), THREE.MathUtils.degToRad(r0[2]));
    _eB.set(THREE.MathUtils.degToRad(r1[0]), THREE.MathUtils.degToRad(r1[1]), THREE.MathUtils.degToRad(r1[2]));
    _qA.setFromEuler(_eA);
    _qB.setFromEuler(_eB);
    _qA.slerp(_qB, alpha);
    _eA.setFromQuaternion(_qA);

    const pos0 = p0?.position ?? [0, 0, 0];
    const pos1 = p1?.position ?? pos0;
    _vA.set(pos0[0], pos0[1], pos0[2]);
    _vB.set(pos1[0], pos1[1], pos1[2]);
    _vA.lerp(_vB, alpha);

    result[boneId] = {
      rotation: [
        THREE.MathUtils.radToDeg(_eA.x),
        THREE.MathUtils.radToDeg(_eA.y),
        THREE.MathUtils.radToDeg(_eA.z),
      ],
      position: [_vA.x, _vA.y, _vA.z],
    };
  }
  return result;
}

function buildLutFloatArray(lut: LUTGrid): { data: Float32Array; rows: number; cols: number } {
  const rows = Math.max(1, lut.length);
  const cols = Math.max(1, lut[0]?.length ?? 23);
  const data = new Float32Array(rows * cols * 4);
  for (let r = 0; r < rows; r++) {
    for (let c = 0; c < cols; c++) {
      const idx = (r * cols + c) * 4;
      const cell = lut[r]?.[c] ?? { r: 0, g: 0, b: 0, a: 0 };
      data[idx] = Number.isFinite(cell.r) ? cell.r : 0;
      data[idx + 1] = Number.isFinite(cell.g) ? cell.g : 0;
      data[idx + 2] = Number.isFinite(cell.b) ? cell.b : 0;
      data[idx + 3] = Number.isFinite(cell.a) ? cell.a : 0;
    }
  }
  return { data, rows, cols };
}

function getZoneMaterialProps(lut: LUTGrid, rowIndex: number) {
  const row = lut[Math.min(rowIndex, Math.max(0, lut.length - 1))] ?? [];
  const col1 = row[0] ?? { r: 0.25, g: 0.28, b: 0.32, a: 0 };
  const col8 = row[7] ?? { r: 0.2, g: 0.2, b: 0.2, a: 0.2 };
  const col11 = row[10] ?? { r: 0.45, g: 0, b: 0, a: 0 };
  const col14 = row[13] ?? { r: 0, g: 0, b: 0, a: 0 };
  const col23 = row[22] ?? { r: 1, g: 0, b: 0, a: 0 };

  const metalness = THREE.MathUtils.clamp((col8.r + col8.g + col8.b + col8.a) * 0.25, 0, 1);
  let roughness = THREE.MathUtils.clamp(col11.r > 1 ? col11.r / 10 : col11.r, 0.06, 0.96);
  roughness = THREE.MathUtils.clamp(roughness - col23.b * 0.15, 0.05, 0.98);
  const emissiveStrength = Math.round(col1.a) === 1 ? 0 : Math.max(0, col14.r) * 26.0;

  return {
    color: new THREE.Color(
      THREE.MathUtils.clamp(col1.r, 0, 1),
      THREE.MathUtils.clamp(col1.g, 0, 1),
      THREE.MathUtils.clamp(col1.b, 0, 1)
    ),
    metalness,
    roughness,
    emissive: new THREE.Color(
      THREE.MathUtils.clamp(col1.r, 0, 1),
      THREE.MathUtils.clamp(col1.g, 0, 1),
      THREE.MathUtils.clamp(col1.b, 0, 1)
    ),
    emissiveIntensity: emissiveStrength,
  };
}

function attachHd2LutShader(
  mat: THREE.MeshPhysicalMaterial,
  sharedUniforms: {
    uLutTex: { value: THREE.DataTexture };
    uLutCols: { value: number };
    uLutRows: { value: number };
    uIdMask1: { value: THREE.Texture };
    uIdMask2: { value: THREE.Texture };
    uSelectedZone: { value: number };
    uHighlightZone: { value: number };
    uDebugMode: { value: number };
  },
  zoneIndex: number,
  useIdMask: boolean
): Hd2ShaderUniforms {
  const localUniforms: Hd2ShaderUniforms = {
    uLutTex: sharedUniforms.uLutTex,
    uLutCols: sharedUniforms.uLutCols,
    uLutRows: sharedUniforms.uLutRows,
    uIdMask1: sharedUniforms.uIdMask1,
    uIdMask2: sharedUniforms.uIdMask2,
    uUseIdMask: { value: useIdMask ? 1.0 : 0.0 },
    uZoneIndex: { value: zoneIndex },
    uSelectedZone: sharedUniforms.uSelectedZone,
    uHighlightZone: sharedUniforms.uHighlightZone,
    uDebugMode: sharedUniforms.uDebugMode,
  };

  mat.onBeforeCompile = (shader) => {
    Object.assign(shader.uniforms, localUniforms);

    shader.vertexShader = shader.vertexShader
      .replace(
        '#include <common>',
        `#include <common>
        varying vec2 vHd2Uv;
        `
      )
      .replace(
        '#include <begin_vertex>',
        `#include <begin_vertex>
        #ifdef USE_UV
          vHd2Uv = uv;
        #else
          vHd2Uv = vec2(0.5, 0.5);
        #endif
        `
      );

    shader.fragmentShader = shader.fragmentShader
      .replace(
        '#include <common>',
        `#include <common>
        uniform sampler2D uLutTex;
        uniform float uLutCols;
        uniform float uLutRows;
        uniform sampler2D uIdMask1;
        uniform sampler2D uIdMask2;
        uniform float uUseIdMask;
        uniform float uZoneIndex;
        uniform float uSelectedZone;
        uniform float uHighlightZone;
        uniform float uDebugMode;
        varying vec2 vHd2Uv;

        vec4 sampleLut(float rowIdx, float colIdx) {
          float u = (colIdx + 0.5) / max(1.0, uLutCols);
          float v = (rowIdx + 0.5) / max(1.0, uLutRows);
          return texture2D(uLutTex, vec2(u, v));
        }

        void resolveHd2Zone(out int bestZone, out float bestWeight, out vec4 m1, out vec4 m2) {
          m1 = texture2D(uIdMask1, vHd2Uv);
          m2 = texture2D(uIdMask2, vHd2Uv);
          if (uUseIdMask < 0.5) {
            bestZone = int(clamp(floor(uZoneIndex + 0.5), 0.0, max(0.0, uLutRows - 1.0)));
            bestWeight = 1.0;
            return;
          }
          float weights[8];
          weights[0] = m1.r;
          weights[1] = m1.g;
          weights[2] = m1.b;
          weights[3] = m1.a;
          weights[4] = m2.r;
          weights[5] = m2.g;
          weights[6] = m2.b;
          weights[7] = m2.a;
          bestZone = 0;
          bestWeight = weights[0];
          for (int i = 1; i < 8; i++) {
            if (weights[i] > bestWeight) {
              bestWeight = weights[i];
              bestZone = i;
            }
          }
        }
        `
      )
      .replace(
        '#include <color_fragment>',
        `#include <color_fragment>
        int hd2Zone = 0;
        float hd2Weight = 1.0;
        vec4 hd2M1 = vec4(0.0);
        vec4 hd2M2 = vec4(0.0);
        resolveHd2Zone(hd2Zone, hd2Weight, hd2M1, hd2M2);
        float fZone = float(hd2Zone);

        vec4 c1 = sampleLut(fZone, 0.0);
        vec4 c6 = sampleLut(fZone, 5.0);
        vec4 c13 = sampleLut(fZone, 12.0);
        vec4 c14 = sampleLut(fZone, 13.0);
        vec4 c17 = sampleLut(fZone, 16.0);
        vec4 c18 = sampleLut(fZone, 17.0);
        vec4 c22 = sampleLut(fZone, 21.0);

        vec3 baseAlbedo = clamp(c1.rgb, 0.0, 1.0);

        if (abs(c1.a - 1.0) < 0.25 && c13.a > 0.01) {
          float edgeMix = clamp(c13.a * 0.22, 0.0, 0.35);
          baseAlbedo = mix(baseAlbedo, clamp(c13.rgb, 0.0, 1.0), edgeMix);
        }

        if (c22.a >= 0.0 && abs(c1.a) > 0.25) {
          float scale = max(2.0, abs(c22.b) * 8.0);
          float n = sin(vHd2Uv.x * scale + sin(vHd2Uv.y * scale * 0.8) * 1.5);
          float patMask = smoothstep(-0.15, 0.25, n);
          vec3 camoCol = mix(clamp(c17.rgb, 0.0, 1.0), clamp(c18.rgb, 0.0, 1.0), patMask);
          baseAlbedo = mix(baseAlbedo, camoCol, 0.55);
        } else if (dot(c6.rgb, vec3(1.0)) > 0.02 && hd2Zone == 7) {
          baseAlbedo = mix(baseAlbedo, clamp(c6.rgb, 0.0, 1.0), 0.25);
        }

        #ifdef USE_MAP
          diffuseColor.rgb = mix(baseAlbedo, diffuseColor.rgb * baseAlbedo * 1.6, 0.45);
        #else
          diffuseColor.rgb = baseAlbedo;
        #endif

        bool isSelectedZone = (hd2Zone == int(floor(uSelectedZone + 0.5)));
        if (uHighlightZone > 0.5 && isSelectedZone) {
          diffuseColor.rgb = mix(diffuseColor.rgb, vec3(0.96, 0.77, 0.09), 0.12);
        }

        if (abs(uDebugMode - 1.0) < 0.1) {
          if (!isSelectedZone) {
            diffuseColor.rgb = vec3(0.12, 0.14, 0.17);
          }
        } else if (abs(uDebugMode - 2.0) < 0.1) {
          diffuseColor.rgb = hd2M1.rgb;
        } else if (abs(uDebugMode - 3.0) < 0.1) {
          diffuseColor.rgb = hd2M2.rgb;
        }
        `
      )
      .replace(
        '#include <roughnessmap_fragment>',
        `#include <roughnessmap_fragment>
        vec4 r11 = sampleLut(float(hd2Zone), 10.0);
        vec4 r23 = sampleLut(float(hd2Zone), 22.0);
        float normRough = r11.r > 1.0 ? (r11.r / 10.0) : r11.r;
        roughnessFactor = clamp(normRough - r23.b * 0.15, 0.06, 0.98);
        if (abs(uDebugMode - 4.0) < 0.1) {
          diffuseColor.rgb = vec3(roughnessFactor);
        }
        `
      )
      .replace(
        '#include <metalnessmap_fragment>',
        `#include <metalnessmap_fragment>
        vec4 m8 = sampleLut(float(hd2Zone), 7.0);
        metalnessFactor = clamp((m8.r + m8.g + m8.b + m8.a) * 0.25, 0.0, 1.0);
        if (abs(uDebugMode - 5.0) < 0.1) {
          diffuseColor.rgb = vec3(metalnessFactor);
        }
        `
      )
      .replace(
        '#include <emissivemap_fragment>',
        `#include <emissivemap_fragment>
        vec4 em1 = sampleLut(float(hd2Zone), 0.0);
        vec4 em14 = sampleLut(float(hd2Zone), 13.0);
        float emPower = abs(em1.a - 1.0) < 0.25 ? 0.0 : max(0.0, em14.r) * 26.0;
        totalEmissiveRadiance = clamp(em1.rgb, 0.0, 1.0) * emPower;
        if (uHighlightZone > 0.5 && isSelectedZone) {
          totalEmissiveRadiance += vec3(0.12, 0.09, 0.01);
        }
        `
      );
  };

  mat.customProgramCacheKey = () => `hd2-lut-shader-${useIdMask ? 'mask' : `zone-${zoneIndex}`}`;
  return localUniforms;
}

const DEBUG_MODE_CYCLE: { mode: ShaderDebugMode; label: string; code: number }[] = [
  { mode: 'full', label: 'HD2 Shader', code: 0 },
  { mode: 'isolate-zone', label: 'Isolate Zone', code: 1 },
  { mode: 'id-mask-1', label: 'ID Mask 1', code: 2 },
  { mode: 'id-mask-2', label: 'ID Mask 2', code: 3 },
  { mode: 'roughness', label: 'Roughness', code: 4 },
  { mode: 'metallic', label: 'Metallic', code: 5 },
];

export const Viewport3D: React.FC<Viewport3DProps> = ({
  lut,
  textures,
  modelType,
  onModelTypeChange,
  activeCatalogAsset,
  externalModel,
  onExternalModelLoaded,
  activeZoneRow = 0,
  highlightActiveZone = false,
  onSelectZoneRow,
  shaderDebugMode = 'full',
  onShaderDebugModeChange,
  activePose,
  activeAnimation,
  isPlaying = false,
  playbackTime = 0,
  playbackSpeed = 1,
  onPlaybackTick,
  selectedBone,
  onSelectBone,
  onRegisterGlbExport,
  onNotify,
}) => {
  const mountRef = useRef<HTMLDivElement | null>(null);
  const customFileRef = useRef<HTMLInputElement | null>(null);
  const [wireframe, setWireframe] = useState(false);
  const [autoSpin, setAutoSpin] = useState(false);
  const [customModelName, setCustomModelName] = useState<string | null>(null);
  const [contextLost, setContextLost] = useState(false);
  const [localDebugMode, setLocalDebugMode] = useState<ShaderDebugMode>(shaderDebugMode);

  const effectiveDebugMode = onShaderDebugModeChange ? shaderDebugMode : localDebugMode;

  const stateRef = useRef({
    lut,
    textures,
    modelType,
    activeCatalogId: activeCatalogAsset?.id ?? 'hd2-b01-tactical',
    activeCatalogCategory: activeCatalogAsset?.category ?? 'armor',
    activePose,
    activeAnimation,
    isPlaying,
    playbackTime,
    playbackSpeed,
    selectedBone,
    wireframe,
    autoSpin,
    activeZoneRow,
    highlightActiveZone,
    shaderDebugMode: effectiveDebugMode,
  });

  stateRef.current = {
    lut,
    textures,
    modelType,
    activeCatalogId: activeCatalogAsset?.id ?? 'hd2-b01-tactical',
    activeCatalogCategory: activeCatalogAsset?.category ?? 'armor',
    activePose,
    activeAnimation,
    isPlaying,
    playbackTime,
    playbackSpeed,
    selectedBone,
    wireframe,
    autoSpin,
    activeZoneRow,
    highlightActiveZone,
    shaderDebugMode: effectiveDebugMode,
  };

  const onPlaybackTickRef = useRef(onPlaybackTick);
  onPlaybackTickRef.current = onPlaybackTick;
  const onSelectBoneRef = useRef(onSelectBone);
  onSelectBoneRef.current = onSelectBone;
  const onSelectZoneRowRef = useRef(onSelectZoneRow);
  onSelectZoneRowRef.current = onSelectZoneRow;
  const onNotifyRef = useRef(onNotify);
  onNotifyRef.current = onNotify;
  const onExternalModelLoadedRef = useRef(onExternalModelLoaded);
  onExternalModelLoadedRef.current = onExternalModelLoaded;

  const cameraPresetFnRef = useRef<((preset: 'front' | 'quarter' | 'side' | 'cape' | 'helmet' | 'weapon') => void) | null>(null);
  const loadExternalModelFnRef = useRef<((bytes: ArrayBuffer, name: string) => Promise<void>) | null>(null);

  useEffect(() => {
    const container = mountRef.current;
    if (!container) return;

    const isSoftwareGl = detectSoftwareGl();
    const renderer = new THREE.WebGLRenderer({
      antialias: !isSoftwareGl,
      powerPreference: 'high-performance',
      preserveDrawingBuffer: true,
    });
    renderer.outputColorSpace = THREE.SRGBColorSpace;
    renderer.toneMapping = THREE.ACESFilmicToneMapping;
    renderer.toneMappingExposure = 1.15;
    renderer.setPixelRatio(isSoftwareGl ? 1 : Math.min(window.devicePixelRatio, 2));
    renderer.shadowMap.enabled = !isSoftwareGl;
    renderer.shadowMap.type = THREE.PCFSoftShadowMap;
    renderer.setSize(container.clientWidth || 640, container.clientHeight || 480);

    container.innerHTML = '';
    container.appendChild(renderer.domElement);

    const handleContextLost = (e: Event) => {
      e.preventDefault();
      setContextLost(true);
    };
    const handleContextRestored = () => {
      setContextLost(false);
    };
    renderer.domElement.addEventListener('webglcontextlost', handleContextLost);
    renderer.domElement.addEventListener('webglcontextrestored', handleContextRestored);

    const scene = new THREE.Scene();
    scene.background = new THREE.Color(0x0b0d12);
    scene.fog = new THREE.FogExp2(0x0b0d12, 0.042);

    if (!isSoftwareGl) {
      const pmrem = new THREE.PMREMGenerator(renderer);
      scene.environment = pmrem.fromScene(new RoomEnvironment(), 0.04).texture;
      pmrem.dispose();
    }

    const camera = new THREE.PerspectiveCamera(
      42,
      (container.clientWidth || 640) / (container.clientHeight || 480),
      0.1,
      60
    );
    camera.position.set(2.3, 1.85, 3.3);

    const controls = new OrbitControls(camera, renderer.domElement);
    controls.target.set(0, 1.0, 0);
    controls.enableDamping = !isSoftwareGl;
    controls.dampingFactor = 0.07;
    controls.minDistance = 0.8;
    controls.maxDistance = 9.0;
    controls.maxPolarAngle = Math.PI * 0.54;
    controls.update();

    const hemiLight = new THREE.HemisphereLight(0xaec8e8, 0x22262e, isSoftwareGl ? 1.45 : 0.75);
    scene.add(hemiLight);

    const keyLight = new THREE.DirectionalLight(0xfff3de, 2.25);
    keyLight.position.set(3.5, 5.2, 3.8);
    keyLight.castShadow = !isSoftwareGl;
    keyLight.shadow.mapSize.set(1024, 1024);
    keyLight.shadow.camera.near = 0.5;
    keyLight.shadow.camera.far = 16;
    keyLight.shadow.camera.left = -2.5;
    keyLight.shadow.camera.right = 2.5;
    keyLight.shadow.camera.top = 3.2;
    keyLight.shadow.camera.bottom = -1.5;
    keyLight.shadow.bias = -0.0005;
    keyLight.shadow.normalBias = 0.02;
    scene.add(keyLight);

    const rimLight = new THREE.DirectionalLight(0x7cc4fa, 1.3);
    rimLight.position.set(-3.2, 2.8, -3.5);
    scene.add(rimLight);

    const floorGroup = new THREE.Group();
    const floorMesh = new THREE.Mesh(
      new THREE.CylinderGeometry(1.15, 1.25, 0.08, 48),
      new THREE.MeshStandardMaterial({ color: 0x181c24, roughness: 0.46, metalness: 0.55 })
    );
    floorMesh.position.y = -0.04;
    floorMesh.receiveShadow = true;
    floorGroup.add(floorMesh);

    const ringMesh = new THREE.Mesh(
      new THREE.RingGeometry(1.06, 1.11, 48),
      new THREE.MeshStandardMaterial({
        color: 0xf5c518,
        roughness: 0.35,
        metalness: 0.8,
        polygonOffset: true,
        polygonOffsetFactor: -1,
        polygonOffsetUnits: -1,
      })
    );
    ringMesh.rotation.x = -Math.PI / 2;
    ringMesh.position.y = 0.002;
    floorGroup.add(ringMesh);

    const gridHelper = new THREE.GridHelper(10, 20, 0x262d38, 0x181c23);
    gridHelper.position.y = -0.08;
    floorGroup.add(gridHelper);
    scene.add(floorGroup);

    const initLut = buildLutFloatArray(stateRef.current.lut);
    const lutDataTex = new THREE.DataTexture(
      initLut.data,
      initLut.cols,
      initLut.rows,
      THREE.RGBAFormat,
      THREE.FloatType
    );
    lutDataTex.minFilter = THREE.NearestFilter;
    lutDataTex.magFilter = THREE.NearestFilter;
    lutDataTex.wrapS = THREE.ClampToEdgeWrapping;
    lutDataTex.wrapT = THREE.ClampToEdgeWrapping;
    lutDataTex.needsUpdate = true;

    const fallbackMaskTex = new THREE.DataTexture(new Uint8Array([255, 0, 0, 255]), 1, 1, THREE.RGBAFormat);
    fallbackMaskTex.needsUpdate = true;

    const sharedShaderUniforms = {
      uLutTex: { value: lutDataTex },
      uLutCols: { value: initLut.cols },
      uLutRows: { value: initLut.rows },
      uIdMask1: { value: fallbackMaskTex as THREE.Texture },
      uIdMask2: { value: fallbackMaskTex as THREE.Texture },
      uSelectedZone: { value: 0 },
      uHighlightZone: { value: 0 },
      uDebugMode: { value: 0 },
    };

    const liveTextures: Record<string, THREE.DataTexture> = {};

    const zoneMaterials: THREE.MeshPhysicalMaterial[] = Array.from({ length: 8 }, (_, idx) => {
      const m = new THREE.MeshPhysicalMaterial({
        color: 0xffffff,
        roughness: 0.45,
        metalness: idx === 4 ? 0.9 : 0.25,
        clearcoat: idx === 3 ? 0.85 : 0.12,
        clearcoatRoughness: 0.15,
        side: idx === 6 ? THREE.DoubleSide : THREE.FrontSide,
      });
      attachHd2LutShader(m, sharedShaderUniforms, idx, false);
      return m;
    });

    const externalMaskMaterial = new THREE.MeshPhysicalMaterial({
      color: 0xffffff,
      roughness: 0.45,
      metalness: 0.25,
      side: THREE.DoubleSide,
    });
    attachHd2LutShader(externalMaskMaterial, sharedShaderUniforms, 0, true);

    const trooperGroup = new THREE.Group();
    const boneMap = new Map<BoneId, THREE.Group>();

    const makeBone = (id: BoneId, parent: THREE.Object3D, x = 0, y = 0, z = 0) => {
      const g = new THREE.Group();
      g.name = `bone_${id}`;
      g.position.set(x, y, z);
      g.userData.boneId = id;
      parent.add(g);
      boneMap.set(id, g);
      return g;
    };

    const addPart = (
      parent: THREE.Object3D,
      geo: THREE.BufferGeometry,
      zoneIdx: number,
      pos: [number, number, number],
      rot: [number, number, number] = [0, 0, 0],
      boneId?: BoneId
    ) => {
      const mesh = new THREE.Mesh(geo, zoneMaterials[zoneIdx]);
      mesh.position.set(pos[0], pos[1], pos[2]);
      mesh.rotation.set(rot[0], rot[1], rot[2]);
      mesh.castShadow = true;
      mesh.receiveShadow = true;
      mesh.userData.zoneIndex = zoneIdx;
      if (boneId) mesh.userData.boneId = boneId;
      parent.add(mesh);
      return mesh;
    };

    const armorBodyMeshes: THREE.Object3D[] = [];
    const dp40Group = new THREE.Group();
    const sc30Group = new THREE.Group();
    const fs05Group = new THREE.Group();
    const tr117Group = new THREE.Group();
    const steelVetHelmetGroup = new THREE.Group();
    const creekCapeBand = new THREE.Group();

    const pelvis = makeBone('pelvis', trooperGroup, 0, 0.96, 0);
    armorBodyMeshes.push(addPart(pelvis, new THREE.BoxGeometry(0.36, 0.12, 0.24), 4, [0, 0.02, 0], [0, 0, 0], 'pelvis'));
    armorBodyMeshes.push(addPart(pelvis, new THREE.BoxGeometry(0.14, 0.16, 0.26), 0, [0, -0.05, 0.02], [0, 0, 0], 'pelvis'));
    armorBodyMeshes.push(addPart(pelvis, new THREE.BoxGeometry(0.08, 0.08, 0.04), 1, [0, 0.02, 0.13], [0, 0, 0], 'pelvis'));

    const spine = makeBone('spine', pelvis, 0, 0.12, 0);
    armorBodyMeshes.push(addPart(spine, new THREE.CylinderGeometry(0.15, 0.14, 0.24, 16), 2, [0, 0.1, 0], [0, 0, 0], 'spine'));
    armorBodyMeshes.push(addPart(spine, new THREE.BoxGeometry(0.24, 0.16, 0.21), 0, [0, 0.1, 0.02], [0, 0, 0], 'spine'));

    const chest = makeBone('chest', spine, 0, 0.22, 0);
    armorBodyMeshes.push(addPart(chest, new THREE.BoxGeometry(0.42, 0.34, 0.28), 0, [0, 0.16, 0], [0, 0, 0], 'chest'));
    armorBodyMeshes.push(addPart(chest, new THREE.BoxGeometry(0.32, 0.06, 0.3), 1, [0, 0.25, 0.01], [0, 0, 0], 'chest'));
    armorBodyMeshes.push(addPart(chest, new THREE.BoxGeometry(0.18, 0.035, 0.305), 5, [0, 0.16, 0.01], [0, 0, 0], 'chest'));
    armorBodyMeshes.push(addPart(chest, new THREE.BoxGeometry(0.26, 0.28, 0.14), 4, [0, 0.18, -0.18], [0, 0, 0], 'chest'));
    armorBodyMeshes.push(addPart(chest, new THREE.CylinderGeometry(0.03, 0.03, 0.1, 12), 5, [0.07, 0.24, -0.25], [Math.PI / 2, 0, 0], 'chest'));

    chest.add(dp40Group);
    addPart(dp40Group, new THREE.BoxGeometry(0.38, 0.09, 0.31), 1, [0, 0.28, 0.01], [0, 0, 0], 'chest');
    addPart(dp40Group, new THREE.CylinderGeometry(0.06, 0.04, 0.04, 6), 1, [0, 0.19, 0.155], [Math.PI / 2, 0, 0], 'chest');
    addPart(dp40Group, new THREE.BoxGeometry(0.62, 0.045, 0.22), 1, [0, 0.33, -0.02], [0, 0, 0], 'chest');

    chest.add(sc30Group);
    addPart(sc30Group, new THREE.CylinderGeometry(0.22, 0.25, 0.14, 16), 1, [0, 0.32, 0], [0.08, 0, 0], 'chest');
    addPart(sc30Group, new THREE.BoxGeometry(0.16, 0.18, 0.09), 7, [-0.14, 0.12, 0.15], [0, 0, 0.12], 'chest');
    addPart(sc30Group, new THREE.BoxGeometry(0.14, 0.16, 0.08), 7, [0.14, 0.12, 0.15], [0, 0, -0.1], 'chest');

    chest.add(fs05Group);
    addPart(fs05Group, new THREE.CylinderGeometry(0.22, 0.24, 0.14, 10), 4, [0, 0.34, 0.01], [0, 0, 0], 'chest');
    addPart(fs05Group, new THREE.BoxGeometry(0.46, 0.26, 0.34), 0, [0, 0.17, 0.02], [0, 0, 0], 'chest');
    addPart(fs05Group, new THREE.BoxGeometry(0.24, 0.18, 0.26), 1, [0.32, 0.31, 0], [0, 0, -0.25], 'chest');
    addPart(fs05Group, new THREE.BoxGeometry(0.24, 0.18, 0.26), 1, [-0.32, 0.31, 0], [0, 0, 0.25], 'chest');

    chest.add(tr117Group);
    addPart(tr117Group, new THREE.CylinderGeometry(0.055, 0.055, 0.26, 12), 5, [-0.08, 0.21, -0.27], [0, 0, 0], 'chest');
    addPart(tr117Group, new THREE.CylinderGeometry(0.055, 0.055, 0.26, 12), 5, [0.08, 0.21, -0.27], [0, 0, 0], 'chest');
    addPart(tr117Group, new THREE.BoxGeometry(0.12, 0.035, 0.03), 7, [0, 0.21, 0.155], [0, 0, 0], 'chest');
    addPart(tr117Group, new THREE.BoxGeometry(0.035, 0.12, 0.03), 7, [0, 0.21, 0.155], [0, 0, 0], 'chest');

    const head = makeBone('head', chest, 0, 0.37, 0);
    addPart(head, new THREE.CylinderGeometry(0.06, 0.07, 0.1, 14), 2, [0, 0.03, 0], [0, 0, 0], 'head');
    addPart(head, new THREE.SphereGeometry(0.145, 24, 18), 0, [0, 0.16, 0], [0, 0, 0], 'head');
    addPart(head, new THREE.BoxGeometry(0.2, 0.065, 0.14), 3, [0, 0.165, 0.09], [0.08, 0, 0], 'head');
    const b01Crest = addPart(head, new THREE.BoxGeometry(0.045, 0.1, 0.24), 1, [0, 0.27, -0.01], [0, 0, 0], 'head');
    addPart(head, new THREE.BoxGeometry(0.16, 0.07, 0.16), 4, [0, 0.09, 0.07], [0, 0, 0], 'head');

    const dp40Plume = new THREE.Group();
    addPart(dp40Plume, new THREE.BoxGeometry(0.035, 0.14, 0.28), 1, [0, 0.32, -0.03], [-0.15, 0, 0], 'head');
    addPart(dp40Plume, new THREE.BoxGeometry(0.16, 0.045, 0.16), 1, [0, 0.24, 0.06], [0.1, 0, 0], 'head');
    head.add(dp40Plume);

    const sc30Hood = new THREE.Group();
    addPart(sc30Hood, new THREE.SphereGeometry(0.165, 20, 14, 0, Math.PI * 2, 0, Math.PI * 0.62), 1, [0, 0.17, -0.01], [-0.15, 0, 0], 'head');
    addPart(sc30Hood, new THREE.CylinderGeometry(0.025, 0.025, 0.09, 10), 4, [0.11, 0.17, 0.08], [Math.PI / 2, 0, 0], 'head');
    head.add(sc30Hood);

    head.add(steelVetHelmetGroup);
    addPart(steelVetHelmetGroup, new THREE.BoxGeometry(0.06, 0.1, 0.12), 1, [0.14, 0.17, 0.04], [0, 0, 0], 'head');
    addPart(steelVetHelmetGroup, new THREE.CylinderGeometry(0.008, 0.012, 0.26, 8), 4, [0.15, 0.32, -0.02], [0, 0, 0], 'head');
    addPart(steelVetHelmetGroup, new THREE.CylinderGeometry(0.026, 0.026, 0.05, 12), 3, [0.06, 0.17, 0.14], [Math.PI / 2, 0, 0], 'head');

    const capeRoot = makeBone('capeRoot', chest, 0, 0.31, -0.15);
    const capeGeo = new THREE.PlaneGeometry(0.56, 1.15, 10, 16);
    const cPos = capeGeo.attributes.position;
    for (let i = 0; i < cPos.count; i++) {
      const x = cPos.getX(i);
      const y = cPos.getY(i);
      const normY = 0.5 - y / 1.15;
      cPos.setY(i, y - 0.575);
      cPos.setZ(i, -normY * 0.14 + Math.sin(x * 7) * 0.02 * normY);
      cPos.setX(i, x * (1 + normY * 0.28));
    }
    capeGeo.computeVertexNormals();
    const mainCapeMesh = addPart(capeRoot, capeGeo, 6, [0, 0, 0], [0, 0, 0], 'capeRoot');
    addPart(capeRoot, new THREE.CylinderGeometry(0.028, 0.028, 0.03, 12), 1, [-0.16, 0, 0.03], [Math.PI / 2, 0, 0], 'capeRoot');
    addPart(capeRoot, new THREE.CylinderGeometry(0.028, 0.028, 0.03, 12), 1, [0.16, 0, 0.03], [Math.PI / 2, 0, 0], 'capeRoot');
    capeRoot.add(creekCapeBand);
    addPart(creekCapeBand, new THREE.BoxGeometry(0.56, 0.12, 0.02), 1, [0, -0.95, -0.13], [0, 0, 0.18], 'capeRoot');
    armorBodyMeshes.push(mainCapeMesh);

    const leftShoulder = makeBone('leftShoulder', chest, 0.25, 0.28, 0);
    armorBodyMeshes.push(addPart(leftShoulder, new THREE.BoxGeometry(0.16, 0.14, 0.18), 1, [0.05, 0.02, 0], [0, 0, -0.2], 'leftShoulder'));
    const leftUpperArm = makeBone('leftUpperArm', leftShoulder, 0.06, -0.04, 0);
    armorBodyMeshes.push(addPart(leftUpperArm, new THREE.CylinderGeometry(0.055, 0.05, 0.26, 12), 2, [0, -0.14, 0], [0, 0, 0], 'leftUpperArm'));
    armorBodyMeshes.push(addPart(leftUpperArm, new THREE.BoxGeometry(0.11, 0.14, 0.11), 0, [0.01, -0.13, 0], [0, 0, 0], 'leftUpperArm'));
    const leftForearm = makeBone('leftForearm', leftUpperArm, 0, -0.28, 0);
    armorBodyMeshes.push(addPart(leftForearm, new THREE.CylinderGeometry(0.048, 0.042, 0.24, 12), 0, [0, -0.12, 0], [0, 0, 0], 'leftForearm'));
    armorBodyMeshes.push(addPart(leftForearm, new THREE.BoxGeometry(0.09, 0.14, 0.09), 7, [0.01, -0.12, 0], [0, 0, 0], 'leftForearm'));
    const leftHand = makeBone('leftHand', leftForearm, 0, -0.25, 0);
    armorBodyMeshes.push(addPart(leftHand, new THREE.BoxGeometry(0.07, 0.09, 0.08), 4, [0, -0.04, 0], [0, 0, 0], 'leftHand'));

    const rightShoulder = makeBone('rightShoulder', chest, -0.25, 0.28, 0);
    armorBodyMeshes.push(addPart(rightShoulder, new THREE.BoxGeometry(0.16, 0.14, 0.18), 1, [-0.05, 0.02, 0], [0, 0, 0.2], 'rightShoulder'));
    const rightUpperArm = makeBone('rightUpperArm', rightShoulder, -0.06, -0.04, 0);
    armorBodyMeshes.push(addPart(rightUpperArm, new THREE.CylinderGeometry(0.055, 0.05, 0.26, 12), 2, [0, -0.14, 0], [0, 0, 0], 'rightUpperArm'));
    armorBodyMeshes.push(addPart(rightUpperArm, new THREE.BoxGeometry(0.11, 0.14, 0.11), 0, [-0.01, -0.13, 0], [0, 0, 0], 'rightUpperArm'));
    const rightForearm = makeBone('rightForearm', rightUpperArm, 0, -0.28, 0);
    armorBodyMeshes.push(addPart(rightForearm, new THREE.CylinderGeometry(0.048, 0.042, 0.24, 12), 0, [0, -0.12, 0], [0, 0, 0], 'rightForearm'));
    armorBodyMeshes.push(addPart(rightForearm, new THREE.BoxGeometry(0.09, 0.14, 0.09), 7, [-0.01, -0.12, 0], [0, 0, 0], 'rightForearm'));
    const rightHand = makeBone('rightHand', rightForearm, 0, -0.25, 0);
    armorBodyMeshes.push(addPart(rightHand, new THREE.BoxGeometry(0.07, 0.09, 0.08), 4, [0, -0.04, 0], [0, 0, 0], 'rightHand'));

    const weaponMount = makeBone('weaponMount', rightHand, 0, -0.05, 0.08);
    armorBodyMeshes.push(addPart(weaponMount, new THREE.BoxGeometry(0.05, 0.09, 0.44), 4, [0, 0, 0.16], [0, 0, 0], 'weaponMount'));
    armorBodyMeshes.push(addPart(weaponMount, new THREE.CylinderGeometry(0.015, 0.015, 0.24, 10), 4, [0, 0.015, 0.48], [Math.PI / 2, 0, 0], 'weaponMount'));
    armorBodyMeshes.push(addPart(weaponMount, new THREE.BoxGeometry(0.04, 0.12, 0.06), 1, [0, -0.08, 0.2], [0.2, 0, 0], 'weaponMount'));
    armorBodyMeshes.push(addPart(weaponMount, new THREE.BoxGeometry(0.04, 0.03, 0.16), 5, [0, 0.06, 0.18], [0, 0, 0], 'weaponMount'));

    const leftThigh = makeBone('leftThigh', pelvis, 0.11, -0.06, 0);
    armorBodyMeshes.push(addPart(leftThigh, new THREE.CylinderGeometry(0.075, 0.065, 0.42, 12), 2, [0, -0.21, 0], [0, 0, 0], 'leftThigh'));
    armorBodyMeshes.push(addPart(leftThigh, new THREE.BoxGeometry(0.14, 0.26, 0.15), 0, [0.01, -0.2, 0.01], [0, 0, 0], 'leftThigh'));
    const leftCalf = makeBone('leftCalf', leftThigh, 0, -0.44, 0);
    armorBodyMeshes.push(addPart(leftCalf, new THREE.BoxGeometry(0.13, 0.11, 0.14), 1, [0, 0.0, 0.02], [0, 0, 0], 'leftCalf'));
    armorBodyMeshes.push(addPart(leftCalf, new THREE.CylinderGeometry(0.06, 0.052, 0.4, 12), 0, [0, -0.21, 0], [0, 0, 0], 'leftCalf'));
    armorBodyMeshes.push(addPart(leftCalf, new THREE.BoxGeometry(0.12, 0.1, 0.24), 4, [0, -0.42, 0.05], [0, 0, 0], 'leftCalf'));

    const rightThigh = makeBone('rightThigh', pelvis, -0.11, -0.06, 0);
    armorBodyMeshes.push(addPart(rightThigh, new THREE.CylinderGeometry(0.075, 0.065, 0.42, 12), 2, [0, -0.21, 0], [0, 0, 0], 'rightThigh'));
    armorBodyMeshes.push(addPart(rightThigh, new THREE.BoxGeometry(0.14, 0.26, 0.15), 0, [-0.01, -0.2, 0.01], [0, 0, 0], 'rightThigh'));
    const rightCalf = makeBone('rightCalf', rightThigh, 0, -0.44, 0);
    armorBodyMeshes.push(addPart(rightCalf, new THREE.BoxGeometry(0.13, 0.11, 0.14), 1, [0, 0.0, 0.02], [0, 0, 0], 'rightCalf'));
    armorBodyMeshes.push(addPart(rightCalf, new THREE.CylinderGeometry(0.06, 0.052, 0.4, 12), 0, [0, -0.21, 0], [0, 0, 0], 'rightCalf'));
    armorBodyMeshes.push(addPart(rightCalf, new THREE.BoxGeometry(0.12, 0.1, 0.24), 4, [0, -0.42, 0.05], [0, 0, 0], 'rightCalf'));

    scene.add(trooperGroup);

    const rifleGroup = new THREE.Group();
    rifleGroup.position.set(0, 1.05, 0);

    const carbineVariant = new THREE.Group();
    addPart(carbineVariant, new THREE.BoxGeometry(0.14, 0.18, 0.96), 0, [0, 0.06, 0]);
    addPart(carbineVariant, new THREE.BoxGeometry(0.12, 0.14, 0.56), 1, [0, 0.05, 0.56]);
    addPart(carbineVariant, new THREE.CylinderGeometry(0.026, 0.026, 0.52, 16), 4, [0, 0.06, 0.98], [Math.PI / 2, 0, 0]);
    addPart(carbineVariant, new THREE.CylinderGeometry(0.036, 0.032, 0.12, 8), 4, [0, 0.06, 1.24], [Math.PI / 2, 0, 0]);
    addPart(carbineVariant, new THREE.BoxGeometry(0.12, 0.2, 0.48), 2, [0, 0.02, -0.64]);
    addPart(carbineVariant, new THREE.BoxGeometry(0.08, 0.24, 0.11), 2, [0, -0.14, -0.18], [0.28, 0, 0]);
    addPart(carbineVariant, new THREE.BoxGeometry(0.085, 0.34, 0.15), 4, [0, -0.18, 0.18], [-0.18, 0, 0]);
    addPart(carbineVariant, new THREE.BoxGeometry(0.1, 0.11, 0.34), 4, [0, 0.21, 0.05]);
    addPart(carbineVariant, new THREE.CylinderGeometry(0.038, 0.038, 0.36, 16), 3, [0, 0.22, 0.05], [Math.PI / 2, 0, 0]);
    addPart(carbineVariant, new THREE.BoxGeometry(0.145, 0.025, 0.45), 5, [0, 0.08, 0.12]);
    addPart(carbineVariant, new THREE.BoxGeometry(0.145, 0.04, 0.36), 7, [0, 0.03, -0.1]);
    rifleGroup.add(carbineVariant);

    const eruptorVariant = new THREE.Group();
    addPart(eruptorVariant, new THREE.BoxGeometry(0.16, 0.2, 1.15), 0, [0, 0.06, 0]);
    addPart(eruptorVariant, new THREE.CylinderGeometry(0.034, 0.038, 1.15, 16), 4, [0, 0.09, 1.05], [Math.PI / 2, 0, 0]);
    addPart(eruptorVariant, new THREE.BoxGeometry(0.09, 0.09, 0.2), 1, [0, 0.09, 1.62]);
    addPart(eruptorVariant, new THREE.BoxGeometry(0.13, 0.16, 0.62), 1, [0, 0.04, 0.62]);
    addPart(eruptorVariant, new THREE.CylinderGeometry(0.052, 0.046, 0.56, 16), 4, [0, 0.25, 0.12], [Math.PI / 2, 0, 0]);
    addPart(eruptorVariant, new THREE.CylinderGeometry(0.045, 0.045, 0.04, 16), 3, [0, 0.25, 0.41], [Math.PI / 2, 0, 0]);
    addPart(eruptorVariant, new THREE.BoxGeometry(0.09, 0.32, 0.18), 4, [0, -0.2, 0.2], [0.1, 0, 0]);
    addPart(eruptorVariant, new THREE.BoxGeometry(0.12, 0.22, 0.55), 2, [0, 0.01, -0.78]);
    eruptorVariant.visible = false;
    rifleGroup.add(eruptorVariant);

    const quasarVariant = new THREE.Group();
    addPart(quasarVariant, new THREE.CylinderGeometry(0.16, 0.18, 1.35, 16), 0, [0, 0.12, 0.05], [Math.PI / 2, 0, 0]);
    addPart(quasarVariant, new THREE.CylinderGeometry(0.19, 0.19, 0.48, 16), 1, [0, 0.12, -0.52], [Math.PI / 2, 0, 0]);
    addPart(quasarVariant, new THREE.CylinderGeometry(0.065, 0.065, 0.92, 14), 5, [0.13, 0.18, 0.42], [Math.PI / 2, 0, 0]);
    addPart(quasarVariant, new THREE.CylinderGeometry(0.065, 0.065, 0.92, 14), 5, [-0.13, 0.18, 0.42], [Math.PI / 2, 0, 0]);
    addPart(quasarVariant, new THREE.CylinderGeometry(0.08, 0.1, 0.36, 16), 3, [0, 0.12, 0.88], [Math.PI / 2, 0, 0]);
    addPart(quasarVariant, new THREE.BoxGeometry(0.12, 0.26, 0.16), 4, [0, -0.14, 0.15]);
    addPart(quasarVariant, new THREE.BoxGeometry(0.24, 0.06, 0.72), 4, [0, 0.31, 0.0]);
    quasarVariant.visible = false;
    rifleGroup.add(quasarVariant);

    rifleGroup.visible = false;
    scene.add(rifleGroup);

    const calibGroup = new THREE.Group();
    calibGroup.position.set(0, 1.0, 0);
    const coreGeo = new THREE.SphereGeometry(0.46, 36, 28);
    coreGeo.computeTangents();
    addPart(calibGroup, coreGeo, 0, [0, 0.15, 0]);
    for (let z = 0; z < 8; z++) {
      const angle = (z / 8) * Math.PI * 2;
      const px = Math.cos(angle) * 0.78;
      const pz = Math.sin(angle) * 0.78;
      addPart(calibGroup, new THREE.BoxGeometry(0.24, 0.38, 0.09), z, [px, -0.25, pz], [0, -angle + Math.PI / 2, 0]);
    }
    calibGroup.visible = false;
    scene.add(calibGroup);

    const customGroup = new THREE.Group();
    customGroup.visible = false;
    scene.add(customGroup);
    let externalMixer: THREE.AnimationMixer | null = null;

    const boneRing = new THREE.Mesh(
      new THREE.TorusGeometry(0.14, 0.012, 10, 28),
      new THREE.MeshBasicMaterial({ color: 0xf5c518 })
    );
    boneRing.visible = false;
    scene.add(boneRing);

    const syncMaterialsAndTextures = () => {
      const s = stateRef.current;

      const nextLut = buildLutFloatArray(s.lut);
      const currentData = lutDataTex.image.data as Float32Array;
      if (
        lutDataTex.image.width !== nextLut.cols ||
        lutDataTex.image.height !== nextLut.rows ||
        currentData.length !== nextLut.data.length
      ) {
        lutDataTex.image = { data: nextLut.data, width: nextLut.cols, height: nextLut.rows };
      } else {
        currentData.set(nextLut.data);
      }
      lutDataTex.needsUpdate = true;

      sharedShaderUniforms.uLutCols.value = nextLut.cols;
      sharedShaderUniforms.uLutRows.value = nextLut.rows;
      sharedShaderUniforms.uSelectedZone.value = s.activeZoneRow;
      sharedShaderUniforms.uHighlightZone.value = s.highlightActiveZone ? 1.0 : 0.0;
      const modeInfo = DEBUG_MODE_CYCLE.find((d) => d.mode === s.shaderDebugMode);
      sharedShaderUniforms.uDebugMode.value = modeInfo ? modeInfo.code : 0;

      const idMask1Asset = s.textures.find((t) => t.name.toLowerCase().includes('id_mask_1') || t.id === 'tex-id-mask-1');
      const idMask2Asset = s.textures.find((t) => t.name.toLowerCase().includes('id_mask_2') || t.id === 'tex-id-mask-2');
      const bumpTexAsset = s.textures.find((t) => t.category === 'armor' || t.name.includes('bump'));
      const normalTexAsset = s.textures.find((t) => t.category === 'normal');
      const capeTexAsset = s.textures.find((t) => t.category === 'cape');
      const weaponTexAsset = s.textures.find((t) => t.category === 'weapon');

      const ensureDataTex = (key: string, asset: TextureAsset | undefined, isSrgb: boolean) => {
        if (!asset) return null;
        const sig = `${asset.id}-${asset.updatedAt}-${asset.width}x${asset.height}`;
        if (liveTextures[key] && liveTextures[key].userData.sig === sig) {
          return liveTextures[key];
        }
        if (liveTextures[key]) liveTextures[key].dispose();
        const tex = new THREE.DataTexture(new Uint8Array(asset.data), asset.width, asset.height, THREE.RGBAFormat);
        tex.colorSpace = isSrgb ? THREE.SRGBColorSpace : THREE.NoColorSpace;
        tex.wrapS = THREE.RepeatWrapping;
        tex.wrapT = THREE.RepeatWrapping;
        tex.anisotropy = renderer.capabilities.getMaxAnisotropy();
        tex.needsUpdate = true;
        tex.userData.sig = sig;
        liveTextures[key] = tex;
        return tex;
      };

      const m1Tex = ensureDataTex('idmask1', idMask1Asset, false);
      const m2Tex = ensureDataTex('idmask2', idMask2Asset, false);
      const bumpTex = ensureDataTex('bump', bumpTexAsset, false);
      const normalTex = ensureDataTex('normal', normalTexAsset, false);
      const capeTex = ensureDataTex('cape', capeTexAsset, true);
      const weaponTex = ensureDataTex('weapon', weaponTexAsset, true);

      if (m1Tex) sharedShaderUniforms.uIdMask1.value = m1Tex;
      if (m2Tex) sharedShaderUniforms.uIdMask2.value = m2Tex;

      externalMaskMaterial.wireframe = s.wireframe;
      externalMaskMaterial.normalMap = normalTex ?? null;
      externalMaskMaterial.bumpMap = bumpTex ?? null;
      externalMaskMaterial.bumpScale = 0.022;
      externalMaskMaterial.needsUpdate = true;

      for (let z = 0; z < 8; z++) {
        const props = getZoneMaterialProps(s.lut, z);
        const mat = zoneMaterials[z];
        mat.color.copy(props.color);
        mat.metalness = props.metalness;
        mat.roughness = props.roughness;
        mat.emissive.copy(props.emissive);
        mat.emissiveIntensity = props.emissiveIntensity;
        mat.wireframe = s.wireframe;

        if (z === 6 && capeTex) {
          mat.map = capeTex;
        } else if (z === 0 && s.modelType === 'rifle' && weaponTex) {
          mat.map = weaponTex;
        } else {
          mat.map = null;
        }

        if (z !== 3 && z !== 6 && normalTex) {
          mat.normalMap = normalTex;
          mat.normalScale.set(0.45, 0.45);
        } else {
          mat.normalMap = null;
        }

        if (z !== 3 && bumpTex) {
          mat.bumpMap = bumpTex;
          mat.bumpScale = 0.025;
        } else {
          mat.bumpMap = null;
        }
        mat.needsUpdate = true;
      }
    };

    const applyPoseToRig = (pose: PoseMap | undefined) => {
      for (const boneId of ALL_BONE_IDS) {
        const bone = boneMap.get(boneId);
        if (!bone) continue;
        const p = pose?.[boneId];
        if (p) {
          bone.rotation.set(
            THREE.MathUtils.degToRad(p.rotation[0]),
            THREE.MathUtils.degToRad(p.rotation[1]),
            THREE.MathUtils.degToRad(p.rotation[2])
          );
          if (p.position && boneId === 'pelvis') {
            bone.position.set(p.position[0], 0.96 + p.position[1], p.position[2]);
          }
        }
      }
    };

    const camGoalPos = new THREE.Vector3(2.3, 1.85, 3.3);
    const camGoalTarget = new THREE.Vector3(0, 1.0, 0);
    let camTransitioning = false;

    cameraPresetFnRef.current = (preset) => {
      if (preset === 'front') {
        camGoalPos.set(0, 1.35, 3.4);
        camGoalTarget.set(0, 1.0, 0);
      } else if (preset === 'quarter') {
        camGoalPos.set(2.3, 1.85, 3.3);
        camGoalTarget.set(0, 1.0, 0);
      } else if (preset === 'side') {
        camGoalPos.set(3.4, 1.4, 0.15);
        camGoalTarget.set(0, 1.0, 0);
      } else if (preset === 'helmet') {
        camGoalPos.set(0.65, 1.82, 1.15);
        camGoalTarget.set(0, 1.72, 0);
      } else if (preset === 'weapon') {
        camGoalPos.set(3.9, 1.8, 2.7);
        camGoalTarget.set(0, 1.08, 0.25);
      } else {
        camGoalPos.set(-1.6, 1.65, -3.1);
        camGoalTarget.set(0, 1.05, 0);
      }
      if (isSoftwareGl) {
        camera.position.copy(camGoalPos);
        controls.target.copy(camGoalTarget);
        controls.update();
        camTransitioning = false;
      } else {
        camTransitioning = true;
      }
      requestRender();
    };

    controls.addEventListener('start', () => {
      camTransitioning = false;
    });

    const raycaster = new THREE.Raycaster();
    const pointer = new THREE.Vector2();
    let downPos = { x: 0, y: 0 };

    const sampleIdMasksAtUv = (uv: THREE.Vector2): number => {
      const m1Asset = stateRef.current.textures.find(
        (t) => t.name.toLowerCase().includes('id_mask_1') || t.id === 'tex-id-mask-1'
      );
      const m2Asset = stateRef.current.textures.find(
        (t) => t.name.toLowerCase().includes('id_mask_2') || t.id === 'tex-id-mask-2'
      );
      const weights = new Array<number>(8).fill(0);

      if (m1Asset) {
        const px = Math.min(m1Asset.width - 1, Math.max(0, Math.floor((uv.x % 1) * m1Asset.width)));
        const py = Math.min(m1Asset.height - 1, Math.max(0, Math.floor((uv.y % 1) * m1Asset.height)));
        const idx = (py * m1Asset.width + px) * 4;
        weights[0] = m1Asset.data[idx];
        weights[1] = m1Asset.data[idx + 1];
        weights[2] = m1Asset.data[idx + 2];
        weights[3] = m1Asset.data[idx + 3];
      }
      if (m2Asset) {
        const px = Math.min(m2Asset.width - 1, Math.max(0, Math.floor((uv.x % 1) * m2Asset.width)));
        const py = Math.min(m2Asset.height - 1, Math.max(0, Math.floor((uv.y % 1) * m2Asset.height)));
        const idx = (py * m2Asset.width + px) * 4;
        weights[4] = m2Asset.data[idx];
        weights[5] = m2Asset.data[idx + 1];
        weights[6] = m2Asset.data[idx + 2];
        weights[7] = m2Asset.data[idx + 3];
      }

      let bestZone = 0;
      let bestVal = -1;
      for (let i = 0; i < 8; i++) {
        if (weights[i] > bestVal) {
          bestVal = weights[i];
          bestZone = i;
        }
      }
      return bestZone;
    };

    const onPointerDown = (e: PointerEvent) => {
      downPos = { x: e.clientX, y: e.clientY };
    };
    const onPointerUp = (e: PointerEvent) => {
      if (Math.hypot(e.clientX - downPos.x, e.clientY - downPos.y) > 6) return;
      const rect = renderer.domElement.getBoundingClientRect();
      pointer.x = ((e.clientX - rect.left) / rect.width) * 2 - 1;
      pointer.y = -((e.clientY - rect.top) / rect.height) * 2 + 1;
      raycaster.setFromCamera(pointer, camera);

      const targetRoot = customGroup.visible
        ? customGroup
        : rifleGroup.visible
          ? rifleGroup
          : calibGroup.visible
            ? calibGroup
            : trooperGroup;

      const hits = raycaster.intersectObjects(targetRoot.children, true);
      if (hits.length === 0) return;

      const hit = hits[0];
      if (onSelectBoneRef.current && hit.object.userData.boneId) {
        onSelectBoneRef.current(hit.object.userData.boneId as BoneId);
      }
      if (onSelectZoneRowRef.current) {
        if (typeof hit.object.userData.zoneIndex === 'number') {
          onSelectZoneRowRef.current(hit.object.userData.zoneIndex);
        } else if (hit.uv) {
          onSelectZoneRowRef.current(sampleIdMasksAtUv(hit.uv));
        } else {
          onSelectZoneRowRef.current(0);
        }
      }
    };
    renderer.domElement.addEventListener('pointerdown', onPointerDown);
    renderer.domElement.addEventListener('pointerup', onPointerUp);

    const mountExternalObject = (root: THREE.Object3D, name: string, clips?: THREE.AnimationClip[]) => {
      customGroup.clear();
      externalMixer = null;

      let meshIndex = 0;
      root.traverse((obj) => {
        if ((obj as THREE.Mesh).isMesh) {
          const mesh = obj as THREE.Mesh;
          mesh.castShadow = true;
          mesh.receiveShadow = true;
          const lower = (mesh.name || '').toLowerCase();
          const zHint = lower.includes('visor') || lower.includes('glass')
            ? 3
            : lower.includes('cape') || lower.includes('cloth')
              ? 6
              : lower.includes('trim') || lower.includes('gold')
                ? 1
                : lower.includes('metal') || lower.includes('frame')
                  ? 4
                  : lower.includes('emissive') || lower.includes('glow')
                    ? 5
                    : meshIndex % 8;
          mesh.userData.zoneIndex = zHint;

          const matCopy = externalMaskMaterial.clone();
          attachHd2LutShader(matCopy, sharedShaderUniforms, zHint, true);
          const origMat = Array.isArray(mesh.material) ? mesh.material[0] : mesh.material;
          if (origMat && 'map' in origMat && (origMat as THREE.MeshStandardMaterial).map) {
            matCopy.map = (origMat as THREE.MeshStandardMaterial).map;
          }
          mesh.material = matCopy;
          meshIndex++;
        }
      });

      const box = new THREE.Box3().setFromObject(root);
      const size = box.getSize(new THREE.Vector3());
      const center = box.getCenter(new THREE.Vector3());
      const maxDim = Math.max(size.x, size.y, size.z, 0.001);
      const scale = 1.85 / maxDim;
      root.scale.setScalar(scale);
      root.position.set(-center.x * scale, -box.min.y * scale, -center.z * scale);
      customGroup.add(root);

      if (clips && clips.length > 0) {
        externalMixer = new THREE.AnimationMixer(root);
        externalMixer.clipAction(clips[0]).play();
      }

      setCustomModelName(name);
      trooperGroup.visible = false;
      rifleGroup.visible = false;
      calibGroup.visible = false;
      customGroup.visible = true;
      onNotifyRef.current?.(`Loaded 3D model "${name}" (${meshIndex} mesh${meshIndex === 1 ? '' : 'es'})`);
      requestRender();
    };

    loadExternalModelFnRef.current = async (bytes, name) => {
      const lower = name.toLowerCase();
      try {
        if (lower.endsWith('.glb') || lower.endsWith('.gltf')) {
          const loader = new GLTFLoader();
          await new Promise<void>((resolve, reject) => {
            loader.parse(
              bytes,
              '',
              (gltf) => {
                mountExternalObject(gltf.scene, name, gltf.animations);
                resolve();
              },
              (err) => reject(err)
            );
          });
        } else if (lower.endsWith('.fbx')) {
          const loader = new FBXLoader();
          const group = loader.parse(bytes, '');
          mountExternalObject(group, name, group.animations);
        } else if (lower.endsWith('.obj')) {
          const text = new TextDecoder().decode(bytes);
          const loader = new OBJLoader();
          const group = loader.parse(text);
          mountExternalObject(group, name);
        } else {
          onNotifyRef.current?.(`Unsupported 3D format: ${name}. Use .glb, .gltf, .fbx, or .obj.`);
        }
      } catch (err) {
        onNotifyRef.current?.(`Could not load 3D model "${name}": ${err instanceof Error ? err.message : 'parse error'}`);
      }
    };

    if (onRegisterGlbExport) {
      onRegisterGlbExport(async () => {
        const exporter = new GLTFExporter();
        const target = customGroup.visible
          ? customGroup
          : stateRef.current.modelType === 'rifle'
            ? rifleGroup
            : stateRef.current.modelType === 'calibration'
              ? calibGroup
              : trooperGroup;
        const result = await exporter.parseAsync(target, { binary: true });
        return new Uint8Array(result as ArrayBuffer);
      });
    }

    let frameId = 0;
    let renderBusy = false;
    let renderDirty = false;
    let lastTickMs = performance.now();
    let localTime = stateRef.current.playbackTime;

    function afterDraw(cb: () => void) {
      const gl = renderer.getContext() as WebGL2RenderingContext;
      const sync = gl.fenceSync(gl.SYNC_GPU_COMMANDS_COMPLETE, 0);
      gl.flush();
      const poll = () => {
        const status = sync && gl.getSyncParameter(sync, gl.SYNC_STATUS);
        if (status === gl.UNSIGNALED) {
          frameId = window.setTimeout(poll, 5);
        } else {
          if (sync) gl.deleteSync(sync);
          frameId = window.setTimeout(cb, 80);
        }
      };
      frameId = window.setTimeout(poll, 5);
    }

    const renderSceneFrame = (dt: number) => {
      const s = stateRef.current;

      if (s.modelType !== 'custom') {
        customGroup.visible = false;
        trooperGroup.visible = s.modelType === 'trooper';
        rifleGroup.visible = s.modelType === 'rifle';
        calibGroup.visible = s.modelType === 'calibration';
      } else if (customGroup.children.length > 0) {
        customGroup.visible = true;
        trooperGroup.visible = false;
        rifleGroup.visible = false;
        calibGroup.visible = false;
      }

      if (trooperGroup.visible) {
        const isHelmetFocus = s.activeCatalogCategory === 'helmet';
        for (const m of armorBodyMeshes) {
          m.visible = !isHelmetFocus;
        }
        const cid = s.activeCatalogId;
        dp40Group.visible = !isHelmetFocus && cid === 'hd2-dp40-hero';
        dp40Plume.visible = cid === 'hd2-dp40-hero';
        sc30Group.visible = !isHelmetFocus && cid === 'hd2-sc30-trailblazer';
        sc30Hood.visible = cid === 'hd2-sc30-trailblazer';
        fs05Group.visible = !isHelmetFocus && cid === 'hd2-fs05-marksman';
        tr117Group.visible = !isHelmetFocus && cid === 'hd2-tr117-alpha';
        steelVetHelmetGroup.visible = cid === 'hd2-steel-veteran-helmet';
        b01Crest.visible = cid !== 'hd2-dp40-hero' && cid !== 'hd2-sc30-trailblazer';
        creekCapeBand.visible = cid === 'hd2-cape-creek';
      }

      if (rifleGroup.visible) {
        const cid = s.activeCatalogId;
        carbineVariant.visible = cid !== 'hd2-r36-eruptor' && cid !== 'hd2-las98-quasar';
        eruptorVariant.visible = cid === 'hd2-r36-eruptor';
        quasarVariant.visible = cid === 'hd2-las98-quasar';
      }

      syncMaterialsAndTextures();

      if (externalMixer && s.isPlaying) {
        externalMixer.update(dt * s.playbackSpeed);
      }

      if (s.activeAnimation && (s.isPlaying || s.activePose === undefined)) {
        if (s.isPlaying) {
          localTime += dt * s.playbackSpeed;
          if (s.activeAnimation.loop && s.activeAnimation.duration > 0) {
            localTime = localTime % s.activeAnimation.duration;
          } else if (localTime >= s.activeAnimation.duration) {
            localTime = s.activeAnimation.duration;
          }
          onPlaybackTickRef.current?.(localTime);
        } else {
          localTime = s.playbackTime;
        }
        applyPoseToRig(samplePoseAtTime(s.activeAnimation, localTime));
      } else if (s.activePose) {
        applyPoseToRig(s.activePose);
      }

      if (s.selectedBone && trooperGroup.visible) {
        const b = boneMap.get(s.selectedBone);
        if (b) {
          b.getWorldPosition(_vA);
          boneRing.position.copy(_vA);
          boneRing.lookAt(camera.position);
          boneRing.visible = true;
        } else {
          boneRing.visible = false;
        }
      } else {
        boneRing.visible = false;
      }

      if (s.autoSpin) {
        trooperGroup.rotation.y += dt * 0.45;
        rifleGroup.rotation.y += dt * 0.45;
        calibGroup.rotation.y += dt * 0.45;
        customGroup.rotation.y += dt * 0.45;
      }

      if (camTransitioning) {
        const dampFactor = 1 - Math.exp(-7 * dt);
        camera.position.lerp(camGoalPos, dampFactor);
        controls.target.lerp(camGoalTarget, dampFactor);
        if (camera.position.distanceTo(camGoalPos) < 0.02) {
          camTransitioning = false;
        }
      }

      controls.update();
      renderer.render(scene, camera);
    };

    function requestRender() {
      if (renderBusy) {
        renderDirty = true;
        return;
      }
      renderBusy = true;
      frameId = requestAnimationFrame(() => {
        renderDirty = false;
        const now = performance.now();
        const dt = Math.min((now - lastTickMs) * 0.001, 0.1);
        lastTickMs = now;
        renderSceneFrame(dt);
        const done = () => {
          renderBusy = false;
          if (renderDirty || stateRef.current.isPlaying || stateRef.current.autoSpin || camTransitioning) {
            requestRender();
          }
        };
        if (isSoftwareGl) afterDraw(done);
        else done();
      });
    }

    if (!isSoftwareGl) {
      renderer.compile(scene, camera);
    }

    const onControlChange = () => requestRender();
    controls.addEventListener('change', onControlChange);

    const resizeObserver = new ResizeObserver(() => {
      if (!container) return;
      const w = container.clientWidth || 640;
      const h = container.clientHeight || 480;
      camera.aspect = w / h;
      camera.updateProjectionMatrix();
      renderer.setSize(w, h);
      requestRender();
    });
    resizeObserver.observe(container);

    (container as HTMLDivElement & { __requestRender?: () => void }).__requestRender = requestRender;
    requestRender();

    return () => {
      cancelAnimationFrame(frameId);
      clearTimeout(frameId);
      resizeObserver.disconnect();
      controls.removeEventListener('change', onControlChange);
      renderer.domElement.removeEventListener('pointerdown', onPointerDown);
      renderer.domElement.removeEventListener('pointerup', onPointerUp);
      renderer.domElement.removeEventListener('webglcontextlost', handleContextLost);
      renderer.domElement.removeEventListener('webglcontextrestored', handleContextRestored);
      controls.dispose();
      lutDataTex.dispose();
      fallbackMaskTex.dispose();
      Object.values(liveTextures).forEach((t) => t.dispose());
      zoneMaterials.forEach((m) => m.dispose());
      externalMaskMaterial.dispose();
      renderer.dispose();
    };
  }, []);

  useEffect(() => {
    if (!externalModel) return;
    const copy = new Uint8Array(externalModel.bytes).buffer;
    loadExternalModelFnRef.current?.(copy, externalModel.name);
  }, [externalModel]);

  useEffect(() => {
    if (modelType === 'rifle') {
      cameraPresetFnRef.current?.('weapon');
    } else if (activeCatalogAsset?.category === 'helmet') {
      cameraPresetFnRef.current?.('helmet');
    } else if (activeCatalogAsset?.category === 'cape') {
      cameraPresetFnRef.current?.('cape');
    } else if (modelType === 'trooper') {
      cameraPresetFnRef.current?.('quarter');
    }
  }, [activeCatalogAsset?.id, activeCatalogAsset?.category, modelType]);

  useEffect(() => {
    const el = mountRef.current as (HTMLDivElement & { __requestRender?: () => void }) | null;
    el?.__requestRender?.();
  }, [
    lut,
    textures,
    modelType,
    activeCatalogAsset?.id,
    activeCatalogAsset?.category,
    activePose,
    activeAnimation,
    isPlaying,
    playbackTime,
    selectedBone,
    wireframe,
    autoSpin,
    activeZoneRow,
    highlightActiveZone,
    effectiveDebugMode,
  ]);

  const cycleDebugMode = () => {
    const idx = DEBUG_MODE_CYCLE.findIndex((d) => d.mode === effectiveDebugMode);
    const next = DEBUG_MODE_CYCLE[(idx + 1) % DEBUG_MODE_CYCLE.length].mode;
    if (onShaderDebugModeChange) onShaderDebugModeChange(next);
    else setLocalDebugMode(next);
  };

  const activeDebugInfo = DEBUG_MODE_CYCLE.find((d) => d.mode === effectiveDebugMode) ?? DEBUG_MODE_CYCLE[0];
  const displayName =
    modelType === 'custom' && customModelName
      ? customModelName
      : activeCatalogAsset?.friendlyName ?? (modelType === 'rifle' ? 'AR-23 Liberator' : 'B-01 Tactical');

  return (
    <div className="relative w-full h-full min-h-[420px] rounded-lg overflow-hidden border border-white/10 bg-[#0B0D12]">
      <div ref={mountRef} data-testid="viewport-canvas-mount" className="w-full h-full cursor-grab active:cursor-grabbing" />

      <input
        ref={customFileRef}
        type="file"
        accept=".glb,.gltf,.fbx,.obj"
        className="hidden"
        onChange={async (e) => {
          const f = e.target.files?.[0];
          if (!f) return;
          const bytes = new Uint8Array(await f.arrayBuffer());
          onExternalModelLoadedRef.current?.({ name: f.name, bytes });
          if (onModelTypeChange) onModelTypeChange('custom');
          e.target.value = '';
        }}
      />

      {contextLost && (
        <div className="absolute inset-0 bg-[#0B0D12]/90 flex flex-col items-center justify-center z-20 p-4 text-center">
          <p className="text-sm font-semibold text-white">3D Viewport Context Reset</p>
          <p className="text-xs text-[#94A3B8] mt-1">Waiting for WebGL graphics context recovery…</p>
        </div>
      )}

      <div className="absolute top-3 left-3 pointer-events-none z-10 flex items-center gap-2 px-2.5 py-1.5 rounded bg-[#0B0D12]/90 border border-white/10 text-[11px]">
        <span data-testid="viewport-active-model" className="font-semibold text-white">
          {displayName}
        </span>
        <span className="text-[#475569]" aria-hidden="true">·</span>
        <span className="text-[#F5C518]">Click model to pick part</span>
      </div>

      <div className="absolute top-3 right-3 z-10 flex items-center gap-1 bg-[#12161F]/95 border border-white/10 rounded p-1">
        {(
          [
            { id: 'trooper', label: 'Armor' },
            { id: 'rifle', label: 'Weapon' },
            { id: 'calibration', label: 'Zones' },
          ] as const
        ).map((m) => (
          <button
            key={m.id}
            onClick={() => onModelTypeChange?.(m.id)}
            className={`px-2.5 py-1 rounded text-[11px] font-semibold whitespace-nowrap transition-colors cursor-pointer ${
              modelType === m.id ? 'bg-[#283142] text-white' : 'text-[#94A3B8] hover:text-white'
            }`}
          >
            {m.label}
          </button>
        ))}
        <button
          onClick={() => customFileRef.current?.click()}
          title="Import .GLB, .FBX, or .OBJ 3D model"
          className={`px-2 py-1 rounded text-[11px] font-semibold whitespace-nowrap transition-colors cursor-pointer ${
            modelType === 'custom'
              ? 'bg-[#F5C518] text-[#0B0D12]'
              : 'text-[#94A3B8] hover:text-white'
          }`}
        >
          + 3D
        </button>
      </div>

      <div className="absolute bottom-3 left-1/2 -translate-x-1/2 z-10 flex items-center gap-1 bg-[#12161F]/95 border border-white/10 rounded px-2 py-1 text-[11px]">
        <button
          onClick={() => cameraPresetFnRef.current?.('front')}
          className="px-2 py-1 rounded text-[#CBD5E1] hover:bg-white/10 cursor-pointer whitespace-nowrap"
        >
          Front
        </button>
        <button
          onClick={() => cameraPresetFnRef.current?.('quarter')}
          className="px-2 py-1 rounded text-[#CBD5E1] hover:bg-white/10 cursor-pointer whitespace-nowrap"
        >
          3/4
        </button>
        <button
          onClick={() => cameraPresetFnRef.current?.('side')}
          className="px-2 py-1 rounded text-[#CBD5E1] hover:bg-white/10 cursor-pointer whitespace-nowrap"
        >
          Side
        </button>
        <button
          onClick={() => cameraPresetFnRef.current?.('cape')}
          className="px-2 py-1 rounded text-[#CBD5E1] hover:bg-white/10 cursor-pointer whitespace-nowrap"
        >
          Back
        </button>
        <span className="h-3.5 w-px bg-white/10 mx-0.5" aria-hidden="true" />
        <button
          onClick={cycleDebugMode}
          title="Cycle HD2 shader diagnostic view"
          className={`px-2 py-1 rounded font-semibold cursor-pointer whitespace-nowrap ${
            effectiveDebugMode === 'full'
              ? 'text-[#CBD5E1] hover:bg-white/10'
              : 'bg-[#F5C518] text-[#0B0D12]'
          }`}
        >
          {activeDebugInfo.label}
        </button>
        <button
          onClick={() => setWireframe((w) => !w)}
          className={`px-2 py-1 rounded cursor-pointer whitespace-nowrap ${
            wireframe ? 'bg-white/15 text-white' : 'text-[#94A3B8] hover:text-white'
          }`}
        >
          Wire
        </button>
        <button
          onClick={() => setAutoSpin((a) => !a)}
          className={`px-2 py-1 rounded cursor-pointer whitespace-nowrap ${
            autoSpin ? 'bg-white/15 text-white' : 'text-[#94A3B8] hover:text-white'
          }`}
        >
          Spin
        </button>
      </div>
    </div>
  );
};
