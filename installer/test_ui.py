import tempfile
from ui import *
assert os.name!='nt'
app=QApplication([]);app.setStyle('Fusion');app.setFont(QFont('Noto Sans CJK SC'))
w=Window();w.show()
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp);d=root/'启动器'/'bin';d.mkdir(parents=True)
    (d/'game_scarlett_master.exe').touch()
    (d.parent/'启动器.exe').touch()
    for p in (root,d,d.parent,d.parent/'启动器.exe'):assert resolve(str(p))==d
    (root/'另一个'/'bin').mkdir(parents=True)
    (root/'另一个'/'bin'/'game_scarlett_master.exe').touch()
    try:resolve(str(root));assert False
    except ValueError:pass
    w.path.setText(str(d.parent));w.next.click()
    assert w.state==1 and w.option.isChecked()
    w.prev.click();assert w.state==0
    w.next.click();w.next.click()
    assert w.job.wait(30000)
    app.processEvents()
    assert w.state==3 and (d/'plugins/ViceWave.asi').is_file()
    w.start();w.option.setChecked(True);w.next.click();w.next.click()
    assert w.job.wait(30000)
    app.processEvents()
    assert w.state==3 and not (d/'plugins/ViceWave.asi').exists()
    print('GUI navigation, install and restore passed')
with tempfile.TemporaryDirectory() as tmp:
    root=Path(tmp)
    launcher=root/'启动器';launcher.mkdir()
    game=root/'Enhanced UltimateVodka-0.7.7'/'client'/'x64'
    game.mkdir(parents=True);(game/GAME).touch()
    assert resolve(str(root))==game
    assert resolve(str(game/GAME))==game
    assert resolve(str(launcher),lambda paths,nearby: paths[0] if nearby else None)==game
    try:resolve(str(launcher),lambda *args:None);assert False
    except ValueError:pass
    b=root/'另一版';b.mkdir();(b/GAME).touch()
    assert resolve(str(root),lambda paths,nearby:b if len(paths)==2 else None)==b
    assert resolve(str(b))==b
    (b/GAME).unlink();(b/'vise_core.dll').touch()
    assert resolve(str(b))==b
    backup=root/'ViceWave-Backup-old';backup.mkdir();(backup/GAME).touch()
    assert resolve(str(root))==game
    w.start();w.path.setText(str(root));w.next.click()
    assert w.state==1 and w.job.d==game and w.game.isHidden()
    w.prev.click();assert w.game.isVisible()
    print('Smart detection tests passed')
