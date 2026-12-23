import { PacketReader } from './packets.js';

// Veza koja je proradila na Windowsima. Python drži BLE vezu i šalje JSON preko SSE.
export function connectPython(callbacks) {
    const events = new EventSource('/imu');
    const reader = new PacketReader(callbacks.sample, callbacks.info);
    let firstStamp = null;

    events.onmessage = event => {
        const message = JSON.parse(event.data);
        if (message.status) callbacks.info(message.status);
        if (message.data) {
            if (firstStamp === null) firstStamp = message.stamp;
            reader.push(message.data, message.stamp - firstStamp);
        }
    };
    events.onerror = () => callbacks.info('Provjeri radi li još Python. Čekam obnovu veze.');
    return () => events.close();
}

// Rezervna veza bez Pythona. Preglednik mora dopustiti pristup BLE uslugama.
async function findChannel(server) {
    const services = await server.getPrimaryServices();
    for (const service of services) {
        try {
            return await service.getCharacteristic(0xffe4);
        } catch (error) {
            if (error.name !== 'NotFoundError') throw error;
        }
    }
    throw Error('Nedostupan kanal FFE4. Zatvori ovaj poslužitelj i pokreni IMU-Windows.bat.');
}

export async function connectBrowser(callbacks) {
    if (!navigator.bluetooth) throw Error('Web Bluetooth nije dostupan. Koristi IMU-Windows.bat.');
    const device = await navigator.bluetooth.requestDevice({
        acceptAllDevices: true,
        optionalServices: [0xffe0, 0xffe5, 0xffe4, 0xfff0, 0xff00]
    });
    const reader = new PacketReader(callbacks.sample, callbacks.info);
    const disconnected = () => callbacks.end('Prekinuta BLE veza.');
    device.addEventListener('gattserverdisconnected', disconnected);
    let timer;

    function close() {
        clearTimeout(timer);
        device.removeEventListener('gattserverdisconnected', disconnected);
        device.gatt.disconnect();
    }

    try {
        callbacks.info('Tražim kanal FFE4…');
        const server = await device.gatt.connect();
        const channel = await findChannel(server);
        const start = performance.now();
        channel.addEventListener('characteristicvaluechanged', event => {
            const data = event.target.value;
            const bytes = new Uint8Array(data.buffer, data.byteOffset, data.byteLength);
            reader.push(bytes, (performance.now() - start) / 1000);
        });
        await channel.startNotifications();
        timer = setTimeout(() => {
            if (!reader.count) callbacks.info('Nema valjanih paketa. Probaj IMU-Windows.bat.');
        }, 4000);
        return close;
    } catch (error) {
        close();
        throw error;
    }
}
