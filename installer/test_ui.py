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
