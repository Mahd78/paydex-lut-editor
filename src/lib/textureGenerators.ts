import { TextureAsset } from '../types/lut';

export function generateProceduralTextures(): TextureAsset[] {
  const now = Date.now();
  const size = 256;

  // 1) ID Mask 1 (Zones 0-3 packed into R,G,B,A)
  const idMask1 = new Uint8ClampedArray(size * size * 4);
  // 2) ID Mask 2 (Zones 4-7 packed into R,G,B,A)
  const idMask2 = new Uint8ClampedArray(size * size * 4);
  // 3) Armor Micro-Bump (Hex weave + wear cavities)
  const armorBump = new Uint8ClampedArray(size * size * 4);
  // 4) Normal Map (Tangent-space neutral-blue bevel grid)
  const normalMap = new Uint8ClampedArray(size * size * 4);
  // 5) Cape Albedo (Helldiver skull crest + weathered border)
  const capeTex = new Uint8ClampedArray(size * size * 4);
  // 6) Weapon Receiver Pattern
  const weaponTex = new Uint8ClampedArray(size * size * 4);

  for (let y = 0; y < size; y++) {
    for (let x = 0; x < size; x++) {
      const i = (y * size + x) * 4;
      const u = x / size;
      const v = y / size;

      // ID Mask 1 quadrants + bands
      const zone =
        v < 0.35
          ? u < 0.65
            ? 0
            : 1
          : v < 0.65
            ? u < 0.5
              ? 2
              : 3
            : u < 0.35
              ? 4
              : u < 0.65
                ? 5
                : u < 0.85
                  ? 6
                  : 7;

      idMask1[i] = zone === 0 ? 255 : 0;
      idMask1[i + 1] = zone === 1 ? 255 : 0;
      idMask1[i + 2] = zone === 2 ? 255 : 0;
      idMask1[i + 3] = zone === 3 ? 255 : 255;

      idMask2[i] = zone === 4 ? 255 : 0;
      idMask2[i + 1] = zone === 5 ? 255 : 0;
      idMask2[i + 2] = zone === 6 ? 255 : 0;
      idMask2[i + 3] = zone === 7 ? 255 : 255;

      // Dimpled armor micro-bump
      const dimple = Math.sin(x * 0.45) * Math.cos(y * 0.45);
      const seam = x % 64 < 2 || y % 64 < 2 ? -40 : 0;
      const bumpVal = Math.max(0, Math.min(255, Math.round(135 + dimple * 28 + seam)));
      armorBump[i] = bumpVal;
      armorBump[i + 1] = bumpVal;
      armorBump[i + 2] = bumpVal;
      armorBump[i + 3] = 255;

      // Normal map
      const nx = x % 64 === 0 ? 90 : x % 64 === 1 ? 166 : 128 + Math.round(dimple * 12);
      const ny = y % 64 === 0 ? 90 : y % 64 === 1 ? 166 : 128 + Math.round(dimple * 12);
      normalMap[i] = nx;
      normalMap[i + 1] = ny;
      normalMap[i + 2] = 245;
      normalMap[i + 3] = 255;

      // Cape fabric + skull emblem + gold hem
      const dx = u - 0.5;
      const dy = v - 0.36;
      const dist = Math.hypot(dx, dy);
      const inEmblem = dist < 0.14 && !(Math.abs(dx) > 0.03 && Math.abs(dx) < 0.065 && dy > -0.02 && dy < 0.025);
      const inHem = v > 0.88 && v < 0.93;
      const weave = ((x + y) % 4 === 0 ? 12 : 0) - 6;
      if (inEmblem || inHem) {
        capeTex[i] = 242;
        capeTex[i + 1] = 194;
        capeTex[i + 2] = 32;
      } else {
        capeTex[i] = Math.max(12, 34 + weave);
        capeTex[i + 1] = Math.max(14, 38 + weave);
        capeTex[i + 2] = Math.max(18, 44 + weave);
      }
      capeTex[i + 3] = 255;

      // Weapon milled receiver texture
      const rib = y % 16 < 3 ? -24 : 8;
      weaponTex[i] = Math.max(20, 74 + rib);
      weaponTex[i + 1] = Math.max(22, 78 + rib);
      weaponTex[i + 2] = Math.max(26, 84 + rib);
      weaponTex[i + 3] = 255;
    }
  }

  return [
    {
      id: 'tex-id-mask-1',
      name: 'b01_id_mask_1.dds',
      category: 'idmask',
      width: size,
      height: size,
      data: idMask1,
      format: 'DDS-BC7',
      updatedAt: now,
    },
    {
      id: 'tex-id-mask-2',
      name: 'b01_id_mask_2.dds',
      category: 'idmask',
      width: size,
      height: size,
      data: idMask2,
      format: 'DDS-BC7',
      updatedAt: now,
    },
    {
      id: 'tex-armor-bump',
      name: 'armor_micro_bump.dds',
      category: 'armor',
      width: size,
      height: size,
      data: armorBump,
      format: 'DDS-BC7',
      updatedAt: now,
    },
    {
      id: 'tex-armor-normal',
      name: 'armor_bevel_normal.dds',
      category: 'normal',
      width: size,
      height: size,
      data: normalMap,
      format: 'DDS-BC7',
      updatedAt: now,
    },
    {
      id: 'tex-cape-albedo',
      name: 'cape_foesmasher_albedo.dds',
      category: 'cape',
      width: size,
      height: size,
      data: capeTex,
      format: 'DDS-BC7',
      updatedAt: now,
    },
    {
      id: 'tex-weapon-albedo',
      name: 'liberator_receiver_albedo.dds',
      category: 'weapon',
      width: size,
      height: size,
      data: weaponTex,
      format: 'DDS-BC7',
      updatedAt: now,
    },
  ];
}
