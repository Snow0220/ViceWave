import install as i, tempfile,shutil,os
from pathlib import Path
def simulate(d,v):
    shutil.copytree(i.DEPS,d,dirs_exist_ok=True)
    for name in ('vise_core.dll','vise-bundle.json'):
        f=d/name
        f.write_bytes(f.read_bytes().replace(b'0.7.1',v))
    (d/'vise.ini').write_text('custom')
    (d/'plugins/custom.asi').write_text('other')
    (d/'plugins/vise-menu-settings.json').write_text('personal')
    (d/'plugins/vise-mnk.asi').unlink()
def check(d):
    assert (d/'vise.ini').read_text()=='custom'
    assert (d/'plugins/custom.asi').read_text()=='other'
    assert (d/'plugins/vise-menu-settings.json').read_text()=='personal'
    assert not (d/'plugins/vise-mnk.asi').exists()
with tempfile.TemporaryDirectory() as t:
    p=Path(t)
    d=p/'新 游戏';d.mkdir()
    changes,_=i.identify(d)
    assert len(changes)==20
    i.install(d,changes,None)
    assert i.previous(d)=='ViceWave' and i.identify(d)[0]==[]
    i.restore(d)
    assert i.previous(d)==None and (d/'vise_core.dll').exists()
    print('fresh, same version, remove OK')
    for v in [b'0.6.0',b'0.9.2']:
        d=p/v.decode()
        simulate(d,v)
        changes,summary=i.identify(d);print(summary)
        assert bool(changes)==(v==b'0.6.0')
        if changes:
            shutil.copytree('base/plugins/ViceSubNative',d/'plugins/ViceSubNative')
            shutil.copy('base/plugins/ViceSubNative.asi',d/'plugins')
            (d/'plugins/ViceSubNative/settings.ini').write_text('custom')
            i.install(d,changes,i.previous(d))
            check(d)
            assert i.identify(d)[0]==[] and (d/'plugins/ViceWave/settings.ini').read_text()=='custom'
            assert not (d/'plugins/ViceSubNative.asi').exists()
            i.install(d,[],i.previous(d))
            i.restore(d);assert i.previous(d)=='ViceWave'
            i.restore(d);assert i.previous(d)=='ViceSubNative'
            print('upgrade, settings, repeat, restore OK')
    d=p/'failure'
    simulate(d,b'0.5.1')
    before={f.relative_to(d):i.digest(f) for f in d.rglob('*') if f.is_file()}
    transfer=i.transfer
    def fail(src,dst,log):
        if dst==d/'plugins/ViceWave.asi':raise PermissionError()
        transfer(src,dst,log)
    i.transfer=fail
    try:i.install(d,i.identify(d)[0],None)
    except PermissionError:pass
    else:assert False
    assert all(i.digest(d/x)==h for x,h in before.items()) and not (d/'plugins/ViceWave').exists()
    print('rollback after file error OK')
    (d/'xinput1_4.dll').write_text('external')
    assert not i.identify(d)[0]
    (d/'vise_core.dll').unlink()
    assert not i.identify(d)[0]
    print('foreign entry, partial install OK')
