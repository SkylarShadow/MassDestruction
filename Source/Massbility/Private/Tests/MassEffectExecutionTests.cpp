#include "Tests/MassExecutionTestStrategy.h"
#include "Attributes/MassAttributeSet.h"
#include "Attributes/MassAttributeAccess.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Effect/MassDamageExecution.h"
#include "Effect/MassEffectDefinition.h"
#include "Effect/MassEffectSubsystem.h"
#include "Combat/MassCombatSubsystem.h"
#include "Entity/MassFragments.h"
#include "Engine/World.h"
#include "MassEntityManager.h"
#include "MassExecutionContext.h"
#include "NativeGameplayTags.h"

bool UMassExecutionTestStrategy::Execute(const FMassExecutionParameters& Input, FMassExecutionResult& Output) const
{
    float Health = 0, Shield = 0, Damage = 0;
    if (!Input.ReadAttribute(0, Health) || !Input.ReadParameter(0, Damage)) return false;
    if (bHalfHealth) return Output.Add(0, -Health * .5f);
    const bool bHasShield = Input.ReadAttribute(1, Shield);
    const float Absorbed = bHasShield ? FMath::Min(Shield, Damage) : 0;
    if (bHasShield && !Output.Add(1, -Absorbed)) return false;
    return Output.Add(bInvalidOutput ? 99 : 0, -(Damage - Absorbed));
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ExecutionTestEffect, "Massbility.Tests.Execution.Effect");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ExecutionTestBasic, "Massbility.Tests.Execution.Basic");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ExecutionTestHealth, "Massbility.Tests.Execution.Health");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ExecutionTestShield, "Massbility.Tests.Execution.Shield");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ExecutionTestDamage, "Massbility.Tests.Execution.Damage");

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMassEffectExecutionTest, "Massbility.Effect.Execution",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMassEffectExecutionTest::RunTest(const FString&)
{
    UWorld* World = NewObject<UWorld>();
    auto* Runtime = NewObject<UMassRuntimeSubsystem>(World);
    auto* Effects = NewObject<UMassEffectSubsystem>(World);
    auto* Combat = NewObject<UMassCombatSubsystem>(World);
    Effects->MassSubsystem = Runtime;
    Effects->CombatSubsystem = Combat;
    Runtime->VitalAttributeTags[0] = TAG_ExecutionTestHealth;
    FString Error;
    TestTrue(TEXT("Empty runtime tag catalog"), Runtime->RuntimeTagCatalog.Compile({}, Error));
    FMassCompiledAttributeLayout Layout;
    Layout.LayoutId = 0;
    Layout.AttributeCount = 1;
    Layout.Attributes[0].AttributeTag = TAG_ExecutionTestShield;
    Layout.Attributes[0].MinValue = 0;
    Runtime->CompiledLayouts.Add(Layout);
    FMassCompiledAttributeLayout NoShield;
    NoShield.LayoutId = 1;
    Runtime->CompiledLayouts.Add(NoShield);
    auto* Definition = NewObject<UMassEffectDefinition>();
    Definition->EffectTag = TAG_ExecutionTestEffect;
    auto* Strategy = NewObject<UMassExecutionTestStrategy>(Definition);
    Strategy->AttributeBindings.Add({TAG_ExecutionTestHealth, false});
    Strategy->AttributeBindings.Add({TAG_ExecutionTestShield, true});
    Strategy->Parameters.Add({TAG_ExecutionTestDamage, 100});
    FMassEffectExecutionDefinition Entry;
    Entry.Execution = Strategy;
    Definition->Executions.Add(Entry);
    const auto Id = Effects->RegisterEffect(*Definition);
    TestTrue(TEXT("Execution-only Effect registers"), Id.IsValid());
    if (!Id.IsValid()) return false;
    TestEqual(TEXT("Execution parameter compiled without modifier"), Effects->CompiledTemplates[Id.Value].SetByCallerTagCount, uint8(1));
    TestEqual(TEXT("Parameter default retained"), Effects->CompiledTemplates[Id.Value].ParameterDefaults[0], 100.f);
    const auto* Compiled = Effects->GetOrCreateVariant(Id, 0);
    if (!TestNotNull(TEXT("Shield variant"), Compiled)) return false;
    // Copy: creating another variant may reallocate the registry.
    auto Effect = *Compiled;
    FMassUnitFragment Unit;
    Unit.AttributeLayoutId = 0;
    FMassVitalFragment Vitals;
    Vitals.Health = Vitals.MaxHealth = 100;
    FMassAttributeFragment Attributes;
    Attributes.AttributeCount = 1;
    Attributes.Values[0] = 60;
    TStaticArray<float, Massbility::MaxEffectSetByCallerValues> Values = {};
    Values[0] = 100;
    const auto Apply = [&]() { return Effects->ApplyEvaluation(Effect, EMassModifierTiming::Instant,
        1, 1, 1, Values, Unit, Vitals, Attributes, {}, {}, {}, 1); };
    TestTrue(TEXT("Shield damage applies"), Apply());
    TestEqual(TEXT("Shield consumed"), Attributes.Values[0], 0.f);
    TestEqual(TEXT("Only remainder hits health"), Vitals.Health, 60.f);
    Vitals.Health = 100; Attributes.Values[0] = 60;
    Strategy->bInvalidOutput = true;
    TestFalse(TEXT("Invalid second output rejects evaluation"), Apply());
    TestEqual(TEXT("Shield rollback"), Attributes.Values[0], 60.f);
    TestEqual(TEXT("Health rollback"), Vitals.Health, 100.f);
    Strategy->bInvalidOutput = false;
    Effect = *Effects->GetOrCreateVariant(Id, 1);
    Unit.AttributeLayoutId = 1; Attributes.AttributeCount = 0;
    TestTrue(TEXT("Optional shield absent"), Apply());
    TestEqual(TEXT("All damage hits health"), Vitals.Health, 0.f);
    Unit.AttributeLayoutId = 0;
    TestFalse(TEXT("Variant cannot cross layouts"), Apply());

    FMassExecutionResult Overflow;
    for (int32 Index = 0; Index <= Massbility::MaxExecutionOutputs; ++Index) Overflow.Add(0, -1);
    Vitals.Health = 100;
    TestFalse(TEXT("Output overflow poisons whole result"), Overflow.Commit(Effect.Executions[0], NoShield, Vitals, Attributes));
    TestEqual(TEXT("Overflow leaves health intact"), Vitals.Health, 100.f);

    // Nonlinear periodic calculation: 100 -> 50 -> 25 -> 12.5, never a combined -150 delta.
    Strategy->bHalfHealth = true;
    Effect.Executions[0].Timing = EMassExecutionTiming::Periodic;
    Effect.PeriodTicks = 1;
    Effect.DurationPolicy = EMassEffectDurationPolicy::Infinite;
    Effects->CompiledVariants[Effect.VariantId] = Effect;
    FMassActiveEffectFragment Active;
    Active.ActiveEffectCount = 1;
    auto& Slot = Active.Slots[0];
    Slot.EffectId = Id; Slot.VariantId = Effect.VariantId; Slot.StackCount = 1;
    Slot.PeriodTicks = 1; Slot.NextPeriodicTick = 1; Slot.SetByCallerValueMask = 1;
    Slot.SetByCallerValueSums = Values;
    Unit.AttributeLayoutId = 1;
    FMassStateFragment State;
    FMassCombatFragment CombatState;
    TSharedRef<FMassEntityManager> Manager = MakeShared<FMassEntityManager>();
    FMassEntityManagerStorageInitParams InitParams;
    InitParams.Set<FMassEntityManager_InitParams_Concurrent>({});
    Manager->Initialize(InitParams);
    FMassExecutionContext Context(*Manager, 0, false);
    Effects->TickEntity({}, Context, 3, Unit, Vitals, Attributes, State, CombatState, Active);
    TestEqual(TEXT("Three periodic executions remain nonlinear"), Vitals.Health, 12.5f);
    TestEqual(TEXT("Next tick advanced"), Slot.NextPeriodicTick, uint32(4));

    Definition->DurationPolicy = EMassEffectDurationPolicy::Infinite;
    Definition->StackPolicy = EMassEffectStackPolicy::AddStack;
    TestFalse(TEXT("Unsupported execution stacking rejected"), Definition->Validate(Error));
    Definition->StackPolicy = EMassEffectStackPolicy::Reject;
    TestTrue(TEXT("Explicit reject stacking accepted"), Definition->Validate(Error));

    // Public queue -> compiled default execution -> entity attributes and combat attribution.
    auto* BasicDefinition = NewObject<UMassEffectDefinition>();
    BasicDefinition->EffectTag = TAG_ExecutionTestBasic;
    auto* BasicStrategy = NewObject<UMassDamageExecution>(BasicDefinition);
    BasicStrategy->Parameters[0].DefaultValue = 5;
    Entry.Execution = BasicStrategy;
    BasicDefinition->Executions.Add(Entry);
    const auto BasicId = Effects->RegisterEffect(*BasicDefinition);
    TestTrue(TEXT("Basic damage effect registers"), BasicId.IsValid());
    const UScriptStruct* Fragments[] = {FMassUnitFragment::StaticStruct(), FMassVitalFragment::StaticStruct(),
        FMassAttributeFragment::StaticStruct(), FMassCombatFragment::StaticStruct(),
        FMassStateFragment::StaticStruct(), FMassActiveEffectFragment::StaticStruct()};
    const auto Archetype = Manager->CreateArchetype(MakeArrayView(Fragments));
    const auto Entity = Manager->CreateEntity(Archetype);
    Manager->GetFragmentDataChecked<FMassUnitFragment>(Entity).AttributeLayoutId = 1;
    auto& EntityVitals = Manager->GetFragmentDataChecked<FMassVitalFragment>(Entity);
    EntityVitals.Health = EntityVitals.MaxHealth = 100;
    FMassEffectSpec Spec;
    Spec.Target = Entity; Spec.Source = Entity; Spec.EffectId = BasicId; Spec.MagnitudeScale = 2;
    Spec.SetSetByCallerMagnitude(BasicStrategy->Parameters[0].DataTag, 10);
    TestTrue(TEXT("Public Effect queue accepts damage"), Effects->QueueEffectSpec(Spec));
    TestEqual(TEXT("Queue has no immediate mutation"), EntityVitals.Health, 100.f);
    Effects->FlushPendingRequests(*Manager, Context, 5);
    TestEqual(TEXT("Execution parameter scaled exactly once"), EntityVitals.Health, 80.f);
    TestEqual(TEXT("Queue drained"), Effects->GetPendingRequestCount(), 0);
    TestTrue(TEXT("Damage attributed to effect"), Manager->GetFragmentDataChecked<FMassCombatFragment>(Entity).LastDamageEffect == BasicId);
    Spec.SetByCallerCount = 0;
    TestTrue(TEXT("Defaults accepted"), Effects->QueueEffectSpec(Spec));
    Effects->FlushPendingRequests(*Manager, Context, 6);
    TestEqual(TEXT("Execution-only default applied"), EntityVitals.Health, 70.f);
    FMassAttributeHandle Health{EMassAttributeStorage::Vital, static_cast<uint8>(EMassVitalAttribute::Health)};
    TestTrue(TEXT("Direct attribute writes remain available"), FMassAttributeAccess::Add(*Runtime, *Manager, Entity, Health, 5));
    TestEqual(TEXT("Direct write does not run execution"), EntityVitals.Health, 75.f);
    Manager->DestroyEntity(Entity);
    return true;
}
#endif
