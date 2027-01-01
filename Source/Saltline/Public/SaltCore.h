#pragma once
#include "CoreMinimal.h"
#include "DcVehicle.h"

DECLARE_LOG_CATEGORY_EXTERN(LogSalt, Log, All);

/** Core maths is metres; Unreal is centimetres. Axes match. */
namespace Salt
{
inline FVector ToUE(const dc::Vec3& V) { return FVector(V.X * 100.0, V.Y * 100.0, V.Z * 100.0); }
inline FVector2D ToUE(const dc::Vec2& V) { return FVector2D(V.X * 100.0, V.Y * 100.0); }
inline dc::Vec3 ToCore(const FVector& V) { return dc::Vec3(V.X * 0.01, V.Y * 0.01, V.Z * 0.01); }
inline dc::Vec2 ToCore2(const FVector& V) { return dc::Vec2(V.X * 0.01, V.Y * 0.01); }
inline FString ToStr(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }
inline std::string ToStd(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
inline FText ToText(const std::string& S) { return FText::FromString(ToStr(S)); }

/** Reads Content/Data/<Name>. Works from the pak in packaged builds. */
bool LoadDataJson(const FString& Name, dc::Json& Out);
template <typename T> T* Load(const FString& Path) { return LoadObject<T>(nullptr, *Path, nullptr, LOAD_NoWarn | LOAD_Quiet); }
}
