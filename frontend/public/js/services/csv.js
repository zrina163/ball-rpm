import { imuSample } from '../models/rotation.js';

export function parseRecording(text) {
    const [header, ...lines] = text.trim().split(/\r?\n/);
    const columns = header.split(',').map(name => name.trim());
    const indices = ['time_s', 'roll', 'pitch', 'yaw'].map(name => columns.indexOf(name));
    const samples = [];
    let lastTime = -1;

    for (const line of lines) {
        if (!line.trim()) continue;
        const fields = line.split(',');
        const values = indices.map(index => fields[index]?.trim() ? Number(fields[index]) : NaN);
        const time = values[0];
        if (!values.every(Number.isFinite) || time < 0 || time < lastTime) {
            throw Error('Provjeri stupce time_s,roll,pitch,yaw i redoslijed vremena.');
        }
        if (time !== lastTime) samples.push(imuSample(...values));
        lastTime = time;
    }
    if (!samples.length) throw Error('CSV ne sadrži uzorke.');
    return samples;
}

export function downloadCsv(text, name) {
    const file = new Blob([text], { type: 'text/csv;charset=utf-8' });
    const link = document.createElement('a');
    link.href = URL.createObjectURL(file);
    link.download = name + '.csv';
    link.click();
    setTimeout(() => URL.revokeObjectURL(link.href), 3000);
}
