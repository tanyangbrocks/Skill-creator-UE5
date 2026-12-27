#include "NPCNaming.h"
#include "NPCKind.h"

namespace
{
    struct FNameStyle
    {
        TArray<FString> Given;
        TArray<FString> Family;
        TArray<FString> Nickname;   // 綽號（放在名字前，例如「疤面卡爾」）
        float FamilyChance   = 0.4f;
        float NicknameChance = 0.f;
    };

    // 名字池（暫用外來音譯風格，與範例「克勞德」一致；世界觀相關・之後會調整）
    const TArray<FString>& GivenPool()
    {
        static const TArray<FString> P = {
            TEXT("克勞德"), TEXT("艾莉絲"), TEXT("瑞恩"), TEXT("米拉"), TEXT("卡爾"), TEXT("諾亞"), TEXT("莉亞"), TEXT("達倫"),
            TEXT("賽琳"), TEXT("托馬斯"), TEXT("伊芙"), TEXT("雷歐"), TEXT("蘿絲"), TEXT("亞瑟"), TEXT("菲歐娜"), TEXT("凱爾"),
            TEXT("奧斯卡"), TEXT("艾瑪"), TEXT("盧克"), TEXT("薇拉"), TEXT("哈洛"), TEXT("妮可"), TEXT("布萊恩"), TEXT("索菲"),
            TEXT("傑克"), TEXT("蕾娜"), TEXT("文森"), TEXT("艾登"), TEXT("潔米"), TEXT("洛基"), TEXT("安娜"), TEXT("馬克斯"),
        };
        return P;
    }
    const TArray<FString>& FamilyPool()
    {
        static const TArray<FString> P = {
            TEXT("韋恩"), TEXT("布朗"), TEXT("海德"), TEXT("石川"), TEXT("費爾"), TEXT("洛克"), TEXT("摩根"), TEXT("艾倫"),
            TEXT("格雷"), TEXT("溫特"), TEXT("斯通"), TEXT("貝克"), TEXT("法倫"), TEXT("戴爾"), TEXT("霍克"), TEXT("萊特"),
        };
        return P;
    }

    const FNameStyle& StyleFor(FName Id)
    {
        static const TMap<FName, FNameStyle> Styles = []()
        {
            TMap<FName, FNameStyle> M;
            { FNameStyle S; S.Given = GivenPool(); S.Family = FamilyPool(); S.FamilyChance = 0.4f; M.Add(TEXT("common"), S); }
            { FNameStyle S; S.Given = GivenPool(); S.Family = FamilyPool(); S.FamilyChance = 0.f;   M.Add(TEXT("given_only"), S); }   // 逃難者、吟遊詩人：只有名字
            { FNameStyle S; S.Given = GivenPool(); S.Family = FamilyPool(); S.FamilyChance = 0.7f; M.Add(TEXT("merchant"), S); }      // 商人：多半報姓
            { FNameStyle S; S.Given = GivenPool(); S.Nickname = { TEXT("獨眼"), TEXT("疤面"), TEXT("快手"), TEXT("黑鼠"), TEXT("跛腳"), TEXT("灰狐") };
              S.NicknameChance = 0.8f; M.Add(TEXT("criminal"), S); }                                                                    // 罪犯：綽號＋名字
            { FNameStyle S; S.Given = { TEXT("格羅姆"), TEXT("薩麥爾"), TEXT("巴洛克"), TEXT("奧利維拉"), TEXT("克洛諾斯"), TEXT("迪亞波"), TEXT("瓦格納"), TEXT("埃克斯") };
              S.Nickname = { TEXT("吞噬者"), TEXT("碎骨者"), TEXT("深淵之主"), TEXT("焚野者"), TEXT("寂靜之王"), TEXT("血月") };
              S.NicknameChance = 1.f; M.Add(TEXT("boss"), S); }
            return M;
        }();
        const FNameStyle* S = Styles.Find(Id);
        return S ? *S : *Styles.Find(TEXT("common"));
    }

    // 子類 → 風格（資料；沒列的用 common）
    FName StyleIdOf(FName Subtype)
    {
        static const TMap<FName, FName> Map = {
            { TEXT("CartMerchant"), TEXT("merchant") }, { TEXT("WalkingMerchant"), TEXT("merchant") },
            { TEXT("Thief"), TEXT("criminal") }, { TEXT("WantedKiller"), TEXT("criminal") }, { TEXT("Trafficker"), TEXT("criminal") },
            { TEXT("WanderingBard"), TEXT("given_only") }, { TEXT("RefugeeChild"), TEXT("given_only") }, { TEXT("Unconscious"), TEXT("given_only") },
        };
        const FName* S = Map.Find(Subtype);
        return S ? *S : FName(TEXT("common"));
    }

    FString Build(const FNameStyle& S, uint32 Seed)
    {
        FRandomStream Rng(static_cast<int32>(Seed));
        FString Out = S.Given[Rng.RandRange(0, S.Given.Num() - 1)];
        if (!S.Nickname.IsEmpty() && Rng.FRand() < S.NicknameChance) Out = S.Nickname[Rng.RandRange(0, S.Nickname.Num() - 1)] + Out;
        else if (!S.Family.IsEmpty() && Rng.FRand() < S.FamilyChance) Out += TEXT("・") + S.Family[Rng.RandRange(0, S.Family.Num() - 1)];
        return Out;
    }
}

FString NPCName::Compose(FName Subtype, FName /*RaceId*/, uint32 Seed) { return Build(StyleFor(StyleIdOf(Subtype)), Seed); }
FString NPCName::ComposeBoss(uint32 Seed) { return Build(StyleFor(TEXT("boss")), Seed); }

FString NPCName::RoleTitle(FName Subtype, const FString& Fallback)
{
    if (const FNPCSubtypeDefinition* D = FNPCKindRegistry::Find(Subtype)) if (!D->DisplayName.IsEmpty()) return D->DisplayName.ToString();
    return Fallback.IsEmpty() ? FString(TEXT("旅人")) : Fallback;
}

FString NPCName::Label(const FString& Role, const FString& Name) { return FString::Printf(TEXT("【%s】%s"), *Role, *Name); }
