#include "SkillChant.h"
#include "DiagLog.h"

namespace
{
    bool IsIdeograph(TCHAR C) { return (C >= 0x4E00 && C <= 0x9FFF) || (C >= 0x3400 && C <= 0x4DBF) || (C >= 0xF900 && C <= 0xFAFF); }
    bool IsHighSurrogate(TCHAR C) { return C >= 0xD800 && C <= 0xDBFF; }
    bool IsKana(TCHAR C) { return (C >= 0x3040 && C <= 0x30FF && C != 0x30FB && C != 0x3099 && C != 0x309A) || (C >= 0x31F0 && C <= 0x31FF); }
    bool IsHangulBlock(TCHAR C) { return C >= 0xAC00 && C <= 0xD7A3; }
    // 小假名（與前一個假名合成一個音，不另計）
    bool IsSmallKana(TCHAR C)
    {
        static const FString Small = TEXT("ぁぃぅぇぉゃゅょゎァィゥェォャュョヮ");
        return Small.Contains(FString(1, &C));
    }
    bool IsLetterLike(TCHAR C)
    {
        if (C < 0x80) { SC_EXIT(SpellExit, "檔案", "C_0x80"); return (C >= 'A' && C <= 'Z') || (C >= 'a' && C <= 'z'); }
        return FChar::IsAlpha(C) && !IsIdeograph(C) && !IsKana(C) && !IsHangulBlock(C);
    }
    bool IsDigitLike(TCHAR C) { return C >= '0' && C <= '9'; }
    bool IsLatinVowel(TCHAR C)
    {
        static const FString V = TEXT("aeiouyAEIOUYàáâãäåèéêëìíîïòóôõöùúûüýÿÀÁÂÃÄÅÈÉÊËÌÍÎÏÒÓÔÕÖÙÚÛÜÝ");
        return V.Contains(FString(1, &C));
    }
    bool IsLatinScript(TCHAR C) { return (C >= 'A' && C <= 'Z') || (C >= 'a' && C <= 'z') || (C >= 0x00C0 && C <= 0x024F); }
}

namespace SkillChant
{
    bool ModeFromEngraveId(const FName& Id, EMode& OutMode)
    {
        if (Id == TEXT("yellow_chant_type")) { SC_EXIT(SpellExit, "檔案", "Id_TEXT_yellow_chant_type"); OutMode = EMode::Type;  return true; }
        if (Id == TEXT("yellow_chant_voice")) { SC_EXIT(SpellExit, "檔案", "Id_TEXT_yellow_chant_voice"); OutMode = EMode::Voice; return true; }
        return false;
    }

    int32 CountCjkUnits(const FString& Text)
    {
        int32 N = 0;
        TCHAR Prev = 0;
        for (int32 i = 0; i < Text.Len(); ++i)
        {
            const TCHAR C = Text[i];
            if (IsIdeograph(C) || IsHangulBlock(C) || IsHighSurrogate(C)) ++N;
            else if (IsKana(C) && !(IsSmallKana(C) && Prev != 0 && IsKana(Prev))) ++N;
            Prev = C;
        }
        return N;
    }

    int32 CountOtherLetters(const FString& Text)
    {
        int32 N = 0;
        for (int32 i = 0; i < Text.Len(); ++i)
            if (IsLetterLike(Text[i]) || IsDigitLike(Text[i])) ++N;
        return N;
    }

    int32 PointsForTyped(const FString& Text)
    {
        const FString T = Text.TrimStartAndEnd();
        if (T.IsEmpty()) { SC_EXIT(SpellExit, "檔案", "T_IsEmpty"); return 0; }
        const float Units = (float)CountCjkUnits(T) * 0.5f + (float)CountOtherLetters(T) * 0.25f;
        return FMath::Max(1, FMath::CeilToInt(Units));
    }

    int32 CountSyllables(const FString& Text)
    {
        int32 N = CountCjkUnits(Text);   // 漢字、假名、韓文字塊
        // 其他文字：以空白或標點分詞，逐詞估算
        FString Word;
        auto Flush = [&]()
        {
            if (Word.IsEmpty()) { SC_EXIT(SpellExit, "檔案", "Word_IsEmpty"); return; }
            bool bLatin = false;
            for (int32 i = 0; i < Word.Len(); ++i) if (IsLatinScript(Word[i])) { bLatin = true; break; }
            if (bLatin)
            {
                int32 Groups = 0; bool bPrevVowel = false;
                for (int32 i = 0; i < Word.Len(); ++i)
                {
                    const bool bV = IsLatinVowel(Word[i]);
                    if (bV && !bPrevVowel) ++Groups;
                    bPrevVowel = bV;
                }
                // 結尾不發音的 e（例如 make、gate）：多於一個母音群、結尾是 e 且前一個不是母音，就少算一個
                const int32 L = Word.Len();
                if (Groups > 1 && L >= 2 && (Word[L - 1] == 'e' || Word[L - 1] == 'E') && !IsLatinVowel(Word[L - 2])
                    && !(L >= 3 && (Word[L - 2] == 'l' || Word[L - 2] == 'L') && !IsLatinVowel(Word[L - 3])))
                    --Groups;
                N += FMath::Max(1, Groups);
            }
            else N += FMath::Max(1, FMath::CeilToInt((float)Word.Len() * 0.5f));   // 其他文字：字母數÷2 近似
            Word.Reset();
        };
        for (int32 i = 0; i < Text.Len(); ++i)
        {
            const TCHAR C = Text[i];
            if (IsLetterLike(C)) Word.AppendChar(C); else Flush();
        }
        Flush();
        return N;
    }

    int32 PointsForVoice(const FString& Text)
    {
        const int32 S = CountSyllables(Text.TrimStartAndEnd());
        return S <= 0 ? 0 : FMath::Max(1, FMath::CeilToInt((float)S * 0.5f));
    }

    bool Validate(EMode Mode, const FString& Text, FString& OutReason)
    {
        const FString T = Text.TrimStartAndEnd();
        if (T.IsEmpty()) { SC_EXIT(SpellExit, "檔案", "T_IsEmpty"); OutReason = TEXT("還沒有輸入咒語內容"); return false; }
        if (T.Len() > MaxChars) { SC_EXIT(SpellExit, "檔案", "T_Len_MaxChars"); OutReason = FString::Printf(TEXT("咒語太長（最多 %d 個字）"), MaxChars); return false; }
        int32 LetterCount = 0;
        for (int32 i = 0; i < T.Len(); ++i) if (IsLetterLike(T[i])) ++LetterCount;
        const bool bPronounceable = CountCjkUnits(T) > 0 || LetterCount > 0;
        if (Mode == EMode::Voice && !bPronounceable)
        {
            OutReason = TEXT("這個唸不出來：裡面沒有能發音的字（只有符號或數字）");
            SC_EXIT(SpellExit, "檔案", "Mode_EMode_Voice_bPronounceable");
            return false;
        }
        if (Mode == EMode::Type && CountCjkUnits(T) + CountOtherLetters(T) == 0)
        {
            OutReason = TEXT("咒語裡至少要有一個字或字母");
            SC_EXIT(SpellExit, "檔案", "Mode_EMode_Type_CountCjkUnits_T_CountOtherLetters_T_0");
            return false;
        }
        return true;
    }

    FString Normalize(const FString& Text)
    {
        FString Out;
        bool bPrevSpace = true;   // 開頭的空白略過
        for (int32 i = 0; i < Text.Len(); ++i)
        {
            TCHAR C = Text[i];
            if (C == 0x3000) C = ' ';                                   // 全形空白
            else if (C >= 0xFF01 && C <= 0xFF5E) C = (TCHAR)(C - 0xFEE0);   // 全形 ASCII → 半形
            if (FChar::IsWhitespace(C))
            {
                if (!bPrevSpace) Out.AppendChar(' ');
                bPrevSpace = true;
                SC_EXIT(SpellExit, "檔案", "FChar_IsWhitespace_C");
                continue;
            }
            bPrevSpace = false;
            Out.AppendChar(FChar::ToLower(C));
        }
        Out.TrimEndInline();
        return Out;
    }

    float SpokenSimilarity(const FString& Target, const FString& Heard)
    {
        auto Strip = [](const FString& In)
        {
            const FString N = Normalize(In);
            FString Out;
            for (int32 i = 0; i < N.Len(); ++i)
            {
                const TCHAR C = N[i];
                if (FChar::IsWhitespace(C)) { SC_EXIT(SpellExit, "檔案", "FChar_IsWhitespace_C"); continue; }
                if (IsLetterLike(C) || IsDigitLike(C) || IsIdeograph(C) || IsKana(C) || IsHangulBlock(C) || IsHighSurrogate(C) || C >= 0x80) Out.AppendChar(C);   // 標點（ASCII 符號）略過
            }
            return Out;
        };
        const FString A = Strip(Target), B = Strip(Heard);
        if (A.IsEmpty() || B.IsEmpty()) { SC_EXIT(SpellExit, "檔案", "A_IsEmpty_B_IsEmpty"); return 0.f; }
        // 編輯距離（Levenshtein）
        TArray<int32> Prev, Cur;
        Prev.SetNumUninitialized(B.Len() + 1);
        Cur.SetNumUninitialized(B.Len() + 1);
        for (int32 j = 0; j <= B.Len(); ++j) Prev[j] = j;
        for (int32 i = 1; i <= A.Len(); ++i)
        {
            Cur[0] = i;
            for (int32 j = 1; j <= B.Len(); ++j)
                Cur[j] = FMath::Min3(Prev[j] + 1, Cur[j - 1] + 1, Prev[j - 1] + (A[i - 1] == B[j - 1] ? 0 : 1));
            Swap(Prev, Cur);
        }
        const int32 Dist = Prev[B.Len()];
        return 1.f - (float)Dist / (float)FMath::Max(A.Len(), B.Len());
    }

    bool Matches(const FString& Target, const FString& Typed)
    {
        const FString A = Normalize(Target);
        return !A.IsEmpty() && A == Normalize(Typed);
    }
}
