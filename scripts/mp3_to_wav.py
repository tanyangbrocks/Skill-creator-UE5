"""
mp3_to_wav.py — 把 asset/audio/ 底下的 mp3 轉成同名 wav（48 kHz、16-bit、立體聲；專案 AudioSampleRate=48000）。
用法：python scripts\\mp3_to_wav.py [資料夾，預設 asset\\audio]
- 需要 ffmpeg（先找 PATH，再找 C:\\Program Files\\FFMPEG）。
- 不刪、不覆蓋 mp3 原檔；wav 已存在且比 mp3 新就跳過。
- ffmpeg 解碼 mp3 時會依檔內 LAME 資訊去掉編碼器補的空白，一般循環點不會多出空隙。
"""
import glob
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
target = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, 'asset', 'audio')


def find_ffmpeg():
    p = shutil.which('ffmpeg')
    if p:
        return p
    for c in glob.glob(r'C:\Program Files\FFMPEG\**\bin\ffmpeg.exe', recursive=True):
        return c
    return None


ff = find_ffmpeg()
if not ff:
    sys.exit('找不到 ffmpeg')

done = skipped = failed = 0
for mp3 in sorted(glob.glob(os.path.join(target, '**', '*.mp3'), recursive=True)):
    wav = os.path.splitext(mp3)[0] + '.wav'
    if os.path.exists(wav) and os.path.getmtime(wav) >= os.path.getmtime(mp3):
        skipped += 1
        continue
    r = subprocess.run([ff, '-y', '-loglevel', 'error', '-i', mp3, '-ar', '48000', '-ac', '2', '-c:a', 'pcm_s16le', wav],
                       capture_output=True, text=True)
    if r.returncode == 0:
        done += 1
        print('轉檔：', os.path.relpath(wav, ROOT), '%.1f MB' % (os.path.getsize(wav) / 1048576))
    else:
        failed += 1
        print('失敗：', mp3, r.stderr.strip()[:200])
print('Result: mp3→wav 轉檔 %d、略過 %d、失敗 %d' % (done, skipped, failed))
sys.exit(1 if failed else 0)
