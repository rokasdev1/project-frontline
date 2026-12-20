/* Shared, deterministic world geometry builder. No dependencies or per-frame allocation. */
function buildWorldMesh(cells, W, H, mapId) {
  const verts = [];
      const pushQ = (p0,p1,p2,p3, nx,ny,nz, u0,v0,u1,v1, tex, lt, sc, wf) => {
        verts.push(
          p0[0],p0[1],p0[2], nx,ny,nz, u0,v1, tex,lt,sc,wf,
          p1[0],p1[1],p1[2], nx,ny,nz, u1,v1, tex,lt,sc,wf,
          p2[0],p2[1],p2[2], nx,ny,nz, u1,v0, tex,lt,sc,wf,
          p0[0],p0[1],p0[2], nx,ny,nz, u0,v1, tex,lt,sc,wf,
          p2[0],p2[1],p2[2], nx,ny,nz, u1,v0, tex,lt,sc,wf,
          p3[0],p3[1],p3[2], nx,ny,nz, u0,v0, tex,lt,sc,wf
        );
      };
      const cellAt = (x, y) => {
        if (x < 0 || y < 0 || x >= W || y >= H) return [1, 0, 0, 0, 96, 0, 0, 200, 0, 28];
        const o = (y * W + x) * 10;
        return [cells[o],cells[o+1],cells[o+2],cells[o+3],cells[o+4],cells[o+5],cells[o+6],cells[o+7],cells[o+8],cells[o+9]];
      };
      const pushWall = (x0,y0, x1,y1, z0,z1, nx,ny, wtex,utex, lt, sc) => {
        if (z1 <= z0 + 0.01) return;
        if (z0 < 1.0 && z1 > 1.0) {
          pushQ([x0,y0,z0],[x1,y1,z0],[x1,y1,1.0],[x0,y0,1.0], nx,ny,0, 0,0,1,1.0-z0, wtex, lt, sc, 0);
          pushQ([x0,y0,1.0],[x1,y1,1.0],[x1,y1,z1],[x0,y0,z1], nx,ny,0, 0,0,1,z1-1.0, utex, lt, sc, 0);
        } else {
          const t = (z0 >= 1.0) ? utex : wtex;
          pushQ([x0,y0,z0],[x1,y1,z0],[x1,y1,z1],[x0,y0,z1], nx,ny,0, 0,0,1,z1-z0, t, lt, sc, 0);
        }
      };

      for (let y = 2; y < H - 2; y++) {
        for (let x = 2; x < W - 2; x++) {
          const [kind, wtex, utex, ftex, hq, fhq, flags, lightB, scorchB, rtex] = cellAt(x, y);
          const fh = fhq * (1.0 / 32.0);
          const h  = hq  * (1.0 / 32.0);
          const lt = lightB * (1.0 / 255.0);
          const sc = scorchB * (1.0 / 255.0);
          const isWater = (flags & 32) ? 1.0 : 0.0;

          const isBunker = true;
          const ceilingAt = (xx, yy) => (mapId === 4 && xx >= 41 && xx <= 71 && yy >= 43 && yy <= 67) ? 4.125 : 2.375;
          const cz = isBunker ? ceilingAt(x, y) : Math.max(1.88, fh + 1.88);
          // Full-height solid cells already have a roof cap; avoid coplanar duplicate faces.
          if ((isBunker && (kind !== 1 || h < cz)) || (!isBunker && (flags & 1) && kind !== 1))
            pushQ([x,y+1,cz],[x+1,y+1,cz],[x+1,y,cz],[x,y,cz], 0,0,-1, 0,0,1,1, rtex, 0.78, 0, 0);
          if (isBunker) {
            for (const [dx,dy,ax,ay,bx,by] of [[0,-1,x,y,x+1,y],[0,1,x+1,y+1,x,y+1],[-1,0,x,y+1,x,y],[1,0,x+1,y,x+1,y+1]]) {
              const nc = ceilingAt(x+dx, y+dy);
              if (nc < cz) pushWall(ax,ay,bx,by, nc,cz, dx,dy, wtex,wtex, lt,0);
            }
          }
          if (kind !== 1) {
            pushQ([x,y,fh],[x+1,y,fh],[x+1,y+1,fh],[x,y+1,fh], 0,0,1, 0,0,1,1, ftex, lt, sc, isWater);
            /* Elevated Platform / Staircase Risers */
            if (fh > 0.01) {
              const nbs = [[0,-1, x,y,x+1,y],[0,1, x+1,y+1,x,y+1],[-1,0, x,y+1,x,y],[1,0, x+1,y,x+1,y+1]];
              for (const [dx,dy,ax,ay,bx,by] of nbs) {
                const nb = cellAt(x+dx, y+dy);
                const nfh = nb[5] * (1.0 / 32.0);
                if (nb[0] !== 1 && fh > nfh + 0.01) pushWall(ax,ay,bx,by, nfh,fh, dx,dy, wtex,wtex, lt, 0);
              }
            }
          }

          if (kind === 1 || kind === 5) {
            /* Solid Multi-Story Wall or Fluted Pillar + True 3D Roof Cap! */
            const nbs = [[0,-1, x,y,x+1,y],[0,1, x+1,y+1,x,y+1],[-1,0, x,y+1,x,y],[1,0, x+1,y,x+1,y+1]];
            for (const [dx,dy,ax,ay,bx,by] of nbs) {
              const nb = cellAt(x+dx, y+dy);
              if (nb[0] !== 1) {
                const nlt = nb[7] * (1.0 / 255.0);
                pushWall(ax,ay,bx,by, 0,h, dx,dy, wtex,utex, Math.max(0.55, nlt), 0);
              }
            }
            /* Roof Cap (Copper Dome patina on Soboras/Theatre/War Museum, Slate/Modernist roofs elsewhere!) */
            pushQ([x,y,h],[x+1,y,h],[x+1,y+1,h],[x,y+1,h], 0,0,1, 0,0,1,1, rtex || 13, 0.96, 0, 0);
            if (rtex === 12 && ((x + y) & 3) === 0 && h > 3.8) {
              /* Iconic Soboras Neo-Byzantine Copper Dome Crown! */
              const dh = h + 1.15;
              pushWall(x+0.15,y+0.15,x+0.85,y+0.15, h,dh, 0,-1, 12,12, 1.0, 0);
              pushWall(x+0.85,y+0.85,x+0.15,y+0.85, h,dh, 0, 1, 12,12, 1.0, 0);
              pushWall(x+0.15,y+0.85,x+0.15,y+0.15, h,dh,-1, 0, 12,12, 1.0, 0);
              pushWall(x+0.85,y+0.15,x+0.85,y+0.85, h,dh, 1, 0, 12,12, 1.0, 0);
              pushQ([x+0.15,y+0.15,dh],[x+0.85,y+0.15,dh],[x+0.85,y+0.85,dh],[x+0.15,y+0.85,dh], 0,0,1, 0,0,1,1, 12, 1.0, 0, 0);
            }
          } else if (kind === 3) {
            /* Walkable Doorway Header Lintel (2.08m tall steel blast-door opening in Maintenance Bunker!) */
            const dh = (mapId === 4) ? (fh + 2.08) : (fh + 0.85);
            if (h > dh) {
              pushWall(x,y,x+1,y, dh,h, 0,-1, wtex,utex, lt, 0);
              pushWall(x+1,y+1,x,y+1, dh,h, 0, 1, wtex,utex, lt, 0);
              pushWall(x,y+1,x,y, dh,h, -1,0, wtex,utex, lt, 0);
              pushWall(x+1,y,x+1,y+1, dh,h, 1, 0, wtex,utex, lt, 0);
            }
          } else if (kind === 2) {
            /* Shooting Window Sill + Upper Header */
            const sides = [[x,y,x+1,y,0,-1],[x+1,y+1,x,y+1,0,1],[x,y+1,x,y,-1,0],[x+1,y,x+1,y+1,1,0]];
            for (const [ax,ay,bx,by,nx,ny] of sides) {
              pushWall(ax,ay,bx,by, 0, fh+0.34, nx,ny, wtex,utex, lt, 0);
              pushWall(ax,ay,bx,by, fh+0.78, h, nx,ny, wtex,utex, lt, 0);
            }
          } else if (kind === 4) {
            /* Sandbag / Wooden Barricade Low Cover */
            const top = fh + h;
            pushWall(x,y,x+1,y, fh,top, 0,-1, wtex,wtex, lt, 0);
            pushWall(x+1,y+1,x,y+1, fh,top, 0, 1, wtex,wtex, lt, 0);
            pushWall(x,y+1,x,y, fh,top, -1,0, wtex,wtex, lt, 0);
            pushWall(x+1,y,x+1,y+1, fh,top, 1, 0, wtex,wtex, lt, 0);
            pushQ([x,y,top],[x+1,y,top],[x+1,y+1,top],[x,y+1,top], 0,0,1, 0,0,1,1, wtex, lt, 0, 0);
          }
        }
      }

  return new Float32Array(verts);
}
if (typeof module !== "undefined") module.exports = { buildWorldMesh };
