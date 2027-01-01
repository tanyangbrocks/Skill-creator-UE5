"""Mixamo 動作庫依檔名分類（規則腳本；電腦端執行，不需要 Blender／UE）。
用法：
  python -I scripts/anim/classify_mixamo.py <動作資料夾> <輸出資料夾> [--apply] [--copy]
    不加 --apply＝只預覽（dry-run）：印出每個資料夾的動作數、未分類清單，並寫 <輸出>/分類對照.json
    --apply    建立資料夾，用「硬連結」把檔案連進去（同一個磁碟不佔額外空間，原檔完全不動）
    --copy     硬連結失敗（跨磁碟）時才用；會真的複製檔案，佔雙倍空間
檔名格式：<動作名>__<8 碼雜湊>.fbx／.gif／.zip；同名不同雜湊＝同動作的變體（原地／位移、不同角色版本等），一起放同一個資料夾。
規則：依序比對動作名（不分大小寫），第一個命中的就是它的資料夾；沒命中的放「09_待人工分類」。要調整分類只改下面的 RULES。
"""
import os, re, sys, json, collections

# (正規表示式, 資料夾路徑)；順序很重要：越特殊的越前面。
RULES = [
    # ── 生物與特殊角色（整組動作是另一種身體，要先攔下來）──
    (r"^skinning test|^entry$", "10_動作包與未完成/測試用"),
    (r"^zombie|^(not so )?scary zombie", "03_生物與特殊角色/殭屍"),
    (r"^mutant", "03_生物與特殊角色/突變體"),
    (r"^orc |^dwarf ", "03_生物與特殊角色/獸人與矮人"),
    (r"^scary clown", "03_生物與特殊角色/小丑"),
    (r"^old man", "03_生物與特殊角色/老人"),
    # ── 狀態變體（同一種移動，但身體狀態不同）──
    (r"^injured|^iv pole", "08_狀態變體/受傷"),
    (r"^drunk", "08_狀態變體/醉酒"),
    (r"^(happy|sad|brutal to happy)\b.*(walk|idle|turn)|^(strut|swagger|goofy|female tough walk|walker walk|pike walk|cautious)", "08_狀態變體/特殊步態與情緒走路"),
    (r"^laying (breathless|mild|moaning|severe|seizure|vomiting)|seizure|^using an inhaler|^taking a pill|cpr|^writhing|^agony|^dizzy|^convuls|^being electrocuted", "08_狀態變體/傷病與不適"),
    (r"^flying$|^floating$", "01_基本移動/飛行與漂浮"),
    (r"^(seated|sitting|laying|sleeping|dice) idle|^male sitting|^female sitting|^stand to sit|^sit to|^type to sit", "07_生活與工作/坐臥與姿勢"),
    (r"^victory idle", "04_表情與社交/情緒與表情"),
    (r"^talking on|^talking phone|^pacing and talking", "07_生活與工作/互動與日常"),
    (r"^pull plant|^pulling a plant", "07_生活與工作/農牧採集"),
    (r"torch", "07_生活與工作/火把與照明"),
    (r"^(draw|sheath|withdraw)|equip|disarm|put back|pull out|put away|^grab rifle|^grab and put|^grabbing pistol|^lower pistol|^drawing gun|^grabbing ammo|^unarmed grab", "02_戰鬥/裝備與收納武器"),
    (r"^(receiv|taking punch|big (body|kidney|rib|side|stomach)|getting hit)", "02_戰鬥/受擊與死亡/受擊反應"),
    (r"^(action idle|offensive idle|warrior idle|ready idle|ninja idle|2hand idle|knife idle|unarmed idle|fight idle|fighting idle|box idle|mma idle|bouncing fight|box walk|box turn|standing idle to (action|fight))|^rallying", "02_戰鬥/戰鬥待機與架式"),
    # ── 舞蹈與表演 ──
    (r"^catwalk", "05_舞蹈與表演/伸展台走秀"),
    (r"breakdance|^bboy|uprock|headspin|head spinning|^brooklyn|crossleg freeze|^flair|^hell slammer|^windmill|^corkscrew kip|^kip up|^inverted double kick", "05_舞蹈與表演/霹靂舞"),
    (r"capoeira|^ginga|^armada|^esquiva|^martelo|^queshada|^rasteira|^troca|^au\b|^meia lua|^bencao|^chapa|^macaco|^pontera|^role\b|^chapaeu|^au to role|^cross jumps|^chip$|^rockin", "05_舞蹈與表演/卡波耶拉與戰舞"),
    (r"hip hop|^northern soul|locking|^house dancing|^twerk|dancing twerk|^robot|^snake|^slide hip|^wave hip|^tut hip|^step hip|^booty|^arms hip|^bboy hip", "05_舞蹈與表演/街舞"),
    (r"salsa|samba|rumba|swing dancing|jazz dancing|belly ?danc|can can|macarena|twist dance|^thriller|gangnam|ymca|moonwalk|running man|chicken dance|hokey pokey|silly dancing|shopping cart dance|maraschino|butterfly twirl|^dancing$|^dance|male dance pose|female dance pose|^shuffling|^bellydancing", "05_舞蹈與表演/社交舞與流行舞"),
    (r"guitar|piano|drums|violin|^singing|^rapping|listening to music", "05_舞蹈與表演/樂器與演唱"),
    # ── 體育運動 ──
    (r"soccer|goalkeeper|goalie|^header|^throw in|^stall", "06_體育運動/足球"),
    (r"football|quarterback|^receiver|^receive$|^intercepting|^defender|^charge$", "06_體育運動/美式足球"),
    (r"baseball|^batter", "06_體育運動/棒球"),
    (r"^golf", "06_體育運動/高爾夫"),
    (r"dribble|frisbee|skateboard|^fishing|^paddling|swimming|treading water|falling into pool", "06_體育運動/其他運動與水上"),
    (r"^snatch|squat|push up|^plank|^start plank|^end plank|burpee|crunch|situp|sit up|jumping jacks|bicep curl|kettlebell|clean and jerk|sumo high pull|warming up|stretching|treadmill|speedbag|jumping rope|front raises|^weight shift$|^idle to push up|^idle to situp|^jump push up|^box jump|^overhead squat|^circle crunch|^end bicycle|^start bicycle|^arm stretching|^neck stretching", "06_體育運動/健身與訓練"),
    (r"flip|cartwheel|handspring|^backflip|^front twist|^stylish|^spin flip|^hurricane|^run to flip|^corkscrew|^butterfly", "06_體育運動/體操與雜技"),
    # ── 戰鬥：持械 ──
    (r"great sword|^draw a great|^sheath a great", "02_戰鬥/近戰武器/雙手大劍"),
    (r"sword and shield|^sword fight|one hand sword|two hand sword|two handed sword|^draw sword|^sheath|^sheathing|^withdrawing sword|^run with sword|stable sword|^slash advance|^thrust slash|^upward thrust|^sword", "02_戰鬥/近戰武器/單手劍與劍盾"),
    (r"club combo|heavy weapon swing|melee axe|^dual weapon|^bash$|^smash$|^sitting (swinging|weapon)|^rifle butt|^upward rifle butt", "02_戰鬥/近戰武器/棍棒斧與重武器"),
    (r"dagger|knife|bayonet|stab|^stealth assassination|^brutal assassination|^assassin", "02_戰鬥/近戰武器/匕首與刺擊"),
    (r"rifle|^shoot rifle|^fire rifle|shooter|^grab and put back|^put back rifle|^reload|prone (firing|reloading)|crouch rapid fire|^female peek and aim|^femme peek", "02_戰鬥/遠程武器/步槍"),
    (r"pistol|^pistol whip|^gunplay|^aiming gun|^drawing gun|^shooting gun|^shooting$|^shoot|^aim$|^aiming$|^idle aiming|^idle crouching aiming|^grabbing pistol|^lower pistol|^grabbing ammo|^sitting gun|^lite rifle", "02_戰鬥/遠程武器/手槍與瞄準"),
    (r"bow\b|arrow|longbow|^standing aim|^standing (draw|equip|disarm)|overdraw", "02_戰鬥/遠程武器/弓"),
    (r"grenade|^throw$|^throwing$|^throw object|^goalie throw|^run and throw", "02_戰鬥/遠程武器/投擲"),
    (r"magic|spell|^casting|^fireball|^great sword casting|^sword and shield casting|power up|^focus$|wide arm spell|^standing (1h|2h)", "02_戰鬥/魔法施法"),
    # ── 戰鬥：徒手與肉搏 ──
    (r"punch|boxing|^jab|uppercut|hook|^fist fight|^mma|^body jab|^cross punch|^combo punch|^lead jab|^quad punch|^elbow|^knee(?!l)|^illegal|^surprise uppercut|^banging fist|^shake fist", "02_戰鬥/徒手與肉搏/拳擊與出拳"),
    (r"kick|roundhouse|leg sweep|^scissor|^mma kick|^stomp|^rasteira|^flying knee|^standing melee (kick|punch|attack|combo|run)|^standing melee", "02_戰鬥/徒手與肉搏/踢擊與近戰連段"),
    (r"takedown|shoulder throw|^grab and slam|^hold off|^knock off|^restrain|hostage|strangl|^headbutt|^superhuman choke|^double leg|^vampiric|^taken|^release|^pull pilot|^removing driver|^pulled from seat|^getting (thrown|strangled|smashed|bit)", "02_戰鬥/徒手與肉搏/摔技與擒拿"),
    (r"block|^defender$|^disarmed", "02_戰鬥/防禦與格擋"),
    (r"^dodg|evade|^evading|^ducking|^aerial evade|^sitting dodges|^corkscrew evade|^standing dodge|^dive roll|^running dive roll|^quick roll|^stand to roll|^sprinting forward roll|^prone roll|^roll |^roll$|^falling to roll|^run to rolling|^run to dive|^standing dive|^sprint to backslide|^running slide|^slipping", "01_基本移動/翻滾與閃避"),
    (r"death|dying|^defeat|knocked|^convuls|^being electrocuted|^hit by car|^falling back death|^flying back death|^livershot|^sweep fall|^wall crash|^fall flat|^falling flat|^fall over|^falling forward|^falling down|^falling from losing|^stumbl|^jogging stumble|^shoulder hit and fall|^tripping|^soccer trip|^headshot", "02_戰鬥/受擊與死亡/死亡與倒地"),
    (r"hit|react|^receiv|^taking punch|^shove|^struck|^stunned|^getting hit|^rib hit|^kidney hit|^side hit|^stomach hit|^spat in face|^spit reaction|^getting up|^standing up|^stand up|^big hit|^agony|^writhing|^pain|^dizzy|^teeter|^wobbling|^edge slip|^wall crash", "02_戰鬥/受擊與死亡/受擊反應"),
    (r"cover|^sneak|^peek|hiding|^emerg|^taking cover|^crouched sneaking|^left cover|^right cover|^stand cover", "02_戰鬥/潛行與掩體"),
    # ── 基本移動 ──
    (r"climb|\bhang|freehang|braced|rope|^wall run|^diagonal wall|vault|ladder|^jump to hang|^jump from wall|^swing into wall|^swing to land|^sprint to wall|^drop to freehang|^moving while hanging|^idle to braced|^stand to freehang|^swinging$|^start swinging", "01_基本移動/攀爬與懸吊"),
    (r"jump|^landing|^hard landing|^fall|^falling|^drop|^standing land|^standing jump|^jumping|^leap|^big jump|^box jump|^joyful jump|^jump ", "01_基本移動/跳躍與落地"),
    (r"crouch|kneel|crawl|prone|^low crawl|^moving backward in (crawl|prone)|^ducking|^sneak|^stand to crouch|^cover to stand", "01_基本移動/蹲伏與匍匐"),
    (r"sprint|^run|running|jog|^unarmed run|^fast run|^slow run|^medium run|^standard run|^two cycle|^strike foward jog|^idle to running|^idle to sprint|^charge|^standing run|^standing sprint|^look behind run|^goofy running|^treadmill", "01_基本移動/跑步與衝刺"),
    (r"strafe|strafing|side ?step|shimmy|^left pivot|^right pivot|^pivot|^long (left|right) side|^medium (left|right)|^short (left|right)|^single step|^step (backward|forward)|^stepping|^quick steps|^long step|^medium step|^short step|^change direction", "01_基本移動/側移與步伐"),
    (r"turn|^180|^quick 180|^spin in place|^spinning", "01_基本移動/轉向"),
    (r"walk|^start walking|^stop walking|^female stop|^female start|^stairs|^ascending stairs|^descending stairs|^walking up|^standard walk|^pacing", "01_基本移動/走路"),
    (r"idle|^standing$|^stand$|^standing idle|^neutral|^breathing|^transition$|^action idle to standing|^t-pose|^weight shift|^leaning|^one shoulder lean|^looking around|^look around|^standing idle", "01_基本移動/待機"),
    # ── 表情與社交 ──
    (r"gesture|pointing|^point|^waving|^wave|^head nod|nodding|^head shake|shaking head|^shrug|^shaking hands|^bow|quick (formal|informal) bow|^salute|greeting|^acknowledg|^agreeing|^thankful|^insult|^taunt|^clapping|^standing clap|^cheering|^standing cheering|^blow a kiss|^kiss|^beckoning|^calling|^yell|^yelling|^standing yell|^standing arguing|^arguing|^asking question|^hand raising|^no$|^yes|^military signaling|^standing thumbs|^standing fist pump|^fist pump|^rallying|^standing taunt|^look away|^look over|^looking (behind|down|right)|^looking$|^shoulder rubbing|^nervously|^cocky|^being cocky|^whatever|^finding|^inspecting|^kneeling (inspecting|pointing)|^sitting and pointing|^telling a secret|^having a meeting|^talking|^listening|^standing greeting|^roar|^laying hand|^laying (nodding|shrugging|shaking)|^stroke|^lengthy|^sarcastic|^thoughtful|^hard head nod|^annoyed|^relieved|^reaching out|^helping out", "04_表情與社交/手勢與溝通"),
    (r"angry|^happy|^sad|crying|laughing|scared|terrified|surprised|bored|disappointed|excited|^victory|^loser|^pouting|^bashful|^thinking|^rejected|^yawn|^plotting|^threatening|^thriller|^convuls|^stunned|^defeat|^joyful|^disbelief|^sitting (angry|dazed|disapproval|disbelief|laughing|victory|fist|thumbs|clap|yell|talking|rubbing)|^shaking it off|^wiping sweat|^picking at shirt|^patting|^petting|^rubbing|^reacting|^counting|^praying|^relieved|^sitting dazed|^laying (breathless|mild|moaning|severe|seizure|sleeping|vomiting)", "04_表情與社交/情緒與表情"),
    # ── 生活與工作 ──
    (r"harvest|digging|dig and plant|plant|pick fruit|cow milking|wheelbarrow|pull plant|fishing|^gathering", "07_生活與工作/農牧採集"),
    (r"driving|car\b|^piloting|^pilot|wheelchair|honking|^jostled passenger|^entering car|^exiting car|^pull pilot", "07_生活與工作/載具與駕駛"),
    (r"sit|seated|sleeping|^laying|^lying|^lay |pose$|^stand to sit|^type to sit|^sit to|^typing|^dice idle|^waking|^leaning on a wall|^fallen idle", "07_生活與工作/坐臥與姿勢"),
    (r"open|clos|pick up|^picking|lift|carry|^push|^pull|^moving object|^taking item|^putting down|^reaching down|^button|^entering code|^pulling|^grab|^gathering objects|^holding|^bartending|^cards|^checking dice|^revealing dice|^shaking dice|^throwing dice|^dice|^gaming|^smoking|^drinking|^taking a pill|^being carried|^using|^sending fax|^searching|^looking through|^rummaging|^check shoe|^writing|^working on device|^texting|^talking on|^pacing and talking|^swatting|^shopping|^walking with|^jogging with box|^inspecting|^administering|^receiving cpr|^briefcase|w briefcase|w_ briefcase|^180 turn w|^standing w briefcase|^standing using|^sitting drinking|^sitting weapon|^placement|^tender placement|^hiding grab|^hold", "07_生活與工作/互動與日常"),
]

UNCLASSIFIED = "09_待人工分類"
TESTS = "10_動作包與未完成/測試用"
PACKS = "10_動作包與未完成/動作包zip"
PARTIAL = "10_動作包與未完成/未下載完"

HASH = re.compile(r"__[0-9a-f]{8}$")


def classify(name):
    n = name.lower()
    for pat, path in RULES:
        if re.search(pat, n):
            return path
    return UNCLASSIFIED


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    apply, copy = "--apply" in sys.argv, "--copy" in sys.argv
    if len(args) < 2:
        raise SystemExit(__doc__)
    src, dst = args[0], args[1]
    files = sorted(os.listdir(src))
    plan = []   # (來源檔名, 目標資料夾)
    for f in files:
        stem, ext = os.path.splitext(f)
        if ext.lower() == ".crdownload":
            plan.append((f, PARTIAL))
        elif ext.lower() == ".zip":
            plan.append((f, PACKS))
        elif ext.lower() in (".fbx", ".gif"):
            base = HASH.sub("", stem)
            if ext.lower() == ".gif" and (stem + ".zip") in files:   # 動作包的預覽圖跟著 zip
                plan.append((f, PACKS))
            else:
                plan.append((f, classify(base)))
        else:
            plan.append((f, UNCLASSIFIED))
    per = collections.Counter()
    names = collections.defaultdict(set)
    for f, d in plan:
        if f.lower().endswith(".fbx"):
            per[d] += 1
            names[d].add(HASH.sub("", os.path.splitext(f)[0]))
    os.makedirs(dst, exist_ok=True)
    json.dump({f: d for f, d in plan}, open(os.path.join(dst, "分類對照.json"), "w", encoding="utf-8"), ensure_ascii=False, indent=0)
    print("== 各資料夾的 FBX 數（動作名數）==")
    for d in sorted(per):
        print("%-48s %4d（%d 種）" % (d, per[d], len(names[d])))
    un = sorted(names.get(UNCLASSIFIED, []))
    print("\n未分類動作名 %d 個：" % len(un))
    print(" | ".join(un))
    if not apply:
        print("\n（預覽；加 --apply 才建立資料夾與連結）")
        return
    made = failed = 0
    for f, d in plan:
        folder = os.path.join(dst, *d.split("/"))
        os.makedirs(folder, exist_ok=True)
        s, t = os.path.join(src, f), os.path.join(folder, f)
        if os.path.exists(t):
            continue
        try:
            os.link(s, t)
        except OSError:
            if not copy:
                failed += 1
                continue
            import shutil
            shutil.copy2(s, t)
        made += 1
    print("\n已建立 %d 個連結%s" % (made, "；失敗 %d（硬連結不行，加 --copy 會複製）" % failed if failed else ""))


if __name__ == "__main__":
    main()
