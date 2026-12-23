// Zadržavamo ime i verziju baze kako bi stara mjerenja ostala dostupna.
function openDatabase() {
    return new Promise((resolve, reject) => {
        const request = indexedDB.open('rpm-sessions', 1);
        request.onupgradeneeded = () => {
            request.result.createObjectStore('sessions', { keyPath: 'id', autoIncrement: true });
        };
        request.onsuccess = () => resolve(request.result);
        request.onerror = () => reject(request.error);
    });
}

async function transaction(mode, action) {
    const database = await openDatabase();
    try {
        return await new Promise((resolve, reject) => {
            const transaction = database.transaction('sessions', mode);
            const request = action(transaction.objectStore('sessions'));
            transaction.oncomplete = () => resolve(request.result);
            transaction.onabort = () => reject(transaction.error);
        });
    } finally {
        database.close();
    }
}

export function saveMeasurement(entry) {
    return transaction('readwrite', store => store.add(entry));
}

export function loadMeasurements() {
    return transaction('readonly', store => store.getAll());
}
