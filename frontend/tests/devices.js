// Test USB šalje jedan redak u dva dijela kao što to može napraviti stvarni port.
function mockPort() {
    return {
        open: async () => {},
        close: async () => {},
        readable: new ReadableStream({
            start(controller) {
                const line = '[  2.40 s] seg  2/64 | ref: (+0.000, +0.000, -1.000) | est: (+0.000, +1.000, +0.000) | g_avg: 0.5300 | motori: -500, +231, +269 Hz\r\n';
                const data = new TextEncoder().encode(line);
                controller.enqueue(data.slice(0, 40));
                controller.enqueue(data.slice(40));
            }
        })
    };
}

function mockDevice() {
    const device = new EventTarget();
    const channel = new EventTarget();
    channel.startNotifications = async () => {
        channel.value = new DataView(new ArrayBuffer(20));
        channel.value.setUint16(0, 0x5561);
        channel.value.setInt16(14, 16384, true);
        channel.dispatchEvent(new Event('characteristicvaluechanged'));
    };
    const service = { getCharacteristic: async () => channel };
    const server = { getPrimaryServices: async () => [service] };
    device.gatt = { disconnect() {}, connect: async () => server };
    return device;
}

Object.defineProperty(navigator, 'serial', { value: { requestPort: async () => mockPort() } });
Object.defineProperty(navigator, 'bluetooth', { value: { requestDevice: async () => mockDevice() } });
