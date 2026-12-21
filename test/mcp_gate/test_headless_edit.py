import importlib.util, json, os, shutil, sys, time
from pathlib import Path
sys.dont_write_bytecode = True
root = Path(__file__).resolve().parents[3]
spec = importlib.util.spec_from_file_location('mc', root / '.main/test/mcp_gate/mcp_client.py')
mc = importlib.util.module_from_spec(spec); spec.loader.exec_module(mc)
work = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else root / '.temp/mcp_headless_probe'
if work.exists(): shutil.rmtree(work)
work.mkdir(); (work / 'Scripts').mkdir()
for name in ('AHKDeck.exe', 'AutoHotkey64.exe'): shutil.copy2(root / '.build' / name, work / name)
script = work / 'Scripts' / 'managed.ahk'
base = '#Requires AutoHotkey v2.0\nmsg := "old"\nFileAppend msg "`n", A_ScriptDir "\\out.txt"\n'
script.write_bytes(base.encode('utf-8'))
env = dict(os.environ); env['AHKDECK_SETTINGS'] = str(work / 'settings.json'); env['AHKDECK_HOTKEYS'] = str(work / 'hotkeys.txt'); env.pop('AHKDECK_ALLOW_INTERNAL_WRITE_SCRIPT', None)
c = mc.McpStdio([str(work / 'AHKDeck.exe'), '--mcp-stdio'], work, env=env)
try:
    reply = c.request('initialize', {'protocolVersion':'2025-06-18','capabilities':{},'clientInfo':{'name':'headless-probe','version':'1'}})
    assert 'result' in reply, reply
    c.notify('notifications/initialized')
    listing, err = c.tool('list_scripts', {}); assert not err, listing
    print('scripts', [(x.get('id'), x.get('name')) for x in listing.get('scripts', [])])
    item = next(x for x in listing['scripts'] if x['name'] == 'managed.ahk'); sid = item['id']
    edited, err = c.tool('edit_editor', {'script': sid, 'content': base.replace('old', 'new')}); assert not err and edited['saved'] is False and edited['dirty'] is True, edited
    assert script.read_bytes() == base.encode('utf-8'), 'edit touched disk'
    patched, err = c.tool('patch_editor', {'edits':[{'op':'replace','old_text':'"new"','new_text':'"patched"'}]}); assert not err and patched['applied'] is True, patched
    checked, err = c.tool('check_editor', {'script': sid}); assert not err and checked.get('ok') is True, checked
    valid, err = c.tool('validate_editor', {}); assert not err and valid.get('ok') is True, valid
    ran, err = c.tool('run_editor', {'timeout_ms': 6000}); assert ran.get('verdict') == 'pass', ran
    out = work / 'temp/work/out.txt'; assert out.read_text(encoding='utf-8').strip() == 'patched', out.read_text() if out.exists() else 'missing'
    assert script.read_bytes() == base.encode('utf-8'), 'dirty run touched disk'
    assert ran.get('script_dir') == 'temp', ran
    saved, err = c.tool('save_script', {'script': sid}); assert not err and saved.get('saved') is True and saved.get('backup'), saved
    disk = script.read_text(encoding='utf-8'); assert 'patched' in disk and 'old' not in disk
    again, err = c.tool('save_script', {'script': sid}); assert not err and again.get('unchanged') is True, again
    reloaded, err = c.tool('edit_editor', {'script': sid, 'content': disk.replace('patched','second')}); assert not err and reloaded['dirty'] is True, reloaded
    script.write_text(disk + '; external edit\r\n', encoding='utf-8', newline='')
    conflict, err = c.tool('save_script', {'script': sid}); assert conflict.get('ok') is False and '基线' in conflict.get('error',''), conflict
    assert script.read_bytes().endswith(b'; external edit\r\n'), 'conflict overwrote disk'
    final, err = c.tool('edit_editor', {'script': sid, 'content': '#Requires AutoHotkey v2.0\nFileAppend "saved`n", A_ScriptDir "\\saved.txt"\n'}); assert not err, final
    saved2, err = c.tool('save_script', {'script': sid}); assert not err and saved2.get('saved') is True, saved2
    rr, err = c.tool('run_script', {'script': sid, 'timeout_ms': 6000}); assert rr.get('verdict') == 'pass' and rr.get('script_dir') is None or rr.get('verdict') == 'pass', rr
    realout = work / 'Scripts/saved.txt'; assert realout.read_text(encoding='utf-8').strip() == 'saved', rr
    print('HEADLESS_MCP_OK', {'dirty_run_dir': ran.get('script_dir'), 'saved_bytes': saved.get('bytes'), 'conflict': conflict.get('error'), 'backup': bool(saved.get('backup'))})
    print('results', mc.RESULTS)
finally:
    c.close()
    time.sleep(0.5)
    shutil.rmtree(work, ignore_errors=True)
