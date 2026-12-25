// std::string（UTF-8，規則層用）⇄ FString／FName 的轉換小工具。
#pragma once

#include "CoreMinimal.h"

#include <string>

namespace SkEd
{
	inline std::string ToStd(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
	inline std::string ToStd(const FName& N) { return ToStd(N.ToString()); }
	inline std::string ToStd(const FText& T) { return ToStd(T.ToString()); }
	inline FString ToFString(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }
	inline FName ToFName(const std::string& S) { return FName(*ToFString(S)); }
}
