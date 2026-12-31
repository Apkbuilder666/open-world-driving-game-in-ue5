#include "DcJson.h"
#include <cstdio>
#include <cstdlib>

namespace dc
{
namespace { const Json GNull; }

const Json& Json::operator[](size_t I) const { return Type == Kind::Array && I < Arr.size() ? Arr[I] : GNull; }
const Json& Json::operator[](const char* Key) const
{
	if (Type != Kind::Object) { return GNull; }
	const auto It = Obj.find(Key);
	return It == Obj.end() ? GNull : It->second;
}

struct JsonParser
{
	const std::string& T;
	size_t P = 0;
	const char* Err = nullptr;
	explicit JsonParser(const std::string& Text) : T(Text) {}

	void Skip() { while (P < T.size() && (T[P] == ' ' || T[P] == '\n' || T[P] == '\t' || T[P] == '\r')) { ++P; } }
	bool Fail(const char* E) { if (!Err) { Err = E; } return false; }
	bool Lit(const char* W)
	{
		const std::string S(W);
		if (T.compare(P, S.size(), S) != 0) { return Fail("bad literal"); }
		P += S.size();
		return true;
	}
	bool Hex4(unsigned& Out)
	{
		if (P + 4 > T.size()) { return Fail("short \\u escape"); }
		Out = 0;
		for (int I = 0; I < 4; ++I)
		{
			const char C = T[P++];
			Out <<= 4;
			if (C >= '0' && C <= '9') { Out |= static_cast<unsigned>(C - '0'); }
			else if (C >= 'a' && C <= 'f') { Out |= static_cast<unsigned>(C - 'a' + 10); }
			else if (C >= 'A' && C <= 'F') { Out |= static_cast<unsigned>(C - 'A' + 10); }
			else { return Fail("bad \\u escape"); }
		}
		return true;
	}
	bool String(std::string& Out)
	{
		++P;
		while (P < T.size())
		{
			const char C = T[P++];
			if (C == '"') { return true; }
			if (C != '\\') { Out += C; continue; }
			if (P >= T.size()) { break; }
			const char E = T[P++];
			switch (E)
			{
			case 'n': Out += '\n'; break;
			case 't': Out += '\t'; break;
			case 'r': Out += '\r'; break;
			case 'b': Out += '\b'; break;
			case 'f': Out += '\f'; break;
			case 'u':
			{
				unsigned U = 0;
				if (!Hex4(U)) { return false; }
				if (U < 0x80) { Out += static_cast<char>(U); }
				else if (U < 0x800) { Out += static_cast<char>(0xC0 | (U >> 6)); Out += static_cast<char>(0x80 | (U & 63)); }
				else { Out += static_cast<char>(0xE0 | (U >> 12)); Out += static_cast<char>(0x80 | ((U >> 6) & 63)); Out += static_cast<char>(0x80 | (U & 63)); }
				break;
			}
			case '"': case '\\': case '/': Out += E; break;
			default: return Fail("bad escape");
			}
		}
		return Fail("unterminated string");
	}
	bool Value(Json& J, int Depth)
	{
		if (Depth > 64) { return Fail("nested too deeply"); }
		Skip();
		if (P >= T.size()) { return Fail("unexpected end"); }
		const char C = T[P];
		if (C == '{')
		{
			J = Json::MakeObject(); ++P; Skip();
			if (P < T.size() && T[P] == '}') { ++P; return true; }
			for (;;)
			{
				Skip();
				if (P >= T.size() || T[P] != '"') { return Fail("expected key"); }
				std::string Key;
				if (!String(Key)) { return false; }
				Skip();
				if (P >= T.size() || T[P] != ':') { return Fail("expected ':'"); }
				++P;
				Json V;
				if (!Value(V, Depth + 1)) { return false; }
				J.Obj[Key] = std::move(V);
				Skip();
				if (P < T.size() && T[P] == ',') { ++P; continue; }
				if (P < T.size() && T[P] == '}') { ++P; return true; }
				return Fail("expected ',' or '}'");
			}
		}
		if (C == '[')
		{
			J = Json::MakeArray(); ++P; Skip();
			if (P < T.size() && T[P] == ']') { ++P; return true; }
			for (;;)
			{
				Json V;
				if (!Value(V, Depth + 1)) { return false; }
				J.Arr.push_back(std::move(V));
				Skip();
				if (P < T.size() && T[P] == ',') { ++P; continue; }
				if (P < T.size() && T[P] == ']') { ++P; return true; }
				return Fail("expected ',' or ']'");
			}
		}
		if (C == '"') { J = Json(std::string()); return String(J.Str); }
		if (C == 't') { J = Json(true); return Lit("true"); }
		if (C == 'f') { J = Json(false); return Lit("false"); }
		if (C == 'n') { J = Json(); return Lit("null"); }
		if (C != '-' && (C < '0' || C > '9')) { return Fail("unexpected character"); }
		char* End = nullptr;
		const double N = std::strtod(T.c_str() + P, &End);
		const size_t Used = static_cast<size_t>(End - (T.c_str() + P));
		if (Used == 0 || !std::isfinite(N)) { return Fail("bad number"); }
		P += Used;
		J = Json(N);
		return true;
	}
};

bool Json::Parse(const std::string& Text, Json& Out, std::string* Error)
{
	JsonParser Ps(Text);
	Json Tmp;
	bool bOk = Ps.Value(Tmp, 0);
	if (bOk) { Ps.Skip(); if (Ps.P != Text.size()) { bOk = Ps.Fail("trailing data"); } }
	if (!bOk)
	{
		if (Error) { *Error = std::string(Ps.Err ? Ps.Err : "error") + " at byte " + std::to_string(Ps.P); }
		return false;
	}
	Out = std::move(Tmp);
	return true;
}

static void WriteString(std::string& Out, const std::string& S)
{
	Out += '"';
	for (const char C : S)
	{
		if (C == '"' || C == '\\') { Out += '\\'; Out += C; }
		else if (C == '\n') { Out += "\\n"; }
		else if (static_cast<unsigned char>(C) < 0x20) { char B[8]; std::snprintf(B, sizeof(B), "\\u%04x", C); Out += B; }
		else { Out += C; }
	}
	Out += '"';
}

void Json::Write(std::string& Out) const
{
	switch (Type)
	{
	case Kind::Null: Out += "null"; break;
	case Kind::Bool: Out += Num != 0.0 ? "true" : "false"; break;
	case Kind::Number:
	{
		char B[40];
		if (Num == std::floor(Num) && std::fabs(Num) < 1e15) { std::snprintf(B, sizeof(B), "%.0f", Num); }
		else { std::snprintf(B, sizeof(B), "%.10g", Num); }
		Out += B; break;
	}
	case Kind::String: WriteString(Out, Str); break;
	case Kind::Array:
	{
		Out += '['; bool bFirst = true;
		for (const Json& V : Arr) { if (!bFirst) { Out += ','; } bFirst = false; V.Write(Out); }
		Out += ']'; break;
	}
	case Kind::Object:
	{
		Out += '{'; bool bFirst = true;
		for (const auto& KV : Obj) { if (!bFirst) { Out += ','; } bFirst = false; WriteString(Out, KV.first); Out += ':'; KV.second.Write(Out); }
		Out += '}'; break;
	}
	}
}
std::string Json::Dump() const { std::string S; Write(S); return S; }
}
