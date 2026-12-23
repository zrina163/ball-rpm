import { Vector3 } from 'three';

function triple(field) {
    const parts = field.split(',');
    const values = parts.map(Number);
    if (parts.length !== 3 || parts.some(part => !part.trim()) || !values.every(Number.isFinite)) {
        return null;
    }
    return values;
}

// Format odgovara printf pozivu u main/calculate_motor_commands.c.
export function parseSerialLine(line) {
    const fields = line.replace(/\x1b\[[0-9;]*m/g, '').split('|');
    if (fields.length !== 5) return null;
    const header = fields[0].match(/\[\s*([\d.]+) s\]\s+seg\s+(\d+)\/\s*(\d+)/);
    const reference = fields[1].match(/ref: *\(([^)]+)\)/);
    const estimate = fields[2].match(/est: *\(([^)]+)\)/);
    const average = fields[3].match(/g_avg: *([\d.]+)/);
    const motors = fields[4].match(/motori: *(.+?) Hz/);
    if (!header || !reference || !estimate || !average || !motors) return null;

    const target = triple(reference[1]);
    const measured = triple(estimate[1]);
    const frequencies = triple(motors[1]);
    if (!target || !measured || !frequencies) return null;
    if (![Number(header[1]), Number(average[1])].every(Number.isFinite)) return null;
    // Zaokruživanje na tri decimale može malo promijeniti duljinu vektora.
    if ([target, measured].some(v => Math.abs(Math.hypot(...v) - 1) > 0.01)) return null;
    return {
        time: Number(header[1]),
        segment: header[2] + '/' + header[3],
        reference: new Vector3(...target).normalize(),
        gravity: new Vector3(...measured).normalize(),
        average: Number(average[1]),
        frequencies
    };
}

async function readLines(reader, callbacks) {
    const decoder = new TextDecoder();
    let pending = '';
    while (true) {
        const { value, done } = await reader.read();
        if (done) return callbacks.end('USB veza završena.');
        const lines = (pending + decoder.decode(value, { stream: true })).split('\n');
        pending = lines.pop().slice(-2048);
        for (const line of lines) {
            const sample = parseSerialLine(line);
            if (sample) {
                callbacks.sample(sample);
            } else if (line.includes('[+] Gotovo nakon') && line.includes('Konacni g_avg')) {
                return callbacks.end('Kraj zapisa ESP32');
            } else if (line.trim()) {
                callbacks.info(line.trim().slice(-160));
            }
        }
    }
}

export async function connectSerial(callbacks) {
    if (!navigator.serial) throw Error('Za USB otvori Chrome ili Edge na laptopu.');
    const port = await navigator.serial.requestPort();
    await port.open({ baudRate: 115200 });
    const reader = port.readable.getReader();

    // Petlja čita samo izlaz pločice. Prekid čitanja ne šalje naredbu motorima.
    readLines(reader, callbacks).catch(error => callbacks.end(error.message));
    return async function close() {
        try {
            await reader.cancel();
        } finally {
            reader.releaseLock();
            await port.close();
        }
    };
}
