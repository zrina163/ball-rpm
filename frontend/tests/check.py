"""Ne koristi stvarni hardver. Za izvođenje zatvori lokalni RPM poslužitelj."""
import os
import sys
import threading
import time
from pathlib import Path

from playwright.sync_api import sync_playwright

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import local_server as local


def choose(page, mode):
    page.click('[data-page="settings"]')
    page.click(f'[data-mode="{mode}"]')
    page.click('#back')


def check_simulation(page):
    page.fill('#name', 'Test 1')
    page.fill('#goal', '0,005')
    assert page.inner_text('#error')
    page.fill('#goal', '0,050')
    assert '0,00702' in page.inner_text('#residual')
    page.fill('#note', 'Pokus spremanja')
    page.click('#start')
    page.wait_for_function("document.querySelector('#m1').textContent.includes('Hz')")
    page.click('#end')
    page.wait_for_function("document.querySelector('#status').textContent.includes('spremljeno')")
    page.reload()
    page.wait_for_selector('#start:enabled')
    page.click('[data-page="past"]')
    page.wait_for_selector('#records button')
    assert 'Pokus spremanja' in page.inner_text('#records')
    with page.expect_download() as download:
        page.click('#records button')
    assert len(download.value.path().read_text().splitlines()) > 1
    page.click('[data-page="new"]')
    print('OK · Simulacija, validacija, povijest i CSV')


def check_sources(page):
    choose(page, 'usb')
    page.click('#start')
    page.wait_for_function("document.querySelector('#m1').textContent === '-500 Hz'")
    page.wait_for_function("document.querySelector('#status').textContent.includes('Zastoj')")
    page.click('#end')
    choose(page, 'imu')
    page.click('#start')
    page.wait_for_function("document.querySelector('#angle').textContent.includes('90,0')")
    page.click('#end')
    choose(page, 'csv')
    page.click('summary')
    page.select_option('#rate', '10')
    page.click('#start')
    page.wait_for_function("document.querySelector('#status').textContent.includes('spremljeno')", timeout=45000)
    with page.expect_download() as download:
        page.click('#save')
    assert len(download.value.path().read_text().splitlines()) == 1463
    print('OK · USB, BLE, zastoj, svi uzorci iz CSV-a')


def check_python(page, stream):
    page.reload()
    page.wait_for_selector('#start:enabled')
    assert page.inner_text('#start') == 'Snimaj'
    page.click('#start')
    for _ in range(50):
        if stream.listeners:
            break
        time.sleep(0.05)
    assert stream.listeners
    packet = bytearray(40)
    packet[:2] = bytes([85, 103])
    packet[14:16] = bytes([255, 127])
    packet[35] = 64
    for part in [packet[:20], packet[20:]]:
        stream.publish(dict(data=list(part), stamp=time.monotonic()))
    page.wait_for_function("document.querySelector('#angle').textContent.includes('90,0')")
    assert '55 67' in page.inner_text('#deviceInfo')
    page.click('#end')
    page.wait_for_function("document.querySelector('#status').textContent.includes('spremljeno')")
    print('OK · Python, SSE, paket 55 67 iz dva dijela')


def main():
    with local.create_server() as server, sync_playwright() as playwright:
        threading.Thread(target=server.serve_forever, daemon=True).start()
        browser = playwright.chromium.launch(
            executable_path=os.getenv('CHROME'), args=['--enable-unsafe-swiftshader']
        )
        page = browser.new_page(viewport=dict(width=1366, height=768))
        page.set_default_timeout(12000)
        errors = []
        page.on('pageerror', lambda error: errors.append(str(error)))
        page.add_init_script(path=Path(__file__).with_name('devices.js'))
        page.goto(local.URL)
        page.wait_for_selector('#start:enabled')
        assert not page.inner_text('#hint')
        if os.getenv('PREVIEW'):
            page.screenshot(path=os.environ['PREVIEW'], full_page=True)
        page.evaluate(Path(__file__).with_name('simulation.js').read_text(encoding='utf-8'))
        print('OK · tri potpune simulacije')
        check_simulation(page)
        check_sources(page)
        server.sensor = local.SensorStream()
        check_python(page, server.sensor)
        page.set_viewport_size(dict(width=390, height=844))
        assert page.evaluate('document.body.scrollWidth') == 390
        assert not errors, errors
        browser.close()
        server.shutdown()


if __name__ == '__main__':
    main()
