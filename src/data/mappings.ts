import { LUTEntry, MappingSchema, MappingType } from '../types/lut';

export const ROW_ZONE_LABELS_8X23: string[] = [
  'Row 1 — Primary Armor Plates (Chest, Helmet, Greaves)',
  'Row 2 — Trim, Pauldrons & Helmets Accent',
  'Row 3 — Tactical Undersuit & Fabric',
  'Row 4 — Visor Glass & Optics',
  'Row 5 — Hardware, Buckles & Straps',
  'Row 6 — Emissive Strips & Status Lights',
  'Row 7 — Cape Fabric & Trim',
  'Row 8 — Secondary Wear, Stencils & Detail',
];

export const MAPPINGS_8X23: MappingSchema = {
  1: {
    name: 'Primary Color',
    description:
      'RGB is the primary color. Alpha controls special behavior: alpha 1 activates column 13, deactivates column 14, and disables alpha influence on columns 17-21.',
    channels: {
      R: { type: 'slider', min: 0, max: 1, description: 'Primary color red' },
      G: { type: 'slider', min: 0, max: 1, description: 'Primary color green' },
      B: { type: 'slider', min: 0, max: 1, description: 'Primary color blue' },
      A: {
        type: 'dropdown',
        options: {
          '0': 'Off/default',
          '1': 'Enable curvature gradient / disable emissive / disable camo alpha masks',
          '2': 'Enable rim-brightening support',
          '3': 'Enable rim-brightening support',
        },
        description: 'Primary alpha mode',
      },
    },
  },
  2: {
    name: 'Bump Map Selection & Inversion Controls',
    description: 'Selects bump map and controls intensity/inversion behavior for columns 4 and 5.',
    channels: {
      R: {
        type: 'dropdown',
        options: {
          '0': 'Flat (dry grime)',
          '1': 'Flat (wet grime)',
          '2': 'Damascus',
          '3': 'Suede (dry grime)',
          '4': 'Suede (wet grime)',
          '5': 'Wall (Bullet Holes)',
          '6': 'Denim',
          '7': 'Corduroy',
          '8': 'Waffle',
          '9': 'Wall (Plaster)',
          '10': 'Wall (Concrete)',
          '11': 'Raincoat',
          '12': 'Wool (Knitted)',
          '13': 'Wool (Woven)',
          '14': 'Scrap Metal',
          '15': 'Leather (Worn)',
          '16': 'Linen',
          '17': 'Linen (Worn)',
          '18': 'Nylon',
          '19': 'Leather (wet grime)',
          '20': 'Leather (dry grime)',
          '21': 'Boulder',
          '22': 'Circuitboard',
          '23': 'Dimpled (Square)',
          '24': 'Vinyl',
          '25': 'Circuitboard (Light)',
        },
        description: 'Bump map index [0-25]',
      },
      G: { type: 'slider', min: 0, max: 1, description: 'Bump map red & green channel intensity [0-1]' },
      B: { type: 'slider', min: -25, max: 25, description: 'Column 4 application inversion' },
      A: { type: 'slider', min: -25, max: 25, description: 'Column 5 application inversion' },
    },
  },
  3: {
    name: 'Bump Map Mask 1 Color',
    description: 'RGB defines bump map mask 1 color.',
    channels: {
      R: { type: 'slider', min: 0, max: 1, description: 'Mask 1 color red' },
      G: { type: 'slider', min: 0, max: 1, description: 'Mask 1 color green' },
      B: { type: 'slider', min: 0, max: 1, description: 'Mask 1 color blue' },
      A: { type: 'disabled', description: 'N/A' },
    },
  },
  4: {
    name: 'Bump Map Mask 1',
    description:
      'Mask 1 sits under Mask 2; metallic and gloss masks sit above both. Negative values invert where mask applies.',
    channels: {
      R: { type: 'slider', min: -25, max: 25, description: 'Bump map blue channel mask' },
      G: { type: 'slider', min: -25, max: 25, description: 'Bump map alpha channel mask' },
      B: { type: 'slider', min: -25, max: 25, description: 'Normal map alpha channel mask' },
      A: { type: 'slider', min: -25, max: 25, description: 'Normal map red channel mask' },
    },
  },
  5: {
    name: 'Bump Map Mask 2',
    description: 'Secondary mask layer above Mask 1.',
    channels: {
      R: { type: 'slider', min: -25, max: 25, description: 'Bump map blue channel mask' },
      G: { type: 'slider', min: -25, max: 25, description: 'Bump map alpha channel mask' },
      B: { type: 'slider', min: -25, max: 25, description: 'Normal map alpha channel mask' },
      A: { type: 'slider', min: -25, max: 25, description: 'Normal map red channel mask' },
    },
  },
  6: {
    name: 'Bump Map Mask 2 Inner Colour',
    description: 'Inner colour is applied where mask is strong. Outer colour (column 7) is applied where mask is weak.',
    channels: {
      R: { type: 'slider', min: 0, max: 1, description: 'Inner colour red' },
      G: { type: 'slider', min: 0, max: 1, description: 'Inner colour green' },
      B: { type: 'slider', min: 0, max: 1, description: 'Inner colour blue' },
      A: { type: 'slider', min: -25, max: 25, description: 'Unknown' },
    },
  },
  7: {
    name: 'Bump Map Mask 2 Outer Colour',
    description: 'Outer colour for Mask 2. Alpha controls column 8 application inversion.',
    channels: {
      R: { type: 'slider', min: 0, max: 1, description: 'Outer colour red' },
      G: { type: 'slider', min: 0, max: 1, description: 'Outer colour green' },
      B: { type: 'slider', min: 0, max: 1, description: 'Outer colour blue' },
      A: { type: 'slider', min: -25, max: 25, description: 'Column 8 application inversion' },
    },
  },
  8: {
    name: 'Bump Map Metallic Mask (Mask 3)',
    description: 'Metallic mask channels. Not considered roughness/gloss for emissive behavior.',
    channels: {
      R: { type: 'slider', min: -25, max: 25, description: 'Bump map blue channel metallic mask' },
      G: { type: 'slider', min: -25, max: 25, description: 'Bump map alpha channel metallic mask' },
      B: { type: 'slider', min: -25, max: 25, description: 'Normal map alpha channel metallic mask' },
      A: { type: 'slider', min: -25, max: 25, description: 'Normal map red channel metallic mask' },
    },
  },
  9: {
    name: 'Unknown',
    description: 'No confirmed behavior yet.',
    channels: {
      R: { type: 'slider', min: -25, max: 25, description: 'Unknown' },
      G: { type: 'slider', min: -25, max: 25, description: 'Unknown' },
      B: { type: 'slider', min: -25, max: 25, description: 'Unknown' },
      A: { type: 'slider', min: -25, max: 25, description: 'Unknown' },
    },
  },
  10: {
    name: 'Bump Map Gloss Mask (Mask 4)',
    description: 'Red/green positive values apply to weaker channel areas. Blue/alpha positive = roughness, negative = gloss.',
    channels: {
      R: { type: 'slider', min: -25, max: 25, description: 'Bump map blue channel gloss mask' },
      G: { type: 'slider', min: -25, max: 25, description: 'Bump map alpha channel gloss mask' },
      B: { type: 'slider', min: -25, max: 25, description: 'Normal map alpha channel gloss mask' },
      A: { type: 'slider', min: -25, max: 25, description: 'Normal map red channel gloss mask' },
    },
  },
  11: {
    name: 'Roughness / Rim Brightening',
    description: 'Affects masks as well. Blue brightens mesh rim, requiring column 1 alpha = 2 or 3.',
    channels: {
      R: { type: 'slider', min: 0, max: 10, description: 'Roughness [0-10]' },
      G: { type: 'slider', min: -25, max: 25, description: 'Unknown' },
      B: { type: 'slider', min: -25, max: 25, description: 'Brightens mesh rim (needs col 1 alpha 2 or 3)' },
      A: { type: 'slider', min: -25, max: 25, description: 'Unknown' },
    },
  },
  12: {
    name: 'Unknown',
    description: 'No confirmed behavior yet.',
    channels: {
      R: { type: 'slider', min: -25, max: 25, description: 'Unknown' },
      G: { type: 'slider', min: -25, max: 25, description: 'Unknown' },
      B: { type: 'slider', min: -25, max: 25, description: 'Unknown' },
      A: { type: 'slider', min: -25, max: 25, description: 'Unknown' },
    },
  },
  13: {
    name: 'Curvature Gradient',
    description: 'Needs column 1 alpha enabled. Useful for two-toned edge/curvature effects.',
    channels: {
      R: { type: 'slider', min: 0, max: 1, description: 'Gradient color red' },
      G: { type: 'slider', min: 0, max: 1, description: 'Gradient color green' },
      B: { type: 'slider', min: 0, max: 1, description: 'Gradient color blue' },
      A: { type: 'slider', min: 0, max: 1, description: 'Intensity [0-1]' },
    },
  },
  14: {
    name: 'Emissive',
    description: 'Red controls emissive strength (recommended 0.001-0.06, 0 = off). Disabled if col 1 alpha = 1.',
    channels: {
      R: { type: 'slider', min: 0, max: 0.06, description: 'Emissive strength [0-0.06]' },
      G: { type: 'slider', min: -25, max: 25, description: 'Unknown' },
      B: { type: 'slider', min: -25, max: 25, description: 'Unknown' },
      A: { type: 'slider', min: -25, max: 25, description: 'Unknown' },
    },
  },
  15: {
    name: 'Tint Override (Keep Zero)',
    description: 'RGBA should be kept at 0.0 for consistent lighting.',
    channels: {
      R: { type: 'slider', min: 0, max: 1, description: 'Keep at 0.0' },
      G: { type: 'slider', min: 0, max: 1, description: 'Keep at 0.0' },
      B: { type: 'slider', min: 0, max: 1, description: 'Keep at 0.0' },
      A: { type: 'slider', min: 0, max: 1, description: 'Keep at 0.0' },
    },
  },
  16: {
    name: 'Unknown',
    description: 'No confirmed behavior yet.',
    channels: {
      R: { type: 'slider', min: -25, max: 25, description: 'Unknown' },
      G: { type: 'slider', min: -25, max: 25, description: 'Unknown' },
      B: { type: 'slider', min: -25, max: 25, description: 'Unknown' },
      A: { type: 'slider', min: -25, max: 25, description: 'Unknown' },
    },
  },
  17: {
    name: 'Camo Color 1',
    description: 'Camo base color 1. Alpha is inverted roughness on camo. Needs column 1 alpha != 0.',
    channels: {
      R: { type: 'slider', min: 0, max: 1, description: 'Camo color 1 red' },
      G: { type: 'slider', min: 0, max: 1, description: 'Camo color 1 green' },
      B: { type: 'slider', min: 0, max: 1, description: 'Camo color 1 blue' },
      A: { type: 'slider', min: -25, max: 25, description: 'Inverted roughness on camo' },
    },
  },
  18: {
    name: 'Camo Color 2',
    description: 'Camo color 2. Alpha is bump map blue channel Mask 5.',
    channels: {
      R: { type: 'slider', min: 0, max: 1, description: 'Camo color 2 red' },
      G: { type: 'slider', min: 0, max: 1, description: 'Camo color 2 green' },
      B: { type: 'slider', min: 0, max: 1, description: 'Camo color 2 blue' },
      A: { type: 'slider', min: -25, max: 25, description: 'Bump map blue channel Mask 5' },
    },
  },
  19: {
    name: 'Camo Color 3',
    description: 'Camo color 3. Alpha is bump map alpha channel Mask 5.',
    channels: {
      R: { type: 'slider', min: 0, max: 1, description: 'Camo color 3 red' },
      G: { type: 'slider', min: 0, max: 1, description: 'Camo color 3 green' },
      B: { type: 'slider', min: 0, max: 1, description: 'Camo color 3 blue' },
      A: { type: 'slider', min: -25, max: 25, description: 'Bump map alpha channel Mask 5' },
    },
  },
  20: {
    name: 'Camo Color 4',
    description: 'Camo color 4 (RGB used only on Camo Types 0 & 1). Alpha is normal map alpha Mask 5.',
    channels: {
      R: { type: 'slider', min: 0, max: 1, description: 'Camo color 4 red' },
      G: { type: 'slider', min: 0, max: 1, description: 'Camo color 4 green' },
      B: { type: 'slider', min: 0, max: 1, description: 'Camo color 4 blue' },
      A: { type: 'slider', min: -25, max: 25, description: 'Normal map alpha Mask 5' },
    },
  },
  21: {
    name: 'Mask 5 Inversion Control',
    description: 'Alpha is application inversion for Mask 5.',
    channels: {
      R: { type: 'slider', min: -25, max: 25, description: 'Unknown' },
      G: { type: 'slider', min: -25, max: 25, description: 'Unknown' },
      B: { type: 'slider', min: -25, max: 25, description: 'Unknown' },
      A: { type: 'slider', min: -25, max: 25, description: 'Application inversion for Mask 5' },
    },
  },
  22: {
    name: 'Camo Controls',
    description: 'Controls camo sharpness, strength, size, and pattern type [-1 to 5].',
    channels: {
      R: { type: 'slider', min: 0, max: 500, description: 'Camo sharpness' },
      G: { type: 'slider', min: -25, max: 25, description: 'Camo green channel strength' },
      B: { type: 'slider', min: -25, max: 25, description: 'Camo size' },
      A: {
        type: 'dropdown',
        options: {
          '-1': 'Disabled',
          '0': 'Type 0',
          '1': 'Type 1',
          '2': 'Type 2',
          '3': 'Type 3',
          '4': 'Type 4',
          '5': 'Type 5',
        },
        description: 'Camo type [-1 to 5]',
      },
    },
  },
  23: {
    name: 'Bump Map Scaling & Mask 1 Matte/Gloss',
    description: 'Blue gloss applies to other masks if overlap occurs. Green matte needs blue active.',
    channels: {
      R: { type: 'slider', min: -25, max: 25, description: 'Bump map scaling' },
      G: { type: 'slider', min: 0, max: 1, description: 'Bump map Mask 1 matte [0-1]' },
      B: { type: 'slider', min: -1, max: 1, description: 'Bump map Mask 1 gloss [-1 to 1]' },
      A: { type: 'slider', min: -25, max: 25, description: 'Unknown' },
    },
  },
};

export const MAPPINGS_5X16: MappingSchema = {
  1: {
    name: 'Primary Color',
    description: 'Color for column 2 & 3',
    channels: {
      R: { type: 'slider', min: 0, max: 1, description: 'Red component' },
      G: { type: 'slider', min: 0, max: 1, description: 'Green component' },
      B: { type: 'slider', min: 0, max: 1, description: 'Blue component' },
      A: { type: 'disabled', description: 'Does nothing' },
    },
  },
  2: {
    name: 'Color Overlay',
    description: 'Adds a colour overlay. Used with column 3 for stitching effects.',
    channels: {
      R: { type: 'slider', min: -25, max: 25, description: 'Inverts green effect. <1 stitching' },
      G: { type: 'slider', min: -25, max: 25, description: 'Radial transparency gradient' },
      B: { type: 'slider', min: -25, max: 25, description: 'Applies overlay directly' },
      A: { type: 'slider', min: -1, max: 1, description: 'Transparency [0-1]. Negative inverts' },
    },
  },
  3: {
    name: 'Color Overlay 2',
    description: 'Duplicate of column 2.',
    channels: {
      R: { type: 'slider', min: -25, max: 25, description: 'Inverts green effect' },
      G: { type: 'slider', min: -25, max: 25, description: 'Radial transparency gradient' },
      B: { type: 'slider', min: -25, max: 25, description: 'Applies overlay directly' },
      A: { type: 'slider', min: -1, max: 1, description: 'Transparency [0-1]' },
    },
  },
  4: {
    name: 'Bumpmap Gradient Recolor',
    description: 'Gradient colour and strength control.',
    channels: {
      R: { type: 'slider', min: 0, max: 1, description: 'Red component' },
      G: { type: 'slider', min: 0, max: 1, description: 'Green component' },
      B: { type: 'slider', min: 0, max: 1, description: 'Blue component' },
      A: { type: 'slider', min: -25, max: 25, description: 'Gradient strength' },
    },
  },
  ...Object.fromEntries(
    [5, 8, 11, 14].map((col, idx) => [
      col,
      {
        name: idx === 0 ? 'Icon Position' : `Icon Position (Layer ${idx + 1})`,
        description: 'Controls decal icon position and atlas boundaries',
        channels: {
          R: { type: 'slider' as const, min: -25, max: 25, description: 'Moves sheet left/right (0.5 = center)' },
          G: { type: 'slider' as const, min: -25, max: 25, description: 'Moves sheet up/down' },
          B: { type: 'slider' as const, min: -25, max: 25, description: 'Lateral atlas size' },
          A: { type: 'slider' as const, min: -25, max: 25, description: 'Vertical atlas size' },
        },
      },
    ])
  ),
  ...Object.fromEntries(
    [6, 9, 12, 15].map((col, idx) => [
      col,
      {
        name: idx === 0 ? 'Icon Focus & Bumpmap' : `Icon Focus & Bumpmap (Layer ${idx + 1})`,
        description: 'Affects icon focus, rotation, and magnification',
        channels: {
          R: { type: 'slider' as const, min: -25, max: 25, description: 'Moves decal focus laterally' },
          G: { type: 'slider' as const, min: -25, max: 25, description: 'Moves decal focus vertically' },
          B: { type: 'slider' as const, min: -25, max: 25, description: 'Rotates sheet' },
          A: { type: 'slider' as const, min: -25, max: 25, description: 'Magnifies decal sheet' },
        },
      },
    ])
  ),
  ...Object.fromEntries(
    [7, 10, 13, 16].map((col, idx) => [
      col,
      {
        name: idx === 0 ? 'Icon & Bumpmap Effects' : `Icon & Bumpmap Effects (Layer ${idx + 1})`,
        description: 'Controls icon strength, transparency, and gradient size',
        channels: {
          R: { type: 'slider' as const, min: 0, max: 1, description: 'Icon strength [0-1]' },
          G: { type: 'slider' as const, min: 0, max: 1, description: 'Icon transparency [0-1]' },
          B: { type: 'slider' as const, min: -10, max: 10, description: 'Gradient size / primary LUT gradient' },
          A: { type: 'slider' as const, min: -10, max: 10, description: 'Gradient transparency' },
        },
      },
    ])
  ),
};

export const MAPPINGS_1X3: MappingSchema = {
  1: {
    name: 'Pattern Color',
    description: 'Controls the base color of the pattern',
    channels: {
      R: { type: 'slider', min: 0, max: 1, description: 'Red component' },
      G: { type: 'slider', min: 0, max: 1, description: 'Green component' },
      B: { type: 'slider', min: 0, max: 1, description: 'Blue component' },
      A: { type: 'slider', min: -25, max: 25, description: 'Pattern alpha/unknown' },
    },
  },
  2: {
    name: 'Pattern Material Properties',
    description: 'Controls metallic properties and pattern opacity',
    channels: {
      R: { type: 'slider', min: 0, max: 1, description: 'Metallic property' },
      G: { type: 'slider', min: 0, max: 1, description: 'Metallic property' },
      B: { type: 'slider', min: 0, max: 1, description: 'Metallic property' },
      A: { type: 'slider', min: 0, max: 1, description: 'Pattern opacity' },
    },
  },
  3: {
    name: 'Pattern Effects',
    description: 'Additional pattern effects and properties',
    channels: {
      R: { type: 'slider', min: -25, max: 25, description: 'Effect R' },
      G: { type: 'slider', min: -25, max: 25, description: 'Effect G' },
      B: { type: 'slider', min: -25, max: 25, description: 'Effect B' },
      A: { type: 'slider', min: -25, max: 25, description: 'Effect A' },
    },
  },
};

export const DEBUG_SHINE_DATA: LUTEntry[] = [
  { r: 1.0, g: 0.0, b: 0.0, a: 0.0 },
  { r: 0.0, g: 1.0, b: 0.0, a: 0.0 },
  { r: 0.0, g: 0.0, b: 1.0, a: 0.0 },
  { r: 1.0, g: 1.0, b: 1.0, a: 0.0 },
  { r: 1.0, g: 0.0, b: 1.0, a: 0.0 },
  { r: 0.1, g: 0.5, b: 0.1, a: 0.0 },
  { r: 0.1, g: 1.0, b: 1.0, a: 0.0 },
  { r: 1.0, g: 1.0, b: 0.0, a: 0.0 },
];

export function isColorColumn(col1Based: number, mappingType: MappingType): boolean {
  if (mappingType === 'material') {
    return [1, 3, 6, 7, 13, 17, 18, 19, 20].includes(col1Based);
  }
  if (mappingType === 'cape') {
    return [1, 4].includes(col1Based);
  }
  return col1Based === 1;
}

export function getMappingsForType(mappingType: MappingType, cols: number): MappingSchema {
  if (mappingType === 'cape') return MAPPINGS_5X16;
  if (mappingType === 'pattern') return MAPPINGS_1X3;
  if (cols === 16) return MAPPINGS_5X16;
  if (cols === 3) return MAPPINGS_1X3;
  return MAPPINGS_8X23;
}
