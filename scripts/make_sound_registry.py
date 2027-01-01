"""
make_sound_registry.py — 匯入 asset/audio/<sfx|music|ambient|ui>/*.wav，建立並填滿音訊登記表 /Game/Data/DA_SoundRegistry（USoundRegistry）。
檔名約定：<事件Id>.wav 或 <事件Id>_01.wav、_02.wav（同 Id 多個變體），例如 Sfx.Dig.Stone_01.wav → 事件 Id「Sfx.Dig.Stone」。
資產名把「.」換成「_」，匯入到 /Game/Audio/<Bus>/。音樂與環境音設為 Looping＋Streaming。
可重複執行（已有就更新內容，不重建；匯入 replace_existing）。也會建立 SC_Master／SC_Music／SC_Sfx／SC_Ambient／SC_Ui（建不起來只警告，不影響播放）。
執行：scripts\\run-editor-python.ps1 scripts\\make_sound_registry.py（要先編譯含 USoundRegistry.h 的版本）。mp3 先跑 python scripts\\mp3_to_wav.py。
"""
import glob
import os
import re
import unreal

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))) if '__file__' in globals() else r'C:\SkillCreatorUE5\_main59'
AUDIO_DIR = os.path.join(ROOT, 'asset', 'audio')
DEST_DIR, DEST_NAME = '/Game/Data', 'DA_SoundRegistry'
PATH = DEST_DIR + '/' + DEST_NAME
cls = getattr(unreal, 'SoundRegistry', None)
if cls is None:
    raise RuntimeError('找不到 USoundRegistry（先編譯含 USoundRegistry.h 的版本）')
AB = unreal.SkillAudioBus
# 播放清單：音樂 Id → 依檔名序號（_01、_02…）順序輪播，每首不循環、播完接下一首、最後接回第一首。
# 其他音樂／環境音是單檔，Looping 開著無限循環。要新增清單就把 Id 加進來（Id＝檔名去掉 _序號）。
PLAYLIST_IDS = {'Music.Grassland.Day'}
BUS_ENUM = {'music': AB.MUSIC, 'sfx': AB.SFX, 'ambient': AB.AMBIENT, 'ui': AB.UI}

at = unreal.AssetToolsHelpers.get_asset_tools()
eal = unreal.EditorAssetLibrary

if eal.does_asset_exist(PATH):
    reg = unreal.load_asset(PATH)
else:
    factory = unreal.DataAssetFactory()
    factory.set_editor_property('data_asset_class', cls)
    reg = at.create_asset(DEST_NAME, DEST_DIR, cls, factory)
if reg is None:
    raise RuntimeError('建立登記表失敗')

# ── 匯流排 SoundClass（選填）──────────────────────────────────────────────
bus_classes = {}
try:
    def get_or_make_class(name):
        p = '/Game/Audio/Classes/' + name
        if eal.does_asset_exist(p):
            return unreal.load_asset(p)
        return at.create_asset(name, '/Game/Audio/Classes', unreal.SoundClass, unreal.SoundClassFactory())
    master = get_or_make_class('SC_Master')
    for key, cname in (('music', 'SC_Music'), ('sfx', 'SC_Sfx'), ('ambient', 'SC_Ambient'), ('ui', 'SC_Ui')):
        sc = get_or_make_class(cname)
        if sc is not None:
            try:
                sc.set_editor_property('parent_class', master)
            except Exception as e:
                print('警告：%s 設父類別失敗：%s' % (cname, e))
            eal.save_asset('/Game/Audio/Classes/' + cname)
            bus_classes[BUS_ENUM[key]] = sc
    if master is not None:
        eal.save_asset('/Game/Audio/Classes/SC_Master')
except Exception as e:
    print('警告：建立 SoundClass 失敗（不影響播放）：%s' % e)
if bus_classes:
    reg.set_editor_property('bus_classes', bus_classes)

# ── 匯入音檔並填登記表 ──────────────────────────────────────────────────
entries = {}
imported = 0
for folder, bus in BUS_ENUM.items():
    files = sorted(glob.glob(os.path.join(AUDIO_DIR, folder, '*.wav')))
    groups = {}
    for f in files:
        base = os.path.splitext(os.path.basename(f))[0]
        ev = re.sub(r'_\d+$', '', base)          # 去掉變體尾碼 _01
        groups.setdefault(ev, []).append(f)
    for ev, flist in groups.items():
        assets = []
        for f in flist:
            base = os.path.splitext(os.path.basename(f))[0]
            aname = re.sub(r'[^A-Za-z0-9_]', '_', base)
            dest = '/Game/Audio/' + folder.capitalize()
            task = unreal.AssetImportTask()
            task.set_editor_property('automated', True)
            task.set_editor_property('filename', f)
            task.set_editor_property('destination_path', dest)
            task.set_editor_property('destination_name', aname)
            task.set_editor_property('replace_existing', True)
            task.set_editor_property('save', False)
            at.import_asset_tasks([task])
            snd = unreal.load_asset(dest + '/' + aname)
            if snd is None:
                print('警告：匯入失敗 %s' % f)
                continue
            if folder in ('music', 'ambient'):
                # 開場檔（<Id>.Intro.wav）只播一次、不循環
                for prop, val in (('looping', ev not in PLAYLIST_IDS and not ev.endswith('.Intro')), ('streaming', True)):
                    try:
                        snd.set_editor_property(prop, val)
                    except Exception as e:
                        print('警告：%s 設 %s 失敗：%s' % (aname, prop, e))
            eal.save_loaded_asset(snd)
            assets.append(snd)
            imported += 1
        if not assets:
            continue
        e = unreal.SoundEntry()
        e.set_editor_property('sounds', assets)
        e.set_editor_property('bus', bus)
        e.set_editor_property('playlist', ev in PLAYLIST_IDS)
        if folder == 'sfx':
            e.set_editor_property('pitch_min', 0.95)
            e.set_editor_property('pitch_max', 1.05)
            e.set_editor_property('min_interval_sec', 0.05)
        entries[unreal.Name(ev)] = e

# 開場檔：<Id>.Intro 不是獨立事件，掛到 <Id> 的 intro_sound（先播開場、Quartz 樣本精度接循環版），並從事件表移除
for k in [k for k in entries if str(k).endswith('.Intro')]:
    parent = unreal.Name(str(k)[:-len('.Intro')])
    if parent in entries:
        entries[parent].set_editor_property('intro_sound', entries[k].get_editor_property('sounds')[0])
    else:
        print('警告：%s 沒有對應的循環版 %s，開場檔被忽略' % (k, parent))
    del entries[k]

# 已存在但這次沒有檔案的 Id 保留（手動調過的參數不要洗掉）；有檔案的 Id 只更新音檔清單
old = dict(reg.get_editor_property('entries'))
for k, v in entries.items():
    if k in old:
        keep = old[k]
        keep.set_editor_property('sounds', v.get_editor_property('sounds'))
        keep.set_editor_property('bus', v.get_editor_property('bus'))
        keep.set_editor_property('playlist', v.get_editor_property('playlist'))
        keep.set_editor_property('intro_sound', v.get_editor_property('intro_sound'))
        entries[k] = keep
merged = dict(old)
merged.update(entries)
reg.set_editor_property('entries', merged)
eal.save_asset(PATH)
print('Result: 音訊登記表 %s：匯入音檔 %d、事件 Id %d（本次 %d）、匯流排類別 %d' % (PATH, imported, len(merged), len(entries), len(bus_classes)))
