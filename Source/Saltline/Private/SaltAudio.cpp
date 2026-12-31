#include "SaltAudio.h"
#include "Components/AudioComponent.h"
#include "DcAudio.h"
#include "Engine/Engine.h"
#include "GameFramework/Actor.h"
#include "MetasoundBuilderSubsystem.h"
#include "MetasoundExecutableOperator.h"
#include "MetasoundFacade.h"
#include "MetasoundNodeRegistrationMacro.h"
#include "MetasoundParamHelper.h"
#include "MetasoundPrimitives.h"
#include "MetasoundSource.h"
#include "MetasoundVertex.h"
#include "Misc/EngineVersionComparison.h"
#include "SaltCore.h"
#include "SaltSettings.h"
#include "Sound/SoundAttenuation.h"

#define LOCTEXT_NAMESPACE "SaltEngineNode"

namespace SaltAudioPins
{
	METASOUND_PARAM(Rpm, "RPM", "Engine speed");
	METASOUND_PARAM(Load, "Load", "Throttle load, 0 to 1");
	METASOUND_PARAM(Slip, "Slip", "Tyre slip, 0 to 1");
	METASOUND_PARAM(Speed, "Speed", "Road speed in m/s");
	METASOUND_PARAM(Wet, "Wet", "Road wetness, 0 to 1");
	METASOUND_PARAM(Cylinders, "Cylinders", "Cylinder count");
	METASOUND_PARAM(Redline, "Redline", "Redline in rpm");
	METASOUND_PARAM(Electric, "Electric", "True for motor whine instead of combustion");
	METASOUND_PARAM(Out, "Out", "Mono output");
}

namespace Metasound
{
/** Wraps dc::EngineSynth, the same code the headless tests check for pitch, level and clicks. */
class FSaltEngineOperator : public TExecutableOperator<FSaltEngineOperator>
{
public:
	static const FNodeClassMetadata& GetNodeInfo()
	{
		static const FNodeClassMetadata Info = []
		{
			FNodeClassMetadata M;
			M.ClassName = { TEXT("Saltline"), TEXT("Engine"), TEXT("Mono") };
			M.MajorVersion = 1; M.MinorVersion = 0;
			M.DisplayName = LOCTEXT("Name", "Saltline Engine");
			M.Description = LOCTEXT("Desc", "Procedural engine, tyre and wind sound");
			M.Author = TEXT("Saltline");
			M.PromptIfMissing = PluginNodeMissingPrompt;
			M.DefaultInterface = GetVertexInterface();
			M.CategoryHierarchy = { LOCTEXT("Cat", "Saltline") };
			return M;
		}();
		return Info;
	}

	static const FVertexInterface& GetVertexInterface()
	{
		using namespace SaltAudioPins;
		static const FVertexInterface Interface(
			FInputVertexInterface(
				TInputDataVertex<float>(METASOUND_GET_PARAM_NAME_AND_METADATA(Rpm), 850.f),
				TInputDataVertex<float>(METASOUND_GET_PARAM_NAME_AND_METADATA(Load), 0.f),
				TInputDataVertex<float>(METASOUND_GET_PARAM_NAME_AND_METADATA(Slip), 0.f),
				TInputDataVertex<float>(METASOUND_GET_PARAM_NAME_AND_METADATA(Speed), 0.f),
				TInputDataVertex<float>(METASOUND_GET_PARAM_NAME_AND_METADATA(Wet), 0.f),
				TInputDataVertex<int32>(METASOUND_GET_PARAM_NAME_AND_METADATA(Cylinders), 6),
				TInputDataVertex<float>(METASOUND_GET_PARAM_NAME_AND_METADATA(Redline), 7000.f),
				TInputDataVertex<bool>(METASOUND_GET_PARAM_NAME_AND_METADATA(Electric), false)),
			FOutputVertexInterface(TOutputDataVertex<FAudioBuffer>(METASOUND_GET_PARAM_NAME_AND_METADATA(Out))));
		return Interface;
	}

	static TUniquePtr<IOperator> CreateOperator(const FBuildOperatorParams& P, FBuildResults&)
	{
		return MakeUnique<FSaltEngineOperator>(P);
	}

	explicit FSaltEngineOperator(const FBuildOperatorParams& P)
		: Rpm(P.InputData.GetOrCreateDefaultDataReadReference<float>(METASOUND_GET_PARAM_NAME(SaltAudioPins::Rpm), P.OperatorSettings))
		, Load(P.InputData.GetOrCreateDefaultDataReadReference<float>(METASOUND_GET_PARAM_NAME(SaltAudioPins::Load), P.OperatorSettings))
		, Slip(P.InputData.GetOrCreateDefaultDataReadReference<float>(METASOUND_GET_PARAM_NAME(SaltAudioPins::Slip), P.OperatorSettings))
		, Speed(P.InputData.GetOrCreateDefaultDataReadReference<float>(METASOUND_GET_PARAM_NAME(SaltAudioPins::Speed), P.OperatorSettings))
		, Wet(P.InputData.GetOrCreateDefaultDataReadReference<float>(METASOUND_GET_PARAM_NAME(SaltAudioPins::Wet), P.OperatorSettings))
		, Cylinders(P.InputData.GetOrCreateDefaultDataReadReference<int32>(METASOUND_GET_PARAM_NAME(SaltAudioPins::Cylinders), P.OperatorSettings))
		, Redline(P.InputData.GetOrCreateDefaultDataReadReference<float>(METASOUND_GET_PARAM_NAME(SaltAudioPins::Redline), P.OperatorSettings))
		, Electric(P.InputData.GetOrCreateDefaultDataReadReference<bool>(METASOUND_GET_PARAM_NAME(SaltAudioPins::Electric), P.OperatorSettings))
		, Out(FAudioBufferWriteRef::CreateNew(P.OperatorSettings))
		, SampleRate(P.OperatorSettings.GetSampleRate())
	{
		Restart();
	}

	virtual void BindInputs(FInputVertexInterfaceData& D) override
	{
		using namespace SaltAudioPins;
		D.BindReadVertex(METASOUND_GET_PARAM_NAME(Rpm), Rpm); D.BindReadVertex(METASOUND_GET_PARAM_NAME(Load), Load); D.BindReadVertex(METASOUND_GET_PARAM_NAME(Slip), Slip);
		D.BindReadVertex(METASOUND_GET_PARAM_NAME(Speed), Speed); D.BindReadVertex(METASOUND_GET_PARAM_NAME(Wet), Wet); D.BindReadVertex(METASOUND_GET_PARAM_NAME(Cylinders), Cylinders);
		D.BindReadVertex(METASOUND_GET_PARAM_NAME(Redline), Redline); D.BindReadVertex(METASOUND_GET_PARAM_NAME(Electric), Electric);
	}
	virtual void BindOutputs(FOutputVertexInterfaceData& D) override { D.BindReadVertex(METASOUND_GET_PARAM_NAME(SaltAudioPins::Out), Out); }

	void Reset(const IOperator::FResetParams&) { Out->Zero(); Restart(); }
	void Execute()
	{
		if (*Cylinders != Built.Cylinders || *Electric != Built.bElectric || !FMath::IsNearlyEqual(*Redline, static_cast<float>(Built.RedlineRpm))) { Restart(); }
		dc::EngineAudioInput In;
		In.Rpm = *Rpm; In.Load = *Load; In.Slip = *Slip; In.SpeedMs = *Speed; In.Wet = *Wet;
		Synth.Render(Out->GetData(), Out->Num(), In);
	}

private:
	void Restart() { Built.Cylinders = *Cylinders; Built.bElectric = *Electric; Built.RedlineRpm = FMath::Max(*Redline, 1000.f); Synth.Init(SampleRate, Built); }
	FFloatReadRef Rpm, Load, Slip, Speed, Wet;
	FInt32ReadRef Cylinders;
	FFloatReadRef Redline;
	FBoolReadRef Electric;
	FAudioBufferWriteRef Out;
	float SampleRate;
	dc::EngineVoice Built;
	dc::EngineSynth Synth;
};

#if UE_VERSION_OLDER_THAN(5, 7, 0)
class FSaltEngineNode : public FNodeFacade
{
public:
	FSaltEngineNode(const FNodeInitData& D) : FNodeFacade(D.InstanceName, D.InstanceID, TFacadeOperatorClass<FSaltEngineOperator>()) {}
};
#else
using FSaltEngineNode = TNodeFacade<FSaltEngineOperator>;
#endif
METASOUND_REGISTER_NODE(FSaltEngineNode);
}
#undef LOCTEXT_NAMESPACE

USoundBase* USaltEngineAudio::BuildSource()
{
	UMetaSoundBuilderSubsystem* Sys = GEngine ? GEngine->GetEngineSubsystem<UMetaSoundBuilderSubsystem>() : nullptr;
	if (!Sys) { return nullptr; }
	EMetaSoundBuilderResult Res = EMetaSoundBuilderResult::Failed;
	FMetaSoundBuilderNodeOutputHandle OnPlay;
	FMetaSoundBuilderNodeInputHandle OnFinished;
	TArray<FMetaSoundBuilderNodeInputHandle> AudioOut;
	UMetaSoundSourceBuilder* B = Sys->CreateSourceBuilder(MakeUniqueObjectName(this, UMetaSoundSourceBuilder::StaticClass(), TEXT("SaltEngine")), OnPlay, OnFinished, AudioOut, Res, EMetaSoundOutputAudioFormat::Mono, false);
	if (Res != EMetaSoundBuilderResult::Succeeded || !B || AudioOut.IsEmpty()) { return nullptr; }
	Builder = B;
	const FMetaSoundNodeHandle Node = B->AddNodeByClassName(FMetasoundFrontendClassName(TEXT("Saltline"), TEXT("Engine"), TEXT("Mono")), Res, 1);
	if (Res != EMetaSoundBuilderResult::Succeeded) { UE_LOG(LogSalt, Warning, TEXT("Saltline Engine MetaSound node is not registered")); return nullptr; }
	const auto Input = [&](const TCHAR* Name, const FMetasoundFrontendLiteral& Default, FName Type)
	{
		const FMetaSoundBuilderNodeOutputHandle G = B->AddGraphInputNode(Name, Type, Default, Res);
		const FMetaSoundBuilderNodeInputHandle Pin = B->FindNodeInputByName(Node, Name, Res);
		B->ConnectNodes(G, Pin, Res);
	};
	FName Type;
	for (const TCHAR* N : { TEXT("RPM"), TEXT("Load"), TEXT("Slip"), TEXT("Speed"), TEXT("Wet"), TEXT("Redline") })
	{
		const FMetasoundFrontendLiteral L = Sys->CreateFloatMetaSoundLiteral(FCString::Strcmp(N, TEXT("Redline")) == 0 ? 7000.f : 0.f, Type);
		Input(N, L, Type);
	}
	{ const FMetasoundFrontendLiteral L = Sys->CreateIntMetaSoundLiteral(6, Type); Input(TEXT("Cylinders"), L, Type); }
	{ const FMetasoundFrontendLiteral L = Sys->CreateBoolMetaSoundLiteral(false, Type); Input(TEXT("Electric"), L, Type); }
	B->ConnectNodes(B->FindNodeOutputByName(Node, TEXT("Out"), Res), AudioOut[0], Res);
	if (Res != EMetaSoundBuilderResult::Succeeded) { return nullptr; }
	return Cast<USoundBase>(B->BuildNewMetaSound(TEXT("SaltEngineSource")).GetObject());
}

void USaltEngineAudio::Configure(const dc::CarSpec& Spec, bool bIsPlayer)
{
	if (!Voice)
	{
		USoundBase* Sound = OverrideSound ? OverrideSound.Get() : BuildSource();
		if (!Sound) { return; }
		Falloff = NewObject<USoundAttenuation>(this);
		Falloff->Attenuation.bAttenuate = true; Falloff->Attenuation.bSpatialize = true;
		Falloff->Attenuation.AttenuationShapeExtents = FVector(400.f); Falloff->Attenuation.FalloffDistance = 9000.f;
		Voice = NewObject<UAudioComponent>(GetOwner());
		Voice->SetupAttachment(this);
		Voice->bAutoActivate = false; Voice->bAutoDestroy = false; Voice->AttenuationSettings = Falloff;
		Voice->RegisterComponent();
		Voice->SetSound(Sound);
	}
	Voice->SetIntParameter(TEXT("Cylinders"), FMath::Max(Spec.Cylinders, 1));
	Voice->SetFloatParameter(TEXT("Redline"), static_cast<float>(Spec.RedlineRpm));
	Voice->SetBoolParameter(TEXT("Electric"), Spec.bElectric);
	Voice->SetVolumeMultiplier(bIsPlayer ? 0.85f : 0.55f);
	if (!Voice->IsPlaying()) { Voice->Play(); }
}

void USaltEngineAudio::Update(float Rpm, float Load, float Slip, float SpeedMs, float Wet)
{
	if (!Voice) { return; }
	Voice->SetFloatParameter(TEXT("RPM"), Rpm); Voice->SetFloatParameter(TEXT("Load"), Load); Voice->SetFloatParameter(TEXT("Slip"), Slip);
	Voice->SetFloatParameter(TEXT("Speed"), SpeedMs); Voice->SetFloatParameter(TEXT("Wet"), Wet);
	if (const USaltUserSettings* S = USaltUserSettings::Get()) { Voice->SetVolumeMultiplier(S->Volume); }
}

void USaltEngineAudio::EndPlay(const EEndPlayReason::Type Reason)
{
	if (Voice) { Voice->Stop(); }
	Super::EndPlay(Reason);
}
