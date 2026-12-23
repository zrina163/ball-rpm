import { imuSample } from '../models/rotation.js';

function decodePacket(bytes, time) {
    const data = new DataView(Uint8Array.from(bytes).buffer);
    // true označava little-endian zapis. Broj je predznačeni 16-bitni cijeli broj.
    function readFraction(offset) {
        return data.getInt16(offset, true) / 32768;
    }

    if (bytes.length === 40) {
        // Provjera formata 55 67 prema ranijim snimkama našeg WT901.
        const components = [14, 16, 18, 20].map(readFraction);
        if (Math.abs(Math.hypot(...components) - 1) > 0.02) return null;
    }

    const offset = bytes.length - 6;
    const roll = readFraction(offset) * 180;
    const pitch = readFraction(offset + 2) * 180;
    const yaw = readFraction(offset + 4) * 180;
    return imuSample(time, roll, pitch, yaw);
}

export class PacketReader {
    constructor(onSample, onInfo) {
        this.onSample = onSample;
        this.onInfo = onInfo;
        this.buffer = [];
        this.count = 0;
        this.lastTime = null;
    }

    push(bytes, time) {
        // Jedna obavijest može sadržavati više paketa ili tek dio paketa.
        if (this.lastTime !== null && time - this.lastTime > 0.5) this.buffer = [];
        this.lastTime = time;
        this.buffer.push(...bytes);

        while (this.buffer.length >= 2) {
            const [header, type] = this.buffer;
            if (header !== 0x55 || (type !== 0x61 && type !== 0x67)) {
                this.buffer.shift();
                continue;
            }

            const length = type === 0x61 ? 20 : 40;
            if (this.buffer.length < length) break;
            const sample = decodePacket(this.buffer.slice(0, length), time);
            if (!sample) {
                this.buffer.shift();
                continue;
            }
            this.buffer.splice(0, length);
            this.onSample(sample);
            this.count++;
            if (this.count === 1 || this.count % 5 === 0) {
                this.onInfo('Primljeno uzoraka · ' + this.count + ' / 55 ' + type.toString(16));
            }
        }
        if (!this.count) this.onInfo('Stižu bajtovi, čekam valjan paket · ' + bytes.length + ' B');
    }
}
