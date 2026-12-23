import { loadMeasurements } from '../services/archive.js';
import { downloadCsv } from '../services/csv.js';
import { element } from './ui.js';

export async function showHistory() {
    const root = element('records');
    root.textContent = 'Učitavanje…';
    try {
        const entries = await loadMeasurements();
        root.textContent = entries.length ? '' : 'Još nema završenih mjerenja.';
        for (const entry of entries.reverse()) {
            const card = document.createElement('article');
            card.className = 'panel';
            // U predlošku su samo stalni elementi. Korisnički tekst upisujemo kao tekst.
            card.innerHTML = `
                <div class="row"><h2></h2><button>Preuzmi CSV</button></div>
                <small></small><p></p><b></b>
            `;
            const metadata = [entry.date, entry.source, entry.goal, entry.duration, entry.count + ' uzoraka'];
            card.querySelector('h2').textContent = entry.name;
            card.querySelector('small').textContent = metadata.filter(Boolean).join(' · ');
            card.querySelector('p').textContent = entry.note;
            card.querySelector('b').textContent = entry.metric + ' · ' + entry.result;
            card.querySelector('button').onclick = () => downloadCsv(entry.csv, 'RPM-' + entry.id);
            root.append(card);
        }
    } catch {
        root.textContent = 'Preglednik ne dopušta lokalnu pohranu. Preuzmi CSV iz detalja mjerenja.';
    }
}
