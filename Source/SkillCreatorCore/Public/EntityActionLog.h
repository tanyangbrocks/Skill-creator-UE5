#pragma once
// 實體行為事件紀錄庫（docs/plan-實體行為事件.md A1，2026-12-31）：附近的實體做了什麼事，即時記錄。
// 兩層：短窗（永遠保留最近 ShortWindow 秒，給技能符文「實體行為」查「剛做出」）＋活動紀錄（玩家可開關，開啟時不限時間、只依筆數上限保留，給畫面動態與覆盤）。
// Core 純 C++，不認識 AActor／世界時鐘：實體用數字鍵（呼叫端傳 AActor::GetUniqueID()）、時間由呼叫端傳入（世界秒數）。
// 動作與類別、語句樣板放在資料表（ActionTable），不寫死在邏輯裡。
#include "CoreMinimal.h"
#include "Containers/Deque.h"

namespace Activity
{
    struct FEvent
    {
        uint32  EntityKey = 0;          // 誰（AActor::GetUniqueID）
        FName   Action;                 // 動作 Id（沿用 ActionDef 的 Id，再加 cast_skill、speak、jump…）
        FName   Category;               // 動作類別（attack、dodge、jump、cast、speak、move、interact、other）
        double  Time = 0.0;             // 世界秒數
        FVector Location = FVector::ZeroVector;
        uint32  TargetKey = 0;          // 對誰做的；沒有為 0
        FName   Param;                  // 例如放的是哪個技能
        FString Text;                   // 玩家打的聊天文字（action＝chat 才有；2027-01-01）
        FString WhoName;                // 畫面動態用的名稱（只有活動紀錄開啟時才填；省效能）
        FString TargetName;
        // 事件播報（2027-01-02；docs/plan-事件播報系統.md）：0＝附近發生的事（原本的活動紀錄）、1＝系統提示、2＝世界重大事件。
        // 頻道不是 0 的事件：Text 就是整行文字、Action 是訊息 Id、Category＝notice／world；不受活動紀錄開關與範圍限制；
        // Seconds＝平常模式保留秒數（0＝用頻道預設）、Color.A＝0 表示沿用頻道顏色。
        uint8   Channel = 0;
        float   Seconds = 0.f;
        FColor  Color = FColor(0, 0, 0, 0);
    };

    // ── 動作表（資料）：動作 Id → 類別、動詞、語句樣板 ──
    // 語句樣板：{who} 主詞、{verb} 動詞、{target} 對象（沒有就省略）、{param} 參數、{text} 聊天文字；「主詞＋動詞」的細節之後可替換，只改這張表
    struct FActionInfo
    {
        FName   Action;
        FName   Category;
        FString Verb;
        FString Template = TEXT("{who}{verb}{target}");
    };
    struct FCategoryInfo { FName Id; FString DisplayName; };

    SKILLCREATORCORE_API const TArray<FActionInfo>&   ActionTable();
    SKILLCREATORCORE_API const TArray<FCategoryInfo>& CategoryTable();
    SKILLCREATORCORE_API const FActionInfo* FindAction(FName Action);
    /** 動作所屬類別：表裡有就用表；沒有時依前綴猜（attack* → attack），再沒有就是 other */
    SKILLCREATORCORE_API FName CategoryOf(FName Action);
    /** 把事件組成一行字（用動作表的樣板）；表裡沒有的動作用動作 Id 當動詞 */
    SKILLCREATORCORE_API FString Describe(const FEvent& E);

    struct FSettings
    {
        bool  bHistoryEnabled = false;      // 活動紀錄（玩家開關）；預設關（你 2026-12-31 決定）
        float ShortWindowSeconds = 2.f;     // 短窗：永遠保留（關閉活動紀錄時，只留這麼久）
        int32 MaxHistoryEvents = 20000;     // 活動紀錄開啟時用「筆數」當上限、不限時間（約 4 MB；你 2026-12-31 決定不限 120 秒）
        float RecordRadiusCm = 4000.f;      // 只記離觀察者（玩家）這麼近的實體：40 格 × 100 cm（1 格＝1 m，與 Grain 無關）
        float ThrottleSeconds = 0.1f;       // 同一實體同一動作這段時間內只記一筆
        int32 MaxEvents = 1024;             // 關閉活動紀錄時的筆數上限（短窗內的量，通常遠低於此）
    };

    class SKILLCREATORCORE_API FEntityActionLog
    {
    public:
        static FEntityActionLog& Get();

        FSettings Settings;

        /** 記一筆事件。Observer＝觀察者（玩家）位置，超出 RecordRadiusCm 不記；同一實體同一動作在 ThrottleSeconds 內重複不記。回傳有沒有記下。
         *  Category 空白時自動補 CategoryOf(Action)。 */
        bool Emit(FEvent E, const FVector& ObserverLocation);

        /** 記一筆播報訊息（系統提示／世界事件，或已填好 Text 的附近訊息）：不看範圍、不節流、不受活動紀錄開關影響（關閉活動紀錄時保留 MessageKeepSeconds 秒） */
        void EmitMessage(FEvent E);
        static constexpr double MessageKeepSeconds = 30.0;

        /** 這個實體在 Window 秒內做過 ActionOrCategory 嗎（NAME_None＝任何動作） */
        bool Did(uint32 EntityKey, FName ActionOrCategory, double Now, float Window) const;

        /** Window 秒內符合 ActionOrCategory 的事件裡，有沒有任何一個讓 Pred 回傳 true（「任意敵方剛攻擊」這類 any 查詢用） */
        bool AnyMatching(FName ActionOrCategory, double Now, float Window, TFunctionRef<bool(const FEvent&)> Pred) const;

        /** 最新的 N 筆（由舊到新）；會複製，只給少量使用（畫面平常模式、Dump） */
        TArray<FEvent> Recent(int32 MaxCount) const;
        /** 不複製的存取：Index 0＝最舊、Num()-1＝最新；給長歷史的畫面用 */
        const FEvent& At(int32 Index) const { return Events[Index]; }
        /** 從開機到現在總共記了幾筆（包含已被丟掉的） */
        uint64 TotalRecorded() const { return TotalCounter; }

        /** 依目前設定修剪：關閉活動紀錄時丟掉短窗外的（含時間倒退殘留的）；開啟時只依筆數上限丟最舊的（Emit 會自動呼叫） */
        void Prune(double Now);
        void Clear();
        int32 Num() const { return Events.Num(); }
        /** 每記一筆就加一；畫面用來判斷要不要重畫 */
        uint32 Version() const { return VersionCounter; }

    private:
        TDeque<FEvent> Events;     // 由舊到新；雙端佇列，丟最舊的是 O(1)
        uint32 VersionCounter = 0;
        uint64 TotalCounter = 0;
    };
}
