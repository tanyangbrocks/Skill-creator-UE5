#!/usr/bin/env python3
"""自動替「單行的 if (條件) return [false|nullptr|0|{}];」早退出口補決策 log（docs/plan-log管理器.md P2）。
  if (!Foo) return;   →   if (!Foo) { SC_DECISION_CHANGE(XxxExit, "函式名", false, "Foo條件文字", TEXT("")); return; }
前綴 XxxExit 依檔案分領域（見 DOMAINS）；名稱以 Exit 結尾的頻道 Normal 預設關，Full 才開，所以不拖慢平常遊玩。
可重複執行（已改過的行是大括號形式，不會再被匹配）。用法：python scripts/log/add_exit_logs.py [--apply]
另：--unprefixed 會把沒有 [前綴] 的 UE_LOG(LogTemp, 等級, TEXT("...")) 依檔名補前綴並改成 SC_DIAG。
"""
import re, os, sys, collections
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..', '..'))
apply = '--apply' in sys.argv
# 檔名（不含副檔名）前綴 → 領域頻道。只放「玩家操作路徑」上的檔案；磁磚迴圈類的熱點檔案（TileWorld3D、MapGenerator3D、Mesher）刻意不放
DOMAINS = [
    (('ASkillCreatorCharacter', 'UCharacterAnimInstance', 'UHeldItemComponent', 'UBodyTurn'), 'CharacterExit'),
    (('USpellCaster', 'ASpellProjectile', 'ABaseProjectile', 'SpellHostRunes', 'USpellRunner', 'SpellBaseline', 'SpellSaveSystem', 'ExecutionLoop', 'SpellCompiler', 'Engraving', 'SpellMigrator'), 'SpellExit'),
    (('UPhenomenonSubsystem', 'UTerrainImpactSubsystem', 'ReactionEffects', 'UElementalAuraComponent'), 'BlastExit'),
    (('UEffectPlayer', 'UEffectRegistry', 'UGasEffectRegistry', 'UAfterimageFXComponent'), 'EffectExit'),
    (('FCombatResolver',), 'CombatExit'),
    (('ASkillCreatorPlayerController', 'ASkillCreatorHUD', 'UInputSettingsWidget', 'UBlockEditorWidget', 'UGameFlowWidget', 'UPlayerHUDWidget', 'UNPCMenuWidget', 'UNPCDialogueWidget', 'UCraftingCardWidget'), 'UiExit'),
    (('UInventoryComponent', 'UDroppedItemManager', 'ADroppedItemActor', 'UPlantSubsystem', 'UCritterSubsystem', 'UCaptureSubsystem', 'UChainSubsystem'), 'ItemExit'),
    (('ANPCCharacter', 'ABeastCharacter', 'AEnemy', 'AEnemyAIController', 'ANPCSpawnController', 'AMobSpawnController'), 'AiExit'),
    (('AVoxelWorldActor', 'ChunkStreamingManager', 'WorldSaveData'), 'VoxelExit'),
    (('UAudioSubsystem', 'USoundRegistry', 'UMusicDirectorSubsystem'), 'AudioExit'),
    (('ASkillCreatorGameMode', 'FlowSaveSystem', 'UZoneSubsystem', 'UWeatherSubsystem'), 'FlowExit'),
]
def domain_of(stem):
    for names, ch in DOMAINS:
        if stem in names: return ch
    return None
IF = re.compile(r'^(\s*)((?:else\s+)?if\s*\()(.*)$')
RET_OK = re.compile(r'^return(?:\s+([^;]*?))?\s*;\s*(//.*)?$')   # 任何單行 return（加 log 不改回傳值）
FUNC = re.compile(r'^(?![#/}\s])(?!namespace|class|struct|static\s+FAuto|UE_|DEFINE_|IMPLEMENT_)[^;=]*?([A-Za-z_~][\w]*(?:::[~A-Za-z_]\w*)*)\s*\([^;]*$')
def split_cond(rest):
    """rest 是 'if (' 之後的文字；回傳 (條件, 括號後的剩餘) 或 None（括號沒在同一行收尾）"""
    depth = 1; i = 0; instr = False
    while i < len(rest):
        c = rest[i]
        if instr:
            if c == '\\': i += 1
            elif c == '"': instr = False
        else:
            if c == '"': instr = True
            elif c == '(': depth += 1
            elif c == ')':
                depth -= 1
                if depth == 0: return rest[:i], rest[i + 1:]
        i += 1
    return None
def sanitize(cond):
    s = re.sub(r'[^A-Za-z0-9_]+', '_', cond).strip('_')
    return (s[:56] or 'Cond')
def main():
    total = collections.Counter(); files = 0
    for r in ('Source', 'Plugins'):
        for dp, dn, fn in os.walk(os.path.join(ROOT, r)):
            if any(x in dp for x in ('VibeUE', 'Intermediate', 'Binaries', 'ThirdParty', 'RealtimeMeshComponent', 'Tests', '__pycache__')): continue
            for f in fn:
                if not f.endswith('.cpp'): continue
                stem = f[:-4]; ch = domain_of(stem)
                if not ch: continue
                p = os.path.join(dp, f)
                raw = open(p, 'rb').read().decode('utf-8', 'ignore'); crlf = '\r\n' in raw
                lines = raw.replace('\r\n', '\n').split('\n'); n = 0; cur = stem
                for i, l in enumerate(lines):
                    if l and not l[0].isspace():
                        m = FUNC.match(l)
                        if m: cur = m.group(1).split('::')[-1] if '::' not in m.group(1) else m.group(1)
                    m = IF.match(l)
                    if not m: continue
                    sc = split_cond(m.group(3))
                    if not sc: continue
                    cond, tail = sc
                    tail = tail.strip()
                    mb = re.match(r'^\{\s*(return[^;]*;)\s*\}\s*(//.*)?$', tail)
                    if mb: tail = mb.group(1)
                    if not tail.startswith('return'): continue
                    mm = RET_OK.match(tail)
                    if not mm: continue
                    retval = mm.group(1)
                    ind = m.group(1); head = m.group(2) + cond + ')'
                    ret = 'return' + (' ' + retval if retval else '') + ';'
                    lines[i] = '%s%s { SC_DECISION_CHANGE(%s, "%s", false, "%s", TEXT("")); %s }' % (ind, head, ch, cur.replace('"', ''), sanitize(cond), ret)
                    n += 1
                if n:
                    txt = '\n'.join(lines)
                    if 'DiagLog.h' not in txt:
                        incs = list(re.finditer(r'^#include .*$', txt, re.M))
                        if not incs: continue
                        txt = txt[:incs[0].end()] + '\n#include "DiagLog.h"' + txt[incs[0].end():]
                    if apply: open(p, 'wb').write((txt.replace('\n', '\r\n') if crlf else txt).encode('utf-8'))
                    total[ch] += n; files += 1
    print('%s：%d 個檔案、%d 個出口' % ('已寫入' if apply else 'dry-run', files, sum(total.values())))
    for k, v in total.most_common(): print('  %4d  %s' % (v, k))

if __name__ == '__main__':
    main()
