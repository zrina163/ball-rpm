// Uvozi prave module iz stranice i uspoređuje tri puna pokusa s ranijim rezultatima.
async () => {
    const { Simulation } = await import('/js/models/Simulation.js');
    const data = await (await fetch('/data/simulation.json')).json();
    const expected = [
        [10, 156959, 0.007781087841856575],
        [50, 13998, 0.010895633854462194],
        [100, 6471, 0.061834505926112074]
    ];

    for (const [key, steps, result] of expected) {
        const simulation = new Simulation(data.params[key], data.loops);
        let sample;
        while (!simulation.finished) {
            const previous = simulation.velocity.clone();
            sample = simulation.step();
            if (previous.distanceTo(simulation.velocity) > 0.0400001) throw Error('Ubrzanje');
            if (Math.abs(sample.orientation.length() - 1) > 1e-8) throw Error('Kvaternion');
            if (!sample.frequencies.every(Number.isFinite)) throw Error('Naredbe');
        }
        if (simulation.tick !== steps || Math.abs(sample.average - result) > 1e-8) {
            throw Error('Promijenjen rezultat za ' + key);
        }
    }
}
