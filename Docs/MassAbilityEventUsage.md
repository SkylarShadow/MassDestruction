# Mass ability events (first implementation)

`UMassAbilityDefinition::Outputs` is still the instant path. Existing assets with no
`Events` validate, activate, submit their outputs and enter cooldown as before.

For an event-driven ability, leave the top-level `Outputs` empty and add up to four
`Events`. Each event has a unique `EventTag`, one `UMassAbilityAction_ApplyOutputs`
object, and one trigger:

- `OnBegin`: execute during successful activation.
- `AfterSimulationTime`: execute once after `DelaySeconds`, quantized to simulation ticks.
- `WaitForEvent`: execute once when `QueueAbilityEvent(Source, InstanceId, EventTag)`
  is consumed by the ability processor.

The action can target `Self`, the target captured at activation (`LockedTarget`), or
the nearest hostile found when the event fires (`NearestAtEvent`). Its Damage and
Effect outputs use the existing output dispatcher. `NearestAtEvent` uses the latest
Mass spatial snapshot and is single-target; cone and multi-target queries are not
implemented yet.

`CurrentTarget` and `ExplicitTarget` abilities require a valid target at activation.
For a swing that requires a nearby enemy to start but selects the actual victim at
the hit event, set the activation `TargetPolicy` to `CurrentTarget` and the action
target policy to `NearestAtEvent`. The activation target only gates the start;
the hit event queries again.

Successful activation begins cooldown immediately. One active ability is allowed per
entity. A second successful activation in the same simulation tick is blocked.
`EndEventTag` ends an active ability on a matching external event; without it the
ability ends when all events have fired. `MaxDurationSeconds` always provides a
timeout. Death, `AbilityBlocked`, or matching blocked ability tags end the ability.
Missing or invalid targets at event time consume the event without an output.

Animation bridge example:

```cpp
// After QueueAbility has been consumed by the ability processor:
const uint32 InstanceId = AbilitySubsystem->GetActiveInstanceId(Entity);

// In the animation notify, on the game thread:
AbilitySubsystem->QueueAbilityEvent(Entity, InstanceId, HitEventTag);
```

The instance ID rejects stale notifies. `QueueAbilityEvent` accepts a request; the
ability processor performs the action later. StateTree may call the existing
`QueueAbility` API to request activation; no StateTree task is included here.
Projectile actions are deferred to a later implementation.
