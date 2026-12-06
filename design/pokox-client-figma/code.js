// PokoX client UI reference generator.
// Builds the full Windows + Android interface reference inside Figma:
// styles, component sheets and every screen from sign-in to gameplay.
//
// Tokens follow client/android/app/src/main/kotlin/com/poko/client/PokoShellChrome.kt
// and the "2008 visual layer, modern contract" rule in docs/plan/12-app-interface.md.

const W = 1440;
const H = 900;

const C = {
  bg: '#16181C', chrome: '#1E2024', chromeTop: '#2A2E36', chromeBot: '#1B1D22',
  panel: '#22252B', raised: '#2A2E36', sunken: '#191B1F',
  text: '#F0F2F5', muted: '#9BA3AF', faint: '#6F7783',
  border: '#3A3F48', borderStrong: '#4A505A', hairline: '#2A2E35',
  accent: '#4C8EF5', accentHover: '#6AA2F7', accentInk: '#08121F',
  success: '#3FBF7F', warn: '#E3A73F', danger: '#E5646B',
  white: '#FFFFFF', black: '#000000',
  sky: '#0F1216', overlay: '#080A0D'
};

const K = {
  bg: '#DDD9CB', chrome: '#ECE9D8', chromeTop: '#F7F5EC', chromeBot: '#D9D5C7',
  panel: '#F7F5EC', raised: '#FFFFFF', sunken: '#EFEDE3',
  text: '#121214', muted: '#5F5E56', faint: '#8A8880',
  border: '#C6C2B2', borderStrong: '#808078', hairline: '#D3CFC0',
  accent: '#316AC5', accentHover: '#3E7BD6', accentInk: '#FFFFFF',
  success: '#2E7D4F', warn: '#9A6A12', danger: '#B03A3A',
  white: '#FFFFFF', black: '#000000',
  sky: '#E7E4D7', overlay: '#121214', classic: true
};

const F = { display: 'Segoe UI', data: 'Consolas' };
let FONT = {};

const TY = {
  hero: { size: 40, weight: 'bold', line: 46 },
  h1: { size: 28, weight: 'bold', line: 36 },
  h2: { size: 20, weight: 'semibold', line: 27 },
  h3: { size: 16, weight: 'semibold', line: 22 },
  body: { size: 14, weight: 'regular', line: 21 },
  bodyStrong: { size: 14, weight: 'semibold', line: 21 },
  small: { size: 12, weight: 'regular', line: 17 },
  smallStrong: { size: 12, weight: 'semibold', line: 17 },
  micro: { size: 11, weight: 'regular', line: 15 },
  mini: { size: 10, weight: 'semibold', line: 13 }
};

const ART = {
  ember: { top: '#2A1610', bot: '#0E0A08', sun: '#F08A3C', a: '#6B3A22', b: '#3A2114', cc: '#1A0F09', glow: '#F08A3C' },
  tide: { top: '#0A1B2A', bot: '#060C12', sun: '#7FD3F0', a: '#1F4E6B', b: '#123246', cc: '#081A26', glow: '#7FD3F0' },
  moss: { top: '#12200F', bot: '#070C06', sun: '#D8E88A', a: '#3E5C34', b: '#263A20', cc: '#111D0E', glow: '#D8E88A' },
  amber: { top: '#1A1408', bot: '#0B0904', sun: '#F2C14E', a: '#5C4A1E', b: '#332A12', cc: '#191408', glow: '#F2C14E' },
  violet: { top: '#16101F', bot: '#080510', sun: '#B79CF0', a: '#3E3063', b: '#261D3E', cc: '#120E1E', glow: '#B79CF0' },
  ice: { top: '#0D1620', bot: '#060A0E', sun: '#BCE7FF', a: '#29505F', b: '#18333D', cc: '#0A181E', glow: '#BCE7FF' }
};

const ICON = {
  play: ['<path d="M7 4l13 8-13 8z" />'],
  library: ['<path d="M4 19.5A2.5 2.5 0 0 1 6.5 17H20" />', '<path d="M6.5 2H20v20H6.5A2.5 2.5 0 0 1 4 19.5v-15A2.5 2.5 0 0 1 6.5 2z" />'],
  store: ['<path d="M3 9l9-7 9 7v11a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2z" />', '<path d="M9 22V12h6v10" />'],
  cart: ['<circle cx="9" cy="21" r="1" />', '<circle cx="20" cy="21" r="1" />', '<path d="M1 1h4l2.68 13.39a2 2 0 0 0 2 1.61h9.72a2 2 0 0 0 2-1.61L23 6H6" />'],
  wallet: ['<path d="M21 12V7H5a2 2 0 0 1 0-4h14v4" />', '<path d="M3 5v14a2 2 0 0 0 2 2h16v-5" />', '<path d="M18 12a2 2 0 0 0 0 4h4v-4z" />'],
  sliders: ['<path d="M4 21v-7M4 10V3M12 21v-9M12 8V3M20 21v-5M20 12V3" />', '<path d="M1 14h6M9 8h6M17 16h6" />'],
  search: ['<circle cx="11" cy="11" r="8" />', '<path d="M21 21l-4.35-4.35" />'],
  user: ['<path d="M20 21v-2a4 4 0 0 0-4-4H8a4 4 0 0 0-4 4v2" />', '<circle cx="12" cy="7" r="4" />'],
  chevron: ['<path d="M9 18l6-6-6-6" />'],
  close: ['<path d="M18 6L6 18M6 6l12 12" />'],
  check: ['<path d="M20 6L9 17l-5-5" />'],
  alert: ['<path d="M10.29 3.86L1.82 18a2 2 0 0 0 1.71 3h16.94a2 2 0 0 0 1.71-3L13.71 3.86a2 2 0 0 0-3.42 0z" />', '<path d="M12 9v4M12 17h.01" />'],
  wifi: ['<path d="M5 12.55a11 11 0 0 1 14.08 0" />', '<path d="M1.42 9a16 16 0 0 1 21.16 0" />', '<path d="M8.53 16.11a6 6 0 0 1 6.95 0" />', '<path d="M12 20h.01" />'],
  download: ['<path d="M21 15v4a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2v-4" />', '<path d="M7 10l5 5 5-5M12 15V3" />'],
  star: ['<path d="M12 2l3.09 6.26L22 9.27l-5 4.87 1.18 6.88L12 17.77l-6.18 3.25L7 14.14 2 9.27l6.91-1.01z" />'],
  grid: ['<rect x="3" y="3" width="7" height="7" /><rect x="14" y="3" width="7" height="7" /><rect x="14" y="14" width="7" height="7" /><rect x="3" y="14" width="7" height="7" />'],
  list: ['<path d="M8 6h13M8 12h13M8 18h13M3 6h.01M3 12h.01M3 18h.01" />'],
  plus: ['<path d="M12 5v14M5 12h14" />'],
  refresh: ['<path d="M23 4v6h-6M1 20v-6h6" />', '<path d="M3.51 9a9 9 0 0 1 14.85-3.36L23 10M1 14l4.64 4.36A9 9 0 0 0 20.49 15" />'],
  back: ['<path d="M19 12H5M12 19l-7-7 7-7" />'],
  shield: ['<path d="M12 22s8-4 8-10V5l-8-3-8 3v7c0 6 8 10 8 10z" />'],
  gift: ['<path d="M20 12v10H4V12M2 7h20v5H2zM12 22V7" />', '<path d="M12 7H7.5a2.5 2.5 0 0 1 0-5C11 2 12 7 12 7zM12 7h4.5a2.5 2.5 0 0 0 0-5C13 2 12 7 12 7z" />'],
  message: ['<path d="M21 15a2 2 0 0 1-2 2H7l-4 4V5a2 2 0 0 1 2-2h14a2 2 0 0 1 2 2z" />'],
  trend: ['<path d="M23 6l-9.5 9.5-5-5L1 18" />', '<path d="M17 6h6v6" />'],
  lock: ['<rect x="3" y="11" width="18" height="11" rx="2" />', '<path d="M7 11V7a5 5 0 0 1 10 0v4" />'],
  exit: ['<path d="M9 21H5a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2h4" />', '<path d="M16 17l5-5-5-5M21 12H9" />']
};

// ---------- colour helpers ----------

function rgb(hex) {
  const h = hex.replace('#', '');
  return {
    r: parseInt(h.substring(0, 2), 16) / 255,
    g: parseInt(h.substring(2, 4), 16) / 255,
    b: parseInt(h.substring(4, 6), 16) / 255
  };
}

function solid(hex, opacity) {
  const p = { type: 'SOLID', color: rgb(hex) };
  if (opacity !== undefined && opacity < 1) p.opacity = opacity;
  return p;
}

function grad(hexA, hexB, vertical) {
  return {
    type: 'GRADIENT_LINEAR',
    gradientTransform: vertical ? [[1, 0, 0], [0, 1, 0]] : [[0, 1, 0], [1, 0, 0]],
    gradientStops: [
      { position: 0, color: Object.assign(rgb(hexA), { a: 1 }) },
      { position: 1, color: Object.assign(rgb(hexB), { a: 1 }) }
    ]
  };
}

// ---------- node helpers ----------

function frame(parent, name, x, y, w, h, opts) {
  const o = opts || {};
  const f = figma.createFrame();
  f.name = name;
  f.resize(w, h);
  f.x = x;
  f.y = y;
  f.fills = o.fill === undefined ? [] : (o.fill === null ? [] : [typeof o.fill === 'string' ? solid(o.fill) : o.fill]);
  f.clipsContent = !!o.clip;
  f.cornerRadius = o.radius || 0;
  if (o.stroke) {
    f.strokes = [solid(o.stroke)];
    f.strokeWeight = o.strokeWeight || 1;
    f.strokeAlign = 'INSIDE';
  }
  if (o.opacity !== undefined) f.opacity = o.opacity;
  if (o.shadow) {
    f.effects = [{
      type: 'DROP_SHADOW',
      color: Object.assign(rgb('#000000'), { a: o.shadow }),
      offset: { x: 0, y: o.shadowY || 6 },
      radius: o.shadowBlur || 18,
      spread: 0,
      visible: true,
      blendMode: 'NORMAL'
    }];
  }
  parent.appendChild(f);
  return f;
}

function rect(parent, name, x, y, w, h, fill, opts) {
  const o = opts || {};
  const r = figma.createRectangle();
  r.name = name;
  r.resize(w, h);
  r.x = x;
  r.y = y;
  r.fills = [typeof fill === 'string' ? solid(fill, o.opacity) : fill];
  r.cornerRadius = o.radius || 0;
  if (o.stroke) {
    r.strokes = [solid(o.stroke)];
    r.strokeWeight = o.strokeWeight || 1;
  }
  parent.appendChild(r);
  return r;
}

function ellipse(parent, name, x, y, w, h, fill, opacity) {
  const e = figma.createEllipse();
  e.name = name;
  e.resize(w, h);
  e.x = x;
  e.y = y;
  e.fills = [solid(fill, opacity)];
  parent.appendChild(e);
  return e;
}

function text(parent, name, value, x, y, opts) {
  const o = opts || {};
  const t = figma.createText();
  t.name = name;
  const style = o.style || TY.body;
  const weight = o.weight || style.weight || 'regular';
  const font = weight === 'mono' ? FONT.data : FONT.display;
  const family = font.family;
  const styles = font.styles;
  const styleKey = weight === 'mono' ? 'regular' : weight;
  t.fontName = { family: family, style: styles[styleKey] || styles.regular };
  t.fontSize = o.size || style.size;
  t.characters = value;
  t.fills = [solid(o.color || C.text, o.opacity)];
  t.letterSpacing = { value: o.tracking !== undefined ? o.tracking : 0 };
  t.lineHeight = { unit: 'PIXELS', value: o.lineHeight || style.line || (o.size || style.size) + 6 };
  if (o.align) t.textAlignHorizontal = o.align;
  if (o.width) {
    t.textAutoResize = 'HEIGHT';
    t.resize(o.width, o.height || 20);
  } else {
    t.textAutoResize = 'WIDTH_AND_HEIGHT';
  }
  t.x = x;
  t.y = y;
  parent.appendChild(t);
  return t;
}

function icon(parent, name, x, y, size, color, paths, opts) {
  const o = opts || {};
  const sw = o.stroke || 2;
  const svg = '<svg xmlns="http://www.w3.org/2000/svg" width="' + size + '" height="' + size +
    '" viewBox="0 0 24 24" fill="' + (o.fill ? color : 'none') +
    '" stroke="' + (o.fill ? 'none' : color) + '" stroke-width="' + sw +
    '" stroke-linecap="round" stroke-linejoin="round">' + paths.join('') + '</svg>';
  const node = figma.createNodeFromSvg(svg);
  node.name = name;
  node.x = x;
  node.y = y;
  parent.appendChild(node);
  return node;
}

function line(parent, x, y, w, color, opacity) {
  return rect(parent, 'divider', x, y, w, 1, color, { opacity: opacity });
}

function keyart(parent, name, x, y, w, h, toneName, opts) {
  const o = opts || {};
  const t = ART[toneName] || ART.ember;
  const id = 'g' + Math.round(x) + '_' + Math.round(y) + '_' + Math.round(w) + '_' + Math.round(h);
  const sunX = o.sunX !== undefined ? o.sunX : w * 0.68;
  const sunY = o.sunY !== undefined ? o.sunY : h * 0.34;
  const sunR = o.sunR !== undefined ? o.sunR : Math.max(6, Math.min(w, h) * 0.14);
  const svg = '<svg xmlns="http://www.w3.org/2000/svg" width="' + w + '" height="' + h + '" viewBox="0 0 ' + w + ' ' + h + '">' +
    '<defs><linearGradient id="' + id + '" x1="0" y1="0" x2="0" y2="1">' +
    '<stop offset="0" stop-color="' + t.top + '"/><stop offset="1" stop-color="' + t.bot + '"/></linearGradient>' +
    '<radialGradient id="' + id + 'r" cx="0.5" cy="0.5" r="0.5">' +
    '<stop offset="0" stop-color="' + t.glow + '" stop-opacity="0.55"/>' +
    '<stop offset="1" stop-color="' + t.glow + '" stop-opacity="0"/></radialGradient></defs>' +
    '<rect width="' + w + '" height="' + h + '" fill="url(#' + id + ')"/>' +
    '<circle cx="' + sunX + '" cy="' + sunY + '" r="' + (sunR * 2.6) + '" fill="url(#' + id + 'r)"/>' +
    '<circle cx="' + sunX + '" cy="' + sunY + '" r="' + sunR + '" fill="' + t.sun + '" opacity="0.9"/>' +
    '<path d="M0 ' + (h * 0.86) + ' L' + (w * 0.18) + ' ' + (h * 0.52) + ' L' + (w * 0.34) + ' ' + (h * 0.7) +
    ' L' + (w * 0.52) + ' ' + (h * 0.44) + ' L' + (w * 0.72) + ' ' + (h * 0.74) + ' L' + (w * 0.88) + ' ' + (h * 0.56) +
    ' L' + w + ' ' + (h * 0.8) + ' L' + w + ' ' + h + ' L0 ' + h + ' Z" fill="' + t.a + '" opacity="0.85"/>' +
    '<path d="M0 ' + (h * 0.93) + ' L' + (w * 0.24) + ' ' + (h * 0.72) + ' L' + (w * 0.46) + ' ' + (h * 0.88) +
    ' L' + (w * 0.7) + ' ' + (h * 0.66) + ' L' + w + ' ' + (h * 0.9) + ' L' + w + ' ' + h + ' L0 ' + h + ' Z" fill="' + t.b + '"/>' +
    '<path d="M0 ' + (h * 0.985) + ' L' + (w * 0.3) + ' ' + (h * 0.9) + ' L' + (w * 0.62) + ' ' + (h * 0.96) +
    ' L' + w + ' ' + (h * 0.9) + ' L' + w + ' ' + h + ' L0 ' + h + ' Z" fill="' + t.cc + '"/>' +
    '<g opacity="0.3" stroke="' + t.sun + '" stroke-width="1">' +
    '<path d="M0 ' + (h * 0.2) + 'H' + w + 'M0 ' + (h * 0.4) + 'H' + w + 'M0 ' + (h * 0.6) + 'H' + w + '"/></g>' +
    '</svg>';
  const node = figma.createNodeFromSvg(svg);
  node.name = name;
  node.x = x;
  node.y = y;
  parent.appendChild(node);
  return node;
}

// ---------- fonts + styles ----------

async function loadFonts() {
  const displayStyles = { regular: 'Regular', semibold: 'Semibold', bold: 'Bold', light: 'Light' };
  const dataStyles = { regular: 'Regular', bold: 'Bold' };
  const out = { display: { family: F.display, styles: {} }, data: { family: F.data, styles: {} } };
  for (const key in displayStyles) {
    try {
      await figma.loadFontAsync({ family: F.display, style: displayStyles[key] });
      out.display.styles[key] = displayStyles[key];
    } catch (e) {
      out.display.styles[key] = null;
    }
  }
  if (!out.display.styles.regular) {
    out.display = { family: 'Inter', styles: {} };
    await figma.loadFontAsync({ family: 'Inter', style: 'Regular' });
    out.display.styles.regular = 'Regular';
    out.display.styles.light = 'Regular';
    try { await figma.loadFontAsync({ family: 'Inter', style: 'Semi Bold' }); out.display.styles.semibold = 'Semi Bold'; } catch (e) { out.display.styles.semibold = 'Regular'; }
    try { await figma.loadFontAsync({ family: 'Inter', style: 'Bold' }); out.display.styles.bold = 'Bold'; } catch (e) { out.display.styles.bold = 'Regular'; }
  }
  for (const key in dataStyles) {
    try {
      await figma.loadFontAsync({ family: F.data, style: dataStyles[key] });
      out.data.styles[key] = dataStyles[key];
    } catch (e) {
      out.data.styles[key] = out.display.styles.regular;
    }
  }
  if (!out.data.styles.regular || out.data.styles.regular === null) out.data = out.display;
  if (!out.display.styles.semibold) out.display.styles.semibold = out.display.styles.bold || out.display.styles.regular;
  if (!out.display.styles.bold) out.display.styles.bold = out.display.styles.semibold;
  return out;
}

function createPaintStyles() {
  const defs = [
    { name: 'colour/bg', hex: C.bg }, { name: 'colour/chrome', hex: C.chrome },
    { name: 'colour/panel', hex: C.panel }, { name: 'colour/raised', hex: C.raised },
    { name: 'colour/sunken', hex: C.sunken }, { name: 'colour/text', hex: C.text },
    { name: 'colour/muted', hex: C.muted }, { name: 'colour/faint', hex: C.faint },
    { name: 'colour/border', hex: C.border }, { name: 'colour/accent', hex: C.accent },
    { name: 'colour/accent-ink', hex: C.accentInk }, { name: 'colour/success', hex: C.success },
    { name: 'colour/warn', hex: C.warn }, { name: 'colour/danger', hex: C.danger },
    { name: 'skin-classic/bg', hex: K.bg }, { name: 'skin-classic/chrome', hex: K.chrome },
    { name: 'skin-classic/panel', hex: K.panel }, { name: 'skin-classic/text', hex: K.text },
    { name: 'skin-classic/accent', hex: K.accent }, { name: 'skin-classic/border', hex: K.borderStrong }
  ];
  defs.forEach(function (d) {
    const s = figma.createPaintStyle();
    s.name = d.name;
    s.paints = [solid(d.hex)];
  });
}

function createTextStyles() {
  [
    { name: 'type/hero', size: 40, weight: 'bold' },
    { name: 'type/h1', size: 28, weight: 'bold' },
    { name: 'type/h2', size: 20, weight: 'semibold' },
    { name: 'type/h3', size: 16, weight: 'semibold' },
    { name: 'type/body', size: 14, weight: 'regular' },
    { name: 'type/body-strong', size: 14, weight: 'semibold' },
    { name: 'type/small', size: 12, weight: 'regular' },
    { name: 'type/micro', size: 11, weight: 'regular' },
    { name: 'type/mini', size: 10, weight: 'semibold' }
  ].forEach(function (d) {
    const s = figma.createTextStyle();
    s.name = d.name;
    s.fontName = { family: FONT.display.family, style: FONT.display.styles[d.weight] || FONT.display.styles.regular };
    s.fontSize = d.size;
    s.lineHeight = { unit: 'PIXELS', value: d.size + 6 };
  });
}


// ---------- atoms ----------

function hgrad(parent, name, x, y, w, h, hexA, hexB, vertical) {
  const r = figma.createRectangle();
  r.name = name;
  r.resize(w, h);
  r.x = x;
  r.y = y;
  r.fills = [grad(hexA, hexB, vertical)];
  parent.appendChild(r);
  return r;
}

function btn(parent, x, y, label, o) {
  const opts = o || {};
  const t = opts.theme || C;
  const h = opts.h || 32;
  const w = opts.w || Math.max(76, Math.round(label.length * 7.2) + 30);
  const state = opts.state || 'default';
  const variant = opts.variant || 'primary';
  const disabled = state === 'disabled';
  let fill = t.accent;
  let ink = t.accentInk;
  let stroke = null;
  if (variant === 'primary') {
    if (disabled) { fill = t.raised; ink = t.faint; }
    else if (state === 'hover') fill = t.accentHover;
    else if (state === 'active') fill = mix(t.accent, '#000000', 0.2);
  } else if (variant === 'secondary') {
    fill = state === 'hover' || state === 'active' ? t.raised : t.panel;
    ink = disabled ? t.faint : t.text;
    stroke = state === 'hover' ? t.borderStrong : t.border;
  } else if (variant === 'ghost') {
    fill = state === 'hover' || state === 'active' ? t.raised : null;
    ink = disabled ? t.faint : t.accent;
    stroke = state === 'hover' ? t.border : null;
  } else if (variant === 'danger') {
    fill = state === 'hover' ? '#EE7A80' : t.danger;
    ink = t.classic ? t.white : '#24080A';
  }
  if (state === 'focus') {
    const ring = frame(parent, 'focus-ring', x - 3, y - 3, w + 6, h + 6, {
      radius: 9, stroke: t.accent, strokeWeight: 2
    });
    ring.fills = [];
    parent.appendChild(ring);
    ring.x = x - 3;
    ring.y = y - 3;
  }
  const f = frame(parent, 'button/' + variant + '/' + state, x, y, w, h, {
    fill: fill, radius: 6, stroke: stroke, strokeWeight: 1, clip: true
  });
  if ((variant === 'primary' || variant === 'danger') && !disabled) {
    const gloss = figma.createRectangle();
    gloss.name = 'gloss';
    gloss.resize(w - 2, Math.round(h * 0.46));
    gloss.x = 1;
    gloss.y = 1;
    gloss.fills = [grad('#FFFFFF', '#FFFFFF00', true)];
    gloss.opacity = variant === 'primary' ? 0.16 : 0.12;
    gloss.cornerRadius = 5;
    f.appendChild(gloss);
  }
  if (opts.icon) {
    icon(f, 'icon', 11, Math.round((h - 16) / 2), 16, ink, opts.icon, { stroke: 2 });
    text(f, 'label', label, 33, Math.round((h - 17) / 2) - 1, { size: 12, weight: 'semibold', color: ink, width: w - 40 });
  } else {
    text(f, 'label', label, 0, Math.round((h - 17) / 2) - 1, { size: 12, weight: 'semibold', color: ink, width: w, align: 'CENTER' });
  }
  return f;
}

function iconBtn(parent, x, y, size, paths, o) {
  const opts = o || {};
  const t = opts.theme || C;
  const f = frame(parent, 'icon-button', x, y, size, size, {
    fill: opts.state === 'hover' ? t.raised : t.panel, radius: 6,
    stroke: opts.state === 'hover' ? t.border : t.hairline
  });
  icon(f, 'glyph', Math.round((size - 16) / 2), Math.round((size - 16) / 2), 16, opts.color || t.muted, paths, { stroke: 2 });
  return f;
}

function input(parent, x, y, w, label, value, o) {
  const opts = o || {};
  const t = opts.theme || C;
  const state = opts.state || 'default';
  const h = opts.h || 36;
  let stroke = t.border;
  if (state === 'focus') stroke = t.accent;
  if (state === 'error') stroke = t.danger;
  if (label) text(parent, 'field-label', label, x, y - 21, { size: 12, weight: 'semibold', color: t.muted });
  const box = frame(parent, 'input/' + state, x, y, w, h, {
    fill: t.sunken, radius: 6, stroke: stroke, strokeWeight: state === 'focus' ? 2 : 1
  });
  text(box, 'value', value || opts.placeholder || '', 12, Math.round((h - 18) / 2) - 1, {
    size: 13, color: value ? t.text : t.faint, width: w - (opts.trailing ? 54 : 26)
  });
  if (opts.trailing) text(box, 'trailing', opts.trailing, w - 52, Math.round((h - 16) / 2) - 1, { size: 11, color: t.muted, width: 44, align: 'RIGHT' });
  if (state === 'error' && opts.error) text(parent, 'field-error', opts.error, x, y + h + 6, { size: 11, color: t.danger });
  return box;
}

function chip(parent, x, y, label, o) {
  const opts = o || {};
  const t = opts.theme || C;
  const tone = opts.tone || 'neutral';
  const map = {
    neutral: { fg: t.muted, bg: t.raised },
    accent: { fg: t.accent, bg: mix(t.accent, t.panel, 0.82) },
    success: { fg: t.success, bg: mix(t.success, t.panel, 0.85) },
    warn: { fg: t.warn, bg: mix(t.warn, t.panel, 0.85) },
    danger: { fg: t.danger, bg: mix(t.danger, t.panel, 0.85) }
  }[tone];
  const w = opts.w || (label.length * 6.4 + 18);
  const f = frame(parent, 'chip/' + tone, x, y, w, 20, { fill: map.bg, radius: 999 });
  text(f, 'text', label, 0, 2, { size: 10, weight: 'semibold', color: map.fg, width: w, align: 'CENTER' });
  return f;
}

function progress(parent, x, y, w, pct, o) {
  const opts = o || {};
  const t = opts.theme || C;
  const track = frame(parent, 'progress', x, y, w, 6, { fill: t.sunken, radius: 999 });
  frame(track, 'fill', 0, 0, Math.max(3, Math.round(w * pct)), 6, { fill: opts.color || t.accent, radius: 999 });
  return track;
}

function toggle(parent, x, y, on, o) {
  const t = (o || {}).theme || C;
  const track = frame(parent, 'toggle/' + (on ? 'on' : 'off'), x, y, 40, 22, {
    fill: on ? t.accent : t.raised, radius: 999, stroke: on ? null : t.border
  });
  ellipse(track, 'knob', on ? 20 : 2, 2, 18, 18, t.white, 0.96);
  return track;
}

function checkbox(parent, x, y, on, o) {
  const t = (o || {}).theme || C;
  const box = frame(parent, 'checkbox/' + (on ? 'on' : 'off'), x, y, 18, 18, {
    fill: on ? t.accent : t.sunken, radius: 4, stroke: on ? t.accent : t.border
  });
  if (on) icon(box, 'check', 1, 1, 16, t.accentInk, ICON.check, { stroke: 3 });
  return box;
}

function stars(parent, x, y, filled, o) {
  const t = (o || {}).theme || C;
  for (let i = 0; i < 5; i++) {
    icon(parent, 'star', x + i * 14, y, 11, i < filled ? t.warn : t.border, ICON.star, { fill: true });
  }
}

function panel(parent, name, x, y, w, h, o) {
  const opts = o || {};
  const t = opts.theme || C;
  return frame(parent, name, x, y, w, h, {
    fill: opts.fill || t.panel, radius: opts.radius === undefined ? 10 : opts.radius,
    stroke: opts.stroke === undefined ? t.hairline : opts.stroke, strokeWeight: 1,
    clip: !!opts.clip, shadow: opts.shadow
  });
}

function avatar(parent, name, x, y, size, initials, o) {
  const opts = o || {};
  const t = opts.theme || C;
  const f = frame(parent, name, x, y, size, size, { fill: t.raised, radius: 999, clip: true });
  ellipse(f, 'tone', -size * 0.2, -size * 0.4, size * 1.4, size * 1.4, opts.tone || t.accent, 0.24);
  text(f, 'initials', initials, 0, Math.round(size * 0.26), {
    size: Math.round(size * 0.36), weight: 'semibold', color: t.text, width: size, align: 'CENTER'
  });
  return f;
}

// ---------- shell chrome ----------

function titleBar(parent, t, titleText) {
  const bar = frame(parent, 'titlebar', 0, 0, W, 36, { fill: t.chrome, clip: true });
  hgrad(bar, 'bevel', 0, 0, W, 36, t.chromeTop, t.chromeBot, true);
  line(bar, 0, 35, W, t.black, t.classic ? 0.2 : 0.5);
  rect(bar, 'logo', 10, 9, 18, 18, t.accent, { radius: 5 });
  text(bar, 'logo-mark', 'P', 10, 10, { size: 12, weight: 'bold', color: t.accentInk, width: 18, align: 'CENTER' });
  text(bar, 'app', 'PokoX', 36, 9, { size: 12, weight: 'bold', color: t.text });
  rect(bar, 'sep', 82, 13, 1, 12, t.borderStrong, { opacity: 0.6 });
  text(bar, 'title', titleText, 92, 10, { size: 12, color: t.muted });
  const zones = [
    { label: 'min', x: W - 138, glyph: ['<path d="M5 12h14" />'], hover: false },
    { label: 'max', x: W - 92, glyph: ['<rect x="5" y="5" width="14" height="14" rx="1" />'], hover: false },
    { label: 'close', x: W - 46, glyph: ['<path d="M6 6l12 12M18 6L6 18" />'], hover: true }
  ];
  zones.forEach(function (z) {
    const zone = frame(bar, 'window-' + z.label, z.x, 0, 46, 36, {
      fill: z.hover ? (t.classic ? '#C75050' : '#3A2226') : null, radius: 0
    });
    icon(zone, 'glyph', 15, 10, 16,
      z.hover ? (t.classic ? t.white : '#F0A0A4') : t.muted, z.glyph, { stroke: 2 });
  });
  return bar;
}

function menuBar(parent, t, y, active) {
  const bar = frame(parent, 'menubar', 0, y, W, 28, { fill: t.chrome });
  line(bar, 0, 27, W, t.black, t.classic ? 0.12 : 0.3);
  const items = ['File', 'Edit', 'View', 'Play', 'Community', 'Wallet', 'Help'];
  let x = 12;
  items.forEach(function (it) {
    const on = it === active;
    const w = it.length * 7 + 16;
    if (on) rect(bar, 'hover', x - 2, 3, w, 22, t.accent, { opacity: 0.16, radius: 4 });
    text(bar, 'item', it, x + 4, 6, {
      size: 12, color: on ? t.text : t.muted, weight: on ? 'semibold' : 'regular'
    });
    x += w + 4;
  });
  text(bar, 'sync', 'Synced 2s ago', W - 108, 7, { size: 11, color: t.faint });
  return bar;
}

function toolBar(parent, t, y, o) {
  const opts = o || {};
  const bar = frame(parent, 'toolbar', 0, y, W, 44, { fill: t.panel });
  line(bar, 0, 43, W, t.hairline, 1);
  iconBtn(bar, 12, 8, 28, ICON.back, { theme: t });
  iconBtn(bar, 44, 8, 28, ['<path d="M5 12h14M12 5l7 7-7 7" />'], { theme: t, color: t.faint });
  iconBtn(bar, 76, 8, 28, ICON.refresh, { theme: t });
  iconBtn(bar, 108, 8, 28, ICON.library, { theme: t });
  rect(bar, 'div', 144, 10, 1, 24, t.border, { opacity: 0.6 });
  const search = frame(bar, 'search', 158, 8, 300, 28, {
    fill: t.sunken, radius: 6, stroke: t.border, strokeWeight: 1
  });
  icon(search, 'search-icon', 9, 7, 14, t.faint, ICON.search, { stroke: 2 });
  text(search, 'placeholder', opts.search || 'Search games, items and people', 29, 5, { size: 12, color: t.faint });
  text(search, 'kbd', 'Ctrl K', 250, 6, { size: 10, weight: 'semibold', color: t.faint });

  text(bar, 'wallet-label', 'BALANCE', W - 430, 15, { size: 10, weight: 'semibold', color: t.faint, tracking: 0.6 });
  text(bar, 'wallet-value', '$248.10', W - 386, 11, { size: 15, weight: 'semibold', color: t.text, tracking: -0.2 });
  text(bar, 'wallet-cr', '1,240 CRED', W - 314, 14, { size: 11, weight: 'mono', color: t.muted });

  const conn = frame(bar, 'connection', W - 216, 10, 96, 24, { fill: t.sunken, radius: 999, stroke: t.hairline });
  ellipse(conn, 'dot', 10, 9, 6, 6, t.success, 1);
  text(conn, 'label', 'Online', 22, 4, { size: 11, weight: 'semibold', color: t.text });
  text(conn, 'ms', '42 ms', 54, 4, { size: 10, weight: 'mono', color: t.faint });

  const cart = iconBtn(bar, W - 110, 8, 28, ICON.cart, { theme: t });
  rect(cart, 'badge', 18, -4, 16, 16, t.danger, { radius: 999 });
  text(cart, 'badge-text', '2', 18, -3, { size: 9, weight: 'bold', color: t.white, width: 16, align: 'CENTER' });

  avatar(bar, 'me', W - 72, 10, 24, 'RC', { theme: t, tone: t.accent });
  text(bar, 'me-name', 'RaftTheCrab', W - 152, 13, { size: 11, color: t.muted, width: 74, align: 'RIGHT' });
  return bar;
}

function ticker(parent, t, y) {
  const strip = frame(parent, 'exchange-ticker', 0, y, W, 30, { fill: t.sunken });
  line(strip, 0, 29, W, t.hairline, 1);
  rect(strip, 'label-bg', 0, 0, 104, 30, t.accent);
  icon(strip, 'trend', 10, 7, 14, t.accentInk, ICON.trend, { stroke: 2 });
  text(strip, 'label', 'EXCHANGE', 30, 8, { size: 10, weight: 'bold', color: t.accentInk, tracking: 0.8 });
  const pairs = [
    { sym: 'POKO', price: '1.284', delta: '2.41%', up: true },
    { sym: 'CRED', price: '0.412', delta: '0.83%', up: false },
    { sym: 'EMBR', price: '6.910', delta: '5.12%', up: true },
    { sym: 'TIDE', price: '2.044', delta: '0.36%', up: true },
    { sym: 'MOSS', price: '0.905', delta: '1.27%', up: false }
  ];
  let x = 124;
  pairs.forEach(function (p) {
    text(strip, 'sym', p.sym, x, 8, { size: 11, weight: 'semibold', color: t.muted });
    text(strip, 'price', p.price, x + 44, 8, { size: 11, weight: 'mono', color: t.text });
    text(strip, 'delta', (p.up ? '\u25B2 ' : '\u25BC ') + p.delta, x + 92, 8, {
      size: 11, weight: 'mono', color: p.up ? t.success : t.danger
    });
    x += 176;
    rect(strip, 'sep', x - 20, 8, 1, 14, t.border, { opacity: 0.5 });
  });
  text(strip, 'vol', '24h volume $1.24M', W - 152, 8, { size: 11, color: t.faint });
  return strip;
}

function statusBar(parent, t, y, o) {
  const opts = o || {};
  const bar = frame(parent, 'statusbar', 0, y, W, 26, { fill: t.chrome });
  line(bar, 0, 0, W, t.black, t.classic ? 0.12 : 0.4);
  icon(bar, 'wifi', 12, 7, 12, t.success, ICON.wifi, { stroke: 2 });
  text(bar, 'conn', opts.connection || 'Connected to poko-relay-03', 30, 5, { size: 11, color: t.muted });
  text(bar, 'latency', '42 ms', 214, 5, { size: 11, weight: 'mono', color: t.success });
  text(bar, 'downloads', opts.downloads || '1 download in progress', 470, 5, { size: 11, color: t.muted });
  text(bar, 'storage', 'Library 12.4 GB of 64 GB', W - 288, 5, { size: 11, color: t.faint });
  text(bar, 'version', 'v0.9.4 \u00B7 build 1180', W - 132, 5, { size: 11, weight: 'mono', color: t.faint });
  return bar;
}

function sideNav(parent, t, y, h, active) {
  const nav = frame(parent, 'sidenav', 0, y, 220, h, { fill: t.chrome });
  rect(nav, 'right-border', 219, 0, 1, h, t.hairline);
  const items = [
    { label: 'Library', icon: ICON.library },
    { label: 'Store', icon: ICON.store },
    { label: 'Marketplace', icon: ICON.gift },
    { label: 'Exchange', icon: ICON.trend },
    { label: 'Wallet', icon: ICON.wallet },
    { label: 'Community', icon: ICON.message },
    { label: 'Settings', icon: ICON.sliders }
  ];
  let iy = 14;
  items.forEach(function (it) {
    const on = it.label === active;
    const row = frame(nav, 'nav/' + it.label, 8, iy, 204, 38, {
      fill: on ? t.raised : null, radius: 7
    });
    if (on) rect(row, 'active-bar', 0, 8, 3, 22, t.accent, { radius: 999 });
    icon(row, 'glyph', 14, 11, 16, on ? t.accent : t.muted, it.icon, { stroke: 2 });
    text(row, 'label', it.label, 42, 9, {
      size: 13, weight: on ? 'semibold' : 'regular', color: on ? t.text : t.muted
    });
    iy += 42;
  });
  const card = frame(nav, 'download-card', 10, h - 132, 200, 72, {
    fill: t.panel, radius: 8, stroke: t.hairline, clip: true
  });
  keyart(card, 'art', 0, 0, 200, 72, 'ember', { sunX: 150, sunY: 26, sunR: 10 });
  rect(card, 'scrim', 0, 0, 200, 72, t.black, { opacity: 0.4 });
  text(card, 'name', 'Ember Grove', 10, 9, { size: 12, weight: 'semibold', color: t.white });
  text(card, 'status', 'Downloading \u00B7 4.2 of 6.2 GB', 10, 27, { size: 10, color: '#D7DCE4' });
  progress(card, 10, 48, 180, 0.68, { color: t.accent });
  text(card, 'pct', '68%', 158, 56, { size: 10, weight: 'mono', color: '#D7DCE4' });
  const storage = frame(nav, 'storage', 10, h - 48, 200, 36, {});
  text(storage, 'label', 'STORAGE', 0, 0, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.7 });
  text(storage, 'value', '12.4 GB of 64 GB', 86, 0, { size: 10, weight: 'mono', color: t.muted });
  progress(storage, 0, 18, 200, 0.19, { color: t.muted });
  return nav;
}

// ---------- page scaffolding ----------

const LAYOUT = { x: 0, y: 0, rowH: 0 };

function newPage(name, bg) {
  const p = figma.createPage();
  p.name = name;
  p.backgrounds = [solid(bg || '#0B0D10')];
  figma.currentPage = p;
  LAYOUT.x = 0;
  LAYOUT.y = 0;
  LAYOUT.rowH = 0;
  return p;
}

function place(f, label) {
  const GAP = 90;
  const MAXW = 5200;
  if (LAYOUT.x + f.width > MAXW && LAYOUT.x > 0) {
    LAYOUT.x = 0;
    LAYOUT.y += LAYOUT.rowH + 96;
    LAYOUT.rowH = 0;
  }
  f.x = LAYOUT.x;
  f.y = LAYOUT.y + 30;
  text(figma.currentPage, 'frame-label', label, LAYOUT.x, LAYOUT.y, {
    size: 14, weight: 'semibold', color: '#7D8694', lineHeight: 18
  });
  LAYOUT.x += f.width + GAP;
  LAYOUT.rowH = Math.max(LAYOUT.rowH, f.height + 30);
  return f;
}

function screenBase(name, w, h, t) {
  return frame(figma.currentPage, name, 0, 0, w, h, { fill: t.bg, clip: true });
}

function desktopScreen(name, t, titleText, navActive, opts) {
  const o = opts || {};
  const f = screenBase(name, W, H, t);
  titleBar(f, t, titleText);
  menuBar(f, t, 36, o.menu || 'View');
  toolBar(f, t, 64, { search: o.search });
  ticker(f, t, 108);
  sideNav(f, t, 138, 736, navActive);
  statusBar(f, t, 874, o.status);
  const content = frame(f, 'content', 248, 166, 1164, 684, {});
  return { frame: f, content: content };
}

function sectionTitle(parent, t, x, y, kicker, title, desc) {
  text(parent, 'kicker', kicker, x, y, { size: 11, weight: 'semibold', color: t.accent, tracking: 1.2 });
  text(parent, 'section-title', title, x, y + 20, { style: TY.h1, color: t.text, tracking: -0.4 });
  if (desc) text(parent, 'section-desc', desc, x, y + 62, { size: 13, color: t.muted, width: 760 });
}

function swatch(parent, t, x, y, w, name, hex, role, dark) {
  const card = frame(parent, 'swatch/' + name, x, y, w, 104, {
    fill: dark ? '#1B1E24' : '#FFFFFF', radius: 8, stroke: dark ? '#2E333B' : '#D8D4C6', strokeWeight: 1
  });
  rect(card, 'chip', 10, 10, w - 20, 44, hex, { radius: 5, stroke: dark ? '#00000040' : '#00000020' });
  text(card, 'name', name, 10, 62, { size: 12, weight: 'semibold', color: dark ? '#F0F2F5' : '#1A1B1F' });
  text(card, 'hex', hex.toUpperCase(), 10, 80, { size: 10, weight: 'mono', color: dark ? '#9BA3AF' : '#5F5E56' });
  text(card, 'role', role, 0, 80, { size: 10, color: dark ? '#6F7783' : '#8A8880', width: w - 12, align: 'RIGHT' });
  return card;
}

function buildFoundations() {
  newPage('00 Foundations', '#0B0D10');
  const t = C;
  const f = screenBase('Foundations', W, 2260, t);

  rect(f, 'top-rule', 0, 0, W, 4, t.accent);
  text(f, 'eyebrow', 'POKOX \u00B7 CLIENT UI REFERENCE', 64, 62, {
    size: 12, weight: 'semibold', color: t.accent, tracking: 1.6
  });
  text(f, 'title', 'Foundations', 64, 86, { size: 56, weight: 'bold', color: t.text, tracking: -1.4, lineHeight: 62 });
  text(f, 'lead',
    'One token set drives Windows and Android. The 2008 chrome is the skin; the modern contract underneath is 44 dp targets, focus rings, WCAG contrast and reduced motion.',
    64, 166, { size: 15, color: t.muted, width: 820, lineHeight: 24 });
  chip(f, 920, 62, 'v0.9.4', { theme: t, tone: 'accent', w: 68 });
  chip(f, 996, 62, 'Dark + Classic skin', { theme: t, tone: 'neutral', w: 148 });

  // colour
  sectionTitle(f, t, 64, 246, '01 \u00B7 COLOUR', 'Surfaces, text and signal',
    'Dark is the default skin. Every surface is a flat step, never a gradient, so the bevel highlights read as chrome rather than decoration.');
  const darks = [
    ['bg', 'window base'], ['chrome', 'title+mene bar'], ['panel', 'cards, toolbars'],
    ['raised', 'hover, chips'], ['sunken', 'inputs, tracks'], ['border', 'hairlines'],
    ['text', 'primary text'], ['muted', 'secondary text'], ['faint', 'tertiary text'],
    ['accent', 'primary action'], ['success', 'connected, gaines'], ['danger', 'errors, destructive']
  ];
  darks.forEach(function (d, i) {
    const col = i % 6;
    const row = Math.floor(i / 6);
    swatch(f, t, 64 + col * 220, 356 + row * 118, 204, d[0], C[d[0]], d[1], true);
  });
  text(f, 'classic-label', 'CLASSIC SKIN \u2014 the 2008 layer, toggled in Settings \u203A Appearance', 64, 610, {
    size: 11, weight: 'semibold', color: t.faint, tracking: 1
  });
  const classics = [
    ['bg', 'window base'], ['chrome', 'title bar'], ['panel', 'cards'], ['raised', 'hover'],
    ['text', 'primary text'], ['muted', 'secondary text'], ['accent', 'primary action'], ['border', 'panel edges']
  ];
  classics.forEach(function (d, i) {
    swatch(f, t, 64 + i * 220, 636, 204, d[0], K[d[0]], d[1], false);
  });

  // type
  sectionTitle(f, t, 64, 786, '02 \u00B7 TYPE', 'Segoe UI, one family, seven steps',
    'Consolas carries wallet balances, prices and latency so digits stay aligned. Headings tighten as they grow; body sits at 1.5 line height.');
  const scale = [
    ['hero', '40 / 46', 'Bold \u2014 landing and empty states'],
    ['h1', '28 / 36', 'Page titles'],
    ['h2', '20 / 27', 'Section and dialog titles'],
    ['h3', '16 / 22', 'Card titles'],
    ['body', '14 / 21', 'Body copy and controls'],
    ['small', '12 / 17', 'Metadata and captions'],
    ['micro', '11 / 15', 'Status bar and labels'],
    ['mini', '10 / 13', 'Chips and table headers']
  ];
  scale.forEach(function (s, i) {
    const y = 856 + i * 62;
    text(f, 'size', s[0].toUpperCase(), 64, y + 8, { size: 10, weight: 'semibold', color: t.faint, tracking: 0.8, width: 90 });
    text(f, 'spec', s[1], 154, y + 8, { size: 10, weight: 'mono', color: t.faint, width: 80 });
    text(f, 'sample', 'Ember Grove \u2014 Chapter Three', 250, y, { style: TY[s[0]], color: t.text });
    text(f, 'use', s[2], 700, y + 6, { size: 12, color: t.muted, width: 420 });
    if (i < scale.length - 1) line(f, 64, y + 56, 1056, t.hairline, 1);
  });

  // numeric + spacing
  const numPanel = panel(f, 'numeric', 1160, 786, 216, 300, { theme: t });
  text(numPanel, 'label', 'TABULAR NUMERALS', 16, 14, { size: 10, weight: 'semibold', color: t.faint, tracking: 0.8 });
  text(numPanel, 'a', '1,240.50', 16, 42, { size: 22, weight: 'semibold', color: t.text });
  text(numPanel, 'b', '111,111.11', 16, 74, { size: 22, weight: 'semibold', color: t.text });
  text(numPanel, 'c', '123,456.78', 16, 106, { size: 22, weight: 'semibold', color: t.text });
  text(numPanel, 'note', 'Consolas, right-aligned in tables so digits never shift.', 16, 148, {
    size: 11, color: t.muted, width: 184, lineHeight: 16
  });
  text(numPanel, 'hint', 'Prices: 4 decimals \u00B7 balances: 2', 16, 214, { size: 10, weight: 'mono', color: t.faint, width: 184 });

  // spacing
  sectionTitle(f, t, 64, 1370, '03 \u00B7 SPACE, RADIUS, DEPTH', 'A 4 px ruler',
    '2, 4, 6, 8, 12, 16, 20, 24, 32, 40, 48. Radii are 6 for controls and 10 for panels. Only two shadows exist, both for floating dialogs.');
  const spaces = [2, 4, 6, 8, 12, 16, 20, 24, 32, 40, 48];
  spaces.forEach(function (s, i) {
    const x = 64 + i * 96;
    rect(f, 'space', x, 1452 + (48 - s), s, s, t.accent, { radius: 2 });
    text(f, 'n', String(s), x, 1512, { size: 11, weight: 'mono', color: t.muted });
  });
  const radii = panel(f, 'radii', 1160, 1370, 216, 168, { theme: t });
  text(radii, 'label', 'RADIUS', 16, 12, { size: 10, weight: 'semibold', color: t.faint, tracking: 0.8 });
  rect(radii, 'r6', 16, 36, 48, 48, t.raised, { radius: 6, stroke: t.border });
  text(radii, 'r6l', '6 controls', 76, 46, { size: 11, color: t.muted });
  rect(radii, 'r10', 16, 96, 48, 48, t.raised, { radius: 10, stroke: t.border });
  text(radii, 'r10l', '10 panels', 76, 106, { size: 11, color: t.muted });
  rect(radii, 'rpill', 140, 36, 60, 24, t.raised, { radius: 999, stroke: t.border });
  text(radii, 'pills', 'pill', 150, 40, { size: 11, color: t.muted });

  // components
  sectionTitle(f, t, 64, 1580, '04 \u00B7 COMPONENTS', 'Controls and their states',
    'Every control ships default, hover, active, focus and disabled. Focus is a 2 px accent ring offset 3 px, visible on both skins.');

  const btnPanel = panel(f, 'component/buttons', 64, 1690, 690, 300, { theme: t });
  text(btnPanel, 'title', 'Buttons', 20, 16, { style: TY.h3, color: t.text });
  text(btnPanel, 'sub', 'Primary, secondary, ghost and destructive \u00D7 five states', 20, 40, { size: 11, color: t.muted });
  const variants = ['primary', 'secondary', 'ghost', 'danger'];
  variants.forEach(function (v, r) {
    text(btnPanel, 'v', v, 20, 76 + r * 50 + 8, { size: 10, weight: 'semibold', color: t.faint, tracking: 0.4, width: 66 });
    let x = 90;
    ['default', 'hover', 'active', 'focus', 'disabled'].forEach(function (st) {
      const w = v === 'primary' ? 96 : 100;
      btn(btnPanel, x, 72 + r * 50, v === 'primary' ? 'Play now' : (v === 'danger' ? 'Delete' : 'Details'), {
        theme: t, variant: v, state: st, w: w, h: 34
      });
      x += w + 12;
    });
  });

  const inputPanel = panel(f, 'component/inputs', 774, 1690, 602, 300, { theme: t });
  text(inputPanel, 'title', 'Inputs, toggles and progress', 20, 16, { style: TY.h3, color: t.text });
  text(inputPanel, 'sub', 'Labels sit 21 px above the field; errors replace the helper line', 20, 40, { size: 11, color: t.muted });
  input(inputPanel, 20, 92, 240, 'EMAIL', 'raftthecrab@poko.gg', { theme: t });
  input(inputPanel, 20, 158, 240, 'USERNAME', '', { theme: t, state: 'focus', placeholder: 'raftthecrab' });
  input(inputPanel, 20, 224, 240, 'DISPLAY NAME', 'Raft', { theme: t, state: 'error', error: 'That name is taken.' });
  input(inputPanel, 288, 92, 180, 'PROMO CODE', '', { theme: t, placeholder: 'POKOX2026' });
  toggle(inputPanel, 288, 160, true, { theme: t });
  text(inputPanel, 'tl', 'Show owner name', 336, 162, { size: 12, color: t.text });
  toggle(inputPanel, 288, 196, false, { theme: t });
  text(inputPanel, 'tl2', 'Reduce motion', 336, 198, { size: 12, color: t.text });
  checkbox(inputPanel, 288, 232, true, { theme: t });
  text(inputPanel, 'cb', 'Remember this device', 314, 233, { size: 12, color: t.text });
  text(inputPanel, 'pl', 'DOWNLOAD 68%', 288, 262, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.6 });
  progress(inputPanel, 380, 266, 116, 0.68, { theme: t });
  text(inputPanel, 'cl', 'CHIPS', 500, 96, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.6, width: 80 });
  chip(inputPanel, 496, 116, 'Owned', { theme: t, tone: 'success', w: 62 });
  chip(inputPanel, 496, 146, 'Sale', { theme: t, tone: 'danger', w: 54 });
  chip(inputPanel, 496, 176, 'New', { theme: t, tone: 'accent', w: 52 });
  chip(inputPanel, 496, 206, '12+', { theme: t, tone: 'neutral', w: 46 });
  stars(inputPanel, 496, 244, 4, { theme: t });

  const skinPanel = panel(f, 'component/skin', 64, 2010, 1312, 214, {
    theme: t, fill: K.panel, stroke: K.borderStrong
  });
  text(skinPanel, 'title', 'Classic skin \u2014 same components, 2008 palette', 20, 16, { style: TY.h3, color: K.text });
  text(skinPanel, 'sub', 'Enabled from Settings \u203A Appearance. Layout, spacing and hit targets do not change.', 20, 40, {
    size: 11, color: K.muted
  });
  ['default', 'hover', 'focus', 'disabled'].forEach(function (st, i) {
    btn(skinPanel, 20 + i * 122, 74, 'Sign in', { theme: K, state: st, w: 106, h: 32 });
  });
  btn(skinPanel, 20, 126, 'Buy item', { theme: K, variant: 'secondary', state: 'default', w: 106, h: 32 });
  btn(skinPanel, 142, 126, 'Refund', { theme: K, variant: 'danger', state: 'default', w: 106, h: 32 });
  input(skinPanel, 520, 84, 220, 'ACCOUNT', 'RaftTheCrab', { theme: K });
  input(skinPanel, 520, 136, 220, 'SEARCH', '', { theme: K, state: 'focus', placeholder: 'Find a game' });
  toggle(skinPanel, 800, 86, true, { theme: K });
  text(skinPanel, 't1', 'Classic theme', 848, 88, { size: 12, color: K.text });
  toggle(skinPanel, 800, 124, false, { theme: K });
  text(skinPanel, 't2', 'Classic sounds', 848, 126, { size: 12, color: K.text });

  // chrome specimen
  sectionTitle(f, t, 64, 2000 - 760, '', '', '');
  place(f, 'Foundations \u00B7 tokens, type, components');
  return f;
}

// ---------- auth ----------

function authShell(name, t, opts) {
  const o = opts || {};
  const f = screenBase(name, W, H, t);
  titleBar(f, t, 'PokoX \u2014 Sign in');
  menuBar(f, t, 36, 'File');
  statusBar(f, t, 874, { connection: o.offline ? 'Offline \u2014 retrying' : 'Connected to poko-auth-01' });

  const art = frame(f, 'keyart', 0, 64, 720, 810, { clip: true });
  keyart(art, 'ember-art', 0, 0, 720, 810, 'ember', { sunX: 480, sunY: 300, sunR: 120 });
  rect(art, 'scrim', 0, 0, 720, 810, t.black, { opacity: 0.28 });
  rect(art, 'vignette', 0, 0, 720, 810, grad('#00000066', '#00000000', true), {});

  rect(art, 'logo-tile', 56, 56, 44, 44, t.accent, { radius: 11 });
  text(art, 'logo-mark', 'P', 56, 62, { size: 26, weight: 'bold', color: t.accentInk, width: 44, align: 'CENTER' });
  text(art, 'brand', 'PokoX', 114, 62, { size: 20, weight: 'bold', color: t.white, tracking: -0.3 });

  text(art, 'quote', 'Everything you play, own and trade \u2014 in one library.', 56, 560, {
    size: 34, weight: 'bold', color: t.white, width: 540, lineHeight: 42, tracking: -0.6
  });
  text(art, 'sub',
    'Games launch in seconds, items stay yours, and the Exchange keeps every price visible while you play.',
    56, 676, { size: 14, color: '#D9DEE7', width: 470, lineHeight: 22 });

  const stats = frame(art, 'stats', 56, 750, 560, 44, {});
  [['2.4M', 'players online'], ['18,402', 'games'], ['$1.2M', '24h traded']].forEach(function (s, i) {
    const x = i * 190;
    text(stats, 'n', s[0], x, 0, { size: 18, weight: 'semibold', color: t.white });
    text(stats, 'l', s[1], x, 24, { size: 10, weight: 'semibold', color: '#B9C1CD', tracking: 0.6 });
  });
  return f;
}

function buildAuth() {
  newPage('01 Auth', '#0B0D10');
  const t = C;

  // Sign in
  const signIn = authShell('Sign in', t);
  const card = frame(signIn, 'auth-card', 800, 148, 480, 604, {});
  text(card, 'title', 'Welcome back', 0, 0, { size: 34, weight: 'bold', color: t.text, tracking: -0.7, lineHeight: 40 });
  text(card, 'sub', 'Sign in to your PokoX account to reach your library and wallet.', 0, 48, {
    size: 13, color: t.muted, width: 420, lineHeight: 20
  });
  input(card, 0, 116, 420, 'EMAIL OR USERNAME', 'raftthecrab@poko.gg', { theme: t, h: 42 });
  input(card, 0, 182, 420, 'PASSWORD', '\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022', { theme: t, h: 42, trailing: 'Show' });
  checkbox(card, 0, 240, true, { theme: t });
  text(card, 'remember', 'Keep me signed in', 28, 241, { size: 12, color: t.text });
  text(card, 'forgot', 'Forgot password?', 0, 241, { size: 12, color: t.accent, width: 420, align: 'RIGHT' });
  btn(card, 0, 284, 'Sign in', { theme: t, w: 420, h: 44, state: 'default' });
  btn(card, 0, 340, 'Continue with Steam', { theme: t, variant: 'secondary', w: 420, h: 44, icon: ICON.shield });
  line(card, 0, 410, 420, t.hairline, 1);
  text(card, 'or', 'OR', 0, 402, { size: 10, weight: 'semibold', color: t.faint, width: 420, align: 'CENTER', tracking: 1 });
  btn(card, 0, 434, 'Create an account', { theme: t, variant: 'ghost', w: 420, h: 44 });
  text(card, 'legal', 'By signing in you accept the Terms of Service and Privacy Policy.', 0, 500, {
    size: 11, color: t.faint, width: 420, lineHeight: 16
  });
  const help = frame(card, 'help', 0, 548, 420, 40, { fill: t.panel, radius: 8, stroke: t.hairline });
  icon(help, 'lock', 12, 12, 16, t.muted, ICON.lock, { stroke: 2 });
  text(help, 'text', 'Trouble signing in? Recover your account', 36, 11, { size: 11, color: t.muted });
  place(signIn, 'Windows \u00B7 Sign in \u00B7 1440 \u00D7 900');

  // Create account
  const signUp = authShell('Create account', t);
  const c2 = frame(signUp, 'auth-card', 800, 120, 480, 660, {});
  text(c2, 'title', 'Create your account', 0, 0, { size: 34, weight: 'bold', color: t.text, tracking: -0.7, lineHeight: 40 });
  text(c2, 'sub', 'One account for Windows, Android and the web library.', 0, 48, {
    size: 13, color: t.muted, width: 420
  });
  input(c2, 0, 108, 420, 'EMAIL', 'raftthecrab@poko.gg', { theme: t, h: 40, trailing: 'Verified' });
  input(c2, 0, 168, 420, 'USERNAME', 'raftthecrab', { theme: t, h: 40, trailing: 'Free' });
  input(c2, 0, 228, 420, 'DISPLAY NAME', '', { theme: t, h: 40, placeholder: 'How friends see you' });
  input(c2, 0, 288, 420, 'PASSWORD', '\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022', { theme: t, h: 40, trailing: 'Strong' });
  progress(c2, 0, 336, 420, 0.82, { theme: t, color: t.success });
  text(c2, 'pw-hint', '12+ characters \u00B7 one number \u00B7 one symbol', 0, 348, { size: 10, color: t.muted });
  checkbox(c2, 0, 380, true, { theme: t });
  text(c2, 'tos', 'I agree to the Terms of Service and Privacy Policy.', 28, 381, { size: 12, color: t.text });
  checkbox(c2, 0, 408, false, { theme: t });
  text(c2, 'marketing', 'Email me about sales and new releases.', 28, 409, { size: 12, color: t.muted });
  btn(c2, 0, 444, 'Create account', { theme: t, w: 420, h: 44 });
  btn(c2, 0, 496, 'I already have an account', { theme: t, variant: 'ghost', w: 420, h: 40 });
  text(c2, 'guard', 'Age 13+ only. Accounts are protected by device binding.', 0, 552, { size: 11, color: t.faint, width: 420 });
  place(signUp, 'Windows \u00B7 Create account');

  // TOS
  const tos = screenBase('Terms of Service', W, H, t);
  titleBar(tos, t, 'PokoX \u2014 Terms of Service');
  menuBar(tos, t, 36, 'File');
  statusBar(tos, t, 874, {});
  const docNav = frame(tos, 'doc-nav', 0, 64, 300, 810, { fill: t.chrome });
  rect(docNav, 'edge', 299, 0, 1, 810, t.hairline);
  text(docNav, 'label', 'LEGAL', 28, 28, { size: 10, weight: 'semibold', color: t.faint, tracking: 1 });
  text(docNav, 'title', 'Policies', 28, 50, { size: 20, weight: 'bold', color: t.text });
  [
    'Terms of Service', 'Privacy Policy', 'Cookie Policy', 'Community Rules',
    'Refund Policy', 'Item Ownership', 'Exchange Rules', 'Account Security'
  ].forEach(function (it, i) {
    const on = i === 0;
    const row = frame(docNav, 'doc/' + it, 16, 100 + i * 40, 268, 34, {
      fill: on ? t.raised : null, radius: 6
    });
    if (on) rect(row, 'bar', 0, 8, 3, 18, t.accent, { radius: 999 });
    text(row, 'label', it, 16, 8, { size: 13, color: on ? t.text : t.muted, weight: on ? 'semibold' : 'regular' });
    text(row, 'meta', i === 0 ? 'v4.2' : '', 210, 9, { size: 10, weight: 'mono', color: t.faint, width: 44, align: 'RIGHT' });
  });
  const docCard = frame(docNav, 'version', 16, 470, 268, 96, { fill: t.panel, radius: 8, stroke: t.hairline });
  text(docCard, 't', 'Version 4.2', 14, 12, { size: 12, weight: 'semibold', color: t.text });
  text(docCard, 'd', 'Effective 14 November 2026. Previous versions stay available.', 14, 32, {
    size: 11, color: t.muted, width: 240, lineHeight: 16
  });
  text(docCard, 'l', 'View history', 14, 72, { size: 11, color: t.accent });

  const doc = frame(tos, 'document', 380, 104, 760, 740, {});
  text(doc, 'eyebrow', 'LEGAL \u00B7 LAST UPDATED 14 NOV 2026', 0, 0, {
    size: 10, weight: 'semibold', color: t.faint, tracking: 1
  });
  text(doc, 'title', 'Terms of Service', 0, 22, { size: 38, weight: 'bold', color: t.text, tracking: -0.8 });
  text(doc, 'intro',
    'These terms cover your PokoX account, the games you launch through it, the items you own and the trades you make on the Exchange.',
    0, 78, { size: 14, color: t.muted, width: 700, lineHeight: 22 });
  const sections = [
    ['1. Your account', 'One person, one account. Accounts are bound to the device you first sign in on; you can move that binding twice per year from Settings \u203A Security. Sharing credentials voids purchase protection.'],
    ['2. Games and licences', 'Buying a game grants a personal, non-transferable licence to play it on your own devices. Ownership of the game itself stays with its publisher.'],
    ['3. Items and the Exchange', 'Items bought or earned are yours to trade under Exchange Rules. Trades settle immediately and cannot be reversed once both sides confirm.'],
    ['4. Payments and refunds', 'Wallet top-ups are final. Game purchases can be refunded within 14 days when play time is under two hours, as described in the Refund Policy.']
  ];
  let y = 148;
  sections.forEach(function (s) {
    const heading = text(doc, 'h', s[0], 0, y, { size: 18, weight: 'semibold', color: t.text, tracking: -0.2 });
    text(doc, 'p', s[1], 0, y + 28, { size: 13, color: t.muted, width: 700, lineHeight: 21 });
    y += 106;
  });
  const accept = frame(tos, 'accept-bar', 0, 806, W, 68, { fill: t.chrome });
  line(accept, 0, 0, W, t.hairline, 1);
  text(accept, 'progress', 'Read 4 of 9 sections', 380, 24, { size: 12, color: t.muted });
  progress(accept, 520, 28, 180, 0.44, { theme: t });
  checkbox(accept, 380, 42, false, { theme: t });
  text(accept, 'check-label', 'I have read and accept the Terms and the Privacy Policy', 406, 43, { size: 11, color: t.text });
  btn(accept, W - 300, 18, 'Decline', { theme: t, variant: 'secondary', w: 120, h: 34 });
  btn(accept, W - 168, 18, 'Accept and continue', { theme: t, state: 'disabled', w: 140, h: 34 });
  place(tos, 'Windows \u00B7 Terms of Service');

  // 2FA
  const twofa = authShell('Two-factor', t);
  const c3 = frame(twofa, 'auth-card', 860, 210, 420, 460, {});
  const back = frame(c3, 'back', 0, 0, 96, 24, {});
  icon(back, 'chev', 0, 4, 16, t.muted, ICON.back, { stroke: 2 });
  text(back, 'label', 'Back', 22, 3, { size: 12, color: t.muted });
  text(c3, 'title', 'Check your code', 0, 48, { size: 32, weight: 'bold', color: t.text, tracking: -0.6, lineHeight: 38 });
  text(c3, 'sub', 'We sent a six-digit code to r\u2022\u2022\u2022@poko.gg. It expires in 9:41.', 0, 94, {
    size: 13, color: t.muted, width: 400, lineHeight: 20
  });
  for (let i = 0; i < 6; i++) {
    const box = frame(c3, 'digit/' + i, i * 66, 146, 52, 62, {
      fill: t.sunken, radius: 8, stroke: i === 2 ? t.accent : t.border, strokeWeight: i === 2 ? 2 : 1
    });
    if (i < 2) text(box, 'd', ['4', '9'][i], 0, 14, { size: 26, weight: 'semibold', color: t.text, width: 52, align: 'CENTER' });
    if (i === 2) rect(box, 'caret', 22, 16, 2, 30, t.accent, { radius: 1 });
  }
  btn(c3, 0, 232, 'Verify', { theme: t, w: 400, h: 44 });
  text(c3, 'resend', 'Resend code in 0:24', 0, 288, { size: 12, color: t.faint, width: 400, align: 'CENTER' });
  btn(c3, 0, 316, 'Use a recovery code instead', { theme: t, variant: 'ghost', w: 400, h: 40 });
  const warn = frame(c3, 'hint', 0, 372, 400, 48, { fill: mix(t.warn, t.panel, 0.88), radius: 8 });
  icon(warn, 'alert', 12, 16, 16, t.warn, ICON.alert, { stroke: 2 });
  text(warn, 'text', 'Never share this code. PokoX staff will not ask for it.', 36, 15, {
    size: 11, color: t.text, width: 350, lineHeight: 16
  });
  place(twofa, 'Windows \u00B7 Two-factor code');

  // Sign-in error / offline
  const err = authShell('Sign in \u2014 error', t);
  const c4 = frame(err, 'auth-card', 800, 168, 480, 520, {});
  text(c4, 'title', 'Welcome back', 0, 0, { size: 34, weight: 'bold', color: t.text, tracking: -0.7, lineHeight: 40 });
  text(c4, 'sub', 'Sign in to your PokoX account to reach your library and wallet.', 0, 48, {
    size: 13, color: t.muted, width: 420
  });
  const banner = frame(c4, 'error-banner', 0, 98, 420, 56, {
    fill: mix(t.danger, t.panel, 0.86), radius: 8, stroke: t.danger
  });
  icon(banner, 'alert', 12, 20, 16, t.danger, ICON.alert, { stroke: 2 });
  text(banner, 't', 'That username or password is incorrect.', 36, 12, { size: 12, weight: 'semibold', color: t.text });
  text(banner, 'd', '3 attempts left before a 15 minute lock.', 36, 30, { size: 11, color: t.muted });
  input(c4, 0, 178, 420, 'EMAIL OR USERNAME', 'raftthecrab@poko.gg', { theme: t, h: 42 });
  input(c4, 0, 250, 420, 'PASSWORD', '\u2022\u2022\u2022\u2022\u2022\u2022\u2022\u2022', { theme: t, h: 42, state: 'error', trailing: 'Show' });
  text(c4, 'attempts', 'Wrong password. Try again or reset it below.', 0, 302, { size: 11, color: t.danger });
  btn(c4, 0, 328, 'Sign in', { theme: t, w: 420, h: 44 });
  btn(c4, 0, 384, 'Reset password', { theme: t, variant: 'secondary', w: 420, h: 40 });
  const offline = frame(c4, 'offline', 0, 436, 420, 40, { fill: t.panel, radius: 8, stroke: t.hairline });
  icon(offline, 'wifi', 12, 12, 16, t.muted, ICON.wifi, { stroke: 2 });
  text(offline, 'text', 'You can still play offline games from your library.', 36, 11, { size: 11, color: t.muted });
  place(err, 'Windows \u00B7 Sign in \u00B7 wrong password');
}

// ---------- desktop app screens ----------

function eyebrow(parent, t, x, y, value) {
  return text(parent, 'eyebrow', value, x, y, { size: 10, weight: 'semibold', color: t.accent, tracking: 1.1 });
}

function gameCard(parent, t, x, y, w, g, o) {
  const opts = o || {};
  const h = opts.h || 300;
  const card = frame(parent, 'card/' + g.title, x, y, w, h, {
    fill: t.panel, radius: 10, stroke: t.hairline, clip: true
  });
  const artH = opts.artH || 152;
  keyart(card, 'art', 0, 0, w, artH, g.tone, { sunX: w * 0.66, sunY: artH * 0.3, sunR: Math.min(w, artH) * 0.16 });
  rect(card, 'art-fade', 0, artH - 40, w, 40, grad('#00000000', '#00000055', true), {});
  if (g.badge) chip(card, w - 68, 10, g.badge, { theme: t, tone: g.badgeTone || 'accent', w: 58 });
  if (g.discount) {
    const tag = frame(card, 'discount', 10, 10, 52, 26, { fill: t.success, radius: 5 });
    text(tag, 't', g.discount, 0, 4, { size: 12, weight: 'bold', color: t.accentInk, width: 52, align: 'CENTER' });
  }
  text(card, 'title', g.title, 14, artH + 12, { style: TY.h3, color: t.text, width: w - 28, tracking: -0.1 });
  text(card, 'genre', g.genre, 14, artH + 36, { size: 11, color: t.muted });
  if (g.hours) {
    text(card, 'hours', g.hours, 14, artH + 54, { size: 11, weight: 'mono', color: t.faint });
  }
  if (g.progress !== undefined) {
    progress(card, 14, h - 46, w - 28, g.progress, { theme: t });
    text(card, 'pct', Math.round(g.progress * 100) + '% complete', 14, h - 32, { size: 10, color: t.muted });
  }
  if (g.installed) {
    const row = frame(card, 'installed', 14, h - 30, w - 28, 18, {});
    ellipse(row, 'dot', 0, 6, 6, 6, t.success, 1);
    text(row, 'label', 'Installed', 12, 1, { size: 10, weight: 'semibold', color: t.muted });
  }
  if (g.price) {
    text(card, 'price', g.price, 0, h - 34, { size: 16, weight: 'semibold', color: t.text, width: w - 14, align: 'RIGHT' });
    if (g.was) text(card, 'was', g.was, 14, h - 30, { size: 11, color: t.faint });
  }
  return card;
}

function buildLibrary() {
  newPage('02 Library', '#0B0D10');
  const t = C;
  const s = desktopScreen('Library', t, 'PokoX \u2014 Library', 'Library', { menu: 'View' });
  const c = s.content;

  eyebrow(c, t, 0, 0, 'YOUR LIBRARY');
  text(c, 'title', 'Good evening, Raft.', 0, 16, { style: TY.h1, color: t.text, tracking: -0.5 });
  text(c, 'sub', '18 games \u00B7 6 installed \u00B7 42 hours played this month', 0, 54, { size: 12, color: t.muted });
  btn(c, 900, 8, 'Browse store', { theme: t, variant: 'secondary', w: 128, h: 34 });
  btn(c, 1040, 8, 'Play', { theme: t, w: 124, h: 34, icon: ICON.play });

  const hero = frame(c, 'hero', 0, 88, 1164, 214, { fill: t.panel, radius: 12, clip: true });
  keyart(hero, 'art', 0, 0, 1164, 214, 'ember', { sunX: 800, sunY: 62, sunR: 68 });
  rect(hero, 'scrim-l', 0, 0, 700, 214, grad('#0C0E12F2', '#0C0E1200', false), {});
  rect(hero, 'scrim-b', 0, 150, 1164, 64, grad('#00000000', '#00000066', true), {});
  chip(hero, 24, 22, 'Continue playing', { theme: t, tone: 'accent', w: 118 });
  text(hero, 'name', 'Ember Grove', 24, 52, { size: 34, weight: 'bold', color: t.white, tracking: -0.8, lineHeight: 40 });
  text(hero, 'meta', 'Chapter Three \u00B7 The Ashen Coast \u00B7 26 minutes played today', 24, 98, {
    size: 12, color: '#D5DBE4'
  });
  progress(hero, 24, 132, 320, 0.42, { theme: t, color: t.accent });
  text(hero, 'pct', '42% complete \u00B7 last played 2 hours ago', 24, 146, { size: 11, color: '#C2C9D4' });
  btn(hero, 24, 168, 'Resume', { theme: t, w: 108, h: 32 });
  btn(hero, 144, 168, 'Details', { theme: t, variant: 'secondary', w: 96, h: 32 });
  text(hero, 'save', 'Cloud save synced 14:02', 936, 190, { size: 10, weight: 'mono', color: '#D5DBE4' });

  const filters = frame(c, 'filters', 0, 322, 1164, 34, {});
  ['All 18', 'Installed 6', 'Cloud 11', 'Wishlist 4'].forEach(function (label, i) {
    const on = i === 0;
    const w = 78 + (i === 1 ? 12 : 0);
    const f = frame(filters, 'filter', i * 96, 0, w, 30, {
      fill: on ? t.raised : null, radius: 6, stroke: on ? t.border : null
    });
    text(f, 'label', label, 0, 6, { size: 12, color: on ? t.text : t.muted, weight: on ? 'semibold' : 'regular', width: w, align: 'CENTER' });
  });
  rect(filters, 'div', 392, 6, 1, 20, t.border, { opacity: 0.6 });
  iconBtn(filters, 408, 1, 28, ICON.grid, { theme: t, color: t.accent, state: 'hover' });
  iconBtn(filters, 442, 1, 28, ICON.list, { theme: t });
  text(filters, 'sort', 'Sort: Recently played', 0, 7, { size: 12, color: t.muted, width: 1130, align: 'RIGHT' });
  icon(filters, 'chev', 1148, 7, 16, t.faint, ICON.chevron, { stroke: 2 });

  const games = [
    { title: 'Ember Grove', genre: 'Action RPG \u00B7 Online co-op', tone: 'ember', hours: '126 h', installed: true, badge: 'New patch', progress: 0.42 },
    { title: 'Tidebound', genre: 'Survival \u00B7 Sailing', tone: 'tide', hours: '64 h', installed: true, badge: '2 friends', badgeTone: 'success' },
    { title: 'Moss Kingdom', genre: 'Cozy builder', tone: 'moss', hours: '212 h', installed: true, installedOnly: true },
    { title: 'The Amber Vault', genre: 'Puzzle heist', tone: 'amber', hours: '9 h', badge: 'Cloud', badgeTone: 'neutral' }
  ];
  games.forEach(function (g, i) {
    gameCard(c, t, i * 297, 374, 273, g, { h: 292 });
  });

  const recent = panel(c, 'recent', 0, 692, 1164, 62, { theme: t });
  text(recent, 'label', 'RECENT ACTIVITY', 16, 12, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.8 });
  text(recent, 'item', 'Purchased "The Amber Vault" \u00B7 $18.99 \u00B7 2 hours ago', 16, 30, { size: 12, color: t.text });
  text(recent, 'trade', 'Sold 1\u00D7 Ashen Sigil on the Exchange \u00B7 +$6.91', 520, 30, { size: 12, color: t.success });
  text(recent, 'view', 'Open activity', 0, 26, { size: 12, color: t.accent, width: 1140, align: 'RIGHT' });
  place(s.frame, 'Windows \u00B7 Library');
}

function buildStore() {
  newPage('03 Store', '#0B0D10');
  const t = C;
  const s = desktopScreen('Store', t, 'PokoX \u2014 Store', 'Store', { menu: 'Play', search: 'Search the store' });
  const c = s.content;

  eyebrow(c, t, 0, 0, 'STORE');
  text(c, 'title', 'Featured this week', 0, 16, { style: TY.h1, color: t.text, tracking: -0.5 });
  btn(c, 900, 10, 'Wishlist', { theme: t, variant: 'secondary', w: 116, h: 34 });
  btn(c, 1028, 10, 'View all', { theme: t, variant: 'ghost', w: 116, h: 34 });

  const hero = frame(c, 'featured', 0, 68, 1164, 288, { fill: t.panel, radius: 12, clip: true });
  keyart(hero, 'art', 0, 0, 1164, 288, 'violet', { sunX: 840, sunY: 96, sunR: 96 });
  rect(hero, 'scrim', 0, 0, 700, 288, grad('#0C0E12FA', '#0C0E1200', false), {});
  chip(hero, 28, 26, 'Editors\u2019 pick', { theme: t, tone: 'warn', w: 106 });
  text(hero, 'title', 'Hollow Choir', 28, 62, { size: 40, weight: 'bold', color: t.white, tracking: -1, lineHeight: 46 });
  text(hero, 'desc', 'A four-player descent into a cathedral that remembers every run. Out now on PokoX.', 28, 116, {
    size: 13, color: '#D6DCE6', width: 480, lineHeight: 20
  });
  stars(hero, 28, 162, 5, { theme: t });
  text(hero, 'rating', '4.8 \u00B7 12,402 reviews \u00B7 93% positive', 104, 158, { size: 11, color: '#C9D0DB' });
  text(hero, 'price', '$29.99', 28, 190, { size: 26, weight: 'bold', color: t.white });
  text(hero, 'was', '$39.99', 118, 200, { size: 13, color: '#A8B0BC' });
  chip(hero, 176, 196, '-25%', { theme: t, tone: 'success', w: 54 });
  btn(hero, 28, 234, 'Buy now', { theme: t, w: 128, h: 36 });
  btn(hero, 166, 234, 'Add to cart', { theme: t, variant: 'secondary', w: 128, h: 36 });
  [['co-op', 'Online co-op'], ['controller', 'Full controller'], ['cloud', 'Cloud saves']].forEach(function (f, i) {
    const x = 760 + 0;
    const y = 236 + i * 0;
    text(hero, 'feat', f[1], 760 + i * 132, 246, { size: 10, color: '#C9D0DB' });
  });

  text(c, 'row-title', 'Deals ending in 24 hours', 0, 378, { style: TY.h2, color: t.text, tracking: -0.2 });
  text(c, 'row-link', 'See all deals', 0, 384, { size: 12, color: t.accent, width: 1140, align: 'RIGHT' });

  const deals = [
    { title: 'Amber Vault', genre: 'Puzzle heist', tone: 'amber', price: '$14.99', was: '$24.99', discount: '-40%' },
    { title: 'Glacier Line', genre: 'Train sim', tone: 'ice', price: '$9.99', was: '$19.99', discount: '-50%' },
    { title: 'Tidebound', genre: 'Survival', tone: 'tide', price: '$19.99', was: '$27.99', discount: '-28%' }
  ];
  deals.forEach(function (g, i) {
    gameCard(c, t, i * 396, 420, 372, g, { h: 254, artH: 128 });
  });
  place(s.frame, 'Windows \u00B7 Store');
}

function buildProduct() {
  newPage('04 Product', '#0B0D10');
  const t = C;
  const s = desktopScreen('Hollow Choir', t, 'PokoX \u2014 Hollow Choir', 'Store', { menu: 'Play', search: 'Search the store' });
  const c = s.content;

  const back = frame(c, 'back', 0, 0, 200, 22, {});
  icon(back, 'chev', 0, 3, 16, t.muted, ICON.back, { stroke: 2 });
  text(back, 'label', 'Back to store', 22, 2, { size: 12, color: t.muted });

  const big = frame(c, 'gallery', 0, 34, 664, 404, { fill: t.panel, radius: 12, clip: true });
  keyart(big, 'art', 0, 0, 664, 404, 'violet', { sunX: 460, sunY: 130, sunR: 104 });
  rect(big, 'scrim', 0, 344, 664, 60, grad('#00000000', '#00000077', true), {});
  chip(big, 14, 14, 'Trailer', { theme: t, tone: 'neutral', w: 62 });
  const playBtn = frame(big, 'play', 288, 168, 88, 88, { fill: t.black, radius: 999, opacity: 0.45 });
  icon(playBtn, 'tri', 30, 28, 30, t.white, ICON.play, { fill: true });
  text(big, 'caption', '1 of 12 screenshots', 14, 374, { size: 10, color: '#D5DBE4' });
  text(big, 'count', '4K \u00B7 HDR', 0, 374, { size: 10, color: '#D5DBE4', width: 650, align: 'RIGHT' });

  for (let i = 0; i < 4; i++) {
    const th = frame(c, 'thumb/' + i, i * 168, 450, 160, 92, {
      radius: 8, clip: true, stroke: i === 0 ? t.accent : t.hairline, strokeWeight: i === 0 ? 2 : 1
    });
    keyart(th, 'art', 0, 0, 160, 92, ['violet', 'ember', 'tide', 'moss'][i], { sunX: 112, sunY: 34, sunR: 18 });
  }

  const info = frame(c, 'info', 700, 34, 464, 508, {});
  chip(info, 0, 0, 'Action \u00B7 Roguelite', { theme: t, tone: 'neutral', w: 128 });
  text(info, 'title', 'Hollow Choir', 0, 30, { size: 40, weight: 'bold', color: t.text, tracking: -1, lineHeight: 46 });
  text(info, 'dev', 'By Lantern House \u00B7 Published by PokoX Originals', 0, 84, { size: 12, color: t.muted });
  stars(info, 0, 108, 5, { theme: t });
  text(info, 'rating', '4.8 \u00B7 12,402 reviews', 76, 104, { size: 11, color: t.text });
  text(info, 'positive', '93% positive \u00B7 4.8 h median session', 200, 104, { size: 11, color: t.muted });

  const priceBox = panel(info, 'price-box', 0, 138, 464, 116, { theme: t });
  text(priceBox, 'price', '$29.99', 16, 14, { size: 30, weight: 'bold', color: t.text, tracking: -0.6 });
  text(priceBox, 'was', '$39.99', 122, 26, { size: 13, color: t.faint });
  chip(priceBox, 174, 22, '-25%', { theme: t, tone: 'success', w: 54 });
  text(priceBox, 'ends', 'Sale ends in 21 hours', 16, 52, { size: 11, color: t.warn });
  btn(priceBox, 16, 72, 'Buy now', { theme: t, w: 200, h: 32 });
  btn(priceBox, 224, 72, 'Add to cart', { theme: t, variant: 'secondary', w: 140, h: 32 });
  btn(priceBox, 372, 72, '', { theme: t, variant: 'secondary', w: 32, h: 32, icon: ICON.star });

  const meta = panel(info, 'meta', 0, 268, 464, 148, { theme: t });
  [
    ['Release', '12 November 2026'],
    ['Platforms', 'Windows \u00B7 Android'],
    ['Playstyle', 'Solo, online co-op (4)'],
    ['Size', '6.2 GB installed'],
    ['Languages', 'EN, FR, DE, JP, ZH']
  ].forEach(function (r, i) {
    text(meta, 'k', r[0], 16, 14 + i * 26, { size: 11, color: t.muted, width: 110 });
    text(meta, 'v', r[1], 130, 14 + i * 26, { size: 11, color: t.text, width: 310 });
  });

  const tags = frame(info, 'tags', 0, 432, 464, 62, {});
  ['Roguelite', 'Co-op', 'Dark fantasy', 'Controller', 'Cloud saves'].forEach(function (tg, i) {
    chip(tags, i * 92, 0, tg, { theme: t, tone: 'neutral', w: Math.max(60, tg.length * 6.6 + 18) });
  });
  text(tags, 'note', 'Buying links your licence to your PokoX account across Windows and Android.', 0, 34, {
    size: 10, color: t.faint, width: 460
  });

  const desc = panel(c, 'description', 0, 566, 664, 118, { theme: t });
  text(desc, 'label', 'ABOUT THIS GAME', 16, 12, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.8 });
  text(desc, 'body',
    'Descend through a cathedral that rebuilds itself around your mistakes. Every run records what killed you, then sets it loose on the next party. Four players, one bell, no second chances.',
    16, 30, { size: 12, color: t.muted, width: 632, lineHeight: 19 });

  const req = panel(c, 'requirements', 700, 566, 464, 118, { theme: t });
  text(req, 'label', 'REQUIREMENTS', 16, 12, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.8 });
  text(req, 'min', 'Minimum', 16, 32, { size: 11, weight: 'semibold', color: t.text });
  text(req, 'minv', 'GTX 1060 \u00B7 8 GB RAM \u00B7 6.2 GB', 16, 50, { size: 10, weight: 'mono', color: t.muted });
  text(req, 'rec', 'Recommended', 240, 32, { size: 11, weight: 'semibold', color: t.text });
  text(req, 'recv', 'RTX 3060 \u00B7 16 GB RAM', 240, 50, { size: 10, weight: 'mono', color: t.muted });
  place(s.frame, 'Windows \u00B7 Product page');
}

function buildCheckout() {
  newPage('05 Checkout', '#0B0D10');
  const t = C;
  const s = desktopScreen('Cart', t, 'PokoX \u2014 Cart', 'Store', { menu: 'Play' });
  const c = s.content;

  eyebrow(c, t, 0, 0, 'CART');
  text(c, 'title', 'Review your order', 0, 16, { style: TY.h1, color: t.text, tracking: -0.5 });
  text(c, 'sub', '2 items \u00B7 prices include tax for your region (EU)', 0, 54, { size: 12, color: t.muted });

  const list = frame(c, 'items', 0, 88, 740, 452, {});
  const items = [
    { title: 'Hollow Choir', dev: 'Lantern House', price: '$29.99', was: '$39.99', tone: 'violet', kind: 'Game' },
    { title: 'Amber Vault \u2014 Deluxe', dev: 'Gilded Key', price: '$24.99', was: '', tone: 'amber', kind: 'Bundle' }
  ];
  items.forEach(function (it, i) {
    const row = panel(list, 'item/' + i, 0, i * 116, 740, 104, { theme: t });
    const art = frame(row, 'art', 12, 12, 132, 80, { radius: 7, clip: true });
    keyart(art, 'a', 0, 0, 132, 80, it.tone, { sunX: 92, sunY: 26, sunR: 16 });
    text(row, 'kind', it.kind.toUpperCase(), 160, 18, { size: 9, weight: 'semibold', color: t.accent, tracking: 0.8 });
    text(row, 'title', it.title, 160, 32, { size: 16, weight: 'semibold', color: t.text, tracking: -0.1 });
    text(row, 'dev', it.dev, 160, 54, { size: 11, color: t.muted });
    text(row, 'licence', 'Licence: account \u00B7 Windows + Android', 160, 72, { size: 10, color: t.faint });
    text(row, 'price', it.price, 0, 22, { size: 16, weight: 'semibold', color: t.text, width: 700, align: 'RIGHT' });
    if (it.was) text(row, 'was', it.was, 0, 44, { size: 11, color: t.faint, width: 700, align: 'RIGHT' });
    text(row, 'remove', 'Remove', 0, 68, { size: 11, color: t.danger, width: 700, align: 'RIGHT' });
    line(row, 160, 86, 560, t.hairline, 1);
    text(row, 'gift', 'Send as a gift', 160, 88, { size: 10, color: t.accent });
  });

  const promo = panel(list, 'promo', 0, 244, 740, 76, { theme: t });
  text(promo, 'label', 'Promo code', 16, 14, { size: 11, weight: 'semibold', color: t.muted });
  input(promo, 16, 34, 260, '', '', { theme: t, placeholder: 'POKOX2026', h: 32 });
  btn(promo, 288, 34, 'Apply', { theme: t, variant: 'secondary', w: 84, h: 32 });
  text(promo, 'hint', 'Codes cannot be combined with wallet credit.', 0, 42, { size: 11, color: t.faint, width: 700, align: 'RIGHT' });

  const walletRow = panel(list, 'wallet', 0, 336, 740, 76, { theme: t });
  checkbox(walletRow, 16, 29, true, { theme: t });
  icon(walletRow, 44, 30, 16, t.accent, ICON.wallet, { stroke: 2 });
  text(walletRow, 't', 'Use wallet balance', 68, 18, { size: 12, weight: 'semibold', color: t.text });
  text(walletRow, 'd', 'Available: $248.10 \u00B7 leaves $193.12', 68, 38, { size: 11, color: t.muted });
  text(walletRow, 'v', '-$54.98', 0, 26, { size: 14, weight: 'semibold', color: t.success, width: 700, align: 'RIGHT' });

  const summary = panel(c, 'summary', 780, 88, 384, 452, { theme: t });
  text(summary, 'title', 'Order summary', 20, 16, { style: TY.h3, color: t.text });
  const rows = [
    ['Subtotal', '$54.98'],
    ['Tax (EU, 21%)', '$0.00'],
    ['Wallet credit', '-$54.98'],
    ['Store discount', '-$0.00']
  ];
  rows.forEach(function (r, i) {
    text(summary, 'k', r[0], 20, 54 + i * 26, { size: 12, color: t.muted });
    text(summary, 'v', r[1], 0, 54 + i * 26, { size: 12, weight: 'mono', color: t.text, width: 344, align: 'RIGHT' });
  });
  line(summary, 20, 172, 344, t.border, 1);
  text(summary, 'total-k', 'Total due', 20, 186, { size: 14, weight: 'semibold', color: t.text });
  text(summary, 'total-v', '$0.00', 0, 182, { size: 22, weight: 'semibold', color: t.success, width: 344, align: 'RIGHT' });
  text(summary, 'paid', 'Paid entirely from wallet balance', 20, 214, { size: 10, color: t.muted });

  btn(summary, 20, 240, 'Place order', { theme: t, w: 344, h: 44 });
  btn(summary, 20, 294, 'Top up wallet instead', { theme: t, variant: 'secondary', w: 344, h: 36 });
  text(summary, 'legal',
    'By placing this order you accept the Terms of Service and the Refund Policy. Licences are bound to your account.',
    20, 344, { size: 10, color: t.faint, width: 344, lineHeight: 15 });
  const secure = frame(summary, 'secure', 20, 404, 344, 30, {});
  icon(secure, 'lock', 0, 7, 14, t.success, ICON.lock, { stroke: 2 });
  text(secure, 't', 'Encrypted checkout \u00B7 3-D Secure', 20, 6, { size: 10, color: t.muted });
  place(s.frame, 'Windows \u00B7 Cart and checkout');
}

function buildMarketplace() {
  newPage('06 Marketplace', '#0B0D10');
  const t = C;
  const s = desktopScreen('Marketplace', t, 'PokoX \u2014 Marketplace', 'Marketplace', { menu: 'Community', search: 'Search items' });
  const c = s.content;

  eyebrow(c, t, 0, 0, 'PLAYER MARKETPLACE');
  text(c, 'title', 'Marketplace', 0, 16, { style: TY.h1, color: t.text, tracking: -0.5 });
  text(c, 'sub', '48,120 listings \u00B7 1.2% fee on completed sales', 0, 54, { size: 12, color: t.muted });
  btn(c, 900, 10, 'Sell an item', { theme: t, w: 130, h: 34, icon: ICON.plus });
  btn(c, 1042, 10, 'My listings', { theme: t, variant: 'secondary', w: 122, h: 34 });

  const rail = panel(c, 'filters', 0, 88, 260, 560, { theme: t });
  text(rail, 'label', 'FILTERS', 16, 14, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.8 });
  const search = frame(rail, 'search', 16, 34, 228, 30, { fill: t.sunken, radius: 6, stroke: t.border });
  icon(search, 'i', 9, 8, 14, t.faint, ICON.search, { stroke: 2 });
  text(search, 'p', 'Search items', 28, 7, { size: 11, color: t.faint });
  text(rail, 'game-label', 'GAME', 16, 82, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.8 });
  ['Ember Grove', 'Tidebound', 'Hollow Choir', 'Moss Kingdom'].forEach(function (g, i) {
    const row = frame(rail, 'game', 10, 100 + i * 30, 240, 28, { fill: i === 0 ? t.raised : null, radius: 6 });
    checkbox(row, 8, 6, i === 0, { theme: t });
    text(row, 'l', g, 34, 5, { size: 11, color: i === 0 ? t.text : t.muted });
    text(row, 'n', String([812, 240, 96, 510][i]), 0, 6, { size: 10, weight: 'mono', color: t.faint, width: 216, align: 'RIGHT' });
  });
  line(rail, 16, 232, 228, t.hairline, 1);
  text(rail, 'rarity', 'RARITY', 16, 246, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.8 });
  ['Mythic', 'Legendary', 'Rare', 'Uncommon'].forEach(function (rr, i) {
    chip(rail, 16 + (i % 2) * 108, 264 + Math.floor(i / 2) * 30, rr, { theme: t, tone: 'neutral', w: 100 });
  });
  text(rail, 'price', 'PRICE RANGE', 16, 342, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.8 });
  const slider = frame(rail, 'slider', 16, 366, 228, 20, {});
  rect(slider, 'track', 0, 7, 228, 6, t.sunken, { radius: 999 });
  rect(slider, 'filled', 46, 7, 130, 6, t.accent, { radius: 999 });
  ellipse(slider, 'k1', 42, 3, 14, 14, t.white);
  ellipse(slider, 'k2', 172, 3, 14, 14, t.white);
  text(rail, 'lo', '$5', 16, 394, { size: 10, weight: 'mono', color: t.muted });
  text(rail, 'hi', '$240+', 0, 394, { size: 10, weight: 'mono', color: t.muted, width: 228, align: 'RIGHT' });
  toggle(rail, 16, 420, true, { theme: t });
  text(rail, 'buynow', 'Buy it now only', 64, 422, { size: 11, color: t.text });
  toggle(rail, 16, 452, false, { theme: t });
  text(rail, 'verified', 'Verified sellers only', 64, 454, { size: 11, color: t.text });
  line(rail, 16, 490, 228, t.hairline, 1);
  btn(rail, 16, 506, 'Apply filters', { theme: t, w: 228, h: 32 });

  const bar = frame(c, 'sortbar', 284, 88, 880, 34, {});
  text(bar, 'count', '812 listings in Ember Grove', 0, 8, { size: 12, color: t.muted });
  text(bar, 'sort', 'Sort: Price low to high', 0, 8, { size: 12, color: t.text, width: 860, align: 'RIGHT' });
  icon(bar, 'chev', 864, 8, 16, t.faint, ICON.chevron, { stroke: 2 });

  const items = [
    { name: 'Ashen Sigil', rarity: 'Mythic', tone: 'ember', price: '$240.00', float: '0.0081', seller: 'koi#2210', badge: 'Low float' },
    { name: 'Tideglass Blade', rarity: 'Legendary', tone: 'tide', price: '$88.50', float: '0.2013', seller: 'mosskid', badge: 'Rare pattern' },
    { name: 'Ember Wolf Pelt', rarity: 'Rare', tone: 'ember', price: '$14.20', float: '0.4401', seller: 'raft', badge: '' },
    { name: 'Choir Bell Fragment', rarity: 'Legendary', tone: 'violet', price: '$61.00', float: '0.0932', seller: 'lantern', badge: 'New' }
  ];
  items.forEach(function (it, i) {
    const col = i % 2;
    const row = Math.floor(i / 2);
    const card = panel(c, 'listing/' + it.name, 284 + col * 448, 134 + row * 176, 432, 160, { theme: t });
    const art = frame(card, 'art', 12, 12, 112, 112, { radius: 8, clip: true });
    keyart(art, 'a', 0, 0, 112, 112, it.tone, { sunX: 76, sunY: 36, sunR: 20 });
    rect(art, 'frame', 0, 0, 112, 112, t.black, { opacity: 0 });
    const rare = it.rarity === 'Mythic' ? t.danger : (it.rarity === 'Legendary' ? t.warn : t.accent);
    rect(card, 'rarity-bar', 12, 12, 3, 112, rare, { radius: 2 });
    text(card, 'name', it.name, 138, 14, { size: 15, weight: 'semibold', color: t.text, tracking: -0.1 });
    text(card, 'rarity', it.rarity.toUpperCase() + ' \u00B7 ' + it.float + ' float', 138, 36, {
      size: 9, weight: 'semibold', color: rare, tracking: 0.5
    });
    text(card, 'seller', 'Seller ' + it.seller + ' \u00B7 4.9 \u2605', 138, 54, { size: 10, color: t.muted });
    text(card, 'price', it.price, 138, 78, { size: 20, weight: 'semibold', color: t.text, tracking: -0.3 });
    text(card, 'usd', 'USD', 138, 102, { size: 9, weight: 'mono', color: t.faint });
    if (it.badge) chip(card, 138, 118, it.badge, { theme: t, tone: 'accent', w: Math.max(58, it.badge.length * 6.2 + 16) });
    btn(card, 268, 16, 'Buy now', { theme: t, w: 152, h: 30 });
    btn(card, 268, 52, 'Make offer', { theme: t, variant: 'secondary', w: 152, h: 30 });
    btn(card, 268, 88, 'Watch', { theme: t, variant: 'ghost', w: 152, h: 30 });
    text(card, 'history', 'Last sold $228.40', 268, 126, { size: 10, color: t.faint });
  });
  place(s.frame, 'Windows \u00B7 Marketplace');
}

function candleChart(parent, t, x, y, w, h) {
  const chart = frame(parent, 'chart', x, y, w, h, {});
  const padL = 8;
  const padB = 26;
  const innerH = h - padB - 12;
  for (let i = 0; i < 5; i++) {
    line(chart, padL, 12 + (innerH / 4) * i, w - 16, t.hairline, 1);
    text(chart, 'axis', ['$1.42', '$1.36', '$1.30', '$1.24', '$1.18'][i], w - 46, 4 + (innerH / 4) * i, {
      size: 9, weight: 'mono', color: t.faint, width: 40, align: 'RIGHT'
    });
  }
  const series = [
    [0.42, 0.5], [0.47, 0.55], [0.52, 0.48], [0.45, 0.58], [0.56, 0.62], [0.6, 0.54],
    [0.5, 0.46], [0.44, 0.52], [0.5, 0.64], [0.62, 0.7], [0.68, 0.6], [0.58, 0.52],
    [0.54, 0.62], [0.64, 0.72], [0.7, 0.66], [0.62, 0.56], [0.54, 0.6], [0.6, 0.74],
    [0.72, 0.8], [0.78, 0.7], [0.68, 0.62], [0.6, 0.68], [0.66, 0.78], [0.76, 0.84]
  ];
  const step = (w - 72) / series.length;
  const bodyW = Math.max(7, step * 0.52);
  series.forEach(function (cnd, i) {
    const open = Math.min(cnd[0], cnd[1]);
    const close = Math.max(cnd[0], cnd[1]);
    const up = cnd[1] >= cnd[0];
    const cx = padL + i * step + step / 2;
    const yOpen = 12 + innerH - open * innerH;
    const yClose = 12 + innerH - close * innerH;
    const top = Math.min(yOpen, yClose);
    const bodyH = Math.max(4, Math.abs(yClose - yOpen));
    const wickTop = top - Math.max(3, step * 0.22) - (i % 3) * 2;
    rect(chart, 'wick', cx - 0.5, wickTop, 1, bodyH + 10 + (i % 2) * 4, up ? t.success : t.danger, { opacity: 0.85 });
    rect(chart, 'body', cx - bodyW / 2, top, bodyW, bodyH, up ? t.success : t.danger, { radius: 1.5 });
  });
  for (let i = 0; i < 4; i++) {
    text(chart, 'time', ['09:00', '13:00', '17:00', '21:00'][i], padL + i * 200, h - 18, {
      size: 9, weight: 'mono', color: t.faint
    });
  }
  return chart;
}

function buildExchange() {
  newPage('07 Exchange', '#0B0D10');
  const t = C;
  const s = desktopScreen('Exchange', t, 'PokoX \u2014 Exchange', 'Exchange', { menu: 'Wallet' });
  const c = s.content;

  eyebrow(c, t, 0, 0, 'ITEM AND CURRENCY EXCHANGE');
  text(c, 'title', 'POKO / USD', 0, 16, { style: TY.h1, color: t.text, tracking: -0.5 });
  text(c, 'sub', '$1.2840 \u00B7 +2.41% today \u00B7 24h volume $1.24M', 0, 54, { size: 12, color: t.success });
  btn(c, 812, 10, 'Deposit', { theme: t, variant: 'secondary', w: 108, h: 34 });
  btn(c, 932, 10, 'Withdraw', { theme: t, variant: 'secondary', w: 108, h: 34 });
  btn(c, 1052, 10, 'Trade', { theme: t, w: 112, h: 34, icon: ICON.trend });

  const chartPanel = panel(c, 'chart-panel', 0, 88, 760, 400, { theme: t });
  ['1H', '4H', '1D', '1W', 'ALL'].forEach(function (tf, i) {
    const f = frame(chartPanel, 'tf', 16 + i * 44, 14, 38, 24, {
      fill: i === 2 ? t.raised : null, radius: 5, stroke: i === 2 ? t.border : null
    });
    text(f, 'l', tf, 0, 4, { size: 10, weight: 'semibold', color: i === 2 ? t.text : t.faint, width: 38, align: 'CENTER' });
  });
  text(chartPanel, 'ohlc', 'O 1.241  H 1.309  L 1.228  C 1.284', 0, 18, { size: 10, weight: 'mono', color: t.muted, width: 730, align: 'RIGHT' });
  candleChart(chartPanel, t, 16, 54, 728, 264);
  line(chartPanel, 16, 330, 728, t.hairline, 1);
  [['Market cap', '$24.8M'], ['Circulating', '19.3M POKO'], ['Holders', '84,210'], ['24h trades', '12,884']].forEach(function (st, i) {
    text(chartPanel, 'k', st[0], 16 + i * 184, 348, { size: 10, color: t.faint });
    text(chartPanel, 'v', st[1], 16 + i * 184, 364, { size: 13, weight: 'semibold', color: t.text });
  });

  const book = panel(c, 'orderbook', 784, 88, 380, 400, { theme: t });
  text(book, 'title', 'Order book', 16, 14, { style: TY.h3, color: t.text });
  text(book, 'spread', 'Spread 0.0012', 0, 18, { size: 10, weight: 'mono', color: t.faint, width: 350, align: 'RIGHT' });
  text(book, 'ch', 'PRICE', 16, 44, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.6 });
  text(book, 'ch2', 'AMOUNT', 0, 44, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.6, width: 270, align: 'RIGHT' });
  text(book, 'ch3', 'TOTAL', 0, 44, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.6, width: 348, align: 'RIGHT' });
  const asks = ['1.291', '1.290', '1.289', '1.288', '1.287', '1.286'];
  asks.forEach(function (p, i) {
    const y = 62 + i * 24;
    rect(book, 'depth', 16, y, 120 - i * 8, 20, t.danger, { opacity: 0.12 });
    text(book, 'p', p, 16, y + 4, { size: 10, weight: 'mono', color: t.danger });
    text(book, 'a', (2.4 + i * 0.7).toFixed(1), 0, y + 4, { size: 10, weight: 'mono', color: t.muted, width: 270, align: 'RIGHT' });
    text(book, 't', '$' + ((2.4 + i * 0.7) * parseFloat(p) * 1000).toFixed(0), 0, y + 4, { size: 10, weight: 'mono', color: t.faint, width: 348, align: 'RIGHT' });
  });
  line(book, 16, 214, 348, t.hairline, 1);
  text(book, 'mid', '1.2840', 16, 224, { size: 16, weight: 'semibold', color: t.text });
  text(book, 'midnote', 'last trade 4s ago', 0, 228, { size: 10, color: t.faint, width: 348, align: 'RIGHT' });
  const bids = ['1.283', '1.282', '1.281', '1.280', '1.279', '1.278'];
  bids.forEach(function (p, i) {
    const y = 250 + i * 24;
    rect(book, 'depth', 16, y, 110 - i * 8, 20, t.success, { opacity: 0.12 });
    text(book, 'p', p, 16, y + 4, { size: 10, weight: 'mono', color: t.success });
    text(book, 'a', (1.8 + i * 0.6).toFixed(1), 0, y + 4, { size: 10, weight: 'mono', color: t.muted, width: 270, align: 'RIGHT' });
    text(book, 't', '$' + ((1.8 + i * 0.6) * parseFloat(p) * 1000).toFixed(0), 0, y + 4, { size: 10, weight: 'mono', color: t.faint, width: 348, align: 'RIGHT' });
  });

  const trade = panel(c, 'trade', 0, 504, 560, 180, { theme: t });
  ['Buy POKO', 'Sell POKO'].forEach(function (lbl, i) {
    const f = frame(trade, 'tab', 16 + i * 108, 14, 100, 28, {
      fill: i === 0 ? t.accent : null, radius: 6, stroke: i === 0 ? null : t.border
    });
    text(f, 'l', lbl, 0, 6, { size: 11, weight: 'semibold', color: i === 0 ? t.accentInk : t.muted, width: 100, align: 'CENTER' });
  });
  input(trade, 16, 60, 160, 'AMOUNT USD', '250.00', { theme: t, h: 34 });
  input(trade, 188, 60, 160, 'RECEIVE POKO', '194.70', { theme: t, h: 34 });
  text(trade, 'fee', 'Fee 0.20% \u00B7 $0.50', 16, 104, { size: 10, color: t.faint });
  btn(trade, 16, 128, 'Buy POKO', { theme: t, w: 332, h: 36 });
  text(trade, 'bal', 'Wallet balance $248.10 \u00B7 available 193.30 POKO', 360, 62, {
    size: 10, color: t.muted, width: 184, lineHeight: 15
  });
  text(trade, 'route', 'Routes through poko-relay-03', 360, 106, { size: 10, color: t.faint, width: 184 });

  const trades = panel(c, 'recent', 584, 504, 580, 180, { theme: t });
  text(trades, 'title', 'Recent trades', 16, 14, { style: TY.h3, color: t.text });
  text(trades, 'ch', 'TIME', 16, 44, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.6 });
  text(trades, 'ch2', 'PRICE', 140, 44, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.6 });
  text(trades, 'ch3', 'AMOUNT', 300, 44, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.6 });
  text(trades, 'ch4', 'SIDE', 0, 44, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.6, width: 548, align: 'RIGHT' });
  const tr = [
    ['14:02:11', '1.2840', '12.4', 'Buy', true], ['14:02:07', '1.2838', '3.1', 'Sell', false],
    ['14:01:59', '1.2841', '8.8', 'Buy', true], ['14:01:52', '1.2836', '1.2', 'Sell', false]
  ];
  tr.forEach(function (r, i) {
    const y = 66 + i * 26;
    text(trades, 't', r[0], 16, y, { size: 10, weight: 'mono', color: t.faint });
    text(trades, 'p', r[1], 140, y, { size: 10, weight: 'mono', color: r[4] ? t.success : t.danger });
    text(trades, 'a', r[2], 300, y, { size: 10, weight: 'mono', color: t.muted });
    chip(trades, 480, y - 3, r[3], { theme: t, tone: r[4] ? 'success' : 'danger', w: 60 });
  });
  place(s.frame, 'Windows \u00B7 Exchange');
}

function buildWallet() {
  newPage('08 Wallet', '#0B0D10');
  const t = C;
  const s = desktopScreen('Wallet', t, 'PokoX \u2014 Wallet', 'Wallet', { menu: 'Wallet' });
  const c = s.content;

  eyebrow(c, t, 0, 0, 'WALLET');
  text(c, 'title', 'Wallet and payouts', 0, 16, { style: TY.h1, color: t.text, tracking: -0.5 });
  text(c, 'sub', 'Signed in as RaftTheCrab \u00B7 account bound to 2 devices', 0, 54, { size: 12, color: t.muted });
  btn(c, 900, 10, 'Withdraw', { theme: t, variant: 'secondary', w: 112, h: 34 });
  btn(c, 1024, 10, 'Add funds', { theme: t, w: 120, h: 34, icon: ICON.plus });

  const cards = [
    { label: 'AVAILABLE', value: '$248.10', note: 'Ready to spend', tone: t.success },
    { label: 'PENDING', value: '$41.20', note: 'Clears in 2 days', tone: t.warn },
    { label: 'POKO', value: '1,284.50', note: '\u2248 $1,649.29', tone: t.accent },
    { label: 'CRED', value: '1,240', note: 'Store credit', tone: t.muted }
  ];
  cards.forEach(function (cd, i) {
    const card = panel(c, 'stat/' + cd.label, i * 297, 88, 273, 104, { theme: t });
    text(card, 'label', cd.label, 16, 14, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.8 });
    text(card, 'value', cd.value, 16, 32, { size: 24, weight: 'semibold', color: t.text, tracking: -0.4 });
    text(card, 'note', cd.note, 16, 72, { size: 11, color: cd.tone });
  });

  const table = panel(c, 'transactions', 0, 208, 760, 452, { theme: t });
  text(table, 'title', 'Transactions', 16, 16, { style: TY.h3, color: t.text });
  ['All', 'Purchases', 'Sales', 'Payouts', 'Trades'].forEach(function (f, i) {
    const on = i === 0;
    const w = f.length * 7.4 + 20;
    let x = 16;
    for (let j = 0; j < i; j++) x += ['All', 'Purchases', 'Sales', 'Payouts', 'Trades'][j].length * 7.4 + 28;
    const tab = frame(table, 'tab/' + f, x, 46, w, 26, {
      fill: on ? t.raised : null, radius: 5, stroke: on ? t.border : null
    });
    text(tab, 'l', f, 0, 5, { size: 11, weight: on ? 'semibold' : 'regular', color: on ? t.text : t.muted, width: w, align: 'CENTER' });
  });
  text(table, 'ch1', 'DATE', 16, 92, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.6 });
  text(table, 'ch2', 'DESCRIPTION', 110, 92, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.6 });
  text(table, 'ch3', 'AMOUNT', 0, 92, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.6, width: 744, align: 'RIGHT' });
  const rows = [
    ['14 Nov 2026', 'Hollow Choir \u2014 game purchase', '-$29.99', 'done'],
    ['14 Nov 2026', 'Marketplace sale \u00B7 Ashen Sigil', '+$240.00', 'done'],
    ['13 Nov 2026', 'Wallet top-up \u00B7 Visa \u2022\u2022\u2022\u2022 4421', '+$100.00', 'done'],
    ['12 Nov 2026', 'POKO trade \u00B7 buy 120.0', '-$154.08', 'done'],
    ['11 Nov 2026', 'Refund \u00B7 Tidebound DLC', '+$12.99', 'pending'],
    ['09 Nov 2026', 'Payout to bank \u2022\u2022\u2022\u2022 8842', '-$300.00', 'done']
  ];
  rows.forEach(function (r, i) {
    const y = 116 + i * 50;
    text(table, 'd', r[0], 16, y + 8, { size: 11, weight: 'mono', color: t.muted });
    text(table, 'desc', r[1], 110, y + 7, { size: 12, color: t.text });
    const pos = r[2].indexOf('+') === 0;
    text(table, 'amt', r[2], 0, y + 6, { size: 13, weight: 'semibold', color: pos ? t.success : t.text, width: 744, align: 'RIGHT' });
    if (r[3] === 'pending') chip(table, 560, y + 4, 'Pending', { theme: t, tone: 'warn', w: 58 });
    line(table, 16, y + 40, 728, t.hairline, 1);
  });
  place(s.frame, 'Windows \u00B7 Wallet');
}

function buildCommunity() {
  newPage('09 Community', '#0B0D10');
  const t = C;
  const s = desktopScreen('Community', t, 'PokoX \u2014 Community', 'Community', { menu: 'Community' });
  const c = s.content;

  eyebrow(c, t, 0, 0, 'COMMUNITY');
  text(c, 'title', 'Friends and parties', 0, 16, { style: TY.h1, color: t.text, tracking: -0.5 });
  text(c, 'sub', '42 friends \u00B7 7 online \u00B7 1 party active', 0, 54, { size: 12, color: t.muted });
  btn(c, 1000, 10, 'Add friend', { theme: t, w: 140, h: 34, icon: ICON.plus });

  const list = panel(c, 'friends', 0, 88, 300, 556, { theme: t });
  const search = frame(list, 'search', 12, 12, 276, 30, { fill: t.sunken, radius: 6, stroke: t.border });
  icon(search, 'i', 9, 8, 14, t.faint, ICON.search, { stroke: 2 });
  text(search, 'p', 'Find a friend', 28, 7, { size: 11, color: t.faint });
  text(list, 'online-label', 'ONLINE \u2014 7', 14, 56, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.8 });
  const friends = [
    ['Koi', 'Playing Hollow Choir', 'KO', 'in-game', t.accent],
    ['Mosskid', 'In the store', 'MK', 'browsing', t.success],
    ['Lantern', 'Online \u00B7 idle', 'LN', 'online', t.warn],
    ['Raft_2', 'Playing Ember Grove', 'R2', 'in-game', t.accent],
    ['Sigil', 'Online', 'SG', 'online', t.warn],
    ['Vex', 'Do not disturb', 'VX', 'dnd', t.faint],
    ['Yuki', 'Offline \u00B7 2 h ago', 'YK', 'offline', t.faint]
  ];
  friends.forEach(function (fr, i) {
    const row = frame(list, 'friend/' + fr[0], 8, 74 + i * 48, 284, 44, { radius: 7, fill: i === 0 ? t.raised : null });
    avatar(row, 'av', 8, 6, 32, fr[2], { theme: t, tone: fr[4] });
    ellipse(row, 'status', 32, 30, 9, 9, fr[3] === 'offline' ? t.faint : (fr[3] === 'dnd' ? t.danger : t.success), 1);
    rect(row, 'status-ring', 30, 28, 13, 13, t.panel, { radius: 999 });
    ellipse(row, 'status-dot', 32, 30, 9, 9, fr[3] === 'offline' ? t.faint : (fr[3] === 'dnd' ? t.danger : t.success), 1);
    text(row, 'name', fr[0], 50, 5, { size: 12, weight: 'semibold', color: t.text });
    text(row, 'status-text', fr[1], 50, 22, { size: 10, color: t.faint, width: 200 });
    if (fr[3] === 'in-game') chip(row, 236, 11, 'Join', { theme: t, tone: 'accent', w: 40 });
  });

  const chat = panel(c, 'chat', 324, 88, 520, 556, { theme: t });
  avatar(chat, 'av', 16, 14, 36, 'KO', { theme: t });
  text(chat, 'name', 'Koi', 62, 14, { size: 13, weight: 'semibold', color: t.text });
  text(chat, 'status', 'Playing Hollow Choir \u00B7 42 min', 62, 32, { size: 10, color: t.success });
  iconBtn(chat, 424, 16, 28, ['<path d="M23 7l-7 5 7 5V7z" />', '<rect x="1" y="5" width="15" height="14" rx="2" />'], { theme: t });
  iconBtn(chat, 458, 16, 28, ICON.sliders, { theme: t });
  line(chat, 0, 60, 520, t.hairline, 1);

  const msgs = [
    { who: 'Koi', me: false, lines: ['bell room is open, need a fourth'], time: '13:58' },
    { who: 'RaftTheCrab', me: true, lines: ['give me 2 minutes, patching'], time: '13:59' },
    { who: 'Koi', me: false, lines: ['bring the tideglass, the third phase eats fire damage'], time: '13:59' },
    { who: 'Mosskid', me: false, lines: ['I can tank if you want to run support'], time: '14:00' },
    { who: 'RaftTheCrab', me: true, lines: ['deal. forming the party now'], time: '14:01' }
  ];
  let my = 74;
  msgs.forEach(function (m) {
    const row = frame(chat, 'msg/' + m.time + m.who, 16, my, 488, 54, {});
    if (m.me) {
      const bubble = frame(row, 'bubble', 128, 0, 360, 46, { fill: mix(t.accent, t.panel, 0.8), radius: 10 });
      text(bubble, 'text', m.lines[0], 12, 8, { size: 12, color: t.text, width: 336, lineHeight: 18 });
      text(row, 'meta', 'You \u00B7 ' + m.time, 0, 50, { size: 9, color: t.faint, width: 488, align: 'RIGHT' });
    } else {
      avatar(row, 'av', 0, 2, 28, m.who.substring(0, 2).toUpperCase(), { theme: t, tone: m.who === 'Koi' ? t.accent : t.success });
      text(row, 'who', m.who, 38, 0, { size: 11, weight: 'semibold', color: t.text });
      const bubble = frame(row, 'bubble', 38, 18, 330, 30, { fill: t.raised, radius: 8 });
      text(bubble, 'text', m.lines[0], 10, 6, { size: 11, color: t.text, width: 310 });
      text(row, 'meta', m.time, 0, 50, { size: 9, color: t.faint, width: 400 });
    }
    my += 62;
  });

  const composer = frame(chat, 'composer', 16, 476, 488, 64, {});
  const box = frame(composer, 'input', 0, 0, 388, 44, { fill: t.sunken, radius: 8, stroke: t.border });
  text(box, 'placeholder', 'Message Koi\u2026', 12, 12, { size: 12, color: t.faint });
  icon(box, 'attach', 348, 14, 16, t.faint, ['<path d="M21.44 11.05l-9.19 9.19a6 6 0 0 1-8.49-8.49l9.19-9.19a4 4 0 0 1 5.66 5.66l-9.2 9.19a2 2 0 0 1-2.83-2.83l8.49-8.48" />'], { stroke: 2 });
  btn(composer, 400, 0, 'Send', { theme: t, w: 88, h: 44 });
  text(composer, 'hint', 'Enter to send \u00B7 Shift+Enter for a new line', 0, 50, { size: 9, color: t.faint });

  const right = panel(c, 'party', 868, 88, 296, 268, { theme: t });
  text(right, 'label', 'YOUR PARTY', 16, 14, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.8 });
  text(right, 'count', '3 of 4', 0, 16, { size: 10, weight: 'mono', color: t.muted, width: 264, align: 'RIGHT' });
  [['Koi', 'Ready', 'KO'], ['Mosskid', 'Ready', 'MK'], ['RaftTheCrab', 'Host', 'RC']].forEach(function (p, i) {
    const row = frame(right, 'member/' + p[0], 12, 40 + i * 48, 272, 42, {});
    avatar(row, 'av', 0, 5, 32, p[2], { theme: t, tone: [t.accent, t.success, t.warn][i] });
    text(row, 'n', p[0], 42, 6, { size: 12, weight: 'semibold', color: t.text });
    text(row, 's', p[1], 42, 24, { size: 10, color: i === 2 ? t.accent : t.success });
    icon(row, 'mic', 240, 13, 14, t.muted, ['<path d="M12 1a3 3 0 0 0-3 3v8a3 3 0 0 0 6 0V4a3 3 0 0 0-3-3z" />', '<path d="M19 10v2a7 7 0 0 1-14 0v-2M12 19v4" />'], { stroke: 2 });
  });
  btn(right, 16, 190, 'Invite a fourth', { theme: t, variant: 'secondary', w: 264, h: 34 });
  btn(right, 16, 228, 'Launch Hollow Choir', { theme: t, w: 264, h: 32, state: 'disabled' });

  const profile = panel(c, 'profile', 868, 372, 296, 272, { theme: t });
  const art = frame(profile, 'banner', 0, 0, 296, 72, { radius: 10, clip: true });
  keyart(art, 'a', 0, 0, 296, 72, 'tide', { sunX: 210, sunY: 30, sunR: 14 });
  rect(art, 'scrim', 0, 0, 296, 72, t.black, { opacity: 0.35 });
  avatar(profile, 'av', 16, 46, 52, 'KO', { theme: t, tone: t.accent });
  text(profile, 'n', 'Koi', 80, 84, { size: 16, weight: 'semibold', color: t.text });
  text(profile, 'h', 'koi#2210 \u00B7 joined 2023', 80, 106, { size: 10, color: t.muted });
  [
    ['Games', '184'], ['Achievements', '2,410'], ['Items', '96']
  ].forEach(function (st, i) {
    text(profile, 'v', st[1], 16 + i * 88, 148, { size: 16, weight: 'semibold', color: t.text, width: 80, align: 'CENTER' });
    text(profile, 'k', st[0], 16 + i * 88, 170, { size: 9, weight: 'semibold', color: t.faint, width: 80, align: 'CENTER' });
  });
  line(profile, 16, 194, 264, t.hairline, 1);
  text(profile, 'recent', 'RECENTLY PLAYED TOGETHER', 16, 206, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.7 });
  ['Ember Grove \u00B7 42 h', 'Tidebound \u00B7 12 h'].forEach(function (g, i) {
    text(profile, 'g', g, 16, 226 + i * 20, { size: 11, color: t.muted });
  });
  place(s.frame, 'Windows \u00B7 Community');
}

function buildSettings() {
  newPage('10 Settings', '#0B0D10');
  const t = C;

  function settingsShell(name, active) {
    const s = desktopScreen(name, t, 'PokoX \u2014 Settings', 'Settings', { menu: 'File' });
    const c = s.content;
    eyebrow(c, t, 0, 0, 'SETTINGS');
    text(c, 'title', 'Settings', 0, 16, { style: TY.h1, color: t.text, tracking: -0.5 });
    text(c, 'sub', 'Changes save instantly and sync to your Android device.', 0, 54, { size: 12, color: t.muted });
    const nav = panel(c, 'settings-nav', 0, 88, 232, 560, { theme: t });
    const items = [
      ['Account', ICON.user], ['Security', ICON.lock], ['Appearance', ICON.sliders],
      ['Downloads', ICON.download], ['Privacy', ICON.shield], ['Audio', ICON.message],
      ['Controls', ICON.grid], ['About', ICON.alert]
    ];
    items.forEach(function (it, i) {
      const on = it[0] === active;
      const row = frame(nav, 'sec/' + it[0], 8, 10 + i * 40, 216, 36, { fill: on ? t.raised : null, radius: 6 });
      if (on) rect(row, 'bar', 0, 8, 3, 20, t.accent, { radius: 999 });
      icon(row, 'i', 14, 10, 16, on ? t.accent : t.muted, it[1], { stroke: 2 });
      text(row, 'l', it[0], 40, 8, { size: 12, weight: on ? 'semibold' : 'regular', color: on ? t.text : t.muted });
    });
    const body = frame(c, 'settings-body', 256, 88, 908, 560, {});
    return { s: s, c: c, body: body };
  }

  // Appearance
  const ap = settingsShell('Settings \u2014 Appearance', 'Appearance');
  const b = ap.body;
  text(b, 'title', 'Appearance', 0, 0, { style: TY.h2, color: t.text, tracking: -0.2 });
  text(b, 'sub', 'The chrome follows the 2008 layout language. Only the palette changes.', 0, 30, { size: 12, color: t.muted });

  ['Dark', 'Classic 2008'].forEach(function (th, i) {
    const theme = i === 0 ? C : K;
    const card = frame(b, 'theme/' + th, i * 300, 68, 284, 208, {
      fill: theme.panel, radius: 10, stroke: i === 0 ? C.accent : theme.borderStrong, strokeWeight: i === 0 ? 2 : 1, clip: true
    });
    const mini = frame(card, 'preview', 12, 12, 260, 132, { fill: theme.bg, radius: 6, clip: true });
    rect(mini, 'tb', 0, 0, 260, 14, theme.chrome);
    rect(mini, 'mb', 0, 14, 260, 8, theme.chrome);
    rect(mini, 'nav', 0, 22, 66, 110, theme.chrome);
    [0, 1, 2, 3].forEach(function (n) {
      rect(mini, 'nav-item', 8, 32 + n * 16, 50, 10, n === 0 ? theme.raised : theme.bg, { radius: 3 });
    });
    rect(mini, 'card', 78, 30, 80, 52, theme.panel, { radius: 5, stroke: theme.hairline });
    rect(mini, 'card2', 166, 30, 80, 52, theme.panel, { radius: 5, stroke: theme.hairline });
    rect(mini, 'chip', 78, 92, 52, 14, theme.accent, { radius: 4 });
    rect(mini, 'bar', 78, 116, 168, 6, theme.sunken, { radius: 3 });
    rect(mini, 'bar-fill', 78, 116, 108, 6, theme.accent, { radius: 3 });
    text(card, 'name', th, 12, 152, { size: 13, weight: 'semibold', color: i === 0 ? C.text : K.text });
    text(card, 'desc', i === 0 ? 'Default \u00B7 low glare for long sessions' : 'The original 2008 chrome, warmed up', 12, 172, {
      size: 10, color: i === 0 ? C.muted : K.muted, width: 240
    });
    if (i === 0) chip(card, 212, 152, 'Active', { theme: C, tone: 'accent', w: 58 });
  });

  text(b, 'labels', 'DENSITY', 16, 300, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.8 });
  ['Comfortable', 'Compact'].forEach(function (d, i) {
    const f = frame(b, 'density/' + d, 16 + i * 128, 322, 120, 32, {
      fill: i === 0 ? t.raised : t.panel, radius: 6, stroke: i === 0 ? t.border : t.border, strokeWeight: 1
    });
    text(f, 'l', d, 0, 8, { size: 11, weight: i === 0 ? 'semibold' : 'regular', color: i === 0 ? t.text : t.muted, width: 120, align: 'CENTER' });
  });
  line(b, 0, 376, 908, t.hairline, 1);
  const toggles = [
    ['Classic window chrome', 'Bevel title bars, warmer panels', true],
    ['Window animations', 'Minimise and restore transitions', true],
    ['Reduce motion', 'Disables parallax and animated tickers', false],
    ['Show Exchange ticker', 'Keep the price ribbon under the toolbar', true],
    ['High contrast focus', 'Thicker focus rings for keyboard users', false]
  ];
  toggles.forEach(function (tg, i) {
    const y = 392 + i * 34;
    toggle(b, 0, y, tg[2], { theme: t });
    text(b, 't', tg[0], 52, y + 1, { size: 12, weight: 'semibold', color: t.text });
    text(b, 'd', tg[1], 260, y + 2, { size: 11, color: t.muted });
  });
  place(ap.s.frame, 'Windows \u00B7 Settings \u00B7 Appearance');

  // Account and security
  const ac = settingsShell('Settings \u2014 Account', 'Account');
  const a = ac.body;
  text(a, 'title', 'Account', 0, 0, { style: TY.h2, color: t.text, tracking: -0.2 });
  const prof = panel(a, 'profile', 0, 40, 908, 116, { theme: t });
  avatar(prof, 'av', 18, 20, 64, 'RC', { theme: t, tone: t.accent });
  text(prof, 'name', 'RaftTheCrab', 100, 24, { size: 20, weight: 'semibold', color: t.text, tracking: -0.2 });
  text(prof, 'mail', 'raftthecrab@poko.gg', 100, 50, { size: 12, color: t.muted });
  chip(prof, 100, 74, 'Verified', { theme: t, tone: 'success', w: 62 });
  chip(prof, 170, 74, 'Member since 2023', { theme: t, tone: 'neutral', w: 118 });
  btn(prof, 748, 22, 'Edit profile', { theme: t, variant: 'secondary', w: 120, h: 32 });
  btn(prof, 748, 62, 'Sign out', { theme: t, variant: 'ghost', w: 120, h: 32 });

  text(a, 'sec2', 'DEVICE BINDING', 0, 184, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.8 });
  text(a, 'sec2d', 'Accounts bind to the first device you sign in on. Two changes per year.', 0, 202, { size: 11, color: t.muted });
  [['Raft-PC', 'Windows 11 \u00B7 this device', 'Active now', t.success],
   ['Pixel 9', 'Android 16 \u00B7 bound 14 Oct', 'Allowed', t.muted]].forEach(function (d, i) {
    const row = panel(a, 'device/' + d[0], 0, 226 + i * 58, 908, 50, { theme: t });
    icon(row, 'i', 16, 17, 16, d[3], i === 0 ? ICON.lock : ICON.user, { stroke: 2 });
    text(row, 'n', d[0], 44, 9, { size: 12, weight: 'semibold', color: t.text });
    text(row, 's', d[1], 44, 27, { size: 10, color: t.faint });
    text(row, 'tag', d[2], 0, 17, { size: 11, color: d[3], width: 700, align: 'RIGHT' });
    if (i === 1) btn(row, 760, 9, 'Unbind', { theme: t, variant: 'secondary', w: 76, h: 30 });
  });

  text(a, 'sec3', 'SECURITY', 0, 356, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.8 });
  [['Two-factor authentication', 'App authenticator \u00B7 enabled', true],
   ['Recovery codes', '8 unused codes', true],
   ['Login alerts', 'Email me on new device sign-ins', true]].forEach(function (sg, i) {
    const y = 380 + i * 36;
    toggle(a, 0, y, sg[2], { theme: t });
    text(a, 't', sg[0], 52, y + 1, { size: 12, weight: 'semibold', color: t.text });
    text(a, 'd', sg[1], 300, y + 2, { size: 11, color: t.muted });
  });
  const danger = panel(a, 'danger', 0, 496, 908, 56, {
    theme: t, fill: mix(t.danger, t.panel, 0.9), stroke: t.danger
  });
  text(danger, 't', 'Delete account', 16, 12, { size: 12, weight: 'semibold', color: t.text });
  text(danger, 'd', 'Removes your library access and wallet balance after 30 days.', 16, 30, { size: 10, color: t.muted });
  btn(danger, 0, 12, 'Delete', { theme: t, variant: 'danger', w: 96, h: 32 });
  place(ac.s.frame, 'Windows \u00B7 Settings \u00B7 Account');
}

// ---------- gameplay and overlay ----------

function minimap(parent, t, x, y, size) {
  const m = frame(parent, 'minimap', x, y, size, size, {
    fill: '#0A0D10', radius: 999, stroke: t.borderStrong, strokeWeight: 2, clip: true
  });
  [
    'M10 30 L70 22 L96 46 L92 84 L40 96 L8 70 Z',
    'M70 22 L74 6 L88 4 L96 46 Z',
    'M92 84 L88 108 L56 110 L40 96 Z'
  ].forEach(function (d, i) {
    const node = figma.createNodeFromSvg('<svg xmlns="http://www.w3.org/2000/svg" width="' + size + '" height="' + size +
      '" viewBox="0 0 120 120"><path d="' + d + '" fill="' + ['#1B2A22', '#23342B', '#16221C'][i] +
      '" stroke="#33503F" stroke-width="1"/></svg>');
    node.name = 'terrain';
    node.x = 0;
    node.y = 0;
    m.appendChild(node);
  });
  ellipse(m, 'me', size / 2 - 4, size / 2 - 4, 8, 8, t.accent, 1);
  ellipse(m, 'me-ring', size / 2 - 9, size / 2 - 9, 18, 18, t.accent, 0.25);
  [['KO', 30, 40], ['MK', 74, 66], ['LN', 54, 26]].forEach(function (p, i) {
    ellipse(m, 'ally/' + p[0], p[1], p[2], 8, 8, t.success, 1);
  });
  ellipse(m, 'marker', 84, 30, 6, 6, t.warn, 1);
  rect(m, 'north', size / 2 - 0.5, 4, 1, 10, t.muted, { opacity: 0.7 });
  text(m, 'n', 'N', size / 2 - 4, 2, { size: 8, weight: 'semibold', color: t.muted });
  return m;
}

function hudFrame(parent, t) {
  const hud = frame(parent, 'HUD', 0, 0, W, H, {});
  return hud;
}

function buildGameplay() {
  newPage('11 Gameplay', '#0B0D10');
  const t = C;

  const game = screenBase('In game \u2014 HUD', W, H, t);
  keyart(game, 'viewport', 0, 0, W, H, 'ember', { sunX: 980, sunY: 420, sunR: 190 });
  rect(game, 'grade', 0, 0, W, H, '#0A0C0F', { opacity: 0.18 });
  const hud = hudFrame(game, t);

  // party
  const party = frame(hud, 'party', 24, 24, 268, 152, {});
  [['Koi', 0.82, 'Tideglass'], ['Mosskid', 0.64, 'Warden'], ['Lantern', 0.95, 'Choir']].forEach(function (p, i) {
    const row = frame(party, 'member/' + p[0], 0, i * 48, 268, 44, {
      fill: '#0C0F13B8', radius: 8, stroke: '#FFFFFF14'
    });
    avatar(row, 'av', 6, 6, 32, p[0].substring(0, 2).toUpperCase(), { theme: t, tone: [t.accent, t.success, t.warn][i] });
    text(row, 'n', p[0], 46, 5, { size: 11, weight: 'semibold', color: t.white });
    progress(row, 46, 22, 150, p[1], { color: p[1] < 0.7 ? t.warn : t.success });
    text(row, 'hp', Math.round(p[1] * 100) + '%', 200, 15, { size: 10, weight: 'mono', color: '#D5DBE4' });
    text(row, 'role', p[2], 0, 26, { size: 9, color: '#AAB3C0', width: 260, align: 'RIGHT' });
  });

  // objective
  const obj = frame(hud, 'objective', 470, 18, 500, 54, {
    fill: '#0C0F13C4', radius: 10, stroke: '#FFFFFF1A'
  });
  icon(obj, 'bell', 14, 18, 18, t.warn, ICON.gift, { stroke: 2 });
  text(obj, 't', 'Free the choir bell', 42, 10, { size: 12, weight: 'semibold', color: t.white });
  text(obj, 'd', 'Third phase \u00B7 2 of 3 seals broken', 42, 28, { size: 10, color: '#B9C1CD' });
  progress(obj, 300, 20, 180, 0.66, { color: t.warn });

  // top right status
  const status = frame(hud, 'status', W - 236, 24, 212, 28, {
    fill: '#0C0F13C4', radius: 999, stroke: '#FFFFFF1A'
  });
  ellipse(status, 'dot', 12, 11, 6, 6, t.success, 1);
  text(status, 'ping', '42 ms', 24, 7, { size: 10, weight: 'mono', color: '#D5DBE4' });
  text(status, 'fps', '144 fps', 76, 7, { size: 10, weight: 'mono', color: '#D5DBE4' });
  text(status, 'res', '2560\u00D71440', 134, 7, { size: 10, weight: 'mono', color: '#9BA3AF' });
  minimap(hud, t, W - 194, 62, 160);

  // wallet in-game
  const wallet = frame(hud, 'wallet', W - 236, 232, 212, 40, {
    fill: '#0C0F13C4', radius: 8, stroke: '#FFFFFF1A'
  });
  icon(wallet, 'i', 10, 12, 16, t.accent, ICON.wallet, { stroke: 2 });
  text(wallet, 'v', '$248.10', 34, 9, { size: 13, weight: 'semibold', color: t.white });
  text(wallet, 'cr', '1,240 CRED', 0, 11, { size: 10, weight: 'mono', color: '#9BA3AF', width: 198, align: 'RIGHT' });

  // crosshair
  const cross = frame(hud, 'crosshair', W / 2 - 14, H / 2 - 14, 28, 28, {});
  rect(cross, 'h', 0, 13, 9, 2, t.white, { opacity: 0.85 });
  rect(cross, 'h2', 19, 13, 9, 2, t.white, { opacity: 0.85 });
  rect(cross, 'v', 13, 0, 2, 9, t.white, { opacity: 0.85 });
  rect(cross, 'v2', 13, 19, 2, 9, t.white, { opacity: 0.85 });

  // abilities
  const bar = frame(hud, 'ability-bar', 460, H - 112, 520, 80, {});
  [['Q', ICON.shield, 0], ['E', ICON.trend, 0], ['R', ICON.gift, 0.42], ['F', ICON.alert, 0]].forEach(function (ab, i) {
    const slot = frame(bar, 'slot/' + ab[0], i * 78, 8, 64, 64, {
      fill: '#0C0F13D0', radius: 9, stroke: i === 2 ? t.accent : '#FFFFFF1A', strokeWeight: i === 2 ? 2 : 1
    });
    icon(slot, 'glyph', 20, 16, 24, ab[3] ? t.faint : t.white, ab[1], { stroke: 2 });
    text(slot, 'key', ab[0], 6, 44, { size: 10, weight: 'semibold', color: '#C9D0DB' });
    if (ab[3]) {
      rect(slot, 'cooldown', 0, 64 - 64 * ab[3], 64, 64 * ab[3], '#000000B0', { radius: 9 });
      text(slot, 'cd', '4.2', 0, 24, { size: 14, weight: 'semibold', color: t.white, width: 64, align: 'CENTER' });
    }
  });
  const hp = frame(hud, 'vitals', 460, H - 24, 520, 20, {});
  rect(hp, 'hp-track', 0, 6, 300, 8, '#0C0F13D0', { radius: 999 });
  rect(hp, 'hp', 0, 6, 246, 8, t.success, { radius: 999 });
  text(hp, 'hp-n', '246 / 300', 310, 2, { size: 9, weight: 'mono', color: '#D5DBE4' });
  rect(hp, 'sh-track', 400, 6, 120, 8, '#0C0F13D0', { radius: 999 });
  rect(hp, 'sh', 400, 6, 78, 8, t.accent, { radius: 999 });

  // chat feed
  const feed = frame(hud, 'chat-feed', 24, H - 170, 380, 146, {});
  [['Koi', 'bell is up, north side'], ['Mosskid', 'tanking the add'], ['Lantern', 'two seals left']].forEach(function (m, i) {
    const row = frame(feed, 'line/' + i, 0, i * 24, 380, 22, {
      fill: '#0C0F13A8', radius: 5
    });
    text(row, 't', m[0], 8, 3, { size: 10, weight: 'semibold', color: i === 0 ? t.accent : '#9FB4FF' });
    text(row, 'm', m[1], 66, 3, { size: 10, color: '#D5DBE4' });
  });

  // quests
  const quests = frame(hud, 'quests', W - 292, H - 220, 268, 192, {
    fill: '#0C0F13A8', radius: 8, stroke: '#FFFFFF14'
  });
  text(quests, 'label', 'QUESTS', 12, 10, { size: 9, weight: 'semibold', color: '#9BA3AF', tracking: 0.8 });
  [['Free the choir bell', '2 / 3 seals', true], ['Recover the tideglass', '1 / 2 shards', true], ['Speak to the warden', 'Complete', false]].forEach(function (q, i) {
    const y = 32 + i * 44;
    ellipse(quests, 'b', 12, y + 4, 6, 6, q[2] ? t.warn : t.success, 1);
    text(quests, 't', q[0], 26, y, { size: 11, weight: 'semibold', color: q[2] ? t.white : '#9BA3AF' });
    text(quests, 's', q[1], 26, y + 16, { size: 10, color: '#AAB3C0' });
  });

  // invite toast
  const toast = frame(hud, 'toast', W / 2 - 170, 84, 340, 56, {
    fill: '#14171CD8', radius: 10, stroke: '#FFFFFF1F', shadow: 0.5
  });
  avatar(toast, 'av', 10, 10, 36, 'KO', { theme: t });
  text(toast, 't', 'Koi invited you to a party', 56, 10, { size: 12, weight: 'semibold', color: t.white });
  text(toast, 'd', 'Hollow Choir \u00B7 3 of 4', 56, 30, { size: 10, color: '#AAB3C0' });
  btn(toast, 244, 14, 'Join', { theme: t, w: 84, h: 28 });
  place(game, 'Windows \u00B7 In game \u00B7 HUD');

  // pause menu
  const pause = screenBase('In game \u2014 Pause', W, H, t);
  keyart(pause, 'viewport', 0, 0, W, H, 'ember', { sunX: 980, sunY: 420, sunR: 190 });
  rect(pause, 'dim', 0, 0, W, H, t.black, { opacity: 0.62 });
  const menu = frame(pause, 'pause-menu', 470, 150, 500, 600, {
    fill: '#14171C', radius: 12, stroke: '#FFFFFF1F', shadow: 0.6, clip: true
  });
  hgrad(menu, 'head', 0, 0, 500, 96, '#1F242C', '#15181D', true);
  text(menu, 'title', 'Paused', 28, 22, { size: 30, weight: 'bold', color: t.white, tracking: -0.6 });
  text(menu, 'sub', 'Ember Grove \u00B7 Chapter Three \u00B7 42:18', 28, 58, { size: 11, color: '#9BA3AF' });
  [
    ['Resume', ICON.play, 'primary'],
    ['Settings', ICON.sliders, 'secondary'],
    ['Friends', ICON.message, 'secondary'],
    ['Leave world', ICON.exit, 'ghost']
  ].forEach(function (b, i) {
    btn(menu, 28, 124 + i * 58, b[0], { theme: t, variant: b[2], w: 444, h: 46, icon: b[1] });
  });
  line(menu, 28, 380, 444, t.hairline, 1);
  [
    ['Session time', '42:18'], ['Items earned', '6'], ['Memory', '4.2 GB'],
    ['Frame pacing', '144 fps \u00B7 7.1 ms'], ['Wallet', '$248.10']
  ].forEach(function (r, i) {
    text(menu, 'k', r[0], 28, 398 + i * 24, { size: 11, color: t.faint });
    text(menu, 'v', r[1], 0, 398 + i * 24, { size: 11, weight: 'mono', color: '#C9D0DB', width: 444, align: 'RIGHT' });
  });
  text(menu, 'hint', 'Esc to resume \u00B7 F1 for help', 28, 546, { size: 10, color: t.faint });
  place(pause, 'Windows \u00B7 In game \u00B7 pause menu');

  // social overlay
  const overlay = screenBase('Overlay \u2014 friends in game', W, H, t);
  keyart(overlay, 'viewport', 0, 0, W, H, 'tide', { sunX: 300, sunY: 200, sunR: 150 });
  rect(overlay, 'dim', 0, 0, W, H, t.black, { opacity: 0.45 });
  const ov = frame(overlay, 'overlay-panel', W / 2 - 400, 110, 800, 600, {
    fill: '#14171CF2', radius: 12, stroke: '#FFFFFF1F', shadow: 0.6, clip: true
  });
  const ovTop = frame(ov, 'top', 0, 0, 800, 44, { fill: '#1F242C' });
  text(ovTop, 't', 'PokoX overlay', 16, 12, { size: 13, weight: 'semibold', color: t.white });
  text(ovTop, 'hint', 'Shift+Tab to close', 0, 14, { size: 10, color: '#9BA3AF', width: 760, align: 'RIGHT' });
  icon(ovTop, 'x', 764, 14, 16, '#9BA3AF', ICON.close, { stroke: 2 });

  const friends = frame(ov, 'friends', 16, 58, 380, 520, {});
  text(friends, 'label', 'FRIENDS \u2014 7 ONLINE', 0, 0, { size: 9, weight: 'semibold', color: '#9BA3AF', tracking: 0.8 });
  const fr = [
    ['Koi', 'Ember Grove \u00B7 in game', 'Join', true],
    ['Mosskid', 'In menu', 'Invite', false],
    ['Lantern', 'Hollow Choir \u00B7 in game', 'Join', true],
    ['Sigil', 'Online', 'Invite', false]
  ];
  fr.forEach(function (p, i) {
    const row = frame(friends, 'f/' + p[0], 0, 24 + i * 52, 380, 46, { fill: '#101318', radius: 8, stroke: '#FFFFFF12' });
    avatar(row, 'av', 8, 7, 32, p[0].substring(0, 2).toUpperCase(), { theme: t, tone: i % 2 ? t.success : t.accent });
    text(row, 'n', p[0], 48, 6, { size: 12, weight: 'semibold', color: t.white });
    text(row, 's', p[1], 48, 24, { size: 10, color: '#9BA3AF' });
    btn(row, 300, 9, p[2], { theme: t, variant: p[3] ? 'primary' : 'secondary', w: 68, h: 28 });
  });

  const chat = frame(ov, 'chat', 412, 58, 372, 520, {});
  text(chat, 'label', 'MESSAGE KOI', 0, 0, { size: 9, weight: 'semibold', color: '#9BA3AF', tracking: 0.8 });
  const thread = frame(chat, 'thread', 0, 24, 372, 400, {});
  [
    ['Koi', 'third phase is up, bell north', false],
    ['You', 'on my way', true],
    ['Koi', 'watch the seals', false]
  ].forEach(function (m, i) {
    const y = i * 60;
    const me = m[2];
    const bubble = frame(thread, 'b/' + i, me ? 100 : 0, y, 272, 48, {
      fill: me ? mix(t.accent, '#14171C', 0.6) : '#101318', radius: 8
    });
    text(bubble, 'who', m[0], 10, 6, { size: 9, weight: 'semibold', color: me ? t.accentInk : '#9BA3AF' });
    text(bubble, 't', m[1], 10, 22, { size: 11, color: t.white, width: 250 });
  });
  const inp = frame(chat, 'composer', 0, 436, 372, 40, { fill: '#101318', radius: 8, stroke: '#FFFFFF1A' });
  text(inp, 'p', 'Reply to Koi\u2026', 12, 10, { size: 12, color: '#6F7783' });
  btn(chat, 284, 436, 'Send', { theme: t, w: 88, h: 40 });
  text(chat, 'note', 'Overlay renders above the game and pauses nothing.', 0, 490, { size: 10, color: '#6F7783' });
  place(overlay, 'Windows \u00B7 In game \u00B7 social overlay');
}

// ---------- system states ----------

function skeletonBlock(parent, t, x, y, w, h, r) {
  return rect(parent, 'skeleton', x, y, w, h, t.raised, { radius: r === undefined ? 6 : r, opacity: 0.7 });
}

function buildStates() {
  newPage('12 States', '#0B0D10');
  const t = C;

  // Loading
  const load = desktopScreen('Loading', t, 'PokoX \u2014 Loading library', 'Library');
  const lc = load.content;
  skeletonBlock(lc, t, 0, 0, 118, 12);
  skeletonBlock(lc, t, 0, 24, 320, 30);
  skeletonBlock(lc, t, 0, 66, 240, 12);
  skeletonBlock(lc, t, 0, 98, 1164, 214, 12);
  [0, 1, 2, 3].forEach(function (i) {
    skeletonBlock(lc, t, i * 297, 342, 273, 292, 10);
  });
  skeletonBlock(lc, t, 0, 660, 1164, 62, 8);
  text(lc, 'msg', 'Loading your library\u2026', 0, 640, { size: 11, color: t.faint, width: 1164, align: 'CENTER' });
  const spinner = frame(lc, 'spinner', W / 2 - 12, -100, 24, 24, {});
  place(load.frame, 'Windows \u00B7 Library \u00B7 loading skeleton');

  // Empty
  const empty = desktopScreen('Empty library', t, 'PokoX \u2014 Library', 'Library');
  const ec = empty.content;
  eyebrow(ec, t, 0, 0, 'YOUR LIBRARY');
  text(ec, 'title', 'Nothing installed yet', 0, 16, { style: TY.h1, color: t.text, tracking: -0.5 });
  text(ec, 'sub', 'Games you buy or borrow appear here, ready to launch.', 0, 54, { size: 12, color: t.muted });
  const box = panel(ec, 'empty', 0, 96, 1164, 400, { theme: t });
  const art = frame(box, 'art', 422, 34, 320, 180, { radius: 12, clip: true });
  keyart(art, 'a', 0, 0, 320, 180, 'moss', { sunX: 220, sunY: 60, sunR: 32 });
  ellipse(box, 'spot', 492, 100, 180, 40, t.black, { opacity: 0.25 });
  text(box, 't', 'Your shelf is empty', 0, 232, { size: 24, weight: 'bold', color: t.text, width: 1164, align: 'CENTER', tracking: -0.4 });
  text(box, 'd',
    'Browse 18,402 games in the store, or redeem a key if you already own one.',
    0, 266, { size: 13, color: t.muted, width: 1164, align: 'CENTER' });
  btn(box, 442, 306, 'Browse the store', { theme: t, w: 160, h: 40 });
  btn(box, 618, 306, 'Redeem a key', { theme: t, variant: 'secondary', w: 140, h: 40 });
  text(box, 'hint', 'Tip: wishlist a game to get a notification when it goes on sale.', 0, 362, {
    size: 10, color: t.faint, width: 1164, align: 'CENTER'
  });
  place(empty.frame, 'Windows \u00B7 Library \u00B7 empty state');

  // Error
  const err = desktopScreen('Load error', t, 'PokoX \u2014 Library error', 'Library');
  const rc = err.content;
  const banner = frame(rc, 'error', 0, 0, 1164, 96, { fill: mix(t.danger, t.panel, 0.9), radius: 10, stroke: t.danger });
  icon(banner, 'a', 20, 26, 20, t.danger, ICON.alert, { stroke: 2 });
  text(banner, 't', 'We could not load your library', 52, 20, { size: 16, weight: 'semibold', color: t.text });
  text(banner, 'd', 'The relay did not answer in 15 seconds. Your installed games are safe on disk.', 52, 46, {
    size: 12, color: t.muted, width: 760
  });
  btn(banner, 0, 28, 'Retry', { theme: t, w: 100, h: 36 });
  text(banner, 'code', 'ERR_RELAY_TIMEOUT \u00B7 poko-relay-03', 0, 46, { size: 10, weight: 'mono', color: t.faint, width: 1080, align: 'RIGHT' });
  text(rc, 'offline-title', 'You can still play offline', 0, 120, { style: TY.h2, color: t.text });
  [['Ember Grove', 'ember', 'Installed \u00B7 6.2 GB'], ['Moss Kingdom', 'moss', 'Installed \u00B7 3.1 GB']].forEach(function (g, i) {
    const row = panel(rc, 'offline/' + g[0], 0, 160 + i * 84, 560, 72, { theme: t });
    const art2 = frame(row, 'a', 10, 10, 80, 52, { radius: 6, clip: true });
    keyart(art2, 'k', 0, 0, 80, 52, g[1], { sunX: 56, sunY: 18, sunR: 10 });
    text(row, 'n', g[0], 104, 14, { size: 13, weight: 'semibold', color: t.text });
    text(row, 'm', g[2], 104, 34, { size: 10, color: t.muted });
    btn(row, 440, 20, 'Play', { theme: t, w: 108, h: 32 });
  });
  const detail = panel(rc, 'detail', 588, 120, 576, 272, { theme: t });
  text(detail, 'l', 'WHAT WE TRIED', 16, 14, { size: 9, weight: 'semibold', color: t.faint, tracking: 0.8 });
  [['13:58', 'GET /v1/library \u00B7 15 000 ms timeout'], ['13:58', 'DNS poko-relay-03.poko.gg \u00B7 ok'], ['13:59', 'Fallback relay-02 \u00B7 unavailable'], ['14:00', 'Waiting for you to retry']].forEach(function (r, i) {
    text(detail, 't', r[0], 16, 40 + i * 28, { size: 10, weight: 'mono', color: t.faint });
    text(detail, 'm', r[1], 64, 40 + i * 28, { size: 11, weight: 'mono', color: t.muted });
  });
  btn(detail, 16, 168, 'Open connection settings', { theme: t, variant: 'secondary', w: 220, h: 32 });
  text(detail, 'status', 'Status page \u2197', 0, 176, { size: 11, color: t.accent, width: 540, align: 'RIGHT' });
  text(detail, 'note', 'Next automatic retry in 0:15', 16, 216, { size: 10, color: t.faint });
  place(err.frame, 'Windows \u00B7 Library \u00B7 connection error');

  // Update required
  const upd = desktopScreen('Update required', t, 'PokoX \u2014 Update required', 'Library');
  const uc = upd.content;
  skeletonBlock(uc, t, 0, 24, 320, 30);
  skeletonBlock(uc, t, 0, 76, 1164, 214, 12);
  [0, 1, 2, 3].forEach(function (i) { skeletonBlock(uc, t, i * 297, 320, 273, 292, 10); });
  rect(upd.frame, 'dim', 220, 138, W - 220, 736, t.black, { opacity: 0.55 });
  const dlg = frame(upd.frame, 'dialog', W / 2 - 240, 300, 480, 268, {
    fill: '#171A1F', radius: 12, stroke: '#FFFFFF22', shadow: 0.65, clip: true
  });
  icon(dlg, 'i', 28, 28, 22, t.accent, ICON.download, { stroke: 2 });
  text(dlg, 't', 'Update required', 62, 26, { size: 20, weight: 'semibold', color: t.white, tracking: -0.2 });
  text(dlg, 'd',
    'PokoX 0.9.4 is required to reach the library. The update is 82 MB and takes about a minute on this connection.',
    28, 70, { size: 12, color: t.muted, width: 424, lineHeight: 18 });
  progress(dlg, 28, 128, 424, 0.34, { color: t.accent });
  text(dlg, 'pct', 'Downloading \u00B7 34%', 28, 142, { size: 10, weight: 'mono', color: t.muted });
  text(dlg, 'eta', '1 min 12 s left', 0, 142, { size: 10, weight: 'mono', color: t.faint, width: 452, align: 'RIGHT' });
  btn(dlg, 28, 180, 'Update now', { theme: t, w: 200, h: 40 });
  btn(dlg, 240, 180, 'Remind me later', { theme: t, variant: 'secondary', w: 212, h: 40 });
  text(dlg, 'note', 'Playing offline games stays available while updating.', 28, 234, { size: 10, color: t.faint });
  place(upd.frame, 'Windows \u00B7 Update required');

  // Maintenance
  const maint = screenBase('Maintenance', W, H, t);
  keyart(maint, 'art', 0, 0, W, H, 'ice', { sunX: 1080, sunY: 220, sunR: 120 });
  rect(maint, 'dim', 0, 0, W, H, t.sky, { opacity: 0.55 });
  const box2 = frame(maint, 'panel', W / 2 - 300, 250, 600, 340, {
    fill: '#14171CE8', radius: 14, stroke: '#FFFFFF1A', shadow: 0.5
  });
  icon(box2, 'i', 32, 34, 24, t.warn, ICON.alert, { stroke: 2 });
  text(box2, 't', 'PokoX is updating the relay', 66, 30, { size: 24, weight: 'bold', color: t.white, tracking: -0.4 });
  text(box2, 'd',
    'The library, store and Exchange are read-only until 14:40 UTC. Installed games keep working offline.',
    32, 82, { size: 13, color: t.muted, width: 536, lineHeight: 20 });
  [['Library', 'read-only'], ['Store', 'read-only'], ['Exchange', 'paused'], ['Installed games', 'available']].forEach(function (r, i) {
    const y = 150 + i * 32;
    ellipse(box2, 'd', 34, y + 6, 6, 6, i === 3 ? t.success : t.warn, 1);
    text(box2, 'k', r[0], 50, y, { size: 12, color: t.text });
    text(box2, 'v', r[1], 0, y, { size: 11, color: t.faint, width: 540, align: 'RIGHT' });
  });
  text(box2, 'eta', 'Back at 14:40 UTC \u00B7 12 minutes', 32, 292, { size: 11, weight: 'mono', color: t.muted });
  place(maint, 'Full screen \u00B7 maintenance');
}
