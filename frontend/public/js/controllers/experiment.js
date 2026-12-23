import { Measurement } from '../models/Measurement.js';
import { Simulation } from '../models/Simulation.js';
import { connectBrowser, connectPython } from '../services/imu.js';
import { connectSerial } from '../services/esp32.js';
import { saveMeasurement } from '../services/archive.js';
import { downloadCsv, parseRecording } from '../services/csv.js';
import { showHistory } from '../views/history.js';
import {
    element, text, clock, format, status, lockForm, clearView, showMode, showEstimate, showSample
} from '../views/ui.js';

function readGoal(parameters) {
    // Decimalni zarez i točka su dopušteni. JSON ključevi su tisućinke g.
    const input = element('goal').value.trim().replace(',', '.');
    const scaled = Number(input) * 1000;
    const key = Math.round(scaled);
    if (Math.abs(scaled - key) > 0.0000001) return null;
    return parameters[key] ?? null;
}

export function setupExperiment(data, recording, pythonImu, draw) {
    let mode = pythonImu ? 'imu' : 'simulation';
    let fileName = 'mjerenje.csv';
    let measurement;
    let parameters;
    let current = null;

    function reset() {
        measurement = new Measurement();
        parameters = mode === 'simulation' ? readGoal(data.params) : null;
        clearView();
        showMode(mode, pythonImu);
        lockForm(false, mode);
        const source = mode === 'csv' ? fileName : element('title').textContent;
        text('source', source);
        if (mode === 'simulation') showEstimate(parameters);
        else text('duration', element('title').textContent);
    }

    function accept(sample) {
        const previous = measurement.latest;
        if (previous && sample.time < previous.time) {
            finish('Novi ciklus uređaja');
            return;
        }
        measurement.add(sample);
        element('save').disabled = false;
        current.lastSample = performance.now();
        if (current.live) status('● Primam podatke');
    }

    async function start(event) {
        event.preventDefault();
        if (current || (mode === 'simulation' && !parameters)) return;
        reset();
        lockForm(true, mode);
        const session = {
            started: new Date().toLocaleString('hr-HR'),
            live: mode === 'imu' || mode === 'usb',
            elapsed: 0,
            index: 0,
            lastSample: null
        };
        current = session;
        if (!session.live) {
            status('Mjerenje u tijeku');
            if (mode === 'simulation') {
                session.simulation = new Simulation(parameters, data.loops);
                accept(session.simulation.step());
            }
            return;
        }

        // Stari događaj nakon odspajanja ne smije završiti novo mjerenje.
        const callbacks = {
            sample(value) { if (session === current) accept(value); },
            info(message) { if (session === current) text('deviceInfo', message); },
            end(reason) { if (session === current) finish(reason); }
        };
        status('Spajanje…', true);
        element('end').disabled = true;
        try {
            let connect = pythonImu ? connectPython : connectBrowser;
            if (mode === 'usb') connect = connectSerial;
            const close = await connect(callbacks);
            if (current !== session) return await close();
            session.close = close;
            element('end').disabled = false;
            if (!measurement.latest) status('Čekam podatke', true);
        } catch (error) {
            if (session !== current) return;
            text('error', error.message);
            await finish('Odspojeno');
        }
    }

    function archiveEntry(started) {
        const latest = measurement.latest;
        return {
            date: started,
            name: element('name').value.trim() || 'Mjerenje ' + started,
            note: element('note').value,
            source: element('source').textContent,
            goal: parameters ? 'Cilj ' + format(parameters.g_cilj) + ' g' : '',
            metric: element('metric').textContent,
            result: format(latest.average, 4) + ' g',
            duration: clock(latest.time - measurement.firstTime),
            count: measurement.rows.length,
            csv: measurement.toCsv()
        };
    }

    async function finish(reason = 'Završeno') {
        if (!current) return;
        const session = current;
        current = null;
        element('end').disabled = true;
        status(reason);
        showSample(measurement, parameters?.g_cilj);
        try {
            if (session.close) await session.close();
        } catch (error) {
            text('error', 'Zatvaranje veze: ' + error.message);
        }
        try {
            if (measurement.latest) {
                await saveMeasurement(archiveEntry(session.started));
                status(reason + ' · spremljeno');
                if (!element('past').hidden) showHistory();
            }
        } catch {
            text('error', 'Pohrana nije uspjela. Preuzmi CSV prije novog mjerenja.');
        } finally {
            lockForm(false, mode);
        }
    }

    function advance(session, seconds) {
        session.elapsed += seconds * Number(element('rate').value);
        if (mode === 'simulation') {
            const simulation = session.simulation;
            while (!simulation.finished && simulation.time <= session.elapsed) {
                accept(simulation.step());
            }
            if (simulation.finished) finish();
        } else {
            while (session.index < recording.length && recording[session.index].time <= session.elapsed) {
                accept(recording[session.index]);
                session.index++;
            }
            if (session.index === recording.length) finish();
        }
    }

    let previousFrame = performance.now();
    let lastDisplay = 0;
    function animate(now) {
        // Nakon povratka s druge kartice ne nadoknađujemo minute odjednom.
        const seconds = Math.max(0, Math.min(0.25, (now - previousFrame) / 1000));
        previousFrame = now;
        if (current && !current.live) advance(current, seconds);
        if (current?.live && current.lastSample !== null && now - current.lastSample > 1000) {
            status('Zastoj podataka', true);
        }
        if (current && now - lastDisplay > 80) {
            showSample(measurement, parameters?.g_cilj);
            lastDisplay = now;
        }
        draw(measurement);
        requestAnimationFrame(animate);
    }

    for (const button of document.querySelectorAll('#modes button')) {
        button.onclick = () => {
            mode = button.dataset.mode;
            reset();
        };
    }
    element('file').onchange = async event => {
        const file = event.target.files[0];
        if (!file) return;
        try {
            const parsed = parseRecording(await file.text());
            if (current || mode !== 'csv') return;
            recording = parsed;
            fileName = file.name;
            reset();
            text('log', fileName + ' · ' + recording.length + ' uzoraka');
        } catch (error) {
            text('msg', error.message);
        } finally {
            event.target.value = '';
        }
    };
    element('goal').oninput = reset;
    element('experiment').onsubmit = start;
    element('end').onclick = () => finish();
    element('save').onclick = () => downloadCsv(measurement.toCsv(), 'RPM');
    reset();
    requestAnimationFrame(animate);
}
