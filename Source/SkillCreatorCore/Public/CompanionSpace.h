// 眷屬空間資料層（2027-01-02；docs/plan-生物捕捉系統.md §七）：捕到的 NPC、獸、小生物放在這裡。純 C++，可 g++ 測。
// 預設容量 100（三類共用）；可依分類（npc／beast／critter）篩選與計數。介面與運作（召喚、派遣、釋放）之後再做。
// 分類與物種都用字串 Id（不用列舉數值），改名不壞檔。
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

namespace Companion
{
    constexpr int DefaultCapacity = 100;
    constexpr int SaveVersion = 1;

    // 分類 Id（資料；之後可加「靈寵」「契約者」等）
    inline const std::vector<std::pair<std::string, std::string>>& Categories()
    {
        static const std::vector<std::pair<std::string, std::string>> C = { { "npc", "NPC" }, { "beast", "獸" }, { "critter", "小生物" } };
        return C;
    }

    struct FRecord
    {
        std::string RecordId;          // 穩定唯一 Id
        std::string SpeciesId;         // 物種 Id（例：critter_rabbit、beast_melee）
        std::string Category;          // npc／beast／critter
        std::string DisplayName;
        std::string TierId;            // 獸階級（tier_1…）；其他空
        int         Level = 1;
        float       Hp = 1.f, MaxHp = 1.f;
        std::string StatsBlob;         // 能力值快照（序列化字串）
        std::string IdentityBlob;      // NPC 完整資料（序列化字串）；其他空
        int64_t     CapturedAtTicks = 0;
        std::string CapturedWorldId;
        std::string DeviceId;          // 用什麼捕的（rope_hemp…）
        std::vector<std::string> Tags;
    };

    class FSpace
    {
    public:
        int Capacity = DefaultCapacity;
        std::vector<FRecord> Records;

        int  Count() const { return static_cast<int>(Records.size()); }
        bool IsFull() const { return Count() >= Capacity; }
        int  CountOf(const std::string& Category) const { int N = 0; for (const FRecord& R : Records) if (R.Category == Category) ++N; return N; }
        // 加入；已滿或 Id 重複回 false
        bool Add(FRecord R)
        {
            if (IsFull() || R.RecordId.empty() || Find(R.RecordId)) return false;
            Records.push_back(std::move(R));
            return true;
        }
        bool Remove(const std::string& RecordId)
        {
            auto It = std::find_if(Records.begin(), Records.end(), [&](const FRecord& R) { return R.RecordId == RecordId; });
            if (It == Records.end()) return false;
            Records.erase(It);
            return true;
        }
        const FRecord* Find(const std::string& RecordId) const
        {
            for (const FRecord& R : Records) if (R.RecordId == RecordId) return &R;
            return nullptr;
        }
        // 依分類篩選（空字串＝全部），依捕捉時間由新到舊
        std::vector<const FRecord*> Filter(const std::string& Category = std::string()) const
        {
            std::vector<const FRecord*> Out;
            for (const FRecord& R : Records) if (Category.empty() || R.Category == Category) Out.push_back(&R);
            std::stable_sort(Out.begin(), Out.end(), [](const FRecord* A, const FRecord* B) { return A->CapturedAtTicks > B->CapturedAtTicks; });
            return Out;
        }
    };

    // ── 存檔格式（純文字；第一行「V<版本>\t容量」，之後一行一筆紀錄，欄位以 Tab 分隔，Tab／換行／反斜線跳脫；舊存檔沒有這欄＝空空間）──
    inline std::string Esc(const std::string& S)
    {
        std::string O; O.reserve(S.size());
        for (char C : S) { if (C == '\\') O += "\\\\"; else if (C == '\t') O += "\\t"; else if (C == '\n') O += "\\n"; else if (C == '\r') O += "\\r"; else O += C; }
        return O;
    }
    inline std::string Unesc(const std::string& S)
    {
        std::string O; O.reserve(S.size());
        for (size_t i = 0; i < S.size(); ++i)
        {
            if (S[i] == '\\' && i + 1 < S.size()) { ++i; O += S[i] == 't' ? '\t' : (S[i] == 'n' ? '\n' : (S[i] == 'r' ? '\r' : S[i])); }
            else O += S[i];
        }
        return O;
    }
    inline std::vector<std::string> SplitTab(const std::string& L)
    {
        std::vector<std::string> V; std::string Cur;
        for (char C : L) { if (C == '\t') { V.push_back(Cur); Cur.clear(); } else Cur += C; }
        V.push_back(Cur);
        return V;
    }
    inline std::string Serialize(const FSpace& S)
    {
        std::ostringstream O;
        O << "V" << SaveVersion << "\t" << S.Capacity << "\n";
        for (const FRecord& R : S.Records)
        {
            std::string Tags; for (size_t i = 0; i < R.Tags.size(); ++i) { if (i) Tags += ","; Tags += R.Tags[i]; }
            O << Esc(R.RecordId) << "\t" << Esc(R.SpeciesId) << "\t" << Esc(R.Category) << "\t" << Esc(R.DisplayName) << "\t" << Esc(R.TierId) << "\t" << R.Level << "\t"
              << R.Hp << "\t" << R.MaxHp << "\t" << Esc(R.StatsBlob) << "\t" << Esc(R.IdentityBlob) << "\t" << R.CapturedAtTicks << "\t" << Esc(R.CapturedWorldId) << "\t"
              << Esc(R.DeviceId) << "\t" << Esc(Tags) << "\n";
        }
        return O.str();
    }
    // 讀回；空字串＝空空間；版本不認得或格式壞掉的行略過（回 false 表示有任何行被略過）
    inline bool Deserialize(const std::string& Text, FSpace& Out)
    {
        Out = FSpace();
        if (Text.empty()) return true;
        bool bClean = true;
        std::istringstream In(Text); std::string Line; bool bFirst = true;
        while (std::getline(In, Line))
        {
            if (Line.empty()) continue;
            const std::vector<std::string> F = SplitTab(Line);
            if (bFirst)
            {
                bFirst = false;
                if (F.size() < 2 || F[0].empty() || F[0][0] != 'V') return false;
                Out.Capacity = std::max(1, std::atoi(F[1].c_str()));
                continue;
            }
            if (F.size() < 14) { bClean = false; continue; }
            FRecord R;
            R.RecordId = Unesc(F[0]); R.SpeciesId = Unesc(F[1]); R.Category = Unesc(F[2]); R.DisplayName = Unesc(F[3]); R.TierId = Unesc(F[4]);
            R.Level = std::atoi(F[5].c_str()); R.Hp = static_cast<float>(std::atof(F[6].c_str())); R.MaxHp = static_cast<float>(std::atof(F[7].c_str()));
            R.StatsBlob = Unesc(F[8]); R.IdentityBlob = Unesc(F[9]); R.CapturedAtTicks = std::atoll(F[10].c_str()); R.CapturedWorldId = Unesc(F[11]); R.DeviceId = Unesc(F[12]);
            const std::string Tags = Unesc(F[13]); std::string Cur;
            for (char C : Tags) { if (C == ',') { if (!Cur.empty()) R.Tags.push_back(Cur); Cur.clear(); } else Cur += C; }
            if (!Cur.empty()) R.Tags.push_back(Cur);
            if (R.RecordId.empty()) { bClean = false; continue; }
            Out.Records.push_back(std::move(R));
        }
        return bClean;
    }
}
