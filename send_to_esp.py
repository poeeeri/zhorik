"""Send one explicitly selected reply to an ESP32 CYD over USB."""
import argparse
import re
import subprocess
import textwrap
import time

COLS, PAGE_ROWS, MAX_ROWS = 37, 11, 88
PUNCT = str.maketrans({'–':'-', '—':'-', '«':'"', '»':'"', '“':'"', '”':'"', '’':"'", '…':'...'})

def prepare(text):
    text = re.sub(r'[^ -~\r\n\tА-Яа-яЁё]', ' ', text.translate(PUNCT))
    lines = []
    for para in text.splitlines():
        p = ' '.join(para.split())
        if p:
            lines.extend(textwrap.wrap(p, COLS, break_on_hyphens=False))
        elif lines and lines[-1]:
            lines.append('')
    while lines and not lines[-1]:
        lines.pop()
    if not lines:
        raise ValueError('Нет текста, который можно вывести.')
    if len(lines) > MAX_ROWS:
        lines = lines[:MAX_ROWS]
        lines[-1] = lines[-1][:COLS-3].rstrip() + '...'
    return lines

def frame(lines):
    data = ('SHOW\t' + '\x1e'.join(lines) + '\n').encode('utf-8')
    assert len(data) <= 8192
    return data

def main():
    p = argparse.ArgumentParser(description=__doc__)
    source = p.add_mutually_exclusive_group(required=True)
    source.add_argument('--text')
    source.add_argument('--clipboard', action='store_true')
    p.add_argument('--port')
    p.add_argument('--dry-run', action='store_true')
    a = p.parse_args()
    if not a.dry_run and not a.port:
        p.error('укажи --port COM5 или --dry-run')
    try:
        text = a.text if not a.clipboard else subprocess.check_output(
            ['powershell.exe', '-NoProfile', '-Command',
             '[Console]::OutputEncoding = [System.Text.UTF8Encoding]::new($false); Get-Clipboard -Raw'],
            encoding='utf-8')
        lines = prepare(text)
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        p.exit(1, f'{exc}\n')
    if a.dry_run:
        pages = (len(lines) + PAGE_ROWS - 1) // PAGE_ROWS
        for i in range(pages):
            print(f'=== {i + 1}/{pages} ===')
            print('\n'.join(lines[i*PAGE_ROWS:(i+1)*PAGE_ROWS]))
        return
    try:
        import serial
    except ImportError:
        p.exit(1, 'Установи зависимость: py -m pip install pyserial\n')
    try:
        with serial.Serial(a.port, 115200, timeout=0.25, write_timeout=2) as uart:
            time.sleep(2)
            uart.reset_input_buffer()
            uart.write(frame(lines))
            deadline = time.monotonic() + 4
            expected = f'OK {len(lines)}'.encode('ascii')
            while time.monotonic() < deadline:
                reply = uart.readline().rstrip(b'\r\n')
                if reply == expected:
                    print(f'OK: принято строк: {len(lines)}.')
                    return
                if reply.startswith(b'ERR'):
                    p.exit(1, 'ESP32 отклонила сообщение. Проверь, что прошит именно CYD-проект.\n')
    except serial.SerialException as exc:
        p.exit(1, f'{exc}\nПроверь порт и закрой Serial Monitor.\n')
    p.exit(1, 'Нет подтверждения от платы. Проверь прошивку и COM-порт.\n')

if __name__ == '__main__':
    main()
