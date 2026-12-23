import { DOWN } from '../models/rotation.js';

export function element(id) {
    return document.getElementById(id);
}

export function text(id, value) {
    element(id).textContent = value;
}

export function status(message, warning = false) {
    text('status', message);
    element('status').classList.toggle('warn', warning);
}

export function format(value, digits = 3) {
    return value.toFixed(digits).replace('.', ',');
}

export function clock(seconds) {
    const minutes = String(Math.floor(seconds / 60)).padStart(2, '0');
    const rest = String(Math.floor(seconds % 60)).padStart(2, '0');
    return minutes + ':' + rest + '.' + Math.floor(seconds * 10 % 10);
}

export function lockForm(locked, mode) {
    for (const button of document.querySelectorAll('#modes button')) button.disabled = locked;
    element('name').disabled = locked;
    element('file').disabled = locked;
    element('start').disabled = locked;
    element('end').disabled = !locked;
    element('goal').disabled = locked || mode !== 'simulation';
    text('locked', locked ? 'Za promjenu izvora završi mjerenje.' : 'Odaberi izvor pa se vrati na mjerenje.');
}

const descriptions = {
    simulation: 'Kugla prati zadanu putanju uz ograničeno ubrzanje. Rezidualna akceleracija je procijenjeni centrifugalni ostatak.',
    csv: 'Reprodukcija snimljenih kutova prema vremenu uzorkovanja. Prosjek se računa po uzorcima.',
    imu: 'Iz kutova roll, pitch i yaw prikazuje se orijentacija senzora. Laptop ne upravlja motorima.',
    usb: 'Nagib dobivamo iz est. Zakret oko vertikale nije dostupan. Hz su naredbe prije ograničenja drivera.'
};

export function showMode(mode, pythonImu) {
    const simulation = mode === 'simulation';
    const motors = simulation || mode === 'usb';
    const live = mode === 'imu' || mode === 'usb';
    for (const button of document.querySelectorAll('#modes button')) {
        button.classList.toggle('on', button.dataset.mode === mode);
    }

    element('setup').hidden = !simulation;
    element('external').hidden = simulation;
    element('choose').hidden = mode !== 'csv';
    element('drive').hidden = !motors;
    element('angles').hidden = motors;
    element('playback').hidden = live;
    element('warning').hidden = mode !== 'usb';
    element('deviceInfo').hidden = !live;

    text('title', document.querySelector('#modes .on').textContent);
    text('desc', descriptions[mode]);
    text('help', descriptions[mode]);
    text('metric', motors ? 'Prosjek s centrifugalnim ostatkom' : 'Norma prosječnog smjera');
    text('scale', '0 – 1,02 g · posljednjih 60 s' + (simulation ? ' · cilj je narančast' : ''));
    text('detail', motors ? 'Odstupanje od reference' : 'Nagib od vertikale');
    text('timeLabel', simulation ? 'Procijenjeno vrijeme do cilja' : 'Izvor podataka');
    text('resLabel', simulation ? 'Procjena rezidualne akceleracije' : 'Trenutačni prosjek');
    text('end', live ? 'Završi zapis' : 'Zaustavi');
    text('start', live ? 'Spoji i snimaj' : 'Pokreni');

    if (mode === 'usb') text('deviceInfo', 'USB · 115200 baud · zatvori druge serijske monitore.');
    if (mode === 'imu' && pythonImu) {
        text('start', 'Snimaj');
        text('deviceInfo', 'Veza preko Pythona · ostavi prozor terminala otvoren.');
    } else if (mode === 'imu') {
        text('deviceInfo', 'Web Bluetooth · za provjerenu Python vezu pokreni IMU-Windows.bat umjesto POKRENI.bat.');
    }
}

export function clearView() {
    for (const id of ['log', 'msg', 'error', 'speed', 'segment', 'reference']) text(id, '');
    for (const id of ['avg', 'err', 'angle', 'v0', 'v1', 'v2', 'm1', 'm2', 'm3', 'residual']) text(id, '—');
    for (const bar of document.querySelectorAll('#bars em')) bar.style.width = '0';
    element('curve').setAttribute('points', '');
    element('area').setAttribute('d', '');
    element('limit').setAttribute('d', '');
    element('save').disabled = true;
    text('clock', clock(0));
    status('Spremno');
}

export function showEstimate(parameters) {
    if (!parameters) {
        text('error', 'Unesi 0,010 do 0,100 g s najviše tri decimale.');
        text('duration', '—');
        return;
    }
    const seconds = Math.round(parameters.t_estimate_s);
    text('duration', Math.floor(seconds / 60) + ' min ' + seconds % 60 + ' s');
    text('speed', format(parameters.n_c, 2) + ' okr/min · kugla');
    text('residual', format(parameters.centrifugal_g, 5) + ' g');
}

function drawChart(measurement, goal) {
    const start = Math.max(0, measurement.latest.time - 60);
    const y = value => 100 - 100 * value / 1.02;
    const points = measurement.chart.map(point => [10 * (point.time - start), y(point.average)]);
    if (!points.length) return;
    element('curve').setAttribute('points', points.join(' '));
    const area = 'M' + points[0][0] + ',100 L' + points.join(' ') + ' L' + points.at(-1)[0] + ',100 Z';
    element('area').setAttribute('d', area);
    if (goal) element('limit').setAttribute('d', 'M0 ' + y(goal) + 'h600');
}

function showMotors(sample) {
    const coordinates = sample.reference.toArray().map(value => format(value));
    text('reference', 'Referenca · ' + coordinates.join(' / '));
    document.querySelectorAll('#bars em').forEach((bar, index) => {
        const frequency = sample.frequencies[index];
        const width = Math.min(Math.abs(frequency) / 50, 50);
        bar.style.width = width + '%';
        bar.style.left = (frequency < 0 ? 50 - width : 50) + '%';
        text('m' + (index + 1), Math.round(frequency) + ' Hz');
    });
}

export function showSample(measurement, goal) {
    const sample = measurement.latest;
    if (!sample) return;
    if (!goal) text('residual', format(sample.average, 4) + ' g');
    text('clock', clock(sample.time));
    text('segment', sample.segment ? 'Luk ' + sample.segment : 'Sustav kugle');
    sample.gravity.toArray().forEach((value, index) => text('v' + index, format(value)));
    text('avg', format(sample.average, 4) + ' g');
    const angle = sample.gravity.angleTo(sample.reference ?? DOWN);
    text('err', format(angle * 180 / Math.PI, 1) + '°');
    if (sample.reference) {
        showMotors(sample);
    } else {
        const labels = ['Roll', 'Pitch', 'Yaw'];
        text('angle', labels.map(key => key + ' ' + format(sample[key.toLowerCase()], 1) + '°').join(' · '));
    }
    drawChart(measurement, goal);
}
