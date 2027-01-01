// 1:1 port of source/dsp/AnalogMeterPhysics.h for the iPad interactive preview.
// True 2nd-order D'Arsonval moving-coil damped harmonic oscillator + full-wave rectifier
// + mechanical end-stops + SSL peak-hold needle & overload LED.

export const SINE_FORM_FACTOR = Math.PI / (2 * Math.SQRT2); // 1.1107207345
export const PLUS3_VU_LINEAR = Math.pow(10, 3 / 20);        // 1.4125375446
export const MAX_STOP_LINEAR = 1.465;                       // Mechanical bumper slightly past +3 VU
export const COIL_SAT_CEILING = 2.25;
export const MIN_DISPLAY_DB = -40.0;

export const MeterMode = Object.freeze({
  VU: 0,
  VUFast: 1,
  PPM: 2,
});

export const RoutingMode = Object.freeze({
  Stereo: 0,
  MidSide: 1,
  Mono: 2,
});

export const PeakHoldMode = Object.freeze({
  Auto2s: 0,
  Infinite: 1,
  Off: 2,
});

export function linearToNormalizedArc(linearVal) {
  return Math.max(0, Math.min(1.035, linearVal / PLUS3_VU_LINEAR));
}

export function linearToVuDb(linearVal) {
  if (linearVal <= 0.01) return MIN_DISPLAY_DB;
  return Math.max(MIN_DISPLAY_DB, 20 * Math.log10(linearVal));
}

export class AnalogMeterChannel {
  constructor(sampleRate = 48000) {
    this.sampleRate = sampleRate;
    this.dt = 1 / sampleRate;
    this.refDbFS = -18.0;
    this.mode = MeterMode.VU;
    this.peakHoldMode = PeakHoldMode.Auto2s;
    this.setReferenceDbFS(-18.0);
    this.updateModeConstants();
    this.reset();
  }

  prepare(sampleRate) {
    this.sampleRate = Math.max(8000, sampleRate);
    this.dt = 1 / this.sampleRate;
    this.updateModeConstants();
    this.reset();
  }

  reset() {
    this.coilPos = 0;
    this.coilVel = 0;
    this.ppmEnvelope = 0;
    this.peakNeedleLinear = 0;
    this.peakHoldSamples = 0;
    this.maxVuDb = MIN_DISPLAY_DB;
    this.hasMax = false;
    this.overloadLed = 0;
    this.overloadHoldSamples = 0;
    this.digitalClipped = false;
  }

  resetPeaks() {
    this.peakNeedleLinear = this.coilPos;
    this.peakHoldSamples = 0;
    this.maxVuDb = linearToVuDb(this.coilPos);
    this.hasMax = this.coilPos > 1e-4;
    this.overloadLed = 0;
    this.overloadHoldSamples = 0;
    this.digitalClipped = false;
  }

  setReferenceDbFS(refDbFS) {
    this.refDbFS = Math.max(-30, Math.min(-3, refDbFS));
    this.refRmsLinear = Math.pow(10, this.refDbFS / 20);
    this.invRefGain = SINE_FORM_FACTOR / this.refRmsLinear;
    this.invPeakRefGain = 1 / (this.refRmsLinear * Math.SQRT2);
  }

  setMode(mode) {
    if (this.mode !== mode) {
      this.mode = mode;
      this.updateModeConstants();
    }
  }

  setPeakHoldMode(holdMode) {
    this.peakHoldMode = holdMode;
  }

  updateModeConstants() {
    let omegaN = 13.62;
    let zeta = 0.8127;
    if (this.mode === MeterMode.VUFast) {
      omegaN = 27.24;
      zeta = 0.785;
    }
    this.omegaSq = omegaN * omegaN;
    this.twoZetaOmega = 2 * zeta * omegaN;

    this.ppmAttackCoeff = 1 - Math.exp(-1 / (0.005 * this.sampleRate));
    this.ppmReleaseMult = Math.pow(10, -1 / (1.7 * this.sampleRate));
    const ppmOmega = 60.0;
    const ppmZeta = 0.96;
    this.ppmCoilOmegaSq = ppmOmega * ppmOmega;
    this.ppmCoilTwoZetaOmega = 2 * ppmZeta * ppmOmega;

    this.peakHoldDurationSamples = Math.round(this.sampleRate * 2.0);
    this.peakReleaseMult = Math.pow(10, -18 / (20 * this.sampleRate));

    this.ledHoldDurationSamples = Math.round(this.sampleRate * 0.22);
    this.ledDecayMult = Math.exp(-1 / (0.12 * this.sampleRate));
  }

  processSample(sample) {
    // Non-finite samples (NaN/Infinity) drive silence but still light the LED,
    // so they can never poison the oscillator state.
    const nonFinite = !Number.isFinite(sample);
    const absSample = nonFinite ? 0 : Math.abs(sample);
    let rectDrive = absSample * this.invRefGain;
    if (rectDrive > COIL_SAT_CEILING) {
      rectDrive = COIL_SAT_CEILING + 0.25 * Math.tanh(rectDrive - COIL_SAT_CEILING);
    }

    if (this.mode === MeterMode.PPM) {
      const peakDrive = absSample * this.invPeakRefGain;
      if (peakDrive > this.ppmEnvelope) {
        this.ppmEnvelope += this.ppmAttackCoeff * (peakDrive - this.ppmEnvelope);
      } else {
        this.ppmEnvelope *= this.ppmReleaseMult;
      }
      const target = Math.min(this.ppmEnvelope, MAX_STOP_LINEAR);
      const accel = this.ppmCoilOmegaSq * (target - this.coilPos) - this.ppmCoilTwoZetaOmega * this.coilVel;
      this.coilVel += accel * this.dt;
      this.coilPos += this.coilVel * this.dt;
    } else {
      const accel = this.omegaSq * (rectDrive - this.coilPos) - this.twoZetaOmega * this.coilVel;
      this.coilVel += accel * this.dt;
      this.coilPos += this.coilVel * this.dt;
    }

    if (!Number.isFinite(this.coilPos) || !Number.isFinite(this.coilVel) || !Number.isFinite(this.ppmEnvelope)) {
      this.coilPos = 0;
      this.coilVel = 0;
      this.ppmEnvelope = 0;
      this.peakNeedleLinear = 0;
    }

    if (this.coilPos < 0) {
      this.coilPos = 0;
      if (this.coilVel < 0) this.coilVel = -this.coilVel * 0.12;
    } else if (this.coilPos > MAX_STOP_LINEAR) {
      this.coilPos = MAX_STOP_LINEAR;
      if (this.coilVel > 0) this.coilVel = -this.coilVel * 0.18;
    }

    if (this.coilPos >= this.peakNeedleLinear) {
      this.peakNeedleLinear = this.coilPos;
      this.peakHoldSamples = this.peakHoldDurationSamples;
    } else if (this.peakHoldMode === PeakHoldMode.Auto2s) {
      if (this.peakHoldSamples > 0) {
        this.peakHoldSamples--;
      } else {
        this.peakNeedleLinear *= this.peakReleaseMult;
        if (this.peakNeedleLinear < this.coilPos) {
          this.peakNeedleLinear = this.coilPos;
        }
      }
    }

    const curDb = linearToVuDb(this.coilPos);
    if (this.coilPos > 1e-4 && (!this.hasMax || curDb > this.maxVuDb)) {
      this.maxVuDb = curDb;
      this.hasMax = true;
    }

    const isDigitalClip = nonFinite || absSample >= 0.9999;
    const isVuOverload = this.coilPos >= PLUS3_VU_LINEAR * 0.995;
    if (isDigitalClip) this.digitalClipped = true;

    if (isDigitalClip || isVuOverload) {
      this.overloadLed = 1.0;
      this.overloadHoldSamples = this.ledHoldDurationSamples;
    } else if (this.overloadHoldSamples > 0) {
      this.overloadHoldSamples--;
    } else {
      this.overloadLed *= this.ledDecayMult;
      if (this.overloadLed < 1e-4) this.overloadLed = 0;
    }
  }

  getSnapshot() {
    return {
      needleLinear: this.coilPos,
      peakNeedleLinear: this.peakNeedleLinear,
      currentVuDb: linearToVuDb(this.coilPos),
      maxVuDb: this.hasMax ? this.maxVuDb : MIN_DISPLAY_DB,
      hasMax: this.hasMax,
      overloadLed: this.overloadLed,
    };
  }
}

export class StereoMeterEngine {
  constructor(sampleRate = 48000) {
    this.left = new AnalogMeterChannel(sampleRate);
    this.right = new AnalogMeterChannel(sampleRate);
    this.routing = RoutingMode.Stereo;
  }

  prepare(sampleRate) {
    this.left.prepare(sampleRate);
    this.right.prepare(sampleRate);
  }

  resetPeaks() {
    this.left.resetPeaks();
    this.right.resetPeaks();
  }

  setReferenceDbFS(db) {
    this.left.setReferenceDbFS(db);
    this.right.setReferenceDbFS(db);
  }

  setMode(mode) {
    this.left.setMode(mode);
    this.right.setMode(mode);
  }

  setRouting(routing) {
    this.routing = routing;
  }

  setPeakHoldMode(holdMode) {
    this.left.setPeakHoldMode(holdMode);
    this.right.setPeakHoldMode(holdMode);
  }

  processBlock(leftArr, rightArr) {
    const n = leftArr.length;
    const invSqrt2 = Math.SQRT1_2;
    if (this.routing === RoutingMode.Stereo) {
      for (let i = 0; i < n; i++) {
        this.left.processSample(leftArr[i]);
        this.right.processSample(rightArr[i]);
      }
    } else if (this.routing === RoutingMode.MidSide) {
      for (let i = 0; i < n; i++) {
        const l = leftArr[i];
        const r = rightArr[i];
        this.left.processSample((l + r) * invSqrt2);
        this.right.processSample((l - r) * invSqrt2);
      }
    } else {
      for (let i = 0; i < n; i++) {
        const m = 0.5 * (leftArr[i] + rightArr[i]);
        this.left.processSample(m);
        this.right.processSample(m);
      }
    }
  }

  readSnapshot() {
    return {
      left: this.left.getSnapshot(),
      right: this.right.getSnapshot(),
    };
  }
}
