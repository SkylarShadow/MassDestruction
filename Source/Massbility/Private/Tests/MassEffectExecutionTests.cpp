#include "Tests/MassExecutionTestStrategy.h"
#include "Attributes/MassAttributeSet.h"
#include "Attributes/MassAttributeAccess.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Effect/MassDamageExecution.h"
#include "Effect/MassEffectDefinition.h"
#include "Effect/MassEffectSubsystem.h"
#include "Combat/MassCombatSubsystem.h"
#include "Agent/MassUnitAgentFragments.h"
#include "Entity/MassFragments.h"
#include "Engine/World.h"
#include "MassEntityManager.h"
#include "MassExecutionContext.h"
#include "NativeGameplayTags.h"
#include "Core/MassRuntimeSettings.h"
#include "Misc/ScopeExit.h"

UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ExecutionTestEffect, "Massbility.Tests.Execution.Effect");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ExecutionTestBasic, "Massbility.Tests.Execution.Basic");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ExecutionTestHealth, "Massbility.Tests.Execution.Health");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ExecutionTestShield, "Massbility.Tests.Execution.Shield");
UE_DEFINE_GAMEPLAY_TAG_STATIC(TAG_ExecutionTestDamage, "Massbility.Tests.Execution.Damage");

bool UMassExecutionTestStrategy::Execute(const FMassExecutionParameters& Input, FMassExecutionResult& Output) const
{
    float Health = 0, Shield = 0, Damage = 0;
    if (!Input.ReadTargetAttribute(TAG_ExecutionTestHealth, Health)) return false;
    if (bHalfHealth) return Output.AddTargetAttribute(TAG_ExecutionTestHealth, -Health * .5f);
    if (!Input.ReadParameter(TAG_ExecutionTestDamage, Damage)) return false;
    const bool bHasShield = Input.ReadTargetAttribute(TAG_ExecutionTestShield, Shield);
    const float Absorbed = bHasShield ? FMath::Min(Shield, Damage) : 0;
    if (bHasShield && !Output.AddTargetAttribute(TAG_ExecutionTestShield, -Absorbed)) return false;
    return Output.AddTargetAttribute(bInvalidOutput ? TAG_ExecutionTestDamage : TAG_ExecutionTestHealth, -(Damage - Absorbed));
}

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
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
    auto* Settings = GetMutableDefault<UMassRuntimeSettings>();
    const auto OldHealth = Settings->HealthAttributeTag;
    Settings->HealthAttributeTag = TAG_ExecutionTestHealth;
    ON_SCOPE_EXIT { Settings->HealthAttributeTag = OldHealth; };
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
    auto* Strategy = GetMutableDefault<UMassExecutionTestStrategy>();
    ON_SCOPE_EXIT { Strategy->bHalfHealth = false; Strategy->bInvalidOutput = false; };
    FMassEffectExecutionDefinition Entry;
    Entry.Execution = UMassExecutionTestStrategy::StaticClass();
    Definition->Executions.Add(Entry);
    const auto Id = Effects->RegisterEffect(*Definition);
    TestTrue(TEXT("Execution-only Effect registers"), Id.IsValid());
    if (!Id.IsValid()) return false;
    TestEqual(TEXT("No implicit execution parameter defaults"), Effects->CompiledTemplates[Id.Value].SetByCallerTagCount, uint8(0));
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
    FMassEffectExecutionContext ExplicitParams;
    ExplicitParams.ParameterCount = 1;
    ExplicitParams.ParameterTags[0] = TAG_ExecutionTestDamage;
    ExplicitParams.ParameterValues[0] = 100;
    const auto Apply = [&]() { return Effects->ApplyEvaluation(Effect, EMassModifierTiming::Instant,
        1, 1, 1, Values, Unit, Vitals, Attributes, {}, {}, ExplicitParams, 1); };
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
    for (int32 Index = 0; Index <= Massbility::MaxExecutionOutputs; ++Index) Overflow.AddTargetAttribute(TAG_ExecutionTestHealth, -1);
    Vitals.Health = 100;
    TestFalse(TEXT("Output overflow poisons whole result"), Overflow.Commit(*Runtime, NoShield, Vitals, Attributes));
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
    Entry.Execution = UMassDamageExecution::StaticClass();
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
    Spec.SetSetByCallerMagnitude(UMassDamageExecution::DamageParameterTag(), 10);
    TestTrue(TEXT("Public Effect queue accepts damage"), Effects->QueueEffectSpec(Spec));
    TestEqual(TEXT("Queue has no immediate mutation"), EntityVitals.Health, 100.f);
    Effects->FlushPendingRequests(*Manager, Context, 5);
    TestEqual(TEXT("Execution parameter scaled exactly once"), EntityVitals.Health, 80.f);
    TestEqual(TEXT("Queue drained"), Effects->GetPendingRequestCount(), 0);
    TestTrue(TEXT("Damage attributed to effect"), Manager->GetFragmentDataChecked<FMassCombatFragment>(Entity).LastDamageEffect == BasicId);
    Spec.SetByCallerCount = 0;
    TestFalse(TEXT("Missing required damage rejected"), Effects->QueueEffectSpec(Spec));
    Effects->FlushPendingRequests(*Manager, Context, 6);
    TestEqual(TEXT("Missing damage leaves health unchanged"), EntityVitals.Health, 80.f);
    Spec.SetSetByCallerMagnitude(UMassDamageExecution::DamageParameterTag(), 0);
    TestTrue(TEXT("Explicit zero accepted"), Effects->QueueEffectSpec(Spec));
    Effects->FlushPendingRequests(*Manager, Context, 7);
    TestEqual(TEXT("Zero damage leaves health unchanged"), EntityVitals.Health, 80.f);
    FMassAttributeHandle Health{EMassAttributeStorage::Vital, static_cast<uint8>(EMassVitalAttribute::Health)};
    TestTrue(TEXT("Direct attribute writes remain available"), FMassAttributeAccess::Add(*Runtime, *Manager, Entity, Health, 5));
    TestEqual(TEXT("Direct write does not run execution"), EntityVitals.Health, 85.f);
    Manager->AddTagToEntity(Entity, FMassAgentHealthDisabledTag::StaticStruct());
    // Adding a tag moves the entity: reacquire all fragment references.
    auto& DisabledVitals = Manager->GetFragmentDataChecked<FMassVitalFragment>(Entity);
    Spec.SetSetByCallerMagnitude(UMassDamageExecution::DamageParameterTag(), 10);
    TestTrue(TEXT("Disabled-health agent still accepts effects"), Effects->QueueEffectSpec(Spec));
    Effects->FlushPendingRequests(*Manager, Context, 8);
    TestEqual(TEXT("Disabled health ignores instant execution damage"), DisabledVitals.Health, 85.f);

    FMassCompiledEffect Periodic;
    Periodic.LayoutId = 1;
    Periodic.DurationPolicy = EMassEffectDurationPolicy::Infinite;
    Periodic.ModifierCount = 1;
    Periodic.Modifiers[0].Attribute = Health;
    Periodic.Modifiers[0].Timing = EMassModifierTiming::Periodic;
    Periodic.Modifiers[0].Operation = EMassModifierOp::Add;
    Periodic.Modifiers[0].Magnitude = -10;
    const int32 PeriodicVariant = Effects->CompiledVariants.Add(Periodic);
    auto& DisabledActive = Manager->GetFragmentDataChecked<FMassActiveEffectFragment>(Entity);
    DisabledActive.ActiveEffectCount = 1;
    auto& DisabledSlot = DisabledActive.Slots[0];
    DisabledSlot.EffectId = BasicId;
    DisabledSlot.VariantId = PeriodicVariant;
    DisabledSlot.StackCount = 1;
    DisabledSlot.StackMagnitudeSum = 1;
    DisabledSlot.PeriodTicks = 1;
    DisabledSlot.NextPeriodicTick = 9;
    Effects->TickEntity(Entity, Context, 11,
        Manager->GetFragmentDataChecked<FMassUnitFragment>(Entity), DisabledVitals,
        Manager->GetFragmentDataChecked<FMassAttributeFragment>(Entity),
        Manager->GetFragmentDataChecked<FMassStateFragment>(Entity),
        Manager->GetFragmentDataChecked<FMassCombatFragment>(Entity), DisabledActive);
    TestEqual(TEXT("Disabled health ignores modifier-only periodic catch-up"), DisabledVitals.Health, 85.f);
    TestEqual(TEXT("Disabled periodic schedule still advances"), DisabledSlot.NextPeriodicTick, uint32(12));
    Manager->DestroyEntity(Entity);
    return true;
}
#endif
