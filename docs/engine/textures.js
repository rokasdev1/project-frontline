/* Procedural 256x256 GoldSrc / CS 1.6 Texture Array Generator (0 KB image assets!)
   Generates 26 crisp mipmapped, 16x-anisotropic textures on startup in ~35ms:
   0..21 = MapCell TexId (brick, sandstone plaster w/ frieze, arched shuttered windows,
           Warsaw shopfront, limestone, Dust2 X-braced wood crates, burlap sandbags,
           cobblestones, tramcars, marble, etc.)
   22 = Brushed Blued Gunmetal (weapons)
   23 = Polished European Walnut Woodgrain (rifle stocks & pistol grips)
   24 = Tactical Black Leather/Kevlar Glove Weave (first-person hands)
   25 = Military Uniform Wool Cloth (3D soldiers)
*/
export function buildTextureAtlas(gl) {
  const S = 256;
  const LAYERS = 26;
  const cv = document.createElement('canvas');
  cv.width = S; cv.height = S;
  const ctx = cv.getContext('2d', { willReadFrequently: true });

  /* Deterministic fast 2D value noise + fBm for organic CS 1.6 weathering & grain */
  const h2 = (x, y, s) => {
    let n = (Math.imul(x, 374761393) + Math.imul(y, 668265263) ^ Math.imul(s, 1442695041)) | 0;
    n = Math.imul(n ^ (n >>> 13), 1274126177);
    return ((n ^ (n >>> 16)) >>> 0) / 4294967295;
  };
  const vnoise = (x, y, s) => {
    const ix = Math.floor(x), iy = Math.floor(y);
    const fx = x - ix, fy = y - iy;
    const ux = fx * fx * (3 - 2 * fx), uy = fy * fy * (3 - 2 * fy);
    const a = h2(ix & 63, iy & 63, s), b = h2((ix + 1) & 63, iy & 63, s);
    const c = h2(ix & 63, (iy + 1) & 63, s), d = h2((ix + 1) & 63, (iy + 1) & 63, s);
    return a + (b - a) * ux + (c - a) * uy + (a - b - c + d) * ux * uy;
  };
  const fbm = (x, y, s) =>
    vnoise(x, y, s) * 0.55 + vnoise(x * 2, y * 2, s + 7) * 0.30 + vnoise(x * 4, y * 4, s + 19) * 0.15;

  const clamp = (v) => (v < 0 ? 0 : v > 255 ? 255 : v | 0);

  /* Helper: apply organic surface fBm noise + bottom ground grime to current canvas */
  function weather(seed, amp, grimeStrength = 0.25) {
    const img = ctx.getImageData(0, 0, S, S);
    const d = img.data;
    for (let y = 0; y < S; y++) {
      const gy = y / S;
      const grime = gy > 0.72 ? (gy - 0.72) * 3.5 * grimeStrength * 75 : 0;
      for (let x = 0; x < S; x++) {
        const n = (fbm(x * 0.055, y * 0.055, seed) - 0.5) * amp
                + (h2(x, y, seed + 91) - 0.5) * (amp * 0.38);
        const i = (y * S + x) * 4;
        d[i]     = clamp(d[i]     + n - grime);
        d[i + 1] = clamp(d[i + 1] + n - grime * 1.05);
        d[i + 2] = clamp(d[i + 2] + n - grime * 1.15);
      }
    }
    ctx.putImageData(img, 0, 0);
  }

  /* Helper: draw CS 1.6 carved stone decorative frieze band (iconic Dust2 / Warsaw cornice!) */
  function drawCarvedFrieze(y0, h, baseHex, darkHex, hiHex) {
    ctx.fillStyle = baseHex;
    ctx.fillRect(0, y0, S, h);
    ctx.fillStyle = hiHex;
    ctx.fillRect(0, y0, S, 2);
    ctx.fillStyle = darkHex;
    ctx.fillRect(0, y0 + h - 3, S, 3);
    for (let x = 0; x < S; x += 16) {
      ctx.fillStyle = darkHex;
      ctx.fillRect(x + 2, y0 + 4, 11, h - 9);
      ctx.fillStyle = hiHex;
      ctx.fillRect(x + 4, y0 + 5, 7, h - 12);
      ctx.fillStyle = baseHex;
      ctx.fillRect(x + 5, y0 + 6, 5, h - 14);
    }
  }

  /* Helper: draw ornate arched dark-wood shuttered window (straight out of CS 1.6 screenshots!) */
  function drawArchedWindow(cx, wy, ww, wh, stoneHi, stoneDk, withCurtain) {
    const r = ww * 0.5;
    const archY = wy + r * 0.65;
    /* Outer carved stone surround */
    ctx.fillStyle = stoneHi;
    ctx.beginPath();
    ctx.arc(cx, archY, r + 7, Math.PI, 0);
    ctx.lineTo(cx + r + 7, wy + wh + 6);
    ctx.lineTo(cx - r - 7, wy + wh + 6);
    ctx.closePath();
    ctx.fill();

    /* Deep recessed dark shadow */
    ctx.fillStyle = '#201b17';
    ctx.beginPath();
    ctx.arc(cx, archY, r, Math.PI, 0);
    ctx.lineTo(cx + r, wy + wh);
    ctx.lineTo(cx - r, wy + wh);
    ctx.closePath();
    ctx.fill();

    /* Glass or dark plank interior */
    ctx.save();
    ctx.beginPath();
    ctx.arc(cx, archY, r - 4, Math.PI, 0);
    ctx.lineTo(cx + r - 4, wy + wh - 3);
    ctx.lineTo(cx - r - 4 + 8, wy + wh - 3);
    ctx.closePath();
    ctx.clip();

    const grad = ctx.createLinearGradient(cx - r, wy, cx + r, wy + wh);
    if (withCurtain) {
      grad.addColorStop(0, '#3a4854');
      grad.addColorStop(0.5, '#253038');
      grad.addColorStop(1, '#151b20');
    } else {
      grad.addColorStop(0, '#4f4338');
      grad.addColorStop(1, '#2b231d');
    }
    ctx.fillStyle = grad;
    ctx.fillRect(cx - r, wy - 4, ww, wh + 8);

    /* Diagonal sky reflection streaks or vertical wood shutter planks */
    if (withCurtain) {
      ctx.fillStyle = 'rgba(185,205,220,0.16)';
      ctx.beginPath();
      ctx.moveTo(cx - r, wy + 24);
      ctx.lineTo(cx + r, wy - 8);
      ctx.lineTo(cx + r, wy + 18);
      ctx.lineTo(cx - r, wy + 50);
      ctx.fill();
      /* Mullion crossbars */
      ctx.fillStyle = '#c8c0ae';
      ctx.fillRect(cx - 2, wy, 4, wh);
      ctx.fillRect(cx - r, wy + wh * 0.44, ww, 4);
      ctx.fillRect(cx - r, wy + wh * 0.72, ww, 3);
    } else {
      ctx.fillStyle = 'rgba(0,0,0,0.32)';
      for (let px = cx - r; px < cx + r; px += 9) ctx.fillRect(px, wy, 2, wh);
      ctx.fillRect(cx - r, wy + wh * 0.5, ww, 4);
    }
    ctx.restore();

    /* Heavy projecting stone sill + drop shadow */
    ctx.fillStyle = stoneHi;
    ctx.fillRect(cx - r - 10, wy + wh, ww + 20, 7);
    ctx.fillStyle = stoneDk;
    ctx.fillRect(cx - r - 10, wy + wh + 7, ww + 20, 5);
  }

  function genBrick(seed, br, bg, bb, damaged) {
    ctx.fillStyle = '#6e685e';
    ctx.fillRect(0, 0, S, S);
    const bh = 16, bw = 32;
    for (let row = 0; row < S / bh; row++) {
      const off = (row & 1) ? 16 : 0;
      for (let col = -1; col <= S / bw; col++) {
        const x = col * bw + off, y = row * bh;
        const v = (h2(col + 99, row, seed) - 0.5) * 34;
        const r = clamp(br + v), g = clamp(bg + v * 0.65), b = clamp(bb + v * 0.5);
        ctx.fillStyle = `rgb(${r},${g},${b})`;
        ctx.fillRect(x + 2, y + 2, bw - 3, bh - 3);
        ctx.fillStyle = 'rgba(255,240,220,0.16)';
        ctx.fillRect(x + 2, y + 2, bw - 3, 2);
        ctx.fillStyle = 'rgba(0,0,0,0.24)';
        ctx.fillRect(x + 2, y + bh - 2, bw - 3, 2);
      }
    }
    if (damaged) {
      for (let k = 0; k < 5; k++) {
        const px = h2(k, 1, seed + 5) * S, py = h2(k, 2, seed + 5) * S * 0.75;
        ctx.fillStyle = 'rgba(28,24,22,0.72)';
        ctx.beginPath(); ctx.arc(px, py, 12 + (k % 3) * 7, 0, Math.PI * 2); ctx.fill();
      }
    }
    weather(seed, 28, 0.38);
  }

  function genSandstonePlaster(seed, r, g, b, withFrieze) {
    ctx.fillStyle = `rgb(${r},${g},${b})`;
    ctx.fillRect(0, 0, S, S);
    /* Subtle large sandstone block ashlar courses (authentic CS 1.6 Dust2 / Warsaw stucco feel) */
    const bh = 32, bw = 64;
    for (let row = 0; row < S / bh; row++) {
      const off = (row & 1) ? 32 : 0;
      for (let col = -1; col <= S / bw; col++) {
        const x = col * bw + off, y = row * bh;
        const dv = (h2(col + 17, row, seed) - 0.5) * 20;
        ctx.fillStyle = `rgb(${clamp(r + dv)},${clamp(g + dv)},${clamp(b + dv * 0.9)})`;
        ctx.fillRect(x + 1, y + 1, bw - 2, bh - 2);
        ctx.fillStyle = 'rgba(255,250,235,0.12)';
        ctx.fillRect(x + 1, y + 1, bw - 2, 2);
        ctx.fillStyle = 'rgba(52,42,30,0.18)';
        ctx.fillRect(x + 1, y + bh - 2, bw - 2, 2);
      }
    }
    if (withFrieze) {
      drawCarvedFrieze(4, 20, `rgb(${clamp(r - 6)},${clamp(g - 8)},${clamp(b - 10)})`,
        `rgb(${clamp(r - 58)},${clamp(g - 56)},${clamp(b - 52)})`,
        `rgb(${clamp(r + 28)},${clamp(g + 26)},${clamp(b + 20)})`);
      drawCarvedFrieze(S - 26, 20, `rgb(${clamp(r - 10)},${clamp(g - 12)},${clamp(b - 14)})`,
        `rgb(${clamp(r - 62)},${clamp(g - 60)},${clamp(b - 54)})`,
        `rgb(${clamp(r + 22)},${clamp(g + 20)},${clamp(b + 16)})`);
    }
    /* Occasional chipped plaster patch exposing brick underneath */
    ctx.fillStyle = 'rgba(138,76,56,0.55)';
    ctx.fillRect(42 + (seed % 40), 112, 22, 14);
    weather(seed, 30, 0.30);
  }

  function genCrate(seed) {
    /* Iconic CS 1.6 Dust2 wooden supply crate with thick beveled frame & diagonal X-brace! */
    ctx.fillStyle = '#9c784c';
    ctx.fillRect(0, 0, S, S);
    /* Horizontal recessed slats */
    for (let y = 0; y < S; y += 32) {
      const dv = (h2(y, 1, seed) - 0.5) * 18;
      ctx.fillStyle = `rgb(${clamp(144 + dv)},${clamp(112 + dv)},${clamp(72 + dv)})`;
      ctx.fillRect(22, y + 2, S - 44, 29);
      ctx.fillStyle = 'rgba(30,20,10,0.45)';
      ctx.fillRect(22, y, S - 44, 3);
    }
    /* Thick diagonal X-brace planks */
    ctx.save();
    ctx.strokeStyle = '#b48d5c';
    ctx.lineWidth = 22;
    ctx.beginPath();
    ctx.moveTo(20, 20); ctx.lineTo(S - 20, S - 20);
    ctx.moveTo(S - 20, 20); ctx.lineTo(20, S - 20);
    ctx.stroke();
    ctx.strokeStyle = 'rgba(35,22,10,0.45)';
    ctx.lineWidth = 2;
    ctx.strokeRect(22, 22, S - 44, S - 44);
    ctx.restore();
    /* Outer heavy timber perimeter border */
    ctx.fillStyle = '#bd9662';
    ctx.fillRect(0, 0, S, 24); ctx.fillRect(0, S - 24, S, 24);
    ctx.fillRect(0, 0, 24, S); ctx.fillRect(S - 24, 0, 24, S);
    /* Crisp inner shadow + highlight bevel */
    ctx.strokeStyle = 'rgba(255,244,215,0.30)'; ctx.lineWidth = 3;
    ctx.strokeRect(2, 2, S - 4, S - 4);
    ctx.strokeStyle = 'rgba(28,18,10,0.55)'; ctx.lineWidth = 4;
    ctx.strokeRect(24, 24, S - 48, S - 48);
    /* Iron corner nail heads */
    ctx.fillStyle = '#36322e';
    for (const [nx, ny] of [[12,12],[S-12,12],[12,S-12],[S-12,S-12],[S/2,12],[S/2,S-12]]) {
      ctx.beginPath(); ctx.arc(nx, ny, 3.2, 0, Math.PI * 2); ctx.fill();
    }
    weather(seed, 24, 0.20);
  }

  const allPixels = new Uint8Array(S * S * 4 * LAYERS);
  const uploadLayer = (idx) => {
    const img = ctx.getImageData(0, 0, S, S).data;
    allPixels.set(img, idx * S * S * 4);
  };

  /* 0: TEX_BRICK_RED */
  genBrick(101, 152, 74, 56, false); uploadLayer(0);
  /* 1: TEX_PLASTER_OCHRE (Warm Dust2/Warsaw weathered ochre w/ carved frieze!) */
  genSandstonePlaster(102, 198, 170, 128, true); uploadLayer(1);
  /* 2: TEX_PLASTER_CREAM */
  genSandstonePlaster(103, 206, 194, 168, true); uploadLayer(2);
  /* 3: TEX_BRICK_DAMAGED */
  genBrick(104, 134, 68, 54, true); uploadLayer(3);
  /* 4: TEX_SHOPFRONT */
  genSandstonePlaster(105, 184, 162, 132, false);
  ctx.fillStyle = '#243026'; ctx.fillRect(8, 14, S - 16, 44);
  ctx.strokeStyle = '#c8b26a'; ctx.lineWidth = 3; ctx.strokeRect(12, 18, S - 24, 36);
  ctx.fillStyle = '#ece0bc'; ctx.font = 'bold 21px Georgia,serif'; ctx.textAlign = 'center';
  ctx.fillText('SKLEP WARSZAWA', S / 2, 43);
  drawArchedWindow(88, 76, 118, 142, '#d8ccb4', '#564c3e', true);
  ctx.fillStyle = '#48301e'; ctx.fillRect(166, 80, 74, 176);
  ctx.fillStyle = '#2a343b'; ctx.fillRect(178, 94, 50, 72);
  ctx.fillStyle = '#382416'; ctx.fillRect(178, 178, 50, 66);
  ctx.fillStyle = '#d4ba5e'; ctx.beginPath(); ctx.arc(174, 172, 4.5, 0, Math.PI * 2); ctx.fill();
  weather(105, 18, 0.25); uploadLayer(4);
  /* 5: TEX_TENEMENT_WIN (Twin CS1.6-style arched windows in warm ochre stone!) */
  genSandstonePlaster(106, 192, 168, 132, true);
  drawArchedWindow(66, 52, 82, 150, '#ddd0b6', '#5e503e', true);
  drawArchedWindow(190, 52, 82, 150, '#ddd0b6', '#5e503e', true);
  weather(106, 18, 0.22); uploadLayer(5);
  /* 6: TEX_LIMESTONE */
  genSandstonePlaster(107, 196, 190, 176, true); uploadLayer(6);
  /* 7: TEX_LIMESTONE_WIN */
  genSandstonePlaster(108, 198, 192, 178, true);
  drawArchedWindow(66, 52, 82, 150, '#e6e0d2', '#646058', false);
  drawArchedWindow(190, 52, 82, 150, '#e6e0d2', '#646058', false);
  weather(108, 16, 0.18); uploadLayer(7);
  /* 8: TEX_RAIL_DEPOT */
  genBrick(109, 140, 70, 54, false);
  drawArchedWindow(S / 2, 34, 168, 136, '#b4aa9a', '#484038', true);
  ctx.fillStyle = '#a89f90'; ctx.fillRect(0, 176, S, 14);
  ctx.fillStyle = '#5c544a'; ctx.fillRect(0, 190, S, 5);
  weather(109, 18, 0.28); uploadLayer(8);
  /* 9: TEX_WOOD_DOOR (used for crates & wooden doors!) */
  genCrate(110); uploadLayer(9);
  /* 10: TEX_SANDBAG */
  ctx.fillStyle = '#5c4e38'; ctx.fillRect(0, 0, S, S);
  for (let row = 0; row < 6; row++) {
    const y = row * 44, off = (row & 1) ? 44 : 0;
    for (let col = -1; col < 4; col++) {
      const x = col * 88 + off;
      const g = ctx.createRadialGradient(x + 44, y + 18, 6, x + 44, y + 24, 48);
      g.addColorStop(0, '#cbb482'); g.addColorStop(0.7, '#9c865c'); g.addColorStop(1, '#584a32');
      ctx.fillStyle = g;
      ctx.beginPath(); ctx.roundRect(x + 3, y + 3, 82, 39, 16); ctx.fill();
      ctx.strokeStyle = 'rgba(42,34,22,0.55)'; ctx.lineWidth = 2; ctx.stroke();
    }
  }
  weather(111, 24, 0.25); uploadLayer(10);
  /* 11: TEX_BARRICADE */
  genCrate(112);
  ctx.fillStyle = '#4c4a48';
  ctx.fillRect(0, S - 46, S, 46);
  weather(112, 26, 0.35); uploadLayer(11);
  /* 12: TEX_RUBBLE */
  ctx.fillStyle = '#625a50'; ctx.fillRect(0, 0, S, S);
  for (let i = 0; i < 160; i++) {
    const x = h2(i, 1, 113) * S, y = h2(i, 2, 113) * S;
    const w = 12 + h2(i, 3, 113) * 26, h = 8 + h2(i, 4, 113) * 18;
    const cols = ['#8e5240', '#9c9486', '#54504a', '#786048'];
    ctx.fillStyle = cols[i & 3];
    ctx.fillRect(x, y, w, h);
    ctx.strokeStyle = 'rgba(0,0,0,0.35)'; ctx.strokeRect(x, y, w, h);
  }
  weather(113, 32, 0.35); uploadLayer(12);
  /* 13: TEX_VEHICLE_STEEL */
  ctx.fillStyle = '#4e544d'; ctx.fillRect(0, 0, S, S);
  for (let x = 0; x < S; x += 64) {
    ctx.fillStyle = 'rgba(0,0,0,0.3)'; ctx.fillRect(x, 0, 3, S);
    ctx.fillStyle = 'rgba(255,255,255,0.12)'; ctx.fillRect(x + 3, 0, 2, S);
    for (let y = 16; y < S; y += 32) {
      ctx.fillStyle = '#788078'; ctx.beginPath(); ctx.arc(x + 10, y, 3, 0, Math.PI * 2); ctx.fill();
    }
  }
  weather(114, 24, 0.35); uploadLayer(13);
  /* 14: TEX_TRAM_SIDE */
  ctx.fillStyle = '#cfc096'; ctx.fillRect(0, 0, S, 140);
  ctx.fillStyle = '#9a2c2a'; ctx.fillRect(0, 140, S, 92);
  ctx.fillStyle = '#dfd0a0'; ctx.fillRect(0, 138, S, 7);
  ctx.fillStyle = '#2d2b2a'; ctx.fillRect(0, 232, S, 24);
  for (let x = 14; x < S; x += 62) {
    ctx.fillStyle = '#242c32'; ctx.fillRect(x, 26, 48, 90);
    ctx.strokeStyle = '#524432'; ctx.lineWidth = 4; ctx.strokeRect(x, 26, 48, 90);
  }
  weather(115, 18, 0.25); uploadLayer(14);
  /* 15: TEX_COBBLE (Dusty warm European cobblestones!) */
  ctx.fillStyle = '#48423a'; ctx.fillRect(0, 0, S, S);
  const cs = 32;
  for (let row = 0; row < S / cs; row++) {
    const off = (row & 1) ? 16 : 0;
    for (let col = -1; col <= S / cs; col++) {
      const x = col * cs + off, y = row * cs;
      const dv = (h2(col + 31, row, 116) - 0.5) * 28;
      const g = ctx.createRadialGradient(x + 12, y + 12, 2, x + 16, y + 16, 19);
      g.addColorStop(0, `rgb(${clamp(146 + dv)},${clamp(138 + dv)},${clamp(124 + dv)})`);
      g.addColorStop(1, `rgb(${clamp(94 + dv)},${clamp(88 + dv)},${clamp(80 + dv)})`);
      ctx.fillStyle = g;
      ctx.beginPath(); ctx.roundRect(x + 2, y + 2, cs - 4, cs - 4, 6); ctx.fill();
    }
  }
  weather(116, 26, 0.0); uploadLayer(15);
  /* 16: TEX_SIDEWALK */
  ctx.fillStyle = '#9c9588'; ctx.fillRect(0, 0, S, S);
  ctx.strokeStyle = 'rgba(42,38,34,0.42)'; ctx.lineWidth = 3;
  for (let k = 0; k < S; k += 64) { ctx.strokeRect(k, 0, 64, S); ctx.strokeRect(0, k, S, 64); }
  weather(117, 26, 0.0); uploadLayer(16);
  /* 17: TEX_RAIL_GRAVEL */
  ctx.fillStyle = '#686056'; ctx.fillRect(0, 0, S, S);
  weather(118, 48, 0.0); uploadLayer(17);
  /* 18: TEX_WOOD_FLOOR */
  ctx.fillStyle = '#7c5d3e'; ctx.fillRect(0, 0, S, S);
  for (let y = 0; y < S; y += 32) {
    const dv = (h2(y, 7, 119) - 0.5) * 22;
    ctx.fillStyle = `rgb(${clamp(126 + dv)},${clamp(94 + dv)},${clamp(64 + dv)})`;
    ctx.fillRect(0, y + 2, S, 30);
    ctx.fillStyle = 'rgba(30,18,8,0.45)'; ctx.fillRect(0, y, S, 2);
  }
  weather(119, 20, 0.0); uploadLayer(18);
  /* 19: TEX_MARBLE_FLOOR */
  ctx.fillStyle = '#b8b2a6'; ctx.fillRect(0, 0, S, S);
  ctx.strokeStyle = 'rgba(72,68,62,0.35)'; ctx.lineWidth = 2;
  for (let k = 0; k < S; k += 64) { ctx.strokeRect(k, 0, 64, S); ctx.strokeRect(0, k, S, 64); }
  weather(120, 18, 0.0); uploadLayer(19);
  /* 20: TEX_PLASTER_CEIL */
  ctx.fillStyle = '#9e9688'; ctx.fillRect(0, 0, S, S);
  ctx.strokeStyle = 'rgba(54,50,44,0.35)'; ctx.lineWidth = 4;
  ctx.strokeRect(16, 16, S - 32, S - 32);
  weather(121, 16, 0.0); uploadLayer(20);
  /* 21: TEX_DIRT_CRATER */
  ctx.fillStyle = '#52483c'; ctx.fillRect(0, 0, S, S);
  const cg = ctx.createRadialGradient(S / 2, S / 2, 12, S / 2, S / 2, S * 0.55);
  cg.addColorStop(0, '#221e1a'); cg.addColorStop(0.55, '#463c32'); cg.addColorStop(1, '#706454');
  ctx.fillStyle = cg; ctx.fillRect(0, 0, S, S);
  weather(122, 42, 0.0); uploadLayer(21);

  /* 22: Brushed Blued Gunmetal (fine machined longitudinal sheen!) */
  ctx.fillStyle = '#484d54'; ctx.fillRect(0, 0, S, S);
  for (let y = 0; y < S; y++) {
    const s = (h2(0, y, 201) - 0.5) * 26;
    ctx.fillStyle = `rgba(${s > 0 ? 220 : 12},${s > 0 ? 230 : 14},${s > 0 ? 240 : 18},${Math.abs(s) / 140})`;
    ctx.fillRect(0, y, S, 1);
  }
  weather(201, 14, 0.0); uploadLayer(22);

  /* 23: Polished European Walnut Woodgrain */
  const wimg = ctx.createImageData(S, S);
  for (let y = 0; y < S; y++) {
    for (let x = 0; x < S; x++) {
      const ring = Math.sin((y * 0.16 + fbm(x * 0.02, y * 0.06, 202) * 8.0)) * 0.5 + 0.5;
      const fine = (h2(x, y, 203) - 0.5) * 14;
      const i = (y * S + x) * 4;
      wimg.data[i]     = clamp(104 + ring * 52 + fine);
      wimg.data[i + 1] = clamp(62 + ring * 34 + fine * 0.7);
      wimg.data[i + 2] = clamp(32 + ring * 18 + fine * 0.5);
      wimg.data[i + 3] = 255;
    }
  }
  ctx.putImageData(wimg, 0, 0); uploadLayer(23);

  /* 24: Tactical Black Leather / Carbon Glove Weave */
  ctx.fillStyle = '#26282a'; ctx.fillRect(0, 0, S, S);
  for (let y = 0; y < S; y += 6) {
    for (let x = 0; x < S; x += 6) {
      ctx.fillStyle = ((x + y) % 12 === 0) ? '#323538' : '#1d1f21';
      ctx.fillRect(x, y, 5, 5);
    }
  }
  weather(204, 14, 0.0); uploadLayer(24);

  /* 25: Military Wool Uniform Fabric */
  ctx.fillStyle = '#c8c8c4'; ctx.fillRect(0, 0, S, S);
  weather(205, 22, 0.0); uploadLayer(25);

  /* Upload as a single WebGL2 TEXTURE_2D_ARRAY with hardware mipmaps + 16x Anisotropic Filtering! */
  const texArr = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D_ARRAY, texArr);
  gl.texImage3D(gl.TEXTURE_2D_ARRAY, 0, gl.RGBA8, S, S, LAYERS, 0, gl.RGBA, gl.UNSIGNED_BYTE, allPixels);
  gl.generateMipmap(gl.TEXTURE_2D_ARRAY);
  gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_MIN_FILTER, gl.LINEAR_MIPMAP_LINEAR);
  gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
  gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_WRAP_S, gl.REPEAT);
  gl.texParameteri(gl.TEXTURE_2D_ARRAY, gl.TEXTURE_WRAP_T, gl.REPEAT);
  const aniso = gl.getExtension('EXT_texture_filter_anisotropic') ||
                gl.getExtension('WEBKIT_EXT_texture_filter_anisotropic');
  if (aniso) {
    const maxA = gl.getParameter(aniso.MAX_TEXTURE_MAX_ANISOTROPY_EXT);
    gl.texParameterf(gl.TEXTURE_2D_ARRAY, aniso.TEXTURE_MAX_ANISOTROPY_EXT, Math.min(16, maxA));
  }

  /* Also build soft volumetric radial sprite texture (64x64) for explosions, smoke, shadows & bullet decals */
  const scv = document.createElement('canvas');
  scv.width = 64; scv.height = 64;
  const sctx = scv.getContext('2d');
  const rg = sctx.createRadialGradient(32, 32, 2, 32, 32, 30);
  rg.addColorStop(0.0, 'rgba(255,255,255,1.0)');
  rg.addColorStop(0.35, 'rgba(255,245,220,0.85)');
  rg.addColorStop(0.7, 'rgba(255,220,180,0.28)');
  rg.addColorStop(1.0, 'rgba(255,200,150,0.0)');
  sctx.fillStyle = rg;
  sctx.fillRect(0, 0, 64, 64);

  const spriteTex = gl.createTexture();
  gl.bindTexture(gl.TEXTURE_2D, spriteTex);
  gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGBA, gl.RGBA, gl.UNSIGNED_BYTE, scv);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.LINEAR);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.LINEAR);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
  gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);

  return { texArr, spriteTex };
}
