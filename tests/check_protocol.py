"""Run with Python 3 and g++ from the project folder (no hardware needed)."""
import pathlib
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))
from send_to_esp import frame, prepare

with tempfile.TemporaryDirectory() as temp:
    out = pathlib.Path(temp) / 'parse'
    subprocess.run(['g++', '-std=c++11', '-Wall', '-Wextra', '-Werror',
                    str(ROOT / 'tests/parse.cpp'), '-o', str(out)], check=True)
    for text in ('Жорик на связи. Ещё один тест.', 'А'*7000,
                 'Первая строка.\n\nЕщё одна строка!', 'Ёжик 🐾 ау!'):
        rows = prepare(text)
        assert all(len(line) <= 37 for line in rows)
        assert int(subprocess.check_output([out], input=frame(rows))) == len(rows)
    assert prepare('Жорик на связи. Ещё один тест.') == ['Жорик на связи. Ещё один тест.']
    assert prepare('А'*7000)[-1].endswith('...')
    for data in (b'SHOW\t\xd0\n', b'SHOW\t\n', b'X\tfirst\n',
                 b'SHOW\ta\x1e\n', b'SHOW\t'+b'A'*38+b'\n'):
        assert subprocess.run([out], input=data).returncode == 1
print('9 USB frames tested successfully')
