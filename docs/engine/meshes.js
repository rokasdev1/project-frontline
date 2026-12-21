/* Procedural High-Poly 3D Geometry Builder for Project Frontline WebGL2 (CS 1.6 / GoldSrc style)
   Vertex layout (13 floats): [px, py, pz,  nx, ny, nz,  u, v, texLayer,  r, g, b, spec]
   Coordinate mapping from C11 (wx, wy, wz) -> WebGL (wx, wz, wy).
*/

export class MeshBuilder {
  constructor() {
    this.v = [];
  }

  vert(px, py, pz, nx, ny, nz, u, v, tex, r = 1, g = 1, b = 1, spec = 0.08) {
    this.v.push(px, py, pz, nx, ny, nz, u, v, tex, r, g, b, spec);
  }

  quad(p0, p1, p2, p3, nx, ny, nz, u0, v0, u1, v1, tex, c0, c1, c2, c3, spec = 0.08) {
    const a = c0 || [1, 1, 1], b = c1 || a, c = c2 || a, d = c3 || a;
    this.vert(p0[0], p0[1], p0[2], nx, ny, nz, u0, v0, tex, a[0], a[1], a[2], spec);
    this.vert(p1[0], p1[1], p1[2], nx, ny, nz, u1, v0, tex, b[0], b[1], b[2], spec);
    this.vert(p2[0], p2[1], p2[2], nx, ny, nz, u1, v1, tex, c[0], c[1], c[2], spec);
    this.vert(p0[0], p0[1], p0[2], nx, ny, nz, u0, v0, tex, a[0], a[1], a[2], spec);
    this.vert(p2[0], p2[1], p2[2], nx, ny, nz, u1, v1, tex, c[0], c[1], c[2], spec);
    this.vert(p3[0], p3[1], p3[2], nx, ny, nz, u0, v1, tex, d[0], d[1], d[2], spec);
  }

  /* Smooth tapered frustum / box between Z=z0 and Z=z1 (auto-orders z0<=z1 so winding is ALWAYS outward!) */
  taper(x0, y0, z0, hx0, hy0, x1, y1, z1, hx1, hy1, tex, col = [1, 1, 1], spec = 0.2) {
    if (z1 < z0) {
      let t;
      t = x0; x0 = x1; x1 = t;
      t = y0; y0 = y1; y1 = t;
      t = z0; z0 = z1; z1 = t;
      t = hx0; hx0 = hx1; hx1 = t;
      t = hy0; hy0 = hy1; hy1 = t;
    }
    const p = [
      [x0 - hx0, y0 - hy0, z0], [x0 + hx0, y0 - hy0, z0],
      [x0 + hx0, y0 + hy0, z0], [x0 - hx0, y0 + hy0, z0],
      [x1 - hx1, y1 - hy1, z1], [x1 + hx1, y1 - hy1, z1],
      [x1 + hx1, y1 + hy1, z1], [x1 - hx1, y1 + hy1, z1],
    ];
    const faces = [
      [0, 3, 2, 1], [4, 5, 6, 7], [0, 4, 7, 3],
      [1, 2, 6, 5], [3, 7, 6, 2], [0, 1, 5, 4]
    ];
    for (const [i0, i1, i2, i3] of faces) {
      const a = p[i0], b = p[i1], c = p[i2], d = p[i3];
      const e1x = b[0] - a[0], e1y = b[1] - a[1], e1z = b[2] - a[2];
      const e2x = c[0] - a[0], e2y = c[1] - a[1], e2z = c[2] - a[2];
      let nx = e1y * e2z - e1z * e2y;
      let ny = e1z * e2x - e1x * e2z;
      let nz = e1x * e2y - e1y * e2x;
      const l = Math.hypot(nx, ny, nz) || 1;
      nx /= l; ny /= l; nz /= l;
      this.quad(a, b, c, d, nx, ny, nz, 0, 0, 1, 1, tex, col, col, col, col, spec);
    }
  }

  /* Smooth N-sided cylinder / cone / barrel between ANY two 3D endpoints with smooth vertex normals! */
  tube(ax, ay, az, r0, bx, by, bz, r1, segs, tex, col = [1, 1, 1], spec = 0.5, caps = true) {
    let dx = bx - ax, dy = by - ay, dz = bz - az;
    const len = Math.hypot(dx, dy, dz);
    if (len < 1e-5) return;
    dx /= len; dy /= len; dz /= len;

    const upx = Math.abs(dy) < 0.92 ? 0 : 1, upy = Math.abs(dy) < 0.92 ? 1 : 0, upz = 0;
    let ux = upy * dz - upz * dy, uy = upz * dx - upx * dz, uz = upx * dy - upy * dx;
    const ul = Math.hypot(ux, uy, uz) || 1;
    ux /= ul; uy /= ul; uz /= ul;
    const wx = dy * uz - dz * uy, wy = dz * ux - dx * uz, wz = dx * uy - dy * ux;

    const slope = (r0 - r1) / len;
    const p0 = [], p1 = [], ns = [];
    for (let i = 0; i <= segs; i++) {
      const a = (i / segs) * Math.PI * 2;
      const ca = Math.cos(a), sa = Math.sin(a);
      const rx = ux * ca + wx * sa, ry = uy * ca + wy * sa, rz = uz * ca + wz * sa;
      let nx = rx + dx * slope, ny = ry + dy * slope, nz = rz + dz * slope;
      const nl = Math.hypot(nx, ny, nz) || 1;
      ns.push([nx / nl, ny / nl, nz / nl]);
      p0.push([ax + rx * r0, ay + ry * r0, az + rz * r0]);
      p1.push([bx + rx * r1, by + ry * r1, bz + rz * r1]);
    }
    const vScale = Math.max(0.4, len * 3.0);
    for (let i = 0; i < segs; i++) {
      const u0 = i / segs, u1 = (i + 1) / segs;
      const n0 = ns[i], n1 = ns[i + 1];
      const a = p0[i], b = p0[i + 1], c = p1[i + 1], d = p1[i];
      this.vert(a[0], a[1], a[2], n0[0], n0[1], n0[2], u0, 0, tex, col[0], col[1], col[2], spec);
      this.vert(b[0], b[1], b[2], n1[0], n1[1], n1[2], u1, 0, tex, col[0], col[1], col[2], spec);
      this.vert(c[0], c[1], c[2], n1[0], n1[1], n1[2], u1, vScale, tex, col[0], col[1], col[2], spec);
      this.vert(a[0], a[1], a[2], n0[0], n0[1], n0[2], u0, 0, tex, col[0], col[1], col[2], spec);
      this.vert(c[0], c[1], c[2], n1[0], n1[1], n1[2], u1, vScale, tex, col[0], col[1], col[2], spec);
      this.vert(d[0], d[1], d[2], n0[0], n0[1], n0[2], u0, vScale, tex, col[0], col[1], col[2], spec);
      if (caps) {
        if (r0 > 1e-4) {
          this.vert(ax, ay, az, -dx, -dy, -dz, 0.5, 0.5, tex, col[0], col[1], col[2], spec);
          this.vert(b[0], b[1], b[2], -dx, -dy, -dz, u1, 0.5, tex, col[0], col[1], col[2], spec);
          this.vert(a[0], a[1], a[2], -dx, -dy, -dz, u0, 0.5, tex, col[0], col[1], col[2], spec);
        }
        if (r1 > 1e-4) {
          this.vert(bx, by, bz, dx, dy, dz, 0.5, 0.5, tex, col[0], col[1], col[2], spec);
          this.vert(d[0], d[1], d[2], dx, dy, dz, u0, 0.5, tex, col[0], col[1], col[2], spec);
          this.vert(c[0], c[1], c[2], dx, dy, dz, u1, 0.5, tex, col[0], col[1], col[2], spec);
        }
      }
    }
  }

  /* Smooth UV ellipsoid / dome (heads, steel helmets, spherical bolt knobs, tree canopies!) */
  ellipsoid(cx, cy, cz, rx, ry, rz, rings, segs, tex, col = [1, 1, 1], spec = 0.2, phiStart = 0, phiEnd = Math.PI) {
    for (let r = 0; r < rings; r++) {
      const p0 = phiStart + (r / rings) * (phiEnd - phiStart);
      const p1 = phiStart + ((r + 1) / rings) * (phiEnd - phiStart);
      const sp0 = Math.sin(p0), cp0 = Math.cos(p0);
      const sp1 = Math.sin(p1), cp1 = Math.cos(p1);
      for (let s = 0; s < segs; s++) {
        const t0 = (s / segs) * Math.PI * 2;
        const t1 = ((s + 1) / segs) * Math.PI * 2;
        const pt = (sp, cp, t) => {
          const nx = sp * Math.cos(t), ny = cp, nz = sp * Math.sin(t);
          return [cx + nx * rx, cy + ny * ry, cz + nz * rz, nx, ny, nz];
        };
        const a = pt(sp0, cp0, t0), b = pt(sp0, cp0, t1);
        const c = pt(sp1, cp1, t1), d = pt(sp1, cp1, t0);
        const u0 = s / segs, u1 = (s + 1) / segs, v0 = r / rings, v1 = (r + 1) / rings;
        /* Outward CCW winding: (a, b, c) and (a, c, d) */
        this.vert(a[0], a[1], a[2], a[3], a[4], a[5], u0, v0, tex, col[0], col[1], col[2], spec);
        this.vert(b[0], b[1], b[2], b[3], b[4], b[5], u1, v0, tex, col[0], col[1], col[2], spec);
        this.vert(c[0], c[1], c[2], c[3], c[4], c[5], u1, v1, tex, col[0], col[1], col[2], spec);
        this.vert(a[0], a[1], a[2], a[3], a[4], a[5], u0, v0, tex, col[0], col[1], col[2], spec);
        this.vert(c[0], c[1], c[2], c[3], c[4], c[5], u1, v1, tex, col[0], col[1], col[2], spec);
        this.vert(d[0], d[1], d[2], d[3], d[4], d[5], u0, v1, tex, col[0], col[1], col[2], spec);
      }
    }
  }

  upload(gl) {
    const data = new Float32Array(this.v);
    const vbo = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, vbo);
    gl.bufferData(gl.ARRAY_BUFFER, data, gl.STATIC_DRAW);
    return { vbo, count: data.length / 13 };
  }
}

/* ============================================================================
   1. WARSAW 1939 STATIC 3D WORLD GEOMETRY + BAKED CS 1.6 AMBIENT OCCLUSION
   ============================================================================ */
export function buildWorldMesh(gl, cellsU8, propsF32, propCount) {
  const W = 96, H = 96;
  const mb = new MeshBuilder();

  const cellAt = (x, y) => {
    if (x < 0 || x >= W || y < 0 || y >= H) return null;
    const o = (y * W + x) * 8;
    return {
      kind: cellsU8[o], wallTex: cellsU8[o + 1], upperTex: cellsU8[o + 2],
      floorTex: cellsU8[o + 3], h: cellsU8[o + 4] / 32.0, flags: cellsU8[o + 5],
      light: cellsU8[o + 6] / 255.0
    };
  };
  const isOccluder = (x, y) => {
    const c = cellAt(x, y);
    return c && (c.kind === 1 || c.kind === 2 || c.kind === 4 || c.kind === 5);
  };
  const isTallWall = (x, y) => {
    const c = cellAt(x, y);
    return c && (c.kind === 1 || c.kind === 2 || c.kind === 5);
  };

  /* Helper: emit a textured vertical wall face with baked GoldSrc floor/corner AO! */
  const emitWallFace = (x0, z0, x1, z1, yLo, yHi, nx, nz, lowTex, upTex, baseLit, aoL, aoR) => {
    /* Split into 1.0-unit stories so ground floor shopfronts/bricks transition cleanly into upper windows! */
    let curY = yLo;
    while (curY < yHi - 1e-4) {
      const nextY = Math.min(yHi, Math.floor(curY + 1e-4) + 1.0);
      const tex = (curY < 0.98) ? lowTex : upTex;
      const vBot = 1.0 - (curY - Math.floor(curY + 1e-4));
      const vTop = 1.0 - (nextY - Math.floor(curY + 1e-4));
      const botAO = (curY < 0.05) ? 0.66 : 0.96;
      const topAO = (nextY >= yHi - 0.02 && yHi > 0.9) ? 1.05 : 1.0;
      const c0 = [baseLit * botAO * aoL, baseLit * botAO * aoL, baseLit * botAO * aoL];
      const c1 = [baseLit * botAO * aoR, baseLit * botAO * aoR, baseLit * botAO * aoR];
      const c2 = [baseLit * topAO * aoR, baseLit * topAO * aoR, baseLit * topAO * aoR];
      const c3 = [baseLit * topAO * aoL, baseLit * topAO * aoL, baseLit * topAO * aoL];
      mb.quad([x0, curY, z0], [x1, curY, z1], [x1, nextY, z1], [x0, nextY, z0],
              nx, 0, nz, 0, vBot, 1, vTop, tex, c0, c1, c2, c3, 0.06);
      curY = nextY;
    }
  };

  for (let y = 0; y < H; y++) {
    for (let x = 0; x < W; x++) {
      const c = cellAt(x, y);
      const indoor = (c.flags & 1) !== 0;
      const baseLit = indoor ? 0.72 : (0.86 + c.light * 0.16);

      /* 1. Floor quad (for walkable/open/doorway/window/pillar tiles) with 4-corner baked AO! */
      if (c.kind !== 1) {
        const cornerAO = (dx, dy) => {
          let occ = 0;
          if (isOccluder(x + dx, y)) occ++;
          if (isOccluder(x, y + dy)) occ++;
          if (isOccluder(x + dx, y + dy)) occ++;
          return 1.0 - occ * 0.13;
        };
        const a00 = baseLit * cornerAO(-1, -1), a10 = baseLit * cornerAO(1, -1);
        const a11 = baseLit * cornerAO(1, 1),   a01 = baseLit * cornerAO(-1, 1);
        const fSpec = (c.floorTex === 15 || c.floorTex === 19) ? 0.20 : 0.05;
        mb.quad([x, 0, y], [x, 0, y + 1], [x + 1, 0, y + 1], [x + 1, 0, y],
                0, 1, 0, 0, 0, 1, 1, c.floorTex,
                [a00, a00, a00], [a01, a01, a01], [a11, a11, a11], [a10, a10, a10], fSpec);

        /* Raised gleaming steel tram/railway rails */
        if (c.flags & 8) { /* RAIL_NS */
          for (const rx of [x + 0.23, x + 0.77]) {
            mb.taper(rx, 0.012, y, 0.028, 0.012, rx, 0.012, y + 1, 0.028, 0.012, 22, [0.85, 0.88, 0.92], 1.1);
          }
        }
        if (c.flags & 16) { /* RAIL_EW */
          for (const rz of [y + 0.23, y + 0.77]) {
            mb.quad([x, 0.018, rz - 0.028], [x, 0.018, rz + 0.028], [x + 1, 0.018, rz + 0.028], [x + 1, 0.018, rz - 0.028],
                    0, 1, 0, 0, 0, 1, 1, 22, [0.85, 0.88, 0.92], null, null, null, 1.1);
          }
        }
        /* Indoor coffered ceiling */
        if (indoor) {
          mb.quad([x, 1.0, y], [x + 1, 1.0, y], [x + 1, 1.0, y + 1], [x, 1.0, y + 1],
                  0, -1, 0, 0, 0, 1, 1, 20, [0.68, 0.68, 0.68], null, null, null, 0.04);
        }
      }

      if (c.kind === 0) continue;

      /* 2. Solid Walls, Low Cover, Pillars, Doorways & Windows */
      const h = c.h;
      const dirs = [
        { dx: 0, dy: -1, x0: x + 1, z0: y,     x1: x,     z1: y,     nx: 0,  nz: -1, lx: 1, ly: 0, rx: -1, ry: 0 }, /* North (-Z) */
        { dx: 0, dy:  1, x0: x,     z0: y + 1, x1: x + 1, z1: y + 1, nx: 0,  nz:  1, lx: -1, ly: 0, rx: 1, ry: 0 }, /* South (+Z) */
        { dx: -1, dy: 0, x0: x,     z0: y,     x1: x,     z1: y + 1, nx: -1, nz:  0, lx: 0, ly: -1, rx: 0, ry: 1 }, /* West (-X) */
        { dx:  1, dy: 0, x0: x + 1, z0: y + 1, x1: x + 1, z1: y,     nx: 1,  nz:  0, lx: 0, ly: 1, rx: 0, ry: -1 }  /* East (+X) */
      ];

      if (c.kind === 1 || c.kind === 4) {
        for (const d of dirs) {
          const nb = cellAt(x + d.dx, y + d.dy);
          const nbH = (nb && (nb.kind === 1 || nb.kind === 4)) ? nb.h : 0;
          if (nbH >= h - 0.01) continue;
          const aoL = isTallWall(x + d.dx + d.lx, y + d.dy + d.ly) ? 0.72 : 1.0;
          const aoR = isTallWall(x + d.dx + d.rx, y + d.dy + d.ry) ? 0.72 : 1.0;
          emitWallFace(d.x0, d.z0, d.x1, d.z1, nbH, h, d.nx, d.nz, c.wallTex, c.upperTex, baseLit, aoL, aoR);
        }
        /* Solid 3D Roof / Low-cover Top Cap */
        const topTex = (c.kind === 4) ? c.wallTex : ((c.wallTex === 0 || c.wallTex === 3) ? 12 : 6);
        const topLit = (c.kind === 4) ? 0.98 : 0.78;
        mb.quad([x, h, y], [x, h, y + 1], [x + 1, h, y + 1], [x + 1, h, y],
                0, 1, 0, 0, 0, 1, 1, topTex, [topLit, topLit, topLit], null, null, null, 0.06);
      } else if (c.kind === 3) {
        /* 3D Doorway Lintel [0.84 .. h] + ceiling underside */
        if (h > 0.84) {
          for (const d of dirs) {
            const nb = cellAt(x + d.dx, y + d.dy);
            if (nb && nb.kind === 1 && nb.h >= h - 0.01) continue;
            emitWallFace(d.x0, d.z0, d.x1, d.z1, 0.84, h, d.nx, d.nz, c.wallTex, c.upperTex, baseLit, 0.92, 0.92);
          }
          mb.quad([x, 0.84, y], [x + 1, 0.84, y], [x + 1, 0.84, y + 1], [x, 0.84, y + 1],
                  0, -1, 0, 0, 0, 1, 1, c.wallTex, [0.58, 0.58, 0.58], null, null, null, 0.04);
          mb.quad([x, h, y], [x, h, y + 1], [x + 1, h, y + 1], [x + 1, h, y],
                  0, 1, 0, 0, 0, 1, 1, 6, [0.78, 0.78, 0.78], null, null, null, 0.05);
        }
      } else if (c.kind === 2) {
        /* 3D Window: lower sill [0..0.34] + upper lintel [0.80..h] + stone ledge + side jambs */
        for (const d of dirs) {
          const nb = cellAt(x + d.dx, y + d.dy);
          if (nb && nb.kind === 1 && nb.h >= h - 0.01) continue;
          emitWallFace(d.x0, d.z0, d.x1, d.z1, 0.0, 0.34, d.nx, d.nz, c.wallTex, c.upperTex, baseLit, 0.9, 0.9);
          if (h > 0.80) emitWallFace(d.x0, d.z0, d.x1, d.z1, 0.80, h, d.nx, d.nz, c.wallTex, c.upperTex, baseLit, 0.9, 0.9);
        }
        mb.quad([x, 0.34, y], [x, 0.34, y + 1], [x + 1, 0.34, y + 1], [x + 1, 0.34, y],
                0, 1, 0, 0, 0, 1, 1, 6, [0.95, 0.93, 0.88], null, null, null, 0.08);
        mb.quad([x, 0.80, y], [x + 1, 0.80, y], [x + 1, 0.80, y + 1], [x, 0.80, y + 1],
                0, -1, 0, 0, 0, 1, 1, 6, [0.62, 0.60, 0.56], null, null, null, 0.05);
        mb.quad([x, h, y], [x, h, y + 1], [x + 1, h, y + 1], [x + 1, h, y],
                0, 1, 0, 0, 0, 1, 1, 6, [0.78, 0.78, 0.78], null, null, null, 0.05);
      } else if (c.kind === 5) {
        /* Classical Fluted Limestone Palace Colonnade Pillar (12-sided column + plinth + capital!) */
        mb.taper(x + 0.5, 0.09, y + 0.14, 0.36, 0.09, x + 0.5, 0.09, y + 0.86, 0.36, 0.09, 6, [0.92, 0.90, 0.86], 0.10);
        mb.tube(x + 0.5, 0.18, y + 0.5, 0.27, x + 0.5, h - 0.14, y + 0.5, 0.24, 12, 6, [0.96, 0.94, 0.90], 0.14, true);
        mb.taper(x + 0.5, h - 0.07, y + 0.12, 0.38, 0.07, x + 0.5, h - 0.07, y + 0.88, 0.38, 0.07, 6, [0.98, 0.96, 0.92], 0.12);
      }
    }
  }

  /* 3. Bake static non-destructible architectural props (Crates, Lamps, Trees, Rubble + Overhead Wires!) */
  const lamps = [];
  for (let i = 0; i < propCount; i++) {
    const px = propsF32[i * 4], py = propsF32[i * 4 + 1];
    const kind = propsF32[i * 4 + 2] | 0, s = propsF32[i * 4 + 3];
    if (kind === 3) {
      /* CS 1.6 Dust2 X-Braced Wooden Supply Crate! */
      const hs = 0.32 * s;
      mb.taper(px, hs, py - hs, hs, hs, px, hs, py + hs, hs, hs, 9, [1.0, 0.98, 0.94], 0.12);
    } else if (kind === 0) {
      /* Tall Ornate Warsaw Cast-Iron Streetlamp (keeps overhead wires cleanly above eye-line!) */
      lamps.push([px, py]);
      mb.tube(px, 0.0, py, 0.11, px, 0.42, py, 0.065, 10, 22, [0.42, 0.45, 0.44], 0.55, true);
      mb.tube(px, 0.42, py, 0.042, px, 2.22, py, 0.032, 10, 22, [0.48, 0.50, 0.48], 0.65, true);
      mb.tube(px, 2.22, py, 0.075, px, 2.48, py, 0.118, 8, 2, [1.35, 1.28, 0.96], 0.9, true);
      mb.tube(px, 2.48, py, 0.145, px, 2.58, py, 0.02, 8, 22, [0.35, 0.37, 0.38], 0.6, true);
    } else if (kind === 1) {
      /* Smooth Organic Autumn Warsaw Linden Tree */
      mb.tube(px, 0.0, py, 0.14 * s, px, 1.05 * s, py, 0.08 * s, 10, 23, [0.68, 0.54, 0.42], 0.05, true);
      mb.ellipsoid(px, 1.25 * s, py, 0.62 * s, 0.42 * s, 0.62 * s, 6, 10, 25, [0.38, 0.52, 0.28], 0.04);
      mb.ellipsoid(px + 0.15 * s, 1.58 * s, py - 0.1 * s, 0.48 * s, 0.34 * s, 0.48 * s, 6, 10, 25, [0.54, 0.58, 0.30], 0.04);
      mb.ellipsoid(px - 0.12 * s, 1.82 * s, py + 0.1 * s, 0.34 * s, 0.25 * s, 0.34 * s, 5, 8, 25, [0.76, 0.56, 0.28], 0.04);
    } else if (kind === 2) {
      /* Masonry Rubble Mound */
      mb.ellipsoid(px, 0.04, py, 0.36 * s, 0.18 * s, 0.32 * s, 4, 8, 12, [0.86, 0.82, 0.78], 0.05, 0, Math.PI * 0.55);
      mb.taper(px + 0.12 * s, 0.12 * s, py - 0.14 * s, 0.12 * s, 0.08 * s, px + 0.14 * s, 0.10 * s, py + 0.08 * s, 0.10 * s, 0.07 * s, 0, [0.9, 0.82, 0.78], 0.06);
    }
  }

  /* Delicate CS 1.6 overhead sagging catenary utility wires high above Warsaw avenues! */
  for (let i = 0; i < lamps.length; i++) {
    for (let j = i + 1; j < lamps.length; j++) {
      const dx = lamps[j][0] - lamps[i][0], dy = lamps[j][1] - lamps[i][1];
      const d = Math.hypot(dx, dy);
      if (d > 4.0 && d < 13.5) {
        const segs = 5;
        for (let k = 0; k < segs; k++) {
          const t0 = k / segs, t1 = (k + 1) / segs;
          const sag0 = Math.sin(t0 * Math.PI) * 0.24;
          const sag1 = Math.sin(t1 * Math.PI) * 0.24;
          mb.tube(lamps[i][0] + dx * t0, 2.24 - sag0, lamps[i][1] + dy * t0, 0.0045,
                  lamps[i][0] + dx * t1, 2.24 - sag1, lamps[i][1] + dy * t1, 0.0045,
                  4, 22, [0.22, 0.22, 0.24], 0.2, false);
        }
      }
    }
  }

  return mb.upload(gl);
}

/* ============================================================================
   2. DYNAMIC 3D PROPS (RED CYLINDRICAL EXPLOSIVE BARRELS, FLAGS, GRENADES)
   ============================================================================ */
export function buildPropMeshes(gl) {
  /* Shootable 16-sided crimson explosive fuel barrel with raised rolling hoops & hazard band */
  const barrel = new MeshBuilder();
  barrel.tube(0, 0.0, 0, 0.21, 0, 0.56, 0, 0.21, 16, 22, [0.95, 0.22, 0.18], 0.75, true);
  barrel.tube(0, 0.22, 0, 0.222, 0, 0.34, 0, 0.222, 16, 22, [1.15, 0.92, 0.24], 0.65, true);
  barrel.tube(0, 0.14, 0, 0.225, 0, 0.17, 0, 0.225, 16, 22, [0.35, 0.36, 0.38], 0.85, true);
  barrel.tube(0, 0.40, 0, 0.225, 0, 0.43, 0, 0.225, 16, 22, [0.35, 0.36, 0.38], 0.85, true);
  barrel.tube(0, 0.55, 0, 0.218, 0, 0.58, 0, 0.215, 16, 22, [0.28, 0.29, 0.31], 0.85, true);

  /* Polish & German 3D Objective Flagpoles */
  const makeFlag = (pol) => {
    const f = new MeshBuilder();
    f.tube(0, 0, 0, 0.032, 0, 2.05, 0, 0.024, 10, 22, [0.68, 0.66, 0.62], 0.8, true);
    f.ellipsoid(0, 2.09, 0, 0.05, 0.05, 0.05, 5, 8, 22, [1.1, 0.95, 0.45], 1.2);
    if (pol) {
      f.taper(0.28, 1.88, -0.012, 0.27, 0.10, 0.28, 1.88, 0.012, 0.27, 0.10, 25, [0.96, 0.95, 0.92], 0.08);
      f.taper(0.28, 1.68, -0.012, 0.27, 0.10, 0.28, 1.68, 0.012, 0.27, 0.10, 25, [0.88, 0.18, 0.20], 0.08);
    } else {
      f.taper(0.28, 1.78, -0.012, 0.27, 0.19, 0.28, 1.78, 0.012, 0.27, 0.19, 25, [0.56, 0.64, 0.56], 0.08);
      f.taper(0.28, 1.78, -0.016, 0.06, 0.13, 0.28, 1.78, 0.016, 0.06, 0.13, 25, [0.16, 0.17, 0.18], 0.1);
    }
    return f.upload(gl);
  };

  /* 3D Stielhandgranate / Frag Grenade */
  const grenade = new MeshBuilder();
  grenade.tube(0, -0.10, 0, 0.018, 0, 0.03, 0, 0.020, 8, 23, [0.85, 0.66, 0.44], 0.2, true);
  grenade.tube(0, 0.03, 0, 0.044, 0, 0.12, 0, 0.044, 10, 22, [0.44, 0.52, 0.42], 0.6, true);

  return {
    barrel: barrel.upload(gl),
    flagPol: makeFlag(true),
    flagGer: makeFlag(false),
    grenade: grenade.upload(gl),
  };
}

/* ============================================================================
   3. SCULPTED ARTICULATED 3D SOLDIER MESHES (NO MINECRAFT CUBES!)
      Built from smooth 10-14-sided limbs, contoured torso, sculpted head & domed steel helmets
   ============================================================================ */
export function buildSoldierMeshes(gl) {
  const makeSoldierSet = (isAtk) => {
    const tunic  = isAtk ? [0.46, 0.54, 0.47] : [0.70, 0.63, 0.39];
    const pants  = isAtk ? [0.36, 0.42, 0.40] : [0.58, 0.52, 0.33];
    const helmet = isAtk ? [0.36, 0.40, 0.42] : [0.50, 0.49, 0.30];
    const boot   = isAtk ? [0.18, 0.18, 0.19] : [0.36, 0.25, 0.16];
    const gear   = isAtk ? [0.22, 0.20, 0.18] : [0.44, 0.31, 0.18];
    const accent = isAtk ? [0.84, 0.87, 0.85] : [0.90, 0.24, 0.20];
    const skin   = [0.88, 0.70, 0.56];

    /* Sculpted upper body (pelvis -> waist -> chest -> shoulders -> neck -> head -> domed helmet!) */
    const body = new MeshBuilder();
    /* Tapered torso with waist & broad shoulders */
    body.tube(0, 0.42, 0, 0.115, 0, 0.76, 0, 0.135, 10, 25, tunic, 0.08, true);
    /* Rounded shoulder pads */
    body.ellipsoid(0, 0.72, -0.135, 0.062, 0.056, 0.062, 5, 8, 25, tunic, 0.08);
    body.ellipsoid(0, 0.72,  0.135, 0.062, 0.056, 0.062, 5, 8, 25, tunic, 0.08);
    /* Leather belt + Y-suspenders + field pack + faction collar/armband */
    body.tube(0, 0.45, 0, 0.125, 0, 0.50, 0, 0.125, 10, 24, gear, 0.35, true);
    body.taper(-0.14, 0.62, -0.09, 0.045, 0.11, -0.14, 0.62, 0.09, 0.045, 0.11, 25, gear, 0.12);
    body.tube(0, 0.74, 0, 0.085, 0, 0.78, 0, 0.075, 10, 25, accent, 0.1, true);
    /* Neck + sculpted oval head + brow shadow + true domed metallic WWII helmet! */
    body.tube(0, 0.77, 0, 0.048, 0, 0.83, 0, 0.046, 8, 25, skin, 0.06, true);
    body.ellipsoid(0.01, 0.885, 0, 0.074, 0.084, 0.068, 6, 12, 25, skin, 0.06);
    /* Dark eye/brow visor strip on front of face */
    body.taper(0.065, 0.892, -0.042, 0.014, 0.013, 0.065, 0.892, 0.042, 0.014, 0.013, 24, [0.32, 0.26, 0.22], 0.05);
    if (isAtk) {
      /* M35 Stahlhelm: solid skirt + smooth spherical dome with steel sheen */
      body.tube(0.0, 0.895, 0, 0.104, 0.0, 0.935, 0, 0.094, 14, 22, helmet, 0.85, true);
      body.ellipsoid(0.0, 0.932, 0, 0.096, 0.070, 0.096, 6, 14, 22, helmet, 0.95, 0, Math.PI * 0.54);
    } else {
      /* Polish wz. 31 helmet: broad brim + smooth olive-steel dome */
      body.tube(0.01, 0.912, 0, 0.114, 0.01, 0.938, 0, 0.092, 14, 22, helmet, 0.75, true);
      body.ellipsoid(0.01, 0.935, 0, 0.094, 0.072, 0.094, 6, 14, 22, helmet, 0.85, 0, Math.PI * 0.54);
    }

    /* Sculpted articulated leg (thigh -> knee -> calf -> jackboot) */
    const leg = new MeshBuilder();
    leg.tube(0, 0.0, 0, 0.056, 0, -0.22, 0, 0.046, 8, 25, pants, 0.06, true);
    leg.tube(0, -0.22, 0, 0.044, 0, -0.36, 0, 0.042, 8, 24, boot, 0.35, true);
    leg.taper(0.02, -0.39, -0.04, 0.068, 0.032, 0.02, -0.39, 0.04, 0.068, 0.032, 24, boot, 0.35);

    /* Aiming Arms + Detailed Rifle / SMG */
    const makeArms = (smg) => {
      const a = new MeshBuilder();
      a.tube(0.02, 0.0,  0.14, 0.044, 0.24, -0.04,  0.07, 0.034, 8, 25, tunic, 0.08, true);
      a.tube(0.02, 0.0, -0.14, 0.044, 0.28, -0.04,  0.03, 0.034, 8, 25, tunic, 0.08, true);
      a.ellipsoid(0.25, -0.04, 0.06, 0.032, 0.028, 0.032, 4, 6, 25, skin, 0.05);
      if (smg) {
        a.tube(0.10, -0.02, 0.05, 0.024, 0.42, -0.02, 0.05, 0.014, 8, 22, [0.44, 0.47, 0.50], 0.9, true);
        a.taper(0.29, -0.11, 0.038, 0.015, 0.08, 0.29, -0.11, 0.062, 0.015, 0.08, 22, [0.35, 0.37, 0.40], 0.8);
      } else {
        a.taper(0.04, -0.03, 0.032, 0.22, 0.026, 0.04, -0.03, 0.068, 0.22, 0.026, 23, [0.9, 0.82, 0.72], 0.25);
        a.tube(0.22, -0.01, 0.05, 0.013, 0.56, -0.01, 0.05, 0.010, 8, 22, [0.46, 0.49, 0.52], 1.0, true);
      }
      return a.upload(gl);
    };

    return {
      body: body.upload(gl),
      leg: leg.upload(gl),
      armsRifle: makeArms(false),
      armsSmg: makeArms(true),
    };
  };

  return {
    atk: makeSoldierSet(true),
    def: makeSoldierSet(false),
  };
}

/* ============================================================================
   4. HIGH-POLY TEXTURED 3D FIRST-PERSON WEAPONS + CS 1.6 TACTICAL GLOVED ARMS
      Viewmodel local frame: +X = right, +Y = up, -Z = forward into screen!
   ============================================================================ */
export function buildWeaponMeshes(gl) {
  const skin  = [0.92, 0.74, 0.58];
  const glove = [0.76, 0.78, 0.80]; /* multiplied with dark leather tex 24 */
  const wood  = [1.05, 0.98, 0.90]; /* multiplied with walnut woodgrain tex 23 */
  const bake  = [0.58, 0.36, 0.26];
  const steel = [0.92, 0.96, 1.02]; /* multiplied with brushed blued gunmetal tex 22 */
  const dark  = [0.55, 0.58, 0.62];
  const brass = [1.35, 1.12, 0.46];

  /* Helper: sculpted forearm + fingerless black tactical glove + wrapped fingers (CS 1.6 iconic style!) */
  const addGlovedArm = (mb, sx, sy, sz, hx, hy, hz, thumbSide) => {
    /* Tapered muscular forearm */
    mb.tube(sx, sy, sz, 0.044, hx, hy, hz, 0.032, 12, 25, skin, 0.06, true);
    /* Tactical wrist cuff + black fingerless glove palm */
    mb.tube(hx + (sx - hx) * 0.16, hy + (sy - hy) * 0.16, hz + (sz - hz) * 0.16, 0.035,
            hx, hy, hz, 0.034, 12, 24, glove, 0.30, true);
    mb.ellipsoid(hx, hy, hz - 0.015, 0.033, 0.028, 0.036, 6, 10, 24, glove, 0.28);
    /* Exposed fingertips + articulated thumb wrapping weapon */
    mb.ellipsoid(hx + thumbSide * 0.024, hy + 0.018, hz - 0.022, 0.012, 0.012, 0.022, 4, 6, 25, skin, 0.06);
    mb.ellipsoid(hx - thumbSide * 0.010, hy - 0.008, hz - 0.042, 0.022, 0.014, 0.014, 4, 6, 25, skin, 0.06);
  };

  /* ----- 1. KARABINER 98K / WZ. 29 RIFLE (with animated bolt sub-mesh!) ----- */
  const rfl = new MeshBuilder();
  /* Curved ergonomic walnut buttstock -> slim wrist -> contoured forend -> upper handguard */
  rfl.taper(0, -0.055,  0.34, 0.022, 0.048, 0, -0.026,  0.14, 0.017, 0.024, 23, wood, 0.32);
  rfl.taper(0, -0.026,  0.14, 0.018, 0.024, 0, -0.010, -0.05, 0.023, 0.028, 23, wood, 0.34);
  rfl.taper(0, -0.010, -0.05, 0.022, 0.026, 0,  0.004, -0.34, 0.015, 0.016, 23, wood, 0.34);
  rfl.taper(0,  0.018, -0.06, 0.017, 0.011, 0,  0.016, -0.28, 0.014, 0.009, 23, wood, 0.28);
  /* 16-sided blued-steel receiver + long tapered round steel barrel */
  rfl.tube(0, 0.024,  0.09, 0.018, 0, 0.024, -0.07, 0.018, 16, 22, dark,  1.25, true);
  rfl.tube(0, 0.024, -0.07, 0.013, 0, 0.024, -0.52, 0.009, 16, 22, steel, 1.40, true);
  /* Twin steel barrel bands + bayonet lug + cleaning rod */
  rfl.tube(0, 0.010, -0.19, 0.022, 0, 0.010, -0.215, 0.022, 12, 22, steel, 1.25, true);
  rfl.tube(0, 0.011, -0.32, 0.020, 0, 0.011, -0.355, 0.018, 12, 22, steel, 1.25, true);
  rfl.tube(0, 0.004, -0.34, 0.004, 0, 0.004, -0.47,  0.004, 8,  22, dark,  1.0,  true);
  /* Tangent rear sight + hooded circular front sight + blade */
  rfl.taper(-0.010, 0.041, -0.10, 0.003, 0.007, -0.010, 0.041, -0.15, 0.003, 0.005, 22, dark, 1.0);
  rfl.taper( 0.010, 0.041, -0.10, 0.003, 0.007,  0.010, 0.041, -0.15, 0.003, 0.005, 22, dark, 1.0);
  rfl.tube(0, 0.042, -0.485, 0.013, 0, 0.042, -0.505, 0.013, 12, 22, dark, 1.15, false);
  rfl.taper(0, 0.039, -0.492, 0.002, 0.011, 0, 0.040, -0.498, 0.002, 0.010, 22, steel, 1.1);
  /* Trigger guard + trigger */
  rfl.taper(0, -0.042, 0.09, 0.007, 0.003, 0, -0.042, 0.00, 0.007, 0.003, 22, dark, 1.0);
  /* Gloved tactical arms */
  addGlovedArm(rfl, -0.22, -0.18, 0.06, -0.022, -0.020, -0.18, 1);
  addGlovedArm(rfl,  0.14, -0.18, 0.26,  0.018, -0.042,  0.10, -1);

  /* Animated Kar98k Bolt Sub-Mesh */
  const rflBolt = new MeshBuilder();
  rflBolt.tube(0, 0.026, 0.08, 0.012, 0, 0.026, 0.01, 0.012, 12, 22, [1.25, 1.28, 1.32], 1.5, true);
  rflBolt.tube(0.012, 0.025, 0.045, 0.005, 0.048, 0.008, 0.055, 0.005, 8, 22, [1.25, 1.28, 1.32], 1.5, true);
  rflBolt.ellipsoid(0.051, 0.006, 0.056, 0.012, 0.012, 0.012, 6, 10, 22, [1.3, 1.32, 1.36], 1.6);

  /* ----- 2. MP 38 / PM WZ. 39 MORS SUBMACHINE GUN ----- */
  const smg = new MeshBuilder();
  smg.tube(0, 0.020,  0.15, 0.022, 0, 0.020, -0.18, 0.021, 16, 22, steel, 1.35, true);
  smg.taper(0, 0.041,  0.12, 0.007, 0.004, 0, 0.041, -0.16, 0.006, 0.004, 22, [1.2, 1.22, 1.26], 1.4);
  smg.taper(0, -0.009, 0.12, 0.021, 0.019, 0, -0.006, -0.11, 0.019, 0.017, 23, bake, 0.35);
  smg.taper(0, -0.112, 0.11, 0.016, 0.018, 0, -0.022,  0.075, 0.017, 0.020, 23, bake, 0.35);
  smg.tube(-0.024, -0.024, 0.28, 0.006, -0.020, -0.016, 0.10, 0.006, 8, 22, dark, 1.1, true);
  smg.tube( 0.024, -0.024, 0.28, 0.006,  0.020, -0.016, 0.10, 0.006, 8, 22, dark, 1.1, true);
  /* Slender barrel + muzzle nut + under-barrel resting bar + hooded sight */
  smg.tube(0, 0.020, -0.18, 0.011, 0, 0.020, -0.41, 0.010, 14, 22, dark,  1.35, true);
  smg.tube(0, 0.020, -0.40, 0.015, 0, 0.020, -0.425, 0.014, 14, 22, steel, 1.4,  true);
  smg.taper(0, 0.002, -0.24, 0.005, 0.007, 0, -0.005, -0.37, 0.005, 0.012, 23, bake, 0.35);
  smg.tube(0, 0.038, -0.375, 0.012, 0, 0.038, -0.395, 0.012, 12, 22, dark, 1.2, false);
  smg.taper(0, 0.036, -0.382, 0.002, 0.010, 0, 0.036, -0.388, 0.002, 0.010, 22, steel, 1.2);
  /* Mag housing + 32-round stick magazine + side cocking handle */
  smg.tube(0, -0.035, -0.14, 0.018, 0, 0.008, -0.14, 0.020, 12, 22, dark, 1.2, true);
  smg.taper(0, -0.185, -0.155, 0.011, 0.018, 0, -0.032, -0.140, 0.013, 0.018, 22, dark, 1.15);
  smg.tube(-0.020, 0.020, -0.03, 0.006, -0.054, 0.020, -0.03, 0.009, 10, 22, [1.2, 1.25, 1.3], 1.4, true);
  addGlovedArm(smg, -0.22, -0.19, 0.04, -0.020, -0.038, -0.13, 1);
  addGlovedArm(smg,  0.14, -0.19, 0.24,  0.014, -0.068,  0.09, -1);

  /* ----- 3. P08 LUGER / VIS WZ. 35 PISTOL ----- */
  const pst = new MeshBuilder();
  pst.tube(0, 0.030, -0.05, 0.0125, 0, 0.030, -0.23, 0.0085, 14, 22, steel, 1.45, true);
  pst.taper(0, 0.042, -0.205, 0.003, 0.008, 0, 0.044, -0.222, 0.002, 0.009, 22, dark, 1.2);
  pst.taper(0, 0.022,  0.060, 0.018, 0.018, 0, 0.024, -0.080, 0.016, 0.015, 22, steel, 1.35);
  pst.taper(0, 0.039,  0.055, 0.013, 0.005, 0, 0.036, -0.070, 0.011, 0.004, 22, [1.2, 1.24, 1.3], 1.45);
  /* Toggle-lock side knobs + twin rear iron sights */
  pst.tube(-0.023, 0.032, 0.024, 0.010, 0.023, 0.032, 0.024, 0.010, 12, 22, dark, 1.35, true);
  pst.taper(-0.008, 0.046, 0.048, 0.003, 0.005, -0.008, 0.046, 0.040, 0.003, 0.005, 22, dark, 1.1);
  pst.taper( 0.008, 0.046, 0.048, 0.003, 0.005,  0.008, 0.046, 0.040, 0.003, 0.005, 22, dark, 1.1);
  /* Frame, open trigger guard, angled walnut grip */
  pst.taper(0, 0.004, 0.045, 0.014, 0.010, 0, 0.008, -0.068, 0.012, 0.008, 22, dark, 1.1);
  pst.taper(0, -0.026, 0.005, 0.005, 0.003, 0, -0.026, -0.044, 0.005, 0.003, 22, dark, 1.0);
  pst.taper(0, -0.022, -0.042, 0.005, 0.016, 0, 0.004, -0.048, 0.005, 0.004, 22, dark, 1.0);
  pst.taper(0, -0.095, 0.092, 0.016, 0.022, 0, -0.006, 0.036, 0.016, 0.020, 23, wood, 0.35);
  addGlovedArm(pst,  0.14, -0.22, 0.22,  0.012, -0.052, 0.062, -1);
  addGlovedArm(pst, -0.15, -0.22, 0.20, -0.014, -0.062, 0.052,  1);

  /* ----- 4. MG-134 / CKM-6 SIX-BARREL ROTARY MINIGUN (body + spinning 6-barrel rotor!) ----- */
  const miniBody = new MeshBuilder();
  /* Heavy ribbed cylindrical receiver + rear electric drive motor + bronze end-cap */
  miniBody.tube(0, 0.00, 0.19, 0.066, 0, 0.00, -0.07, 0.060, 16, 22, dark,  1.25, true);
  miniBody.tube(0, 0.030, 0.25, 0.040, 0, 0.030, 0.11, 0.040, 14, 22, steel, 1.35, true);
  miniBody.tube(0, 0.030, 0.275, 0.030, 0, 0.030, 0.245, 0.038, 14, 22, brass, 1.55, true);
  miniBody.tube(0, 0.00, 0.055, 0.070, 0, 0.00, 0.025, 0.070, 16, 22, steel, 1.35, true);
  miniBody.tube(0, 0.00, -0.015, 0.068, 0, 0.00, -0.048, 0.068, 16, 22, steel, 1.35, true);
  /* Iconic top chainsaw carry handle */
  miniBody.tube(0, 0.058,  0.09, 0.009, 0, 0.118,  0.05, 0.009, 10, 22, dark, 1.1, true);
  miniBody.tube(0, 0.058, -0.04, 0.009, 0, 0.118, -0.07, 0.009, 10, 22, dark, 1.1, true);
  miniBody.tube(0, 0.118,  0.06, 0.012, 0, 0.118, -0.08, 0.012, 12, 23, wood, 0.4, true);
  /* Side ammo feed chute + olive rotary drum + gleaming golden brass cartridge belt! */
  miniBody.taper(-0.074, -0.038, 0.04, 0.022, 0.015, -0.050, -0.002, 0.02, 0.018, 0.015, 22, dark, 1.0);
  miniBody.tube(-0.096, -0.074, 0.095, 0.052, -0.096, -0.074, -0.035, 0.052, 14, 25, [0.36, 0.42, 0.30], 0.45, true);
  for (let c = 0; c < 5; c++) {
    const cy = -0.040 + c * 0.011, cx = -0.072 + c * 0.0065;
    miniBody.tube(cx, cy, 0.045, 0.0055, cx, cy, -0.010, 0.0055, 8, 22, brass, 1.6, true);
  }
  /* Left gloved hand holding bottom-left support grip cleanly below the 6 spinning barrels! */
  addGlovedArm(miniBody, -0.26, -0.24, 0.12, -0.048, -0.068, -0.09, 1);

  /* Separate GPU-rotated 6-barrel cluster + 3 circular perforated steel clamp discs! */
  const miniRotor = new MeshBuilder();
  const ringR = 0.035;
  for (let b = 0; b < 6; b++) {
    const a = (b / 6) * Math.PI * 2;
    const bx = Math.cos(a) * ringR, by = Math.sin(a) * ringR;
    const col = (b & 1) ? steel : [1.15, 1.18, 1.24];
    miniRotor.tube(bx, by, -0.06, 0.0105, bx, by, -0.54, 0.0092, 12, 22, col, 1.5, true);
  }
  miniRotor.tube(0, 0, -0.15, 0.050, 0, 0, -0.175, 0.050, 16, 22, dark,  1.3, true);
  miniRotor.tube(0, 0, -0.35, 0.048, 0, 0, -0.375, 0.048, 16, 22, dark,  1.3, true);
  miniRotor.tube(0, 0, -0.49, 0.049, 0, 0, -0.515, 0.049, 16, 22, steel, 1.45, true);

  /* ----- 5. CS 1.6 COMBAT KNIFE / BAYONET (T Melee Slash!) ----- */
  const knife = new MeshBuilder();
  knife.taper(0, 0.004, 0.0, 0.005, 0.022, 0, 0.014, -0.26, 0.001, 0.003, 22, [1.45, 1.50, 1.56], 1.7);
  knife.taper(0, 0.0, 0.015, 0.012, 0.036, 0, 0.0, -0.005, 0.012, 0.036, 22, dark, 1.1);
  knife.tube(0, -0.004, 0.13, 0.016, 0, -0.004, 0.01, 0.018, 12, 24, glove, 0.35, true);
  addGlovedArm(knife,  0.16, -0.16, 0.24,  0.01, -0.01, 0.07, -1);
  addGlovedArm(knife, -0.24, -0.14, 0.14, -0.14, -0.03, -0.06,  1);

  return {
    rifle: rfl.upload(gl),
    rifleBolt: rflBolt.upload(gl),
    smg: smg.upload(gl),
    pistol: pst.upload(gl),
    miniBody: miniBody.upload(gl),
    miniRotor: miniRotor.upload(gl),
    knife: knife.upload(gl),
  };
}
