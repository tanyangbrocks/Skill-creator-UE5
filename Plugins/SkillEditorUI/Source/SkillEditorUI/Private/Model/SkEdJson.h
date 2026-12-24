// 極小的 JSON 讀寫（純 C++，不依賴 UE 的 Json 模組，方便在沒有 UE5 的地方測試）。
// 只支援編輯器版面檔需要的部分：null／布林／數字／字串（UTF-8，含 \uXXXX 與代理對）／陣列／物件（保留欄位順序）。
#pragma once

#include <string>
#include <utility>
#include <vector>

namespace SkEd
{
	struct JsonValue
	{
		enum class Type { Null, Bool, Number, String, Array, Object };
		Type Kind = Type::Null;
		bool bValue = false;
		double Number = 0.0;
		std::string Text;
		std::vector<JsonValue> Items;                                   // Array
		std::vector<std::pair<std::string, JsonValue>> Members;         // Object

		static JsonValue MakeBool(bool B) { JsonValue V; V.Kind = Type::Bool; V.bValue = B; return V; }
		static JsonValue MakeNumber(double N) { JsonValue V; V.Kind = Type::Number; V.Number = N; return V; }
		static JsonValue MakeString(const std::string& S) { JsonValue V; V.Kind = Type::String; V.Text = S; return V; }
		static JsonValue MakeArray() { JsonValue V; V.Kind = Type::Array; return V; }
		static JsonValue MakeObject() { JsonValue V; V.Kind = Type::Object; return V; }

		void Add(const JsonValue& Item) { Items.push_back(Item); }
		void Set(const std::string& Key, const JsonValue& Value) { Members.emplace_back(Key, Value); }
		const JsonValue* Find(const std::string& Key) const
		{
			for (const auto& Member : Members)
			{
				if (Member.first == Key)
				{
					return &Member.second;
				}
			}
			return nullptr;
		}
		double NumberOr(const std::string& Key, double Default) const
		{
			const JsonValue* V = Find(Key);
			return (V && V->Kind == Type::Number) ? V->Number : Default;
		}
		std::string StringOr(const std::string& Key, const std::string& Default) const
		{
			const JsonValue* V = Find(Key);
			return (V && V->Kind == Type::String) ? V->Text : Default;
		}
	};

	std::string WriteJson(const JsonValue& Value);                                         // 緊湊輸出
	bool ParseJson(const std::string& Text, JsonValue& Out, std::string& OutError);         // 失敗時 OutError 說明位置
}
