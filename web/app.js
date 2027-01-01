import { StereoMeterEngine, MeterMode, RoutingMode, PeakHoldMode } from './physics.js';
import { AnalogMeterRenderer, PALETTES } from './meter-renderer.js';

const SIM_SAMPLE_RATE = 48000;
const engine = new StereoMeterEngine(SIM_SAMPLE_RATE);

const shell = document.getElementById('pluginShell');
const paletteBadge = document.getElementById('paletteBadge');
const dimsBadge = document.getElementById('dimsBadge');

const modeSelect = document.getElementById('modeSelect');
const refSelect = document.getElementById('refSelect');
const routingSelect = document.getElementById('routingSelect');

const paletteBtn = document.getElementById('paletteBtn');
const collapseBtn = document.getElementById('collapseBtn');
const pinBtn = document.getElementById('pinBtn');
const floatPaletteBtn = document.getElementById('floatPaletteBtn');
const floatExpandBtn = document.getElementById('floatExpandBtn');
const floatPinBtn = document.getElementById('floatPinBtn');

const leftLabel = document.getElementById('leftLabel');
const rightLabel = document.getElementById('rightLabel');
const leftCur = document.getElementById('leftCur');
const leftMax = document.getElementById('leftMax');
const rightCur = document.getElementById('rightCur');
const rightMax = document.getElementById('rightMax');

const leftRenderer = new AnalogMeterRenderer(document.getElementById('leftCanvas'));
const rightRenderer = new AnalogMeterRenderer(document.getElementById('rightCanvas'));

const playBtn = document.getElementById('playBtn');
const signalSelect = document.getElementById('signalSelect');
const monitorBtn = document.getElementById('monitorBtn');
const peakHoldBtn = document.getElementById('peakHoldBtn');
const resetPeakBtn = document.getElementById('resetPeakBtn');
const trimSlider = document.getElementById('trimSlider');
const trimValue = document.getElementById('trimValue');

let paletteIdx = 0;
let collapsed = false;
let pinned = false;
let peakHoldMode = PeakHoldMode.Auto2s;
let driveTrimDb = 0;

let running = true;
let monitorAudible = false;
let signalType = 'mixbus';
let simPhase = 0;
let simSampleCounter = 0;

// Optional Web Audio (for audible monitoring or live iPad mic input)
let audioCtx = null;
let micAnalyserL = null;
let micAnalyserR = null;
let micStream = null;
let micBufL = null;
let micBufR = null;
let synthNode = null;
let monitorGain = null;

function applyPalette(idx) {
  paletteIdx = ((idx % PALETTES.length) + PALETTES.length) % PALETTES.length;
  const pal = PALETTES[paletteIdx];
  shell.setAttribute('data-palette', pal.id);
  paletteBadge.textContent = pal.short;
  leftRenderer.setPalette(paletteIdx);
  rightRenderer.setPalette(paletteIdx);
}

function setCollapsed(next) {
  collapsed = next;
  const curH = shell.getBoundingClientRect().height;
  shell.classList.toggle('collapsed', collapsed);
  if (collapsed) {
    shell.dataset.expandedHeight = String(Math.round(curH));
    shell.style.height = `${Math.max(136, Math.round(curH * 0.62))}px`;
  } else {
    const restoreH = Number(shell.dataset.expandedHeight) || 452;
    shell.style.height = `${Math.max(240, restoreH)}px`;
  }
  updateDimsBadge();
}

function setPinned(next) {
  pinned = next;
  shell.classList.toggle('pinned', pinned);
  pinBtn.classList.toggle('pin-active', pinned);
  floatPinBtn.classList.toggle('pin-active', pinned);
}

function updateDimsBadge() {
  const r = shell.getBoundingClientRect();
  dimsBadge.textContent = `${Math.round(r.width)} × ${Math.round(r.height)}`;
}

// Control event bindings
paletteBtn.addEventListener('click', () => applyPalette(paletteIdx + 1));
floatPaletteBtn.addEventListener('click', () => applyPalette(paletteIdx + 1));
collapseBtn.addEventListener('click', () => setCollapsed(true));
floatExpandBtn.addEventListener('click', () => setCollapsed(false));
pinBtn.addEventListener('click', () => setPinned(!pinned));
floatPinBtn.addEventListener('click', () => setPinned(!pinned));

// Touch reveal in collapsed mode + double-click bezel to restore
let touchRevealTimer = null;
shell.addEventListener('pointerdown', (e) => {
  if (!collapsed) return;
  if (e.target.closest('.floating-controls') || e.target.closest('.resize-grip')) return;
  shell.classList.add('touch-reveal');
  clearTimeout(touchRevealTimer);
  touchRevealTimer = setTimeout(() => shell.classList.remove('touch-reveal'), 2800);
});

shell.addEventListener('dblclick', (e) => {
  if (collapsed && !e.target.closest('.floating-controls')) {
    setCollapsed(false);
  }
});

modeSelect.addEventListener('change', () => {
  const m = Number(modeSelect.value);
  engine.setMode(m);
  const label = m === MeterMode.PPM ? 'PPM' : 'VU';
  leftRenderer.setModeLabel(label);
  rightRenderer.setModeLabel(label);
});

refSelect.addEventListener('change', () => {
  engine.setReferenceDbFS(Number(refSelect.value));
});

routingSelect.addEventListener('change', () => {
  const r = Number(routingSelect.value);
  engine.setRouting(r);
  if (r === RoutingMode.MidSide) {
    leftLabel.textContent = 'M';
    rightLabel.textContent = 'S';
  } else if (r === RoutingMode.Mono) {
    leftLabel.textContent = 'L+R';
    rightLabel.textContent = 'L+R';
  } else {
    leftLabel.textContent = 'L';
    rightLabel.textContent = 'R';
  }
});

const resetPeaks = () => engine.resetPeaks();
document.getElementById('leftMeterWrap').addEventListener('click', resetPeaks);
document.getElementById('rightMeterWrap').addEventListener('click', resetPeaks);
document.getElementById('leftMaxBox').addEventListener('click', resetPeaks);
document.getElementById('rightMaxBox').addEventListener('click', resetPeaks);
resetPeakBtn.addEventListener('click', resetPeaks);

peakHoldBtn.addEventListener('click', () => {
  peakHoldMode = (peakHoldMode + 1) % 3;
  engine.setPeakHoldMode(peakHoldMode);
  const show = peakHoldMode !== PeakHoldMode.Off;
  leftRenderer.setShowPeakNeedle(show);
  rightRenderer.setShowPeakNeedle(show);
  const labels = ['Peak: Auto 2s', 'Peak: Hold', 'Peak: Off'];
  peakHoldBtn.textContent = labels[peakHoldMode];
});

trimSlider.addEventListener('input', () => {
  driveTrimDb = Number(trimSlider.value);
  trimValue.textContent = `${driveTrimDb >= 0 ? '+' : ''}${driveTrimDb.toFixed(1)} dB`;
});

// Size presets
document.querySelectorAll('.size-btn').forEach((btn) => {
  btn.addEventListener('click', () => {
    document.querySelectorAll('.size-btn').forEach((b) => b.classList.remove('active'));
    btn.classList.add('active');
    const [w, h] = btn.dataset.size.split('x').map(Number);
    shell.style.width = `${Math.min(w, window.innerWidth - 32)}px`;
    shell.style.height = `${collapsed ? Math.round(h * 0.62) : h}px`;
    shell.dataset.expandedHeight = String(h);
    updateDimsBadge();
  });
});

// Touch + Mouse drag resize grip
const resizeGrip = document.getElementById('resizeGrip');
let draggingResize = false;
let dragStartX = 0;
let dragStartY = 0;
let startW = 0;
let startH = 0;

resizeGrip.addEventListener('pointerdown', (e) => {
  e.preventDefault();
  draggingResize = true;
  dragStartX = e.clientX;
  dragStartY = e.clientY;
  const rect = shell.getBoundingClientRect();
  startW = rect.width;
  startH = rect.height;
  resizeGrip.setPointerCapture(e.pointerId);
});

resizeGrip.addEventListener('pointermove', (e) => {
  if (!draggingResize) return;
  const maxW = Math.min(1280, window.innerWidth - 24);
  const newW = Math.max(320, Math.min(maxW, startW + (e.clientX - dragStartX) * 1.4));
  const minH = collapsed ? 128 : 220;
  const newH = Math.max(minH, Math.min(720, startH + (e.clientY - dragStartY)));
  shell.style.width = `${Math.round(newW)}px`;
  shell.style.height = `${Math.round(newH)}px`;
  if (!collapsed) shell.dataset.expandedHeight = String(Math.round(newH));
  updateDimsBadge();
});

resizeGrip.addEventListener('pointerup', (e) => {
  draggingResize = false;
  if (resizeGrip.hasPointerCapture(e.pointerId)) {
    resizeGrip.releasePointerCapture(e.pointerId);
  }
});

// ==================== AUDIO SIGNAL GENERATOR & MIC ====================
function stopMic() {
  if (micStream) {
    micStream.getTracks().forEach((t) => t.stop());
    micStream = null;
  }
  micAnalyserL = null;
  micAnalyserR = null;
}

async function startMic() {
  stopMic();
  try {
    if (!audioCtx) audioCtx = new (window.AudioContext || window.webkitAudioContext)();
    if (audioCtx.state === 'suspended') await audioCtx.resume();
    micStream = await navigator.mediaDevices.getUserMedia({ audio: { echoCancellation: false, noiseSuppression: false, autoGainControl: false } });
    const src = audioCtx.createMediaStreamSource(micStream);
    const splitter = audioCtx.createChannelSplitter(2);
    src.connect(splitter);
    micAnalyserL = audioCtx.createAnalyser();
    micAnalyserR = audioCtx.createAnalyser();
    micAnalyserL.fftSize = 1024;
    micAnalyserR.fftSize = 1024;
    splitter.connect(micAnalyserL, 0);
    splitter.connect(micAnalyserR, src.channelCount > 1 ? 1 : 0);
    micBufL = new Float32Array(micAnalyserL.fftSize);
    micBufR = new Float32Array(micAnalyserR.fftSize);
    engine.prepare(audioCtx.sampleRate);
  } catch (err) {
    alert('Microphone access was blocked or unavailable. Switching back to Analog Stereo Mix Bus.');
    signalSelect.value = 'mixbus';
    signalType = 'mixbus';
    engine.prepare(SIM_SAMPLE_RATE);
  }
}

function setupAudibleMonitor(enable) {
  monitorAudible = enable;
  monitorBtn.textContent = enable ? '🔊 Audio On' : '🔇 Visual Only';
  monitorBtn.classList.toggle('active-chip', enable);

  if (enable && signalType !== 'mic') {
    if (!audioCtx) audioCtx = new (window.AudioContext || window.webkitAudioContext)();
    if (audioCtx.state === 'suspended') audioCtx.resume();
    if (!synthNode) {
      // Lightweight ScriptProcessor fallback for broad Safari/iPadOS support
      synthNode = audioCtx.createScriptProcessor(1024, 0, 2);
      monitorGain = audioCtx.createGain();
      monitorGain.gain.value = 0.25;
      synthNode.onaudioprocess = (ev) => {
        const outL = ev.outputBuffer.getChannelData(0);
        const outR = ev.outputBuffer.getChannelData(1);
        if (!running || !monitorAudible || signalType === 'mic') {
          outL.fill(0);
          outR.fill(0);
          return;
        }
        generateStereoProgram(outL, outR, audioCtx.sampleRate, true);
      };
      synthNode.connect(monitorGain);
      monitorGain.connect(audioCtx.destination);
    }
  }
}

monitorBtn.addEventListener('click', () => setupAudibleMonitor(!monitorAudible));

signalSelect.addEventListener('change', () => {
  signalType = signalSelect.value;
  engine.resetPeaks();
  if (signalType === 'mic') {
    startMic();
  } else {
    stopMic();
    engine.prepare(SIM_SAMPLE_RATE);
  }
});

playBtn.addEventListener('click', () => {
  running = !running;
  playBtn.textContent = running ? '■ Stop Signal' : '▶ Start Signal';
  playBtn.classList.toggle('running', running);
});
playBtn.textContent = '■ Stop Signal';
playBtn.classList.add('running');

// Rich realistic musical program synthesizer (drivable straight into our 2nd-order VU physics!)
let monitorSampleIdx = 0;

function generateStereoProgram(bufL, bufR, sr, isMonitorPath = false) {
  const n = bufL.length;
  const trimLinear = Math.pow(10, driveTrimDb / 20);
  const refRms = Math.pow(10, -18 / 20); // calibrated nominal RMS at -18 dBFS
  const baseAmp = refRms * Math.SQRT2 * trimLinear;

  let idx = isMonitorPath ? monitorSampleIdx : simSampleCounter;

  for (let i = 0; i < n; i++) {
    const t = idx / sr;
    idx++;

    let l = 0;
    let r = 0;

    if (signalType === 'tone0vu') {
      // Exact ANSI 1 kHz 0 VU burst: 1.0s ON, 0.7s OFF so you can watch exact 300ms rise & 1.1% overshoot!
      const cycle = t % 1.7;
      const on = cycle < 1.0 ? 1 : 0;
      const s = on * baseAmp * Math.sin(2 * Math.PI * 1000 * t);
      l = s;
      r = s;
    } else if (signalType === 'pingpong') {
      // Rhythmic stereo ping-pong synth chords to inspect L/R independence & Mid/Side mode
      const beat = (t * 2.0) % 4.0;
      const beatFrac = beat % 1.0;
      const env = Math.exp(-beatFrac * 4.5) * (1 - Math.exp(-beatFrac * 90));
      const freq = beat < 2 ? 220 : 277.18;
      const sig = baseAmp * 1.15 * env * (0.7 * Math.sin(2 * Math.PI * freq * t) + 0.3 * Math.sin(2 * Math.PI * freq * 2 * t));
      const panL = Math.floor(beat) % 2 === 0 ? 1.0 : 0.18;
      const panR = Math.floor(beat) % 2 === 0 ? 0.18 : 1.0;
      l = sig * panL;
      r = sig * panR;
    } else {
      // Musical stereo mix bus (112 BPM kick + snare + warm bass + wide stereo Rhodes/pad)
      const hotBoost = signalType === 'hotmaster' ? 1.48 : 0.96;
      const bpm = 112;
      const beatPos = (t * bpm) / 60;
      const barFrac = beatPos % 4;
      const qFrac = beatPos % 1;

      // Punchy analog kick on beats 0, 1.75, 2
      const kickEnv = Math.exp(-qFrac * 11) * (barFrac < 1 || (barFrac >= 2 && barFrac < 3) ? 1.0 : 0.35);
      const kickFreq = 48 + 75 * Math.exp(-qFrac * 24);
      const kick = kickEnv * Math.sin(2 * Math.PI * kickFreq * qFrac) * 0.78;

      // Snare burst on beats 1 and 3
      const snarePhase = (barFrac + 3) % 2;
      const snareOn = snarePhase < 0.45 ? Math.exp(-snarePhase * 14) : 0;
      const noiseL = Math.sin(idx * 12.9898) * 43758.5453;
      const noiseR = Math.sin(idx * 78.2331) * 43758.5453;
      const nL = (noiseL - Math.floor(noiseL)) * 2 - 1;
      const nR = (noiseR - Math.floor(noiseR)) * 2 - 1;
      const snareL = snareOn * (0.55 * Math.sin(2 * Math.PI * 190 * t) + 0.45 * nL) * 0.72;
      const snareR = snareOn * (0.55 * Math.sin(2 * Math.PI * 193 * t) + 0.45 * nR) * 0.75;

      // Warm stereo electric piano chord swell (slightly asymmetric L/R for organic stereo needle dance)
      const swellL = 0.45 + 0.35 * Math.sin(2 * Math.PI * 0.42 * t + 0.3);
      const swellR = 0.45 + 0.35 * Math.sin(2 * Math.PI * 0.39 * t + 1.4);
      const chordL = swellL * (0.55 * Math.sin(2 * Math.PI * 261.63 * t) + 0.45 * Math.sin(2 * Math.PI * 329.63 * t));
      const chordR = swellR * (0.55 * Math.sin(2 * Math.PI * 392.00 * t) + 0.45 * Math.sin(2 * Math.PI * 493.88 * t));

      l = baseAmp * hotBoost * (kick * 0.95 + snareL * 0.85 + chordL * 0.42);
      r = baseAmp * hotBoost * (kick * 0.92 + snareR * 0.90 + chordR * 0.46);
    }

    // Soft analog console headroom clip at +/- 0.995
    bufL[i] = Math.max(-0.999, Math.min(0.999, l));
    bufR[i] = Math.max(-0.999, Math.min(0.999, r));
  }

  if (isMonitorPath) {
    monitorSampleIdx = idx;
  } else {
    simSampleCounter = idx;
  }
}

// Pre-allocated frame buffers (zero GC pressure in animation loop!)
const maxFrameSamples = 2048;
const frameBufL = new Float32Array(maxFrameSamples);
const frameBufR = new Float32Array(maxFrameSamples);

function formatDb(db, hasVal) {
  if (!hasVal || db <= -39.5) return '−∞';
  if (Math.abs(db) < 0.05) return '0.0';
  return db.toFixed(1);
}

let lastTime = performance.now();
let readoutTicks = 0;

function tick(now) {
  const dtSec = Math.min(0.04, Math.max(0.001, (now - lastTime) / 1000));
  lastTime = now;

  if (signalType === 'mic' && micAnalyserL && micAnalyserR && running) {
    micAnalyserL.getFloatTimeDomainData(micBufL);
    micAnalyserR.getFloatTimeDomainData(micBufR);
    const trimLinear = Math.pow(10, driveTrimDb / 20);
    const n = Math.min(micBufL.length, Math.round(dtSec * audioCtx.sampleRate));
    for (let i = 0; i < n; i++) {
      frameBufL[i] = micBufL[i] * trimLinear;
      frameBufR[i] = micBufR[i] * trimLinear;
    }
    engine.processBlock(frameBufL.subarray(0, n), frameBufR.subarray(0, n));
  } else {
    const n = Math.min(maxFrameSamples, Math.max(64, Math.round(dtSec * SIM_SAMPLE_RATE)));
    const sliceL = frameBufL.subarray(0, n);
    const sliceR = frameBufR.subarray(0, n);
    if (running) {
      generateStereoProgram(sliceL, sliceR, SIM_SAMPLE_RATE, false);
    } else {
      sliceL.fill(0);
      sliceR.fill(0);
    }
    engine.processBlock(sliceL, sliceR);
  }

  const snap = engine.readSnapshot();
  leftRenderer.render(snap.left.needleLinear, snap.left.peakNeedleLinear, snap.left.overloadLed);
  rightRenderer.render(snap.right.needleLinear, snap.right.peakNeedleLinear, snap.right.overloadLed);

  if (++readoutTicks >= 4) {
    readoutTicks = 0;
    leftCur.textContent = formatDb(snap.left.currentVuDb, snap.left.needleLinear > 0.01);
    leftMax.textContent = formatDb(snap.left.maxVuDb, snap.left.hasMax);
    rightCur.textContent = formatDb(snap.right.currentVuDb, snap.right.needleLinear > 0.01);
    rightMax.textContent = formatDb(snap.right.maxVuDb, snap.right.hasMax);
  }

  requestAnimationFrame(tick);
}

window.addEventListener('resize', updateDimsBadge);
applyPalette(0);
updateDimsBadge();
requestAnimationFrame(tick);
