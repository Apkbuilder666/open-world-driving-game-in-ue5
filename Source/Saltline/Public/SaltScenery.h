#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "SaltScenery.generated.h"

class UInstancedStaticMeshComponent;
class UMaterial;
class UMaterialExpression;
class UPCGComponent;
class UPCGGraphInterface;
class USplineComponent;
class UStaticMesh;

/** One mesh, many instances, for one 250 m tile. Filled by Tools/unreal/build_content.py. */
UCLASS()
class SALTLINE_API ASaltProps : public AActor
{
	GENERATED_BODY()
public:
	ASaltProps();
	UFUNCTION(BlueprintCallable, Category = "Saltline") void Fill(UStaticMesh* Mesh, const TArray<FTransform>& Transforms, bool bCollide, bool bVisible);
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Saltline") TObjectPtr<UInstancedStaticMeshComponent> Instances;
};

/** Centre line of one road. Gives designers a spline to work with, and PCG something to dress. */
UCLASS()
class SALTLINE_API ASaltRoadSpline : public AActor
{
	GENERATED_BODY()
public:
	ASaltRoadSpline();
	UFUNCTION(BlueprintCallable, Category = "Saltline") void SetPoints(const TArray<FVector>& Points, float InHalfWidth, UPCGGraphInterface* Dressing);
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Saltline") TObjectPtr<USplineComponent> Spline;
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "Saltline") TObjectPtr<UPCGComponent> Pcg;
	UPROPERTY(EditAnywhere, BlueprintReadOnly, Category = "Saltline") float HalfWidth = 380.f;
};

/** Editor-time helpers for things Unreal does not expose to Python. */
UCLASS()
class SALTLINE_API USaltEditorTools : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()
public:
	/** Wires two named outputs of Node into the material's Clear Coat and Clear Coat Roughness pins. Does nothing in a packaged game. */
	UFUNCTION(BlueprintCallable, Category = "Saltline") static bool LinkClearCoat(UMaterial* Material, UMaterialExpression* Node, const FString& CoatOutput, const FString& RoughnessOutput);
};
