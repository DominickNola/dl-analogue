import { linearToNormalizedArc, PLUS3_VU_LINEAR } from './physics.js';

export const PALETTES = [
  {
    id: 'slate',
    name: 'Console Slate',
    short: 'A · Console Slate',
    bezelOuter: '#0d0e10',
    bezelTop: '#090a0c',
    bezelBottom: '#3a3f46',
    dialCenter: '#f1f1ec',
    dialMid: '#e5e5df',
    dialEdge: '#c9c9c2',
    lampColor: 'rgba(255, 248, 224, 0.24)',
    vignetteAlpha: 0.44,
    isDark: false,
    scaleInk: '#1d1f23',
    scaleSubtle: '#464a52',
    redZone: '#b8242a',
    vuNeedle: '#141619',
    vuHighlight: 'rgba(95, 102, 114, 0.40)',
    needleShadow: 'rgba(0, 0, 0, 0.26)',
    peakNeedle: '#d9262e',
    ledUnlitCenter: '#421317',
    ledUnlitRim: '#160809',
    ledLitCore: '#ff3b3b',
    ledLitGlow: 'rgba(255, 34, 34, 0.72)',
  },
  {
    id: 'tungsten',
    name: 'Warm Tungsten',
    short: 'B · Warm Tungsten',
    bezelOuter: '#110e0c',
    bezelTop: '#0b0907',
    bezelBottom: '#423830',
    dialCenter: '#fbe3a7',
    dialMid: '#f0c878',
    dialEdge: '#c58e42',
    lampColor: 'rgba(255, 244, 200, 0.36)',
    vignetteAlpha: 0.46,
    isDark: false,
    scaleInk: '#221912',
    scaleSubtle: '#524030',
    redZone: '#c02a22',
    vuNeedle: '#18120d',
    vuHighlight: 'rgba(110, 90, 70, 0.38)',
    needleShadow: 'rgba(34, 16, 0, 0.29)',
    peakNeedle: '#dc2e26',
    ledUnlitCenter: '#471912',
    ledUnlitRim: '#1b0907',
    ledLitCore: '#ff5228',
    ledLitGlow: 'rgba(255, 86, 24, 0.78)',
  },
  {
    id: 'midnight',
    name: 'Midnight Phosphor',
    short: 'C · Midnight Phosphor',
    bezelOuter: '#07090b',
    bezelTop: '#050608',
    bezelBottom: '#2e3540',
    dialCenter: '#202630',
    dialMid: '#171b22',
    dialEdge: '#0e1116',
    lampColor: 'rgba(128, 184, 255, 0.10)',
    vignetteAlpha: 0.56,
    isDark: true,
    scaleInk: '#dcecf8',
    scaleSubtle: '#8299b0',
    redZone: '#ff3b52',
    vuNeedle: '#f2f7fc',
    vuHighlight: 'rgba(255, 255, 255, 0.45)',
    needleShadow: 'rgba(0, 0, 0, 0.45)',
    peakNeedle: '#ff3f58',
    ledUnlitCenter: '#3f1018',
    ledUnlitRim: '#170609',
    ledLitCore: '#ff3650',
    ledLitGlow: 'rgba(255, 34, 68, 0.80)',
  },
];

const MIN_ANGLE = -0.74;
const MAX_ANGLE = 0.74;

const VU_MARKS = [
  { db: -20, text: '20', major: true, red: false },
  { db: -10, text: '10', major: true, red: false },
  { db: -7, text: '7', major: true, red: false },
  { db: -6, text: '', major: false, red: false },
  { db: -5, text: '5', major: true, red: false },
  { db: -4, text: '', major: false, red: false },
  { db: -3, text: '3', major: true, red: false },
  { db: -2, text: '2', major: true, red: false },
  { db: -1, text: '1', major: true, red: false },
  { db: 0, text: '0', major: true, red: false },
  { db: 0.5, text: '', major: false, red: true },
  { db: 1, text: '1', major: true, red: true },
  { db: 1.5, text: '', major: false, red: true },
  { db: 2, text: '2', major: true, red: true },
  { db: 3, text: '3', major: true, red: true },
];

export class AnalogMeterRenderer {
  constructor(canvas) {
    this.canvas = canvas;
    this.ctx = canvas.getContext('2d', { alpha: false });
    this.cacheCanvas = document.createElement('canvas');
    this.cacheCtx = this.cacheCanvas.getContext('2d');
    this.paletteIndex = 0;
    this.modeLabel = 'VU';
    this.showPeakNeedle = true;
    this.width = 0;
    this.height = 0;
    this.dpr = 1;
    this.cacheDirty = true;
  }

  setPalette(index) {
    if (this.paletteIndex !== index) {
      this.paletteIndex = index;
      this.cacheDirty = true;
    }
  }

  setModeLabel(label) {
    if (this.modeLabel !== label) {
      this.modeLabel = label;
      this.cacheDirty = true;
    }
  }

  setShowPeakNeedle(show) {
    this.showPeakNeedle = show;
  }

  ensureSize() {
    const rect = this.canvas.getBoundingClientRect();
    const dpr = Math.min(window.devicePixelRatio || 1, 3);
    const w = Math.max(10, Math.round(rect.width));
    const h = Math.max(10, Math.round(rect.height));
    if (w !== this.width || h !== this.height || dpr !== this.dpr) {
      this.width = w;
      this.height = h;
      this.dpr = dpr;
      this.canvas.width = Math.round(w * dpr);
      this.canvas.height = Math.round(h * dpr);
      this.cacheCanvas.width = this.canvas.width;
      this.cacheCanvas.height = this.canvas.height;
      this.cacheDirty = true;
    }
  }

  computeGeometry(w, h) {
    const bezel = Math.max(4, Math.min(11, Math.min(w, h) * 0.036));
    const gx = 1 + bezel;
    const gy = 1 + bezel;
    const gw = w - 2 - bezel * 2;
    const gh = h - 2 - bezel * 2;
    const pivotX = gx + gw * 0.5;
    const pivotY = gy + gh + gh * 0.30;
    const maxRWidth = (gw * 0.42) / Math.sin(MAX_ANGLE);
    const maxRHeight = gh * 0.89;
    const arcRadius = Math.min(maxRWidth, maxRHeight);
    const needleLength = arcRadius * 1.15;
    const ledRadius = Math.max(3.2, Math.min(7.5, Math.min(gw, gh) * 0.032));
    return {
      bezel,
      glass: { x: gx, y: gy, w: gw, h: gh },
      pivot: { x: pivotX, y: pivotY },
      arcRadius,
      needleLength,
      led: {
        x: gx + gw - ledRadius * 2.45,
        y: gy + ledRadius * 2.45,
        r: ledRadius,
      },
    };
  }

  linearToAngle(linearVal) {
    const norm = linearToNormalizedArc(linearVal);
    return MIN_ANGLE + norm * (MAX_ANGLE - MIN_ANGLE);
  }

  rebuildCache() {
    const ctx = this.cacheCtx;
    const w = this.width;
    const h = this.height;
    const p = PALETTES[this.paletteIndex];
    const g = this.computeGeometry(w, h);
    const cornerR = Math.max(2, Math.min(5, Math.min(w, h) * 0.018));

    ctx.save();
    ctx.setTransform(this.dpr, 0, 0, this.dpr, 0, 0);
    ctx.clearRect(0, 0, w, h);

    // 1. Outer machined bezel
    this.roundRectPath(ctx, 1, 1, w - 2, h - 2, cornerR);
    ctx.fillStyle = p.bezelOuter;
    ctx.fill();

    const bevelGrad = ctx.createLinearGradient(0, 1, 0, h - 1);
    bevelGrad.addColorStop(0, p.bezelTop);
    bevelGrad.addColorStop(1, p.bezelBottom);
    ctx.strokeStyle = bevelGrad;
    ctx.lineWidth = 2;
    this.roundRectPath(ctx, 2, 2, w - 4, h - 4, cornerR);
    ctx.stroke();

    // 2. Recessed backlit dial face
    ctx.save();
    ctx.beginPath();
    ctx.rect(g.glass.x, g.glass.y, g.glass.w, g.glass.h);
    ctx.clip();

    const cx = g.glass.x + g.glass.w * 0.5;
    const cy = g.glass.y + g.glass.h * 0.42;
    const glowR = Math.max(g.glass.w, g.glass.h) * 0.72;
    const dialGrad = ctx.createRadialGradient(cx, cy, 0, cx, cy, glowR);
    dialGrad.addColorStop(0, p.dialCenter);
    dialGrad.addColorStop(0.55, p.dialMid);
    dialGrad.addColorStop(1, p.dialEdge);
    ctx.fillStyle = dialGrad;
    ctx.fillRect(g.glass.x, g.glass.y, g.glass.w, g.glass.h);

    // Soft top tungsten lamp hotspot
    const lampR = g.glass.w * 0.48;
    const lampGrad = ctx.createRadialGradient(cx, g.glass.y + 2, 0, cx, g.glass.y + 2, lampR);
    lampGrad.addColorStop(0, p.lampColor);
    lampGrad.addColorStop(1, 'rgba(0,0,0,0)');
    ctx.fillStyle = lampGrad;
    ctx.fillRect(g.glass.x, g.glass.y, g.glass.w, g.glass.h);

    // 3. Recessed 4-edge glass shadow vignette
    const va = p.vignetteAlpha;
    const sTop = g.glass.h * 0.14;
    const sBot = g.glass.h * 0.11;
    const sSide = g.glass.w * 0.085;

    let vg = ctx.createLinearGradient(0, g.glass.y, 0, g.glass.y + sTop);
    vg.addColorStop(0, `rgba(0,0,0,${va})`);
    vg.addColorStop(1, 'rgba(0,0,0,0)');
    ctx.fillStyle = vg;
    ctx.fillRect(g.glass.x, g.glass.y, g.glass.w, sTop);

    vg = ctx.createLinearGradient(0, g.glass.y + g.glass.h, 0, g.glass.y + g.glass.h - sBot);
    vg.addColorStop(0, `rgba(0,0,0,${va * 0.8})`);
    vg.addColorStop(1, 'rgba(0,0,0,0)');
    ctx.fillStyle = vg;
    ctx.fillRect(g.glass.x, g.glass.y + g.glass.h - sBot, g.glass.w, sBot);

    vg = ctx.createLinearGradient(g.glass.x, 0, g.glass.x + sSide, 0);
    vg.addColorStop(0, `rgba(0,0,0,${va * 0.78})`);
    vg.addColorStop(1, 'rgba(0,0,0,0)');
    ctx.fillStyle = vg;
    ctx.fillRect(g.glass.x, g.glass.y, sSide, g.glass.h);

    vg = ctx.createLinearGradient(g.glass.x + g.glass.w, 0, g.glass.x + g.glass.w - sSide, 0);
    vg.addColorStop(0, `rgba(0,0,0,${va * 0.78})`);
    vg.addColorStop(1, 'rgba(0,0,0,0)');
    ctx.fillStyle = vg;
    ctx.fillRect(g.glass.x + g.glass.w - sSide, g.glass.y, sSide, g.glass.h);

    // 4. VU Arc & Red Overload Band (Canvas angles: -PI/2 is straight up)
    const strokeScale = Math.max(0.65, Math.min(1.8, g.arcRadius / 150));
    const zeroAngle = this.linearToAngle(1.0);
    const plus3Angle = this.linearToAngle(PLUS3_VU_LINEAR);

    ctx.beginPath();
    ctx.arc(g.pivot.x, g.pivot.y, g.arcRadius, -Math.PI / 2 + MIN_ANGLE, -Math.PI / 2 + zeroAngle);
    ctx.strokeStyle = p.scaleInk;
    ctx.lineWidth = 1.6 * strokeScale;
    ctx.stroke();

    const redThick = Math.max(5, Math.min(16, g.arcRadius * 0.088));
    const redR = g.arcRadius - redThick * 0.35;
    ctx.beginPath();
    ctx.arc(g.pivot.x, g.pivot.y, redR, -Math.PI / 2 + zeroAngle, -Math.PI / 2 + plus3Angle);
    ctx.strokeStyle = p.redZone;
    ctx.lineWidth = redThick;
    ctx.lineCap = 'butt';
    ctx.stroke();

    const arcPt = (ang, r) => ({
      x: g.pivot.x + Math.sin(ang) * r,
      y: g.pivot.y - Math.cos(ang) * r,
    });

    // 5. Upper VU ticks & labels
    const numFont = Math.max(8.5, Math.min(18, g.arcRadius * 0.115));
    ctx.font = `500 ${numFont}px -apple-system, BlinkMacSystemFont, "SF Pro Text", Inter, sans-serif`;
    ctx.textAlign = 'center';
    ctx.textBaseline = 'middle';

    for (const m of VU_MARKS) {
      const ang = this.linearToAngle(Math.pow(10, m.db / 20));
      const p0 = arcPt(ang, g.arcRadius);
      const p1 = arcPt(ang, g.arcRadius + (m.major ? g.arcRadius * 0.135 : g.arcRadius * 0.072));
      ctx.beginPath();
      ctx.moveTo(p0.x, p0.y);
      ctx.lineTo(p1.x, p1.y);
      ctx.strokeStyle = m.red ? p.redZone : p.scaleInk;
      ctx.lineWidth = (m.major ? 1.55 : 1.1) * strokeScale;
      ctx.stroke();

      if (m.text) {
        const lblPt = arcPt(ang, g.arcRadius + g.arcRadius * 0.225);
        ctx.fillStyle = m.red ? p.redZone : p.scaleInk;
        ctx.fillText(m.text, lblPt.x, lblPt.y);
      }
    }

    // "-" and "+" signs
    const signFont = Math.max(12, Math.min(26, g.arcRadius * 0.19));
    ctx.font = `700 ${signFont}px -apple-system, BlinkMacSystemFont, "SF Pro Text", sans-serif`;
    ctx.fillStyle = p.scaleInk;
    ctx.fillText('–', g.glass.x + g.glass.w * 0.085, g.glass.y + g.glass.h * 0.79);
    ctx.fillStyle = p.redZone;
    ctx.fillText('+', g.glass.x + g.glass.w * 0.915, g.glass.y + g.glass.h * 0.79);

    // 6. Inner Percentage Scale (0..100%)
    const pctFont = Math.max(6.5, Math.min(12, g.arcRadius * 0.072));
    ctx.font = `500 ${pctFont}px -apple-system, BlinkMacSystemFont, "SF Pro Text", sans-serif`;
    ctx.fillStyle = p.scaleSubtle;
    for (let pct = 0; pct <= 100; pct += 10) {
      const ang = this.linearToAngle(pct / 100);
      const dPt = arcPt(ang, g.arcRadius - g.arcRadius * 0.048);
      const dotR = (pct % 20 === 0 ? 1.55 : 1.05) * strokeScale;
      ctx.beginPath();
      ctx.arc(dPt.x, dPt.y, dotR, 0, Math.PI * 2);
      ctx.fill();
      if (pct % 20 === 0) {
        const tPt = arcPt(ang, g.arcRadius - g.arcRadius * 0.125);
        ctx.fillText(String(pct), tPt.x, tPt.y);
      }
    }

    // 7. Brand & Mode Typography
    const brandFont = Math.max(8.5, Math.min(17, g.glass.h * 0.095));
    ctx.font = `700 ${brandFont}px -apple-system, BlinkMacSystemFont, "SF Pro Display", Inter, sans-serif`;
    ctx.fillStyle = p.scaleInk;
    ctx.globalAlpha = 0.88;
    ctx.fillText('DL Analogue', cx, g.glass.y + g.glass.h * 0.64);

    const modeFont = Math.max(10, Math.min(22, g.glass.h * 0.125));
    ctx.font = `500 ${modeFont}px -apple-system, BlinkMacSystemFont, "SF Pro Display", Inter, sans-serif`;
    ctx.fillStyle = p.scaleSubtle;
    ctx.globalAlpha = 0.92;
    ctx.fillText(this.modeLabel, cx, g.glass.y + g.glass.h * 0.78);
    ctx.globalAlpha = 1;

    ctx.restore();

    // Crisp hairline around glass aperture
    ctx.strokeStyle = 'rgba(0, 0, 0, 0.75)';
    ctx.lineWidth = 1;
    ctx.strokeRect(g.glass.x, g.glass.y, g.glass.w, g.glass.h);

    ctx.restore();
    this.cacheDirty = false;
  }

  render(needleLinear, peakNeedleLinear, overloadLed) {
    this.ensureSize();
    if (this.cacheDirty) {
      this.rebuildCache();
    }

    const ctx = this.ctx;
    const p = PALETTES[this.paletteIndex];
    const g = this.computeGeometry(this.width, this.height);

    ctx.save();
    ctx.setTransform(1, 0, 0, 1, 0, 0);
    ctx.drawImage(this.cacheCanvas, 0, 0);

    ctx.setTransform(this.dpr, 0, 0, this.dpr, 0, 0);
    ctx.beginPath();
    ctx.rect(g.glass.x, g.glass.y, g.glass.w, g.glass.h);
    ctx.clip();

    // 1. Top-Right Recessed Peak LED
    {
      const { x, y, r } = g.led;
      ctx.beginPath();
      ctx.arc(x, y, r * 1.25, 0, Math.PI * 2);
      ctx.fillStyle = p.ledUnlitRim;
      ctx.fill();

      const jGrad = ctx.createRadialGradient(x - r * 0.3, y - r * 0.3, r * 0.1, x, y, r);
      jGrad.addColorStop(0, p.ledUnlitCenter);
      jGrad.addColorStop(1, p.ledUnlitRim);
      ctx.beginPath();
      ctx.arc(x, y, r, 0, Math.PI * 2);
      ctx.fillStyle = jGrad;
      ctx.fill();

      if (overloadLed > 0.01) {
        const intensity = Math.max(0, Math.min(1, overloadLed));
        const haloR = r * (2.6 + 1.4 * intensity);
        const bloom = ctx.createRadialGradient(x, y, r * 0.2, x, y, haloR);
        bloom.addColorStop(0, p.ledLitGlow);
        bloom.addColorStop(1, 'rgba(255, 0, 0, 0)');
        ctx.save();
        ctx.globalAlpha = intensity;
        ctx.beginPath();
        ctx.arc(x, y, haloR, 0, Math.PI * 2);
        ctx.fillStyle = bloom;
        ctx.fill();

        const core = ctx.createRadialGradient(x - r * 0.25, y - r * 0.25, 0, x, y, r);
        core.addColorStop(0, '#ffffff');
        core.addColorStop(0.35, p.ledLitCore);
        core.addColorStop(1, p.ledLitCore);
        ctx.beginPath();
        ctx.arc(x, y, r * 0.95, 0, Math.PI * 2);
        ctx.fillStyle = core;
        ctx.fill();
        ctx.restore();
      }

      // Tiny glass highlight
      ctx.beginPath();
      ctx.ellipse(x - r * 0.28, y - r * 0.32, r * 0.24, r * 0.16, -0.5, 0, Math.PI * 2);
      ctx.fillStyle = 'rgba(255,255,255,0.34)';
      ctx.fill();
    }

    const drawTaperedNeedle = (angle, baseW, tipW, len, color, ox, oy) => {
      const sinA = Math.sin(angle);
      const cosA = Math.cos(angle);
      const px = g.pivot.x + ox;
      const py = g.pivot.y + oy;
      const startR = len * 0.16;
      const bx = px + sinA * startR;
      const by = py - cosA * startR;
      const tx = px + sinA * len;
      const ty = py - cosA * len;

      ctx.beginPath();
      ctx.moveTo(bx - cosA * baseW, by - sinA * baseW);
      ctx.lineTo(tx - cosA * tipW, ty - sinA * tipW);
      ctx.lineTo(tx + cosA * tipW, ty + sinA * tipW);
      ctx.lineTo(bx + cosA * baseW, by + sinA * baseW);
      ctx.closePath();
      ctx.fillStyle = color;
      ctx.fill();
    };

    const nScale = Math.max(0.65, Math.min(1.85, g.arcRadius / 150));

    // 2. Secondary thin red Peak-Hold needle
    if (this.showPeakNeedle && peakNeedleLinear > 0.005) {
      const peakAng = this.linearToAngle(peakNeedleLinear);
      drawTaperedNeedle(peakAng, 1.2 * nScale, 0.55 * nScale, g.needleLength * 0.99,
        'rgba(0,0,0,0.18)', 2.0 * nScale, 2.2 * nScale);
      drawTaperedNeedle(peakAng, 1.2 * nScale, 0.55 * nScale, g.needleLength * 0.99,
        p.peakNeedle, 0, 0);
    }

    // 3. Primary tapered VU needle + cast drop shadow
    const vuAng = this.linearToAngle(needleLinear);
    const baseW = 2.35 * nScale;
    const tipW = 0.72 * nScale;
    drawTaperedNeedle(vuAng, baseW * 1.15, tipW * 1.25, g.needleLength,
      p.needleShadow, 3.0 * nScale, 3.2 * nScale);
    drawTaperedNeedle(vuAng, baseW, tipW, g.needleLength, p.vuNeedle, 0, 0);
    drawTaperedNeedle(vuAng, baseW * 0.25, tipW * 0.25, g.needleLength * 0.96,
      p.vuHighlight, -0.45 * nScale, 0);

    // Subtle glass sheen
    const sheen = ctx.createLinearGradient(
      g.glass.x, g.glass.y,
      g.glass.x + g.glass.w * 0.45, g.glass.y + g.glass.h * 0.55
    );
    sheen.addColorStop(0, p.isDark ? 'rgba(255,255,255,0.045)' : 'rgba(255,255,255,0.09)');
    sheen.addColorStop(1, 'rgba(255,255,255,0)');
    ctx.fillStyle = sheen;
    ctx.fillRect(g.glass.x, g.glass.y, g.glass.w, g.glass.h);

    ctx.restore();
  }

  roundRectPath(ctx, x, y, w, h, r) {
    ctx.beginPath();
    ctx.moveTo(x + r, y);
    ctx.lineTo(x + w - r, y);
    ctx.quadraticCurveTo(x + w, y, x + w, y + r);
    ctx.lineTo(x + w, y + h - r);
    ctx.quadraticCurveTo(x + w, y + h, x + w - r, y + h);
    ctx.lineTo(x + r, y + h);
    ctx.quadraticCurveTo(x, y + h, x, y + h - r);
    ctx.lineTo(x, y + r);
    ctx.quadraticCurveTo(x, y, x + r, y);
    ctx.closePath();
  }
}
