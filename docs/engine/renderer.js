/* Hardware-Accelerated Native-Resolution WebGL2 Renderer (CS 1.6 / GoldSrc Aesthetic)
   - Full Retina/1080p MSAA (ZERO pixels!)
   - Procedural Painted Volumetric Skybox w/ Cumulus Clouds, Sun Halo & Horizon Ridges
   - 16x Anisotropic 256x256 Texture Array + Baked Vertex AO + Dynamic Explosion/Muzzle Lights
   - Smooth Blinn-Phong Metallic Specular + Soft Volumetric Explosions, Shadows & Bullet Decals
*/
import { buildTextureAtlas } from './textures.js';
import { buildWorldMesh, buildPropMeshes, buildSoldierMeshes, buildWeaponMeshes } from './meshes.js';

/* Compact 4x4 Column-Major Matrix Math */
const mat4 = {
  id: () => new Float32Array([1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1]),
  persp(out, fovyRad, aspect, near, far) {
    const f = 1.0 / Math.tan(fovyRad * 0.5), nf = 1.0 / (near - far);
    out.fill(0);
    out[0] = f / aspect; out[5] = f;
    out[10] = (far + near) * nf; out[11] = -1;
    out[14] = 2 * far * near * nf;
    return out;
  },
  lookAt(out, ex, ey, ez, cx, cy, cz) {
    let zx = ex - cx, zy = ey - cy, zz = ez - cz;
    let l = Math.hypot(zx, zy, zz) || 1; zx /= l; zy /= l; zz /= l;
    let xx = zz, xy = 0, xz = -zx; /* cross((0,1,0), z) */
    l = Math.hypot(xx, xy, xz) || 1; xx /= l; xz /= l;
    const yx = zy * xz - zz * xy, yy = zz * xx - zx * xz, yz = zx * xy - zy * xx;
    out[0]=xx; out[1]=yx; out[2]=zx; out[3]=0;
    out[4]=xy; out[5]=yy; out[6]=zy; out[7]=0;
    out[8]=xz; out[9]=yz; out[10]=zz; out[11]=0;
    out[12]=-(xx*ex + xy*ey + xz*ez);
    out[13]=-(yx*ex + yy*ey + yz*ez);
    out[14]=-(zx*ex + zy*ey + zz*ez);
    out[15]=1;
    return out;
  },
  mul(out, a, b) {
    for (let c = 0; c < 4; c++) {
      const b0=b[c*4], b1=b[c*4+1], b2=b[c*4+2], b3=b[c*4+3];
      out[c*4+0] = a[0]*b0 + a[4]*b1 + a[8]*b2  + a[12]*b3;
      out[c*4+1] = a[1]*b0 + a[5]*b1 + a[9]*b2  + a[13]*b3;
      out[c*4+2] = a[2]*b0 + a[6]*b1 + a[10]*b2 + a[14]*b3;
      out[c*4+3] = a[3]*b0 + a[7]*b1 + a[11]*b2 + a[15]*b3;
    }
    return out;
  },
  trs(out, tx, ty, tz, rx, ry, rz, sx = 1, sy = 1, sz = 1) {
    /* Y * X * Z Euler rotation * Scale + Translation */
    const cy = Math.cos(ry), syr = Math.sin(ry);
    const cx = Math.cos(rx), sxr = Math.sin(rx);
    const cz = Math.cos(rz), szr = Math.sin(rz);
    const m00 = cy * cz + syr * sxr * szr, m01 = -cy * szr + syr * sxr * cz, m02 = syr * cx;
    const m10 = cx * szr,                  m11 = cx * cz,                    m12 = -sxr;
    const m20 = -syr * cz + cy * sxr * szr, m21 = syr * szr + cy * sxr * cz, m22 = cy * cx;
    out[0]=m00*sx; out[1]=m10*sx; out[2]=m20*sx; out[3]=0;
    out[4]=m01*sy; out[5]=m11*sy; out[6]=m21*sy; out[7]=0;
    out[8]=m02*sz; out[9]=m12*sz; out[10]=m22*sz; out[11]=0;
    out[12]=tx; out[13]=ty; out[14]=tz; out[15]=1;
    return out;
  }
};

function compileProg(gl, vsSrc, fsSrc) {
  const mk = (type, src) => {
    const sh = gl.createShader(type);
    gl.shaderSource(sh, src);
    gl.compileShader(sh);
    if (!gl.getShaderParameter(sh, gl.COMPILE_STATUS)) {
      throw new Error(gl.getShaderInfoLog(sh));
    }
    return sh;
  };
  const p = gl.createProgram();
  gl.attachShader(p, mk(gl.VERTEX_SHADER, vsSrc));
  gl.attachShader(p, mk(gl.FRAGMENT_SHADER, fsSrc));
  gl.linkProgram(p);
  if (!gl.getProgramParameter(p, gl.LINK_STATUS)) throw new Error(gl.getProgramInfoLog(p));
  return p;
}

/* ===== SHADER 1: PAINTED CS 1.6 VOLUMETRIC SKYBOX ===== */
const SKY_VS = `#version 300 es
out vec2 v_ndc;
void main() {
  vec2 p = vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1);
  v_ndc = p;
  gl_Position = vec4(p, 0.9999, 1.0);
}`;

const SKY_FS = `#version 300 es
precision highp float;
in vec2 v_ndc;
uniform vec3 u_fwd, u_right, u_up;
uniform float u_tanHalfY, u_aspect, u_time;
out vec4 o_col;

float hash(vec2 p) { return fract(sin(dot(p, vec2(127.1, 311.7))) * 43758.5453); }
float vnoise(vec2 p) {
  vec2 i = floor(p), f = fract(p);
  f = f * f * (3.0 - 2.0 * f);
  return mix(mix(hash(i), hash(i + vec2(1, 0)), f.x),
             mix(hash(i + vec2(0, 1)), hash(i + vec2(1, 1)), f.x), f.y);
}
float fbm(vec2 p) {
  float v = 0.0, a = 0.52;
  for (int i = 0; i < 4; i++) { v += a * vnoise(p); p *= 2.04; a *= 0.48; }
  return v;
}

void main() {
  vec3 rd = normalize(u_fwd + u_right * (v_ndc.x * u_tanHalfY * u_aspect) + u_up * (v_ndc.y * u_tanHalfY));
  float y = clamp(rd.y, 0.0, 1.0);

  /* Crisp CS 1.6 blue-to-warm-sand horizon sky gradient */
  vec3 zenith  = vec3(0.24, 0.40, 0.64);
  vec3 midSky  = vec3(0.56, 0.67, 0.80);
  vec3 horizon = vec3(0.84, 0.80, 0.70);
  vec3 col = mix(horizon, midSky, smoothstep(0.0, 0.28, y));
  col = mix(col, zenith, smoothstep(0.24, 0.88, y));

  /* Dramatic sunlit cumulus cloud deck (matching Dust2 skybox!) */
  vec3 sunDir = normalize(vec3(0.45, 0.34, -0.82));
  if (rd.y > 0.015) {
    vec2 cuv = rd.xz / (rd.y + 0.22) * 1.15 + vec2(u_time * 0.006, 0.0);
    float c1 = fbm(cuv);
    float c2 = fbm(cuv * 2.1 + vec2(2.3, 1.7));
    float cloud = smoothstep(0.43, 0.76, c1 * 0.75 + c2 * 0.25) * smoothstep(0.015, 0.16, rd.y);
    vec3 cLit = mix(vec3(0.76, 0.78, 0.82), vec3(1.0, 0.96, 0.88), clamp(dot(rd, sunDir) * 0.5 + 0.5, 0.0, 1.0));
    vec3 cShd = vec3(0.42, 0.46, 0.54);
    vec3 cCol = mix(cShd, cLit, smoothstep(0.35, 0.80, c2));
    col = mix(col, cCol, cloud * 0.82);
  }

  /* Crisp golden sun disc & soft atmospheric Mie scattering halo */
  float sdot = max(dot(rd, sunDir), 0.0);
  col += vec3(1.0, 0.88, 0.66) * pow(sdot, 14.0) * 0.36;
  col += vec3(1.0, 0.96, 0.86) * smoothstep(0.9991, 0.9996, sdot) * 1.15;

  /* Natural layered distant ridges & hazy skyline (inspired by CS 1.6 mountain skyboxes!) */
  float az = atan(rd.z, rd.x);
  float m1 = 0.025 + 0.075 * fbm(vec2(az * 2.4 + 1.2, 0.8)) + 0.022 * fbm(vec2(az * 7.5, 2.3));
  float m2 = 0.012 + 0.045 * fbm(vec2(az * 3.8 + 4.1, 1.9));
  float mask1 = smoothstep(m1 + 0.005, m1 - 0.004, rd.y);
  float mask2 = smoothstep(m2 + 0.004, m2 - 0.003, rd.y);
  vec3 farRidge  = mix(vec3(0.56, 0.58, 0.62), horizon * 0.92, clamp(rd.y * 6.0 + 0.25, 0.0, 1.0));
  vec3 nearRidge = mix(vec3(0.42, 0.41, 0.39), horizon * 0.78, clamp(rd.y * 8.0 + 0.2, 0.0, 1.0));
  col = mix(col, farRidge, mask1 * 0.72);
  col = mix(col, nearRidge, mask2 * 0.78);

  o_col = vec4(col, 1.0);
}`;

/* ===== SHADER 2: GOLDSRC / CS 1.6 WORLD, SOLDIERS & TEXTURED WEAPONS ===== */
const WORLD_VS = `#version 300 es
layout(location=0) in vec3 a_pos;
layout(location=1) in vec3 a_nrm;
layout(location=2) in vec3 a_uvl;
layout(location=3) in vec4 a_col;

uniform mat4 u_vp;
uniform mat4 u_model;

out vec3 v_wpos;
out vec3 v_wnrm;
out vec3 v_uvl;
out vec4 v_col;

void main() {
  vec4 wp = u_model * vec4(a_pos, 1.0);
  v_wpos = wp.xyz;
  v_wnrm = normalize(mat3(u_model) * a_nrm);
  v_uvl  = a_uvl;
  v_col  = a_col;
  gl_Position = u_vp * wp;
}`;

const WORLD_FS = `#version 300 es
precision highp float;
precision highp sampler2DArray;

in vec3 v_wpos;
in vec3 v_wnrm;
in vec3 v_uvl;
in vec4 v_col;

uniform sampler2DArray u_tex;
uniform vec3 u_camPos;
uniform vec3 u_tint;
uniform int  u_isVM;
uniform int  u_dlightCount;
uniform vec4 u_dlights[6]; /* xyz = pos, w = intensity */

out vec4 o_col;

void main() {
  vec3 tex = texture(u_tex, v_uvl).rgb;
  vec3 albedo = tex * v_col.rgb * u_tint;
  vec3 N = normalize(v_wnrm);
  vec3 V = normalize(u_camPos - v_wpos);

  /* Crisp directional Warsaw golden-morning sun + sky/ground hemisphere fill */
  vec3 sunDir = (u_isVM == 1) ? normalize(vec3(-0.38, 0.78, 0.48)) : normalize(vec3(0.45, 0.78, -0.44));
  float ndl = max(dot(N, sunDir), 0.0);
  vec3 hemi = mix(vec3(0.36, 0.34, 0.30), vec3(0.54, 0.58, 0.66), N.y * 0.5 + 0.5);
  vec3 lit = hemi + vec3(0.92, 0.86, 0.74) * ndl;

  /* Metallic Blinn-Phong specular sheen (gun barrels, steel helmets, brass ammo, rails!) */
  vec3 H = normalize(sunDir + V);
  float spec = pow(max(dot(N, H), 0.0), (u_isVM == 1) ? 36.0 : 24.0) * v_col.a;
  vec3 specCol = vec3(1.0, 0.96, 0.86) * spec * 0.55;

  /* Real-time dynamic warm orange explosion & muzzle-flash point lights */
  vec3 dyn = vec3(0.0);
  if (u_isVM == 1) {
    if (u_dlightCount > 0) dyn += vec3(1.1, 0.72, 0.28) * u_dlights[0].w * (0.45 + 0.55 * max(dot(N, vec3(0,0,-1)), 0.0));
  } else {
    for (int i = 0; i < 6; i++) {
      if (i >= u_dlightCount) break;
      vec3 ld = u_dlights[i].xyz - v_wpos;
      float d2 = dot(ld, ld) + 0.35;
      float att = u_dlights[i].w / (1.0 + d2 * 0.24);
      dyn += vec3(1.15, 0.62, 0.18) * att * (0.35 + 0.65 * max(dot(N, normalize(ld)), 0.0));
    }
  }

  vec3 col = albedo * (lit + dyn) + specCol;

  /* Atmospheric horizon haze on world geometry (keeps distant silhouettes readable like CS 1.6!) */
  if (u_isVM == 0) {
    float dist = length(u_camPos - v_wpos);
    float fog = smoothstep(14.0, 56.0, dist);
    vec3 fogCol = vec3(0.76, 0.74, 0.68);
    col = mix(col, fogCol, fog * 0.82);
  }

  /* Gentle filmic contrast curve so highlights glow without washing out */
  col = col / (col * 0.22 + 0.84);
  o_col = vec4(col, 1.0);
}`;

/* ===== SHADER 3: VOLUMETRIC EXPLOSIONS, SMOKE, SHADOWS, TRACERS & BULLET DECALS ===== */
const FX_VS = `#version 300 es
layout(location=0) in vec3 a_pos;
layout(location=1) in vec2 a_uv;
layout(location=2) in vec4 a_col;

uniform mat4 u_vp;
out vec2 v_uv;
out vec4 v_col;
void main() {
  v_uv = a_uv; v_col = a_col;
  gl_Position = u_vp * vec4(a_pos, 1.0);
}`;

const FX_FS = `#version 300 es
precision mediump float;
in vec2 v_uv;
in vec4 v_col;
uniform sampler2D u_sprite;
out vec4 o_col;
void main() {
  float m = texture(u_sprite, v_uv).a;
  float a = m * v_col.a;
  if (a < 0.015) discard;
  o_col = vec4(v_col.rgb, a);
}`;

export class WebGLRenderer {
  constructor(canvas) {
    this.canvas = canvas;
    const gl = canvas.getContext('webgl2', { antialias: true, alpha: false, powerPreference: 'high-performance' });
    if (!gl) throw new Error('WebGL2 is required');
    this.gl = gl;

    const { texArr, spriteTex } = buildTextureAtlas(gl);
    this.texArr = texArr;
    this.spriteTex = spriteTex;

    this.skyProg   = compileProg(gl, SKY_VS, SKY_FS);
    this.worldProg = compileProg(gl, WORLD_VS, WORLD_FS);
    this.fxProg    = compileProg(gl, FX_VS, FX_FS);

    this.uSky = {
      fwd: gl.getUniformLocation(this.skyProg, 'u_fwd'),
      right: gl.getUniformLocation(this.skyProg, 'u_right'),
      up: gl.getUniformLocation(this.skyProg, 'u_up'),
      tanHalfY: gl.getUniformLocation(this.skyProg, 'u_tanHalfY'),
      aspect: gl.getUniformLocation(this.skyProg, 'u_aspect'),
      time: gl.getUniformLocation(this.skyProg, 'u_time'),
    };
    this.uWorld = {
      vp: gl.getUniformLocation(this.worldProg, 'u_vp'),
      model: gl.getUniformLocation(this.worldProg, 'u_model'),
      tex: gl.getUniformLocation(this.worldProg, 'u_tex'),
      camPos: gl.getUniformLocation(this.worldProg, 'u_camPos'),
      tint: gl.getUniformLocation(this.worldProg, 'u_tint'),
      isVM: gl.getUniformLocation(this.worldProg, 'u_isVM'),
      dlightCount: gl.getUniformLocation(this.worldProg, 'u_dlightCount'),
      dlights: gl.getUniformLocation(this.worldProg, 'u_dlights'),
    };
    this.uFx = {
      vp: gl.getUniformLocation(this.fxProg, 'u_vp'),
      sprite: gl.getUniformLocation(this.fxProg, 'u_sprite'),
    };

    /* Pre-build all static shared 3D meshes */
    this.props    = buildPropMeshes(gl);
    this.soldiers = buildSoldierMeshes(gl);
    this.weapons  = buildWeaponMeshes(gl);
    this.worldMesh = null;
    this.worldRev = -1;

    /* Dynamic batch buffer for FX (billboards, decals, shadows, tracers) */
    this.fxVbo = gl.createBuffer();
    this.fxAdd = [];
    this.fxAlpha = [];

    this.proj = mat4.id();
    this.view = mat4.id();
    this.vp   = mat4.id();
    this.tmpM = mat4.id();
    this.tmpM2 = mat4.id();
    this.idM  = mat4.id();
    this.vmProj = mat4.id();
    this.dlightData = new Float32Array(24);
    this.highDpi = true;
    this.resize();
  }

  resize() {
    const dpr = this.highDpi ? Math.min(window.devicePixelRatio || 1, 2.0) : 1.0;
    const w = Math.max(320, Math.round(this.canvas.clientWidth * dpr));
    const h = Math.max(180, Math.round(this.canvas.clientHeight * dpr));
    if (this.canvas.width !== w || this.canvas.height !== h) {
      this.canvas.width = w;
      this.canvas.height = h;
    }
    this.gl.viewport(0, 0, this.canvas.width, this.canvas.height);
  }

  rebuildWorldIfNeeded(mapRev, cellsU8, propsF32, propCount) {
    if (this.worldRev === mapRev && this.worldMesh) return;
    if (this.worldMesh) this.gl.deleteBuffer(this.worldMesh.vbo);
    this.worldMesh = buildWorldMesh(this.gl, cellsU8, propsF32, propCount);
    this.worldRev = mapRev;
  }

  bindWorldVbo(vbo) {
    const gl = this.gl;
    gl.bindBuffer(gl.ARRAY_BUFFER, vbo);
    const st = 13 * 4;
    gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 3, gl.FLOAT, false, st, 0);
    gl.enableVertexAttribArray(1); gl.vertexAttribPointer(1, 3, gl.FLOAT, false, st, 12);
    gl.enableVertexAttribArray(2); gl.vertexAttribPointer(2, 3, gl.FLOAT, false, st, 24);
    gl.enableVertexAttribArray(3); gl.vertexAttribPointer(3, 4, gl.FLOAT, false, st, 36);
  }

  drawMesh(mesh, modelMat, tint = [1, 1, 1]) {
    const gl = this.gl;
    gl.uniformMatrix4fv(this.uWorld.model, false, modelMat);
    gl.uniform3f(this.uWorld.tint, tint[0], tint[1], tint[2]);
    this.bindWorldVbo(mesh.vbo);
    gl.drawArrays(gl.TRIANGLES, 0, mesh.count);
  }

  pushQuadFx(arr, p0, p1, p2, p3, r, g, b, a) {
    arr.push(
      p0[0],p0[1],p0[2], 0,0, r,g,b,a,  p1[0],p1[1],p1[2], 1,0, r,g,b,a,  p2[0],p2[1],p2[2], 1,1, r,g,b,a,
      p0[0],p0[1],p0[2], 0,0, r,g,b,a,  p2[0],p2[1],p2[2], 1,1, r,g,b,a,  p3[0],p3[1],p3[2], 0,1, r,g,b,a
    );
  }

  pushBillboard(arr, cx, cy, cz, sz, rx, ry, rz, ux, uy, uz, r, g, b, a) {
    const hx = rx * sz, hy = ry * sz, hz = rz * sz;
    const vx = ux * sz, vy = uy * sz, vz = uz * sz;
    this.pushQuadFx(arr,
      [cx - hx - vx, cy - hy - vy, cz - hz - vz],
      [cx + hx - vx, cy + hy - vy, cz + hz - vz],
      [cx + hx + vx, cy + hy + vy, cz + hz + vz],
      [cx - hx + vx, cy - hy + vy, cz - hz + vz], r, g, b, a);
  }

  flushFx(arr, additive, depthWrite = false) {
    if (!arr.length) return;
    const gl = this.gl;
    gl.depthMask(depthWrite);
    gl.blendFunc(gl.SRC_ALPHA, additive ? gl.ONE : gl.ONE_MINUS_SRC_ALPHA);
    gl.bindBuffer(gl.ARRAY_BUFFER, this.fxVbo);
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array(arr), gl.STREAM_DRAW);
    const st = 9 * 4;
    gl.enableVertexAttribArray(0); gl.vertexAttribPointer(0, 3, gl.FLOAT, false, st, 0);
    gl.enableVertexAttribArray(1); gl.vertexAttribPointer(1, 2, gl.FLOAT, false, st, 12);
    gl.enableVertexAttribArray(2); gl.vertexAttribPointer(2, 4, gl.FLOAT, false, st, 20);
    gl.disableVertexAttribArray(3);
    gl.drawArrays(gl.TRIANGLES, 0, arr.length / 9);
  }

  render(sf, si, npcsF, npcN, propsF, propN, explF, explN, grenF, grenN, tracF, tracN, partF, partN, decalF, decalN) {
    const gl = this.gl;
    this.resize();
    const aspect = this.canvas.width / this.canvas.height;

    const camX = sf[0], camZ = sf[1], camY = sf[2]; /* C11 (x, y, z) -> WebGL (x, z, y) */
    const yaw = sf[3], pitch = sf[4];
    const fovDeg = sf[5] || 78;
    const aiming = si[8] === 1;
    const screen = si[0];
    const time = sf[25];

    /* Compute horizontal->vertical FOV accurately for aspect ratio */
    const hFovRad = (fovDeg * (aiming ? 0.72 : 1.0)) * Math.PI / 180;
    const vFovRad = 2 * Math.atan(Math.tan(hFovRad * 0.5) / aspect);
    const tanHalfY = Math.tan(vFovRad * 0.5);

    const cp = Math.cos(pitch), sp = Math.sin(pitch);
    const cy = Math.cos(yaw), sy = Math.sin(yaw);
    const fx = cy * cp, fy = sp, fz = sy * cp;
    /* Right = normalize(cross(fwd, up)) = (-sin(yaw), 0, cos(yaw)) */
    const rx = -sy, ry = 0, rz = cy;
    /* Camera Up = cross(right, fwd) */
    const ux = ry * fz - rz * fy;
    const uy = rz * fx - rx * fz;
    const uz = rx * fy - ry * fx;

    mat4.persp(this.proj, vFovRad, aspect, 0.08, 120.0);
    mat4.lookAt(this.view, camX, camY, camZ, camX + fx, camY + fy, camZ + fz);
    mat4.mul(this.vp, this.proj, this.view);

    /* 1. Painted Volumetric CS 1.6 Skybox */
    gl.disable(gl.DEPTH_TEST);
    gl.disable(gl.CULL_FACE);
    gl.disable(gl.BLEND);
    gl.useProgram(this.skyProg);
    gl.uniform3f(this.uSky.fwd, fx, fy, fz);
    gl.uniform3f(this.uSky.right, rx, ry, rz);
    gl.uniform3f(this.uSky.up, ux, uy, uz);
    gl.uniform1f(this.uSky.tanHalfY, tanHalfY);
    gl.uniform1f(this.uSky.aspect, aspect);
    gl.uniform1f(this.uSky.time, time);
    gl.drawArrays(gl.TRIANGLES, 0, 3);

    /* Gather dynamic point lights (muzzle flash + active explosions) */
    let dlN = 0;
    if (sf[14] > 0 && screen === 1 && dlN < 6) {
      this.dlightData[dlN*4+0] = camX + fx * 0.8;
      this.dlightData[dlN*4+1] = camY + fy * 0.8;
      this.dlightData[dlN*4+2] = camZ + fz * 0.8;
      this.dlightData[dlN*4+3] = 2.0;
      dlN++;
    }
    for (let i = 0; i < explN && dlN < 6; i++) {
      const age = explF[i*6+3], maxA = explF[i*6+4];
      const u = age / maxA;
      if (u < 0.72) {
        this.dlightData[dlN*4+0] = explF[i*6+0];
        this.dlightData[dlN*4+1] = explF[i*6+2] + 0.5;
        this.dlightData[dlN*4+2] = explF[i*6+1];
        this.dlightData[dlN*4+3] = (1.0 - u / 0.72) * 5.2;
        dlN++;
      }
    }

    /* 2. World City Geometry + Dynamic Props + Articulated 3D Soldiers */
    gl.clear(gl.DEPTH_BUFFER_BIT);
    gl.enable(gl.DEPTH_TEST);
    gl.depthMask(true);
    gl.enable(gl.CULL_FACE);
    gl.cullFace(gl.BACK);

    gl.useProgram(this.worldProg);
    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D_ARRAY, this.texArr);
    gl.uniform1i(this.uWorld.tex, 0);
    gl.uniformMatrix4fv(this.uWorld.vp, false, this.vp);
    gl.uniform3f(this.uWorld.camPos, camX, camY, camZ);
    gl.uniform1i(this.uWorld.isVM, 0);
    gl.uniform1i(this.uWorld.dlightCount, dlN);
    gl.uniform4fv(this.uWorld.dlights, this.dlightData);

    if (this.worldMesh) this.drawMesh(this.worldMesh, this.idM);

    /* Dynamic props (red explosive barrels, waving flags, burning fire wrecks) */
    this.fxAdd.length = 0;
    this.fxAlpha.length = 0;
    for (let i = 0; i < propN; i++) {
      const px = propsF[i*4], pz = propsF[i*4+1], kind = propsF[i*4+2] | 0, s = propsF[i*4+3];
      const dx = px - camX, dz = pz - camZ;
      if (dx * dx + dz * dz > 52 * 52) continue;
      if (kind === 8) { /* PROP_BARREL */
        mat4.trs(this.tmpM, px, 0, pz, 0, 0.3, 0, s, s, s);
        this.drawMesh(this.props.barrel, this.tmpM);
        this.pushQuadFx(this.fxAlpha, [px-0.34*s,0.015,pz-0.34*s],[px+0.34*s,0.015,pz-0.34*s],[px+0.34*s,0.015,pz+0.34*s],[px-0.34*s,0.015,pz+0.34*s], 0,0,0, 0.45);
      } else if (kind === 5 || kind === 6) {
        const wv = Math.sin(time * 4.5 + px) * 0.14;
        mat4.trs(this.tmpM, px, 0, pz, 0, wv, 0, 1, 1, 1);
        this.drawMesh(kind === 5 ? this.props.flagPol : this.props.flagGer, this.tmpM);
      } else if (kind === 4) { /* Burning fire wreck */
        const fl = 0.25 + 0.08 * Math.sin(time * 15 + px);
        this.pushBillboard(this.fxAdd, px, 0.32, pz, fl, rx, ry, rz, ux, uy, uz, 1.0, 0.55, 0.12, 0.85);
        this.pushBillboard(this.fxAdd, px, 0.24, pz, fl * 0.65, rx, ry, rz, ux, uy, uz, 1.0, 0.92, 0.52, 0.9);
      }
    }

    /* 3D Tumbling Grenades */
    for (let i = 0; i < grenN; i++) {
      const gx = grenF[i*6], gz = grenF[i*6+1], gy = grenF[i*6+2], spin = grenF[i*6+3];
      mat4.trs(this.tmpM, gx, gy, gz, spin, spin * 1.3, 0, 1, 1, 1);
      this.drawMesh(this.props.grenade, this.tmpM);
      this.pushBillboard(this.fxAdd, gx, gy + 0.10, gz, 0.09, rx, ry, rz, ux, uy, uz, 1.0, 0.84, 0.32, 0.8);
    }

    /* 3D Articulated WWII Soldiers (smooth limbs, domed steel helmets, soft drop shadows!) */
    for (let i = 0; i < npcN; i++) {
      const o = i * 10;
      const nx = npcsF[o], nz = npcsF[o+1], nyaw = npcsF[o+2];
      const dx = nx - camX, dz = nz - camZ;
      const d2 = dx * dx + dz * dz;
      if (d2 > 50 * 50 || d2 < 0.28) continue; /* cull far or clipping right inside camera eye! */
      /* Quick frustum dot cull behind camera */
      if (d2 > 4.0 && (dx * fx + dz * fz) < -2.0) continue;

      const side = npcsF[o+3] | 0, pose = npcsF[o+4] | 0, animT = npcsF[o+5];
      const flashT = npcsF[o+6], hurtT = npcsF[o+7], weap = npcsF[o+8] | 0;
      const set = (side === 0) ? this.soldiers.atk : this.soldiers.def;
      const rotY = -nyaw;

      if (pose === 5) {
        /* Fallen soldier lying flat on cobblestones (never stuck red-tinted!) */
        mat4.trs(this.tmpM, nx, 0.11, nz, 0, rotY, Math.PI * 0.5, 1, 1, 1);
        this.drawMesh(set.body, this.tmpM, [0.76, 0.74, 0.72]);
        continue;
      }
      const tint = (hurtT > 0) ? [1.65, 0.48, 0.42] : [1, 1, 1];

      /* Soft circular feathered drop shadow on ground */
      this.pushQuadFx(this.fxAlpha,
        [nx - 0.34, 0.015, nz - 0.34], [nx + 0.34, 0.015, nz - 0.34],
        [nx + 0.34, 0.015, nz + 0.34], [nx - 0.34, 0.015, nz + 0.34], 0, 0, 0, 0.50);

      const crouch = (pose === 4);
      const yDrop = crouch ? -0.22 : 0.0;
      const stride = (pose === 1) ? Math.sin(animT * 2.2) * 0.52 : 0.0;

      /* Torso + Sculpted Head + Domed Steel Helmet */
      mat4.trs(this.tmpM, nx, yDrop, nz, 0, rotY, crouch ? -0.18 : 0, 1, 1, 1);
      this.drawMesh(set.body, this.tmpM, tint);

      /* Articulated Left & Right Legs */
      const hipY = 0.42 + yDrop * 0.65;
      const lxOff = Math.sin(nyaw) * 0.075, lzOff = -Math.cos(nyaw) * 0.075;
      mat4.trs(this.tmpM, nx + lxOff, hipY, nz + lzOff, 0, rotY,  stride, 1, crouch ? 0.72 : 1, 1);
      this.drawMesh(set.leg, this.tmpM, tint);
      mat4.trs(this.tmpM, nx - lxOff, hipY, nz - lzOff, 0, rotY, -stride, 1, crouch ? 0.72 : 1, 1);
      this.drawMesh(set.leg, this.tmpM, tint);

      /* Aiming Arms + 3D Weapon */
      mat4.trs(this.tmpM, nx, 0.68 + yDrop, nz, 0, rotY, flashT > 0 ? 0.10 : 0, 1, 1, 1);
      this.drawMesh(weap === 1 ? set.armsSmg : set.armsRifle, this.tmpM, tint);

      if (flashT > 0) {
        const mx = nx + Math.cos(nyaw) * 0.58, mz = nz + Math.sin(nyaw) * 0.58;
        this.pushBillboard(this.fxAdd, mx, 0.68 + yDrop, mz, 0.24, rx, ry, rz, ux, uy, uz, 1.0, 0.82, 0.30, 0.95);
      }
    }

    /* 3. Persistent Wall Bullet-Hole Decals, Soft Volumetric Explosions, Smoke, Tracers & Particles */
    for (let i = 0; i < decalN; i++) {
      const o = i * 5;
      const dx = decalF[o], dz = decalF[o+1], dy = decalF[o+2], dnx = decalF[o+3], dnz = decalF[o+4];
      const sz = 0.068;
      /* Tangent along wall face */
      const tx = -dnz * sz, tz = dnx * sz;
      this.pushQuadFx(this.fxAlpha,
        [dx - tx, dy - sz, dz - tz], [dx + tx, dy - sz, dz + tz],
        [dx + tx, dy + sz, dz + tz], [dx - tx, dy + sz, dz - tz], 0.05, 0.04, 0.03, 0.86);
    }

    /* Volumetric Soft-Edged Explosions (inspired by CS 1.6 screenshot #4!) */
    for (let i = 0; i < explN; i++) {
      const o = i * 6;
      const ex = explF[o], ez = explF[o+1], ey = explF[o+2];
      const age = explF[o+3], maxA = explF[o+4], rad = explF[o+5];
      const u = age / maxA;
      const grow = Math.sin(Math.min(1.0, u * 1.55) * Math.PI * 0.5);
      const sz = rad * 0.38 * (0.3 + 0.85 * grow);
      if (u < 0.65) {
        const fl = 1.0 - u / 0.65;
        this.pushBillboard(this.fxAdd, ex, ey + 0.35 + u * 0.5, ez, sz * 1.15, rx, ry, rz, ux, uy, uz, 1.0, 0.72, 0.22, fl * 0.92);
        this.pushBillboard(this.fxAdd, ex, ey + 0.28 + u * 0.4, ez, sz * 0.68, rx, ry, rz, ux, uy, uz, 1.0, 0.98, 0.78, fl);
      }
      if (u > 0.08) {
        const smA = (1.0 - u) * 0.65;
        this.pushBillboard(this.fxAlpha, ex + 0.2, ey + 0.65 + u * 2.0, ez - 0.15, sz * (0.7 + u * 0.9), rx, ry, rz, ux, uy, uz, 0.18, 0.17, 0.16, smA);
        this.pushBillboard(this.fxAlpha, ex - 0.25, ey + 0.95 + u * 2.4, ez + 0.2, sz * (0.55 + u * 0.8), rx, ry, rz, ux, uy, uz, 0.24, 0.23, 0.22, smA * 0.85);
      }
    }

    /* Particles (sparks, brick dust, blood, rising smoke) */
    for (let i = 0; i < partN; i++) {
      const o = i * 9;
      const px = partF[o], pz = partF[o+1], py = partF[o+2];
      const life = partF[o+3], maxL = partF[o+4], kind = partF[o+5] | 0;
      const r = partF[o+6], g = partF[o+7], b = partF[o+8];
      const a = Math.max(0, Math.min(1, life / (maxL || 1)));
      if (kind === 3) {
        this.pushBillboard(this.fxAlpha, px, py, pz, 0.34 + (1 - a) * 0.45, rx, ry, rz, ux, uy, uz, r, g, b, a * 0.42);
      } else if (kind === 0) {
        this.pushBillboard(this.fxAdd, px, py, pz, 0.065, rx, ry, rz, ux, uy, uz, 1.0, 0.86, 0.38, a);
      } else {
        this.pushBillboard(this.fxAlpha, px, py, pz, 0.075, rx, ry, rz, ux, uy, uz, r, g, b, a * 0.85);
      }
    }

    /* Glowing 3D Bullet Tracer Ribbons */
    for (let i = 0; i < tracN; i++) {
      const o = i * 7;
      const x0 = tracF[o], z0 = tracF[o+1], y0 = tracF[o+2];
      const x1 = tracF[o+3], z1 = tracF[o+4], y1 = tracF[o+5];
      const a = Math.min(1, tracF[o+6] * 12);
      const w = 0.018;
      this.pushQuadFx(this.fxAdd,
        [x0, y0 - w, z0], [x1, y1 - w, z1], [x1, y1 + w, z1], [x0, y0 + w, z0], 1.0, 0.88, 0.42, a * 0.9);
    }

    gl.enable(gl.BLEND);
    gl.disable(gl.CULL_FACE);
    gl.useProgram(this.fxProg);
    gl.uniformMatrix4fv(this.uFx.vp, false, this.vp);
    gl.activeTexture(gl.TEXTURE0);
    gl.bindTexture(gl.TEXTURE_2D, this.spriteTex);
    gl.uniform1i(this.uFx.sprite, 0);
    this.flushFx(this.fxAlpha, false, false);
    this.flushFx(this.fxAdd, true, false);
    gl.depthMask(true);

    /* 4. DEDICATED HIGH-POLY FIRST-PERSON WEAPON + GLOVED ARMS VIEWMODEL PASS */
    if ((screen === 1 || screen === 2) && si[1] === 1) {
      gl.clear(gl.DEPTH_BUFFER_BIT);
      gl.disable(gl.BLEND);
      gl.enable(gl.CULL_FACE);
      gl.cullFace(gl.BACK);

      const vmFov = 64 * Math.PI / 180;
      mat4.persp(this.vmProj, vmFov, aspect, 0.02, 5.0);
      gl.useProgram(this.worldProg);
      gl.activeTexture(gl.TEXTURE0);
      gl.bindTexture(gl.TEXTURE_2D_ARRAY, this.texArr);
      gl.uniform1i(this.uWorld.tex, 0);
      gl.uniformMatrix4fv(this.uWorld.vp, false, this.vmProj);
      gl.uniform3f(this.uWorld.camPos, 0, 0, 0);
      gl.uniform1i(this.uWorld.isVM, 1);

      const flashT = sf[14];
      this.dlightData[0] = 0; this.dlightData[1] = 0; this.dlightData[2] = -0.6;
      this.dlightData[3] = flashT > 0 ? 1.6 : 0.0;
      gl.uniform1i(this.uWorld.dlightCount, flashT > 0 ? 1 : 0);
      gl.uniform4fv(this.uWorld.dlights, this.dlightData);

      const weap = si[2];
      const bobP = sf[10], bobA = sf[11], rec = sf[12];
      const reloadF = sf[15], switchF = sf[16], meleeT = sf[17], boltT = sf[18], miniSpin = sf[19];

      if (meleeT > 0) {
        /* Sweeping CS 1.6 Combat Knife slash! */
        const mu = Math.sin((meleeT / 0.24) * Math.PI);
        mat4.trs(this.tmpM, 0.16 - mu * 0.34, -0.10 + mu * 0.04, -0.34 - mu * 0.12,
                 -0.12, 0.85 - mu * 1.65, -0.25 + mu * 0.5, 1, 1, 1);
        this.drawMesh(this.weapons.knife, this.tmpM);
      } else {
        const bobX = Math.cos(bobP) * 0.011 * bobA * (aiming ? 0.2 : 1.0);
        const bobY = Math.abs(Math.sin(bobP)) * 0.010 * bobA * (aiming ? 0.2 : 1.0);
        let vx = (aiming ? 0.00 : 0.145) + bobX;
        let vy = (aiming ? -0.098 : -0.148) - bobY;
        let vz = (aiming ? -0.34 : -0.39) + rec * 0.65;
        let vPitch = rec * 1.9;
        let vYaw = aiming ? 0.0 : 0.07;

        if (weap === 3) {
          vx = (aiming ? 0.105 : 0.178) + bobX * 0.6;
          vy = (aiming ? -0.132 : -0.152) - bobY * 0.6;
          vz = -0.45 + rec * 0.45;
          vYaw = aiming ? 0.08 : 0.15;
        }
        if (reloadF > 0) {
          const dip = Math.sin(reloadF * Math.PI);
          vy -= dip * 0.14; vPitch -= dip * 0.52; vYaw -= dip * 0.32;
        }
        if (switchF > 0) {
          vy -= switchF * 0.22; vPitch -= switchF * 0.45;
        }

        mat4.trs(this.tmpM, vx, vy, vz, vPitch, vYaw, 0, 1, 1, 1);
        if (weap === 0) {
          this.drawMesh(this.weapons.rifle, this.tmpM);
          /* Animated cycling bolt! */
          const pull = (boltT > 0) ? Math.sin(Math.min(1, boltT / 0.24) * Math.PI) : 0;
          mat4.trs(this.tmpM2, 0, 0, pull * 0.052, 0, 0, -pull * 0.85, 1, 1, 1);
          const boltM = mat4.mul(mat4.id(), this.tmpM, this.tmpM2);
          this.drawMesh(this.weapons.rifleBolt, boltM);
        } else if (weap === 1) {
          this.drawMesh(this.weapons.smg, this.tmpM);
        } else if (weap === 2) {
          this.drawMesh(this.weapons.pistol, this.tmpM);
        } else {
          this.drawMesh(this.weapons.miniBody, this.tmpM);
          mat4.trs(this.tmpM2, 0, 0, 0, 0, 0, miniSpin, 1, 1, 1);
          const rotM = mat4.mul(mat4.id(), this.tmpM, this.tmpM2);
          this.drawMesh(this.weapons.miniRotor, rotM, flashT > 0 ? [1.22, 1.05, 0.94] : [1, 1, 1]);
        }

        /* Volumetric First-Person Muzzle Flash Flare */
        if (flashT > 0) {
          const mz = weap === 0 ? -0.54 : (weap === 1 ? -0.45 : (weap === 2 ? -0.25 : -0.58));
          const my = weap === 3 ? 0.00 : 0.025;
          const fsz = weap === 3 ? 0.18 : 0.13;
          const mx = vx - Math.sin(vYaw) * (-mz), mwy = vy + my + Math.sin(vPitch) * (-mz), mwz = vz + Math.cos(vYaw) * mz;
          this.fxAdd.length = 0;
          this.pushBillboard(this.fxAdd, mx, mwy, mwz, fsz, 1, 0, 0, 0, 1, 0, 1.0, 0.78, 0.25, 0.95);
          this.pushBillboard(this.fxAdd, mx, mwy, mwz, fsz * 0.55, 1, 0, 0, 0, 1, 0, 1.0, 0.98, 0.82, 1.0);
          gl.enable(gl.BLEND);
          gl.disable(gl.CULL_FACE);
          gl.useProgram(this.fxProg);
          gl.uniformMatrix4fv(this.uFx.vp, false, this.vmProj);
          gl.activeTexture(gl.TEXTURE0);
          gl.bindTexture(gl.TEXTURE_2D, this.spriteTex);
          gl.uniform1i(this.uFx.sprite, 0);
          this.flushFx(this.fxAdd, true, false);
          gl.depthMask(true);
        }
      }
    }
  }
}
