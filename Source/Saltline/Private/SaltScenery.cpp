#include "SaltScenery.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SplineComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpression.h"
#include "PCGComponent.h"
#include "PCGGraph.h"

ASaltProps::ASaltProps()
{
	Instances = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Instances"));
	SetRootComponent(Instances);
	Instances->SetMobility(EComponentMobility::Static);
}

void ASaltProps::Fill(UStaticMesh* Mesh, const TArray<FTransform>& Transforms, bool bCollide, bool bVisible)
{
	Instances->SetStaticMesh(Mesh);
	Instances->ClearInstances();
	Instances->AddInstances(Transforms, false, true);
	Instances->SetCollisionProfileName(bCollide ? TEXT("BlockAll") : TEXT("NoCollision"));
	Instances->SetVisibility(bVisible);
	Instances->SetCastShadow(bVisible);
}

ASaltRoadSpline::ASaltRoadSpline()
{
	Spline = CreateDefaultSubobject<USplineComponent>(TEXT("Spline"));
	SetRootComponent(Spline);
	Spline->SetMobility(EComponentMobility::Static);
	Pcg = CreateDefaultSubobject<UPCGComponent>(TEXT("Pcg"));
}

void ASaltRoadSpline::SetPoints(const TArray<FVector>& Points, float InHalfWidth, UPCGGraphInterface* Dressing)
{
	HalfWidth = InHalfWidth;
	Spline->SetSplinePoints(Points, ESplineCoordinateSpace::World, true);
	if (Dressing) { Pcg->SetGraph(Dressing); }
}

bool USaltEditorTools::LinkClearCoat(UMaterial* Material, UMaterialExpression* Node, const FString& CoatOutput, const FString& RoughnessOutput)
{
#if WITH_EDITORONLY_DATA
	if (!Material || !Node) { return false; }
	int32 Coat = INDEX_NONE, Rough = INDEX_NONE;
	for (int32 I = 0; I < Node->Outputs.Num(); ++I)
	{
		const FString Name = Node->Outputs[I].OutputName.ToString();
		if (Name == CoatOutput) { Coat = I; }
		if (Name == RoughnessOutput) { Rough = I; }
	}
	UMaterialEditorOnlyData* Data = Material->GetEditorOnlyData();
	if (Coat == INDEX_NONE || Rough == INDEX_NONE || !Data) { return false; }
	Data->ClearCoat.Connect(Coat, Node);
	Data->ClearCoatRoughness.Connect(Rough, Node);
	return true;
#else
	return false;
#endif
}
