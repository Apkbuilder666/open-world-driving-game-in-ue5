// Minimal JSON reader/writer. No exceptions, no RTTI, so it builds under Unreal's defaults.
#pragma once
#include "DcMath.h"
#include <map>

namespace dc
{
class DRIVECORE_API Json
{
public:
	enum class Kind : uint8_t { Null, Bool, Number, String, Array, Object };

	Json() = default;
	Json(bool B) : Type(Kind::Bool), Num(B ? 1.0 : 0.0) {}
	Json(double N) : Type(Kind::Number), Num(N) {}
	Json(int N) : Type(Kind::Number), Num(N) {}
	Json(const char* S) : Type(Kind::String), Str(S) {}
	Json(const std::string& S) : Type(Kind::String), Str(S) {}

	static Json MakeArray() { Json J; J.Type = Kind::Array; return J; }
	static Json MakeObject() { Json J; J.Type = Kind::Object; return J; }

	/** Returns false and fills Error if Text is not one complete JSON value. */
	static bool Parse(const std::string& Text, Json& Out, std::string* Error = nullptr);
	std::string Dump() const;

	bool IsNull() const { return Type == Kind::Null; }
	bool IsArray() const { return Type == Kind::Array; }
	bool IsObject() const { return Type == Kind::Object; }
	bool IsNumber() const { return Type == Kind::Number; }
	bool Has(const std::string& Key) const { return Type == Kind::Object && Obj.count(Key) != 0; }
	size_t Size() const { return Type == Kind::Array ? Arr.size() : Obj.size(); }

	const Json& operator[](size_t I) const;
	const Json& operator[](const char* Key) const;
	Json& Set(const std::string& Key, const Json& V) { Type = Kind::Object; Obj[Key] = V; return *this; }
	Json& Push(const Json& V) { Type = Kind::Array; Arr.push_back(V); return *this; }

	double AsNum(double Default = 0.0) const { return Type == Kind::Number || Type == Kind::Bool ? Num : Default; }
	int AsInt(int Default = 0) const { return Type == Kind::Number ? static_cast<int>(std::lround(Clamp(Num, -2.0e9, 2.0e9))) : Default; }
	bool AsBool(bool Default = false) const { return Type == Kind::Bool || Type == Kind::Number ? Num != 0.0 : Default; }
	std::string AsStr(const std::string& Default = std::string()) const { return Type == Kind::String ? Str : Default; }
	const std::map<std::string, Json>& Items() const { return Obj; }

private:
	Kind Type = Kind::Null;
	double Num = 0.0;
	std::string Str;
	std::vector<Json> Arr;
	std::map<std::string, Json> Obj;
	void Write(std::string& Out) const;
	friend struct JsonParser;
};
}
