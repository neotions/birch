// Original Cavern creature cues, rendered to deterministic 48 kHz mono PCM.
import { writeFileSync } from "node:fs";

const sampleRate = 48000;
const tau = 2 * Math.PI;
const cues = [
    // duration, peak, [start Hz, end Hz, gain, onset s, duration s] resonators.
    ["enemy-giant", .65, .37, [[70, 46, 1, 0, .60], [131, 82, .38, .06, .42], [188, 156, .21, .19, .26]]],
    ["enemy-burrower", .36, .31, [[174, 285, 1, 0, .16], [210, 128, .62, .13, .18], [364, 230, .29, .16, .15]]],
    ["enemy-spore", .59, .30, [[130, 184, .65, 0, .43], [258, 395, .8, .13, .39], [515, 700, .18, .27, .29]]],
    ["enemy-shade", .61, .31, [[302, 219, .82, 0, .54], [455, 329, .48, .08, .37], [608, 428, .19, .21, .32]]],
    ["enemy-lightning", .48, .35, [[191, 310, .47, 0, .43], [386, 618, .83, .03, .37], [578, 926, .36, .11, .27], [769, 1236, .14, .16, .22]]],
    ["player-hurt", .23, .32, [[131, 63, 1, 0, .21], [228, 118, .37, .012, .14], [305, 229, .16, .03, .12]]],
];
const ease = (t) => {
    t = Math.min(1, Math.max(0, t));
    return t * t * (3 - 2 * t);
};
for (const [file, seconds, peak, modes] of cues) {
    const frames = Math.round(seconds * sampleRate);
    const samples = new Float64Array(frames);
    let rawPeak = 0;
    for (let i = 0; i < frames; ++i) {
        const t = i / sampleRate;
        let value = 0;
        for (const [from, to, gain, delay, length] of modes) {
            const s = t - delay;
            if (s <= 0 || s >= length) continue;
            const env = ease(s / Math.min(.035, length * .22)) *
                        ease((length - s) / Math.min(.17, length * .60));
            const phase = tau * (from * s + (to - from) * s * s / (2 * length));
            value += gain * env * Math.sin(phase);
        }
        samples[i] = value;
        rawPeak = Math.max(rawPeak, Math.abs(value));
    }
    const wav = Buffer.alloc(44 + frames * 2);
    wav.write("RIFF", 0); wav.writeUInt32LE(wav.length - 8, 4);
    wav.write("WAVEfmt ", 8); wav.writeUInt32LE(16, 16);
    wav.writeUInt16LE(1, 20); wav.writeUInt16LE(1, 22);
    wav.writeUInt32LE(sampleRate, 24); wav.writeUInt32LE(sampleRate * 2, 28);
    wav.writeUInt16LE(2, 32); wav.writeUInt16LE(16, 34);
    wav.write("data", 36); wav.writeUInt32LE(frames * 2, 40);
    for (let i = 0; i < frames; ++i)
        wav.writeInt16LE(Math.round(32767 * peak * samples[i] / rawPeak), 44 + i * 2);
    writeFileSync(new URL(`../games/dangerous_cavern/audio/${file}.wav`, import.meta.url), wav);
}
