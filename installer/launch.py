import sys,os,traceback,ctypes
from pathlib import Path
sys.path.insert(0,str(Path(__file__).resolve().parent))
try:
    import runpy
    runpy.run_path(str(Path(__file__).with_name('ui.py')),run_name='__main__')
except Exception:
    (Path(os.environ['LOCALAPPDATA'])/'ViceWave-Setup.log').write_text(traceback.format_exc(),encoding='utf8')
    ctypes.windll.user32.MessageBoxW(None,'无法打开安装界面，请查看 %LOCALAPPDATA%\\ViceWave-Setup.log','ViceWave',16)
    sys.exit(1)
