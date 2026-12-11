#include "MassHybridPresentationSubsystem.h"
#include "MassEntitySubsystem.h"
#include "MassEntityManager.h"
#include "Core/MassRuntimeSubsystem.h"
#include "Entity/MassFragments.h"
#include "Entity/MassUnitDefinition.h"
#include "Engine/World.h"

bool FMassAnimationOverride::Request(int32 Id, const FMassVisualClip& Clip, const FMassVisualClip* ActiveClip,
    FMassAnimationRequestHandle NewHandle, double Now)
{
    if (!NewHandle.IsValid() || Id == INDEX_NONE || !FMath::IsFinite(Now)) return false;
    if (Handle.IsValid() && ActiveClip &&
        (Clip.Priority < ActiveClip->Priority || (Id == AnimationId && !Clip.bRestartOnRepeat))) return false;
    AnimationId = Id; Handle = NewHandle; StartedAt = Now;
    return true;
}
bool FMassAnimationOverride::Cancel(FMassAnimationRequestHandle RequestHandle)
{
    if (!RequestHandle.IsValid() || RequestHandle.Value != Handle.Value) return false;
    *this = {}; return true;
}
void FMassAnimationOverride::Expire(const FMassVisualClip* Clip, double Now)
{
    if (Handle.IsValid() && (!Clip || (!Clip->bLoop && (Now - StartedAt) * Clip->PlayRate >= Clip->Duration)))
        *this = {};
}
FMassCompiledVisualAnimations* UMassHybridPresentationSubsystem::Compile(const UMassHybridVisualTrait& Trait)
{
    if (InvalidTraits.Contains(&Trait)) return nullptr;
    auto* Key = const_cast<UMassHybridVisualTrait*>(&Trait);
    if (auto* Found = Compiled.Find(Key)) return Found;
    FString Error;
    if (!Trait.Validate(Error))
    { UE_LOG(LogTemp, Error, TEXT("Hybrid visual %s: %s"), *Trait.GetPathName(), *Error); InvalidTraits.Add(&Trait); return nullptr; }
    auto& Result = Compiled.Add(Key); Result.Trait = Key;
    TArray<FGameplayTag> Tags; Trait.Animations.GetKeys(Tags);
    Tags.Sort([](FGameplayTag A, FGameplayTag B) { return A.GetTagName().LexicalLess(B.GetTagName()); });
    for (FGameplayTag Tag : Tags) Result.Ids.Add(Tag, Result.Clips.Add(Trait.Animations.FindChecked(Tag)));
    return &Result;
}
FMassHybridVisualEntry* UMassHybridPresentationSubsystem::ResolveEntry(FMassEntityHandle Entity)
{
    auto* Entities = GetWorld()->GetSubsystem<UMassEntitySubsystem>();
    auto* Runtime = GetWorld()->GetSubsystem<UMassRuntimeSubsystem>();
    if (!Entities || !Runtime) return nullptr;
    auto& Manager = Entities->GetMutableEntityManager();
    if (!Manager.IsEntityValid(Entity)) return nullptr;
    const auto* Unit = Manager.GetFragmentDataPtr<FMassUnitFragment>(Entity);
    const auto* State = Manager.GetFragmentDataPtr<FMassStateFragment>(Entity);
    if (!Unit || !State || EnumHasAnyFlags(State->StateFlags, EMassStateFlags::Dying | EMassStateFlags::Dead)) return nullptr;
    const auto* Definition = Runtime->FindUnitDefinition(Unit->UnitDefinitionId);
    const auto* Trait = Definition ? Cast<UMassHybridVisualTrait>(Definition->GetVisualTrait()) : nullptr;
    if (!Trait || !Compile(*Trait)) return nullptr;
    auto& Entry = Entries.FindOrAdd(Entity);
    if (Entry.Trait != Trait)
    { Release(Entry); Entry = {}; Entry.Trait = const_cast<UMassHybridVisualTrait*>(Trait); }
    return Entry.bTerminal ? nullptr : &Entry;
}
FMassAnimationRequestHandle UMassHybridPresentationSubsystem::RequestInternal(FMassHybridVisualEntry& Entry,
    const FMassCompiledVisualAnimations& Config, int32 AnimationId, double Now)
{
    if (Entry.bTerminal || !Config.Clips.IsValidIndex(AnimationId) || NextRequest == MAX_int64) return {};
    const FMassVisualClip* Active = Config.Clips.IsValidIndex(Entry.Override.AnimationId)
        ? &Config.Clips[Entry.Override.AnimationId] : nullptr;
    Entry.Override.Expire(Active, Now);
    FMassAnimationRequestHandle Handle; Handle.Value = ++NextRequest;
    return Entry.Override.Request(AnimationId, Config.Clips[AnimationId], Active, Handle, Now) ? Handle : FMassAnimationRequestHandle{};
}
FMassAnimationRequestHandle UMassHybridPresentationSubsystem::RequestAnimation(FMassEntityHandle Entity, FGameplayTag AnimationTag)
{
    if (!IsInGameThread() || !AnimationTag.IsValid() || AnimationTag == MassVisualTags::Death) return {};
    auto* Entry = ResolveEntry(Entity); if (!Entry) return {};
    const auto& Config = Compiled.FindChecked(Entry->Trait);
    return RequestInternal(*Entry, Config, Config.Find(AnimationTag), GetWorld()->GetTimeSeconds());
}
bool UMassHybridPresentationSubsystem::CancelAnimation(FMassEntityHandle Entity, FMassAnimationRequestHandle Handle)
{
    if (!IsInGameThread()) return false;
    auto* Entry = Entries.Find(Entity);
    return Entry && !Entry->bTerminal && Entry->Override.Cancel(Handle);
}
