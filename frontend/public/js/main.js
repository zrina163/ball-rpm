import { setupExperiment } from './controllers/experiment.js';
import { parseRecording } from './services/csv.js';
import { createScene } from './views/scene.js';
import { element, text } from './views/ui.js';
import { showHistory } from './views/history.js';

function showPage(name) {
    for (const button of document.querySelectorAll('nav button')) {
        const selected = button.dataset.page === name;
        button.classList.toggle('current', selected);
        element(button.dataset.page).hidden = !selected;
    }
    if (name === 'past') showHistory();
}

async function startApplication() {
    // /config govori je li poslužitelj pokrenut s Bleakom.
    const config = await (await fetch('/config')).json();
    const data = await (await fetch('./data/simulation.json')).json();
    const csv = await (await fetch('./data/mjerenje.csv')).text();
    const recording = parseRecording(csv);

    let draw = () => {};
    try {
        draw = await createScene();
    } catch (error) {
        text('hint', '3D nije dostupan. Provjeri WebGL 2 i model.glb.');
        console.warn(error);
    }

    for (const button of document.querySelectorAll('nav button')) {
        button.onclick = () => showPage(button.dataset.page);
    }
    element('source').onclick = () => showPage('settings');
    element('back').onclick = () => showPage('new');
    setupExperiment(data, recording, config.pythonImu, draw);
}

startApplication().catch(error => {
    text('msg', 'Provjeri radi li lokalni poslužitelj. ' + error.message);
});
