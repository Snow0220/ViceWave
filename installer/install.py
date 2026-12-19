"""ViceWave release installer, GPL-3.0-only. Runs from NSIS private temp."""
from pathlib import Path
import sys,os,ctypes,re,json,shutil,uuid,hashlib,subprocess,time,traceback
ROOT=Path(__file__).resolve().parent
DATA=ROOT/'payload'
DEPS=ROOT/'dependencies'
V=(0,7,1)
oldnames=('ViceWave','ViceSubNative')
def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()
def msg(text,flags=0x40):
    return ctypes.windll.user32.MessageBoxW(None,text,'ViceWave · 罪城声浪',flags|0x10000)
def ask(text):
    return msg(text,0x124)==6
def safe(p):
    if p.is_symlink() or getattr(p,'is_junction',lambda:False)():
        raise ValueError('请先核对链接目录或文件：'+str(p))
    return p
def identify(bin):
    core=bin/'vise_core.dll'
    proxy=bin/'xinput1_4.dll'
    paths=sorted(str(f.relative_to(DEPS)).replace('\\','/') for f in DEPS.rglob('*') if f.is_file())
    exists=lambda rel:(bin/rel).exists()
    if not core.exists():
        hits=[x for x in paths+['dinput8.dll','version.dll','dsound.dll','winmm.dll','xinput9_1_0.dll'] if exists(x) and not (x.startswith('plugins/locales/') or x=='vise.ini')]
        if hits:return [],'缺少 VISE 核心，发现其他加载器或残留文件：'+', '.join(hits[:4])+'。\n仅安装字幕。需要先修复 VISE，字幕才能加载。'
        return [x for x in paths if not exists(x)],'首次安装 VISE 0.7.1 和四个配套插件。'
    b=core.read_bytes()
    if digest(core)==digest(DEPS/'vise_core.dll'):
        return [],'已有 VISE 0.7.1，保留现有依赖。'+('' if proxy.exists() else '\n缺少标准入口，请确认自定义加载器能启动 VISE。')
    try: manifest=json.loads((bin/'vise-bundle.json').read_text(encoding='utf-8-sig'))
    except (ValueError,OSError):manifest={}
    if not isinstance(manifest,dict):manifest={}
    m=re.search(rb'\x00(\d+\.\d+\.\d+)\x00{1,16}"version"\x00',b)
    if not m:
        m=re.search(rb'\x00(\d+\.\d+\.\d+)\x00{1,16}'+re.escape('vise-bundle.json'.encode('utf-16le')),b)
    embedded=m[1].decode() if m else ''
    declared=str(manifest.get('version',''))
    skip='无法确认 VISE 版本或文件归属。仅安装字幕，保留现有依赖。请确认加载器兼容。'
    if embedded and declared and embedded!=declared:return [],skip
    v=embedded or declared
    if not re.fullmatch(r'\d{1,4}\.\d{1,4}\.\d{1,4}',v) or b'vise_core_bootstrap' not in b:return [],skip
    if tuple(map(int,v.split('.')))>=V:return [],f'已有 VISE {v}，保留现有依赖，不降级。'
    if not embedded and (manifest.get('schema')!='vise.bundle_manifest.v1' or v.encode()+b'\0' not in b):return [],skip
    if manifest.get('target_build','1.0.2.1')!='1.0.2.1':return [],skip
    if not proxy.is_file() or b'vise_core_bootstrap' not in proxy.read_bytes():return [],'入口来自其他加载器或不完整。保留已有 VISE，仅安装字幕。'
    if exists('ViceHook.dll') and b'vise-compat-vicehook' not in (bin/'ViceHook.dll').read_bytes():return [],skip
    changes=[]
    for x in paths:
        if x.startswith('plugins/locales/') or x=='vise.ini':continue
        if x.endswith('.asi'):
            if not exists(x):continue
            if b'vise_plugin_init' not in (bin/x).read_bytes():return [],skip
        if not exists(x) or digest(bin/x)!=digest(DEPS/x):changes.append(x)
    return changes,f'VISE {v} → 0.7.1。将备份并更新核心、标准入口、版本资料及已安装的配套组件。\n保留 vise.ini、语言文件、其他模组及其设置。'
def transfer(src,dst,log):
    safe(src);safe(dst)
    if dst.exists():raise FileExistsError(str(dst))
    dst.parent.mkdir(parents=True,exist_ok=True)
    src.rename(dst)
    log.append((src,dst))
def reverse(log):
    for src,dst in reversed(log):
        if src.exists():raise FileExistsError(str(src))
        dst.rename(src)
def previous(bin):
    plugins=bin/'plugins'
    names=[n for n in oldnames if (plugins/(n+'.asi')).exists() or (plugins/n).exists()]
    if len(names)>1:raise ValueError('检测到两套字幕目录或插件，请先核对重复安装。')
    if names:
        n=names[0]
        safe(plugins/n)
        if not (plugins/n/'settings.ini').is_file() or not (plugins/(n+'.asi')).is_file():
            raise ValueError('原字幕插件与目录不配套，请先核对 '+n)
        return n
def install(bin,changes,old):
    plugins=bin/'plugins'
    token=time.strftime('%Y%m%d-%H%M%S')+'-'+uuid.uuid4().hex[:6]
    archive=bin/('ViceWave-Backup-'+token)
    archive.mkdir()
    stage=archive/'stage'
    dst=stage/'ViceWave'
    shutil.copytree(DATA,stage)
    if old:
        src=plugins/old
        for item in ['settings.ini','probe.ini','catalog.vsc','catalog.json','music.vsmd','police.vspd']:
            if (src/item).is_file():
                safe(src/item)
                magic={'catalog.vsc':b'VSNAT03','police.vspd':b'VSPD01'}.get(item)
                if magic:
                    with (src/item).open('rb') as h:
                        if not h.read(len(magic))==magic:continue
                shutil.copy2(src/item,dst/item)
        for i in range(68,61,-1):
            d=src/f'Overlay{i}'
            if d.is_dir():
                if not (d/'AutoDetect.on').is_file():(dst/'Overlay68/AutoDetect.on').rename(dst/'Overlay68/AutoDetect.off')
                break
    (dst/'installed-681.txt').write_text(token)
    for rel in changes:
        to=stage/'deps'/rel
        to.parent.mkdir(parents=True,exist_ok=True)
        shutil.copyfile(DEPS/rel,to)
        if digest(to)!=digest(DEPS/rel):raise ValueError(rel)
    if digest(stage/'ViceWave.asi')!=digest(DATA/'ViceWave.asi'):raise ValueError('ASI 校验失败')
    log=[]
    try:
        if old:
            transfer(plugins/(old+'.asi'),archive/'original.bin',log)
            transfer(plugins/old,archive/'data',log)
        for rel in sorted(changes,key=lambda x:x=='xinput1_4.dll'):
            target=bin/rel
            if target.exists():transfer(target,archive/'dependencies'/rel,log)
            transfer(stage/'deps'/rel,target,log)
        transfer(dst,plugins/'ViceWave',log)
        transfer(stage/'ViceWave.asi',plugins/'ViceWave.asi',log)
        (archive/'restore.json').write_text(json.dumps(dict(old=old,dependencies=changes)),encoding='utf8')
    except Exception:
        reverse(log)
        raise
    return archive
def restore(bin):
    plugins=bin/'plugins'
    token=(plugins/'ViceWave/installed-681.txt').read_text().strip()
    if not re.fullmatch(r'\d{8}-\d{6}-[a-f0-9]{6}',token):raise ValueError('找不到本安装器的备份标记。')
    archive=safe(bin/('ViceWave-Backup-'+token))
    old=json.loads((archive/'restore.json').read_text(encoding='utf8'))['old']
    if old not in (*oldnames,None):raise ValueError('备份记录无效')
    if digest(plugins/'ViceWave.asi')!=digest(DATA/'ViceWave.asi'):raise ValueError('当前插件已变更，停止恢复。')
    log=[]
    try:
        transfer(plugins/'ViceWave.asi',archive/'removed.bin',log)
        transfer(plugins/'ViceWave',archive/'removed-data',log)
        if old:
            transfer(archive/'data',plugins/old,log)
            transfer(archive/'original.bin',plugins/(old+'.asi'),log)
    except Exception:
        reverse(log)
        raise
    return archive
def errorlog():
    (Path(os.environ.get('LOCALAPPDATA',str(Path.home())))/'ViceWave-Setup.log').write_text(traceback.format_exc(),encoding='utf8')
