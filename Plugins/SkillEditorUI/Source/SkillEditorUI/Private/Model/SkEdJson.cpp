#include "SkEdJson.h"
#include "DiagLog.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace SkEd
{
	namespace
	{
		void AppendEscaped(std::string& Out, const std::string& S)
		{
			Out += '"';
			for (const char Raw : S)
			{
				const unsigned char C = static_cast<unsigned char>(Raw);
				switch (C)
				{
				case '"': Out += "\\\""; break;
				case '\\': Out += "\\\\"; break;
				case '\n': Out += "\\n"; break;
				case '\r': Out += "\\r"; break;
				case '\t': Out += "\\t"; break;
				default:
					if (C < 0x20)
					{
						char Buffer[8];
						std::snprintf(Buffer, sizeof(Buffer), "\\u%04x", static_cast<unsigned>(C));
						Out += Buffer;
					}
					else
					{
						Out += Raw;   // UTF-8 位元組原樣輸出
					}
				}
			}
			Out += '"';
		}

		void Write(const JsonValue& V, std::string& Out)
		{
			switch (V.Kind)
			{
			case JsonValue::Type::Null: Out += "null"; break;
			case JsonValue::Type::Bool: Out += V.bValue ? "true" : "false"; break;
			case JsonValue::Type::Number:
			{
				char Buffer[40];
				if (std::floor(V.Number) == V.Number && std::fabs(V.Number) < 1e15)
				{
					std::snprintf(Buffer, sizeof(Buffer), "%.0f", V.Number);
				}
				else
				{
					std::snprintf(Buffer, sizeof(Buffer), "%.9g", V.Number);
				}
				Out += Buffer;
				break;
			}
			case JsonValue::Type::String: AppendEscaped(Out, V.Text); break;
			case JsonValue::Type::Array:
				Out += '[';
				for (size_t I = 0; I < V.Items.size(); I++)
				{
					if (I)
					{
						Out += ',';
					}
					Write(V.Items[I], Out);
				}
				Out += ']';
				break;
			case JsonValue::Type::Object:
				Out += '{';
				for (size_t I = 0; I < V.Members.size(); I++)
				{
					if (I)
					{
						Out += ',';
					}
					AppendEscaped(Out, V.Members[I].first);
					Out += ':';
					Write(V.Members[I].second, Out);
				}
				Out += '}';
				break;
			}
		}

		class FParser
		{
		public:
			explicit FParser(const std::string& InText) : Text(InText) {}

			bool ParseDocument(JsonValue& Out, std::string& Error)
			{
				SkipSpace();
				if (!ParseValue(Out, 0))
				{
					Error = Message;
					SC_EXIT(SkEdExit, "檔案", "ParseValue_Out_0");
					return false;
				}
				SkipSpace();
				if (Pos != Text.size())
				{
					Error = "第 " + std::to_string(Pos) + " 個位元組後面還有多餘的內容";
					SC_EXIT(SkEdExit, "檔案", "Pos_Text_size");
					return false;
				}
				return true;
			}

		private:
			static constexpr int MaxDepth = 64;

			void SkipSpace()
			{
				while (Pos < Text.size() && (Text[Pos] == ' ' || Text[Pos] == '\n' || Text[Pos] == '\r' || Text[Pos] == '\t'))
				{
					Pos++;
				}
			}
			bool Fail(const std::string& Why)
			{
				Message = "第 " + std::to_string(Pos) + " 個位元組：" + Why;
				return false;
			}
			bool Expect(const char* Word)
			{
				size_t I = 0;
				while (Word[I])
				{
					if (Pos + I >= Text.size() || Text[Pos + I] != Word[I])
					{
						SC_EXIT(SkEdExit, "檔案", "Pos_I_Text_size_Text_Pos_I_Word_I");
						return false;
					}
					I++;
				}
				Pos += I;
				return true;
			}
			static void AppendUtf8(std::string& Out, unsigned Code)
			{
				if (Code < 0x80)
				{
					Out += static_cast<char>(Code);
				}
				else if (Code < 0x800)
				{
					Out += static_cast<char>(0xC0 | (Code >> 6));
					Out += static_cast<char>(0x80 | (Code & 0x3F));
				}
				else if (Code < 0x10000)
				{
					Out += static_cast<char>(0xE0 | (Code >> 12));
					Out += static_cast<char>(0x80 | ((Code >> 6) & 0x3F));
					Out += static_cast<char>(0x80 | (Code & 0x3F));
				}
				else
				{
					Out += static_cast<char>(0xF0 | (Code >> 18));
					Out += static_cast<char>(0x80 | ((Code >> 12) & 0x3F));
					Out += static_cast<char>(0x80 | ((Code >> 6) & 0x3F));
					Out += static_cast<char>(0x80 | (Code & 0x3F));
				}
			}
			bool ParseHex4(unsigned& Code)
			{
				if (Pos + 4 > Text.size())
				{
					SC_EXIT(SkEdExit, "檔案", "Pos_4_Text_size");
					return Fail("\\u 後面不夠 4 個字元");
				}
				Code = 0;
				for (int I = 0; I < 4; I++)
				{
					const char C = Text[Pos + static_cast<size_t>(I)];
					unsigned Digit = 0;
					if (C >= '0' && C <= '9') Digit = static_cast<unsigned>(C - '0');
					else if (C >= 'a' && C <= 'f') Digit = static_cast<unsigned>(C - 'a' + 10);
					else if (C >= 'A' && C <= 'F') Digit = static_cast<unsigned>(C - 'A' + 10);
					else return Fail("\\u 後面不是十六進位數字");
					Code = Code * 16 + Digit;
				}
				Pos += 4;
				return true;
			}
			bool ParseString(std::string& Out)
			{
				Pos++;   // 開頭的 "
				while (Pos < Text.size())
				{
					const char C = Text[Pos++];
					if (C == '"')
					{
						SC_EXIT(SkEdExit, "檔案", "C");
						return true;
					}
					if (C != '\\')
					{
						Out += C;
						SC_EXIT(SkEdExit, "檔案", "C");
						continue;
					}
					if (Pos >= Text.size())
					{
						SC_EXIT(SkEdExit, "檔案", "Pos_Text_size");
						break;
					}
					const char E = Text[Pos++];
					switch (E)
					{
					case '"': Out += '"'; break;
					case '\\': Out += '\\'; break;
					case '/': Out += '/'; break;
					case 'n': Out += '\n'; break;
					case 'r': Out += '\r'; break;
					case 't': Out += '\t'; break;
					case 'b': Out += '\b'; break;
					case 'f': Out += '\f'; break;
					case 'u':
					{
						unsigned Code = 0;
						if (!ParseHex4(Code))
						{
							SC_EXIT(SkEdExit, "檔案", "ParseHex4_Code");
							return false;
						}
						if (Code >= 0xD800 && Code <= 0xDBFF)   // 代理對
						{
							unsigned Low = 0;
							if (!Expect("\\u") || !ParseHex4(Low) || Low < 0xDC00 || Low > 0xDFFF)
							{
								SC_EXIT(SkEdExit, "檔案", "Expect_ParseHex4_Low_Low_0xDC00_Low_0xDFFF");
								return Fail("不成對的 UTF-16 代理字元");
							}
							Code = 0x10000 + ((Code - 0xD800) << 10) + (Low - 0xDC00);
						}
						AppendUtf8(Out, Code);
						break;
					}
					default: return Fail("不認得的跳脫字元");
					}
				}
				return Fail("字串沒有結尾");
			}
			bool ParseValue(JsonValue& Out, int Depth)
			{
				if (Depth > MaxDepth)
				{
					SC_EXIT(SkEdExit, "檔案", "Depth_MaxDepth");
					return Fail("巢狀太深");
				}
				SkipSpace();
				if (Pos >= Text.size())
				{
					SC_EXIT(SkEdExit, "檔案", "Pos_Text_size");
					return Fail("內容提早結束");
				}
				const char C = Text[Pos];
				if (C == '{')
				{
					Out = JsonValue::MakeObject();
					Pos++;
					SkipSpace();
					if (Pos < Text.size() && Text[Pos] == '}')
					{
						Pos++;
						SC_EXIT(SkEdExit, "檔案", "Pos_Text_size_Text_Pos");
						return true;
					}
					for (;;)
					{
						SkipSpace();
						if (Pos >= Text.size() || Text[Pos] != '"')
						{
							SC_EXIT(SkEdExit, "檔案", "Pos_Text_size_Text_Pos");
							return Fail("物件的欄位名稱要用雙引號");
						}
						std::string Key;
						if (!ParseString(Key))
						{
							SC_EXIT(SkEdExit, "檔案", "ParseString_Key");
							return false;
						}
						SkipSpace();
						if (Pos >= Text.size() || Text[Pos] != ':')
						{
							SC_EXIT(SkEdExit, "檔案", "Pos_Text_size_Text_Pos");
							return Fail("欄位名稱後面少了冒號");
						}
						Pos++;
						JsonValue Member;
						if (!ParseValue(Member, Depth + 1))
						{
							SC_EXIT(SkEdExit, "檔案", "ParseValue_Member_Depth_1");
							return false;
						}
						Out.Set(Key, Member);
						SkipSpace();
						if (Pos < Text.size() && Text[Pos] == ',')
						{
							Pos++;
							SC_EXIT(SkEdExit, "檔案", "Pos_Text_size_Text_Pos");
							continue;
						}
						if (Pos < Text.size() && Text[Pos] == '}')
						{
							Pos++;
							SC_EXIT(SkEdExit, "檔案", "Pos_Text_size_Text_Pos");
							return true;
						}
						return Fail("物件少了逗號或右大括號");
					}
				}
				if (C == '[')
				{
					Out = JsonValue::MakeArray();
					Pos++;
					SkipSpace();
					if (Pos < Text.size() && Text[Pos] == ']')
					{
						Pos++;
						SC_EXIT(SkEdExit, "檔案", "Pos_Text_size_Text_Pos");
						return true;
					}
					for (;;)
					{
						JsonValue Item;
						if (!ParseValue(Item, Depth + 1))
						{
							SC_EXIT(SkEdExit, "檔案", "ParseValue_Item_Depth_1");
							return false;
						}
						Out.Add(Item);
						SkipSpace();
						if (Pos < Text.size() && Text[Pos] == ',')
						{
							Pos++;
							SC_EXIT(SkEdExit, "檔案", "Pos_Text_size_Text_Pos");
							continue;
						}
						if (Pos < Text.size() && Text[Pos] == ']')
						{
							Pos++;
							SC_EXIT(SkEdExit, "檔案", "Pos_Text_size_Text_Pos");
							return true;
						}
						return Fail("陣列少了逗號或右中括號");
					}
				}
				if (C == '"')
				{
					Out = JsonValue::MakeString("");
					SC_EXIT(SkEdExit, "檔案", "C");
					return ParseString(Out.Text);
				}
				if (Expect("true")) { SC_EXIT(SkEdExit, "檔案", "Expect_true"); Out = JsonValue::MakeBool(true); return true; }
				if (Expect("false")) { SC_EXIT(SkEdExit, "檔案", "Expect_false"); Out = JsonValue::MakeBool(false); return true; }
				if (Expect("null")) { SC_EXIT(SkEdExit, "檔案", "Expect_null"); Out = JsonValue(); return true; }
				if (C == '-' || (C >= '0' && C <= '9'))
				{
					char* End = nullptr;
					const double Number = std::strtod(Text.c_str() + Pos, &End);
					if (End == Text.c_str() + Pos)
					{
						SC_EXIT(SkEdExit, "檔案", "End_Text_c_str_Pos");
						return Fail("數字格式不對");
					}
					Pos = static_cast<size_t>(End - Text.c_str());
					Out = JsonValue::MakeNumber(Number);
					SC_EXIT(SkEdExit, "檔案", "C_C_C");
					return true;
				}
				return Fail("看不懂的內容");
			}

			const std::string& Text;
			size_t Pos = 0;
			std::string Message;
		};
	}

	std::string WriteJson(const JsonValue& Value)
	{
		std::string Out;
		Write(Value, Out);
		return Out;
	}

	bool ParseJson(const std::string& Text, JsonValue& Out, std::string& OutError)
	{
		FParser Parser(Text);
		JsonValue Result;
		std::string Error;
		if (!Parser.ParseDocument(Result, Error))
		{
			OutError = Error;
			SC_EXIT(SkEdExit, "檔案", "Parser_ParseDocument_Result_Error");
			return false;
		}
		Out = Result;
		return true;
	}
}
