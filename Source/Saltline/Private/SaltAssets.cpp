#include "SaltAssets.h"
#include "Engine/StaticMesh.h"

bool USaltCarAsset::Resolve()
{
	dc::Json J;
	std::string Err;
	if (!Salt::LoadDataJson(FString::Printf(TEXT("Cars/%s.json"), *CarId.ToString()), J)) { return false; }
	if (!dc::CarSpec::FromJson(J, Spec, &Err)) { UE_LOG(LogSalt, Error, TEXT("%s"), *Salt::ToStr(Err)); return false; }
	const auto Fill = [this](TSoftObjectPtr<UStaticMesh>& Mesh, const TCHAR* Part)
	{
		if (Mesh.IsNull()) { const FString N = FString::Printf(TEXT("SM_%s_%s"), *CarId.ToString(), Part); Mesh = TSoftObjectPtr<UStaticMesh>(FSoftObjectPath(FString::Printf(TEXT("/Game/Cars/%s.%s"), *N, *N))); }
	};
	Fill(Body, TEXT("Body")); Fill(Glass, TEXT("Glass")); Fill(Interior, TEXT("Interior")); Fill(Wheel, TEXT("Wheel")); Fill(Caliper, TEXT("Caliper")); Fill(Steering, TEXT("Steering"));
	return true;
}
