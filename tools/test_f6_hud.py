"""Bundle the real Luau files with an offline native-sprite test fixture."""
import subprocess
import sys
from pathlib import Path

root = Path(__file__).resolve().parents[1]
ui = root / 'ui'
parts = []
for name in ('vi_stance_font', 'vi_stance_hud'):
    src = (ui / 'lib' / (name + '.luau')).read_text(encoding='utf-8')
    parts.append(f'modules.{name} = (function()\n{src}\nend)()')
panel = (ui / 'vi_stance.luau').read_text(encoding='utf-8').replace('@STANCE_SESSION@', '0123456789abcdef')
parts.append('do\n' + panel + '\nend')
test = (root / 'tests/f6_hud_test.luau').read_text(encoding='utf-8')
dest = root / 'build/f6_hud_test.luau'
dest.parent.mkdir(exist_ok=True)
dest.write_text(test.replace('-- INSERT_SOURCES', '\n'.join(parts)), encoding='utf-8')
raise SystemExit(subprocess.call([sys.argv[1], str(dest), *sys.argv[2:]]))
