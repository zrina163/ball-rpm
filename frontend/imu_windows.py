"""WT901 → Bleak → lokalni HTTP poslužitelj. Pokreće se iz IMU-Windows.bat."""
import asyncio
import time

from bleak import BleakClient, BleakScanner
from local_server import SensorStream, create_server, open_page

NOTIFY = "0000ffe4-0000-1000-8000-00805f9a34fb"


async def choose_device():
    print("Uključi WT901. Zatvori druge BLE čitače. Tražim uređaje 7 s…")
    devices = await BleakScanner.discover(timeout=7)
    if not devices:
        print("Nema BLE uređaja. Provjeri Bluetooth.")
        return None

    def sort_key(device):
        name = (device.name or "").upper()
        return (not name.startswith(("WT", "WIT")), name)

    devices.sort(key=sort_key)
    for number, device in enumerate(devices, start=1):
        print(number, device.name or "bez imena", device.address)

    while True:
        choice = input("Upiši redni broj IMU-a, npr. 2 (0 za izlaz): ").strip()
        if choice == "0":
            return None
        if choice.isdecimal() and 1 <= int(choice) <= len(devices):
            return devices[int(choice) - 1]
        print("Upiši samo broj s početka retka.")


async def read_sensor(device, stream):
    last_packet = time.monotonic()

    def on_packet(characteristic, data):
        nonlocal last_packet
        last_packet = time.monotonic()
        # Kutovi se dekodiraju na jednom mjestu u JS-u za obje BLE veze.
        stream.publish({"data": list(data), "stamp": last_packet})

    async with BleakClient(device, timeout=15) as client:
        await client.start_notify(NOTIFY, on_packet)
        last_packet = time.monotonic()
        stream.publish({"status": "BLE spojen · čekam pakete FFE4"})
        while client.is_connected:
            await asyncio.sleep(0.5)
            if time.monotonic() - last_packet > 8:
                raise TimeoutError("Nema paketa na FFE4 već 8 s")


async def main():
    device = await choose_device()
    if device is None:
        return

    stream = SensorStream()
    with create_server(stream) as server:
        open_page(server)
        try:
            while True:
                try:
                    stream.publish({"status": "Spajanje na WT901…"})
                    await read_sensor(device, stream)
                    stream.publish({"status": "BLE prekinut. Pokušavam ponovno."})
                except Exception as error:
                    stream.publish({"status": f"{type(error).__name__}: {error}. Pokušavam za 3 s."})
                await asyncio.sleep(3)
        finally:
            server.shutdown()


if __name__ == "__main__":
    try:
        asyncio.run(main())
    except KeyboardInterrupt:
        print("Kraj.")
