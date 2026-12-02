#!/usr/bin/env python3
"""Machine-readable command contracts use the real executable and real packages."""
import json
import pathlib
import shutil
import subprocess
import sys
import tempfile
binary, game = map(pathlib.Path, sys.argv[1:3])
def call(args):
    return subprocess.run([str(binary), *args], text=True, encoding="utf-8", capture_output=True, check=False)
result=call(['--validate','--game',str(game),'--json'])
assert result.returncode==0 and json.loads(result.stdout)['ok']
with tempfile.TemporaryDirectory(prefix='birch-cli-') as temp:
    fixture=pathlib.Path(temp)/'package café 日本語'
    shutil.copytree(game,fixture)
    manifest=fixture/'game.yaml'
    manifest.write_text(manifest.read_text(encoding="utf-8").replace('id: birch:fabric', '''id: 'birch:"fabric' '''), encoding='utf-8')
    result=call(['--validate','--game',str(fixture),'--json'])
    assert result.returncode==0, result.stderr
    assert json.loads(result.stdout)['game']=='birch:"fabric'
    manifest.write_text(manifest.read_text(encoding="utf-8").replace('birch:"fabric', 'birch:café日本語'), encoding="utf-8")
    result=call(['--validate','--game',str(fixture),'--json'])
    assert result.returncode==0 and json.loads(result.stdout)['game']=='birch:café日本語', result.stderr
    (fixture/'scripts/game.lua').write_text('error("test script failure")')
    result=call(['--validate','--game',str(fixture),'--json'])
    assert result.returncode!=0 and json.loads(result.stderr)['code']=='E_RUNTIME'
result=call(['--unknown','--json'])
assert result.returncode!=0 and json.loads(result.stderr)['code']=='E_RUNTIME'
result=call(['--validate','--game','/nonexistent/birch-package','--json'])
assert result.returncode!=0 and isinstance(json.loads(result.stderr),dict)
print('CLI valid/error JSON, unusual identifiers, missing packages, and protected script errors passed')
