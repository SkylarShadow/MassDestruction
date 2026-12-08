# MassUnitAgentComponent

Attach `UMassUnitAgentComponent` to an existing Actor and assign a
`UMassUnitDefinition`. On BeginPlay it creates one Definition-backed Mass entity;
on EndPlay it destroys that entity. It never creates a collision component or
an ISM visual for the Actor. Do not register the same Actor separately through
the GAS external-target proxy, or it will appear twice in the spatial index.

## Ownership

- `OwnerDriven` (default): the Actor supplies the transform. The entity is
  excluded from Mass locomotion but remains in targeting and soft separation.
  `bApplyMassSeparationToOwner` applies the computed separation through
  CharacterMovement's swept movement for Characters, or a swept Actor offset
  otherwise. Turning it off keeps the Actor in the grid without moving it.
- `MassDriven`: Mass locomotion supplies the transform and the component copies
  it onto the Actor. This requires a MovementTrait in the Definition.
- `Disabled`: the Actor supplies the transform and is never moved by Mass;
  selecting Separation in AvoidanceTrait still lets other units react to it.

`OwnerAuthority` health uses `SetOwnerVitals` for changes from the owner's
health system. Mass effect damage raises `OnMassVitalsChanged`, which the owner
must handle and persist in its health system. `MassAuthority` raises the same
event when Mass health changes. `Disabled` prevents Mass effects from changing
Health or MaxHealth, while leaving other effect attributes available. The
Definition supplies initial health in all modes.

`MassAbilities` grants the Definition's Mass ability loadout. `OwnerAbilities`
and `Disabled` leave that loadout off; an owner using GAS continues to execute
its own abilities. The component does not automatically bind GAS attributes or
activate GAS abilities.

Agent creation skips the Definition's AI behavior validation and initialization;
the Actor supplies its own decisions even when reusing an AI unit Definition.
Owner-driven and disabled movement reject Mass forced-movement requests with
`OwnerDrivenTargetUnsupported`; apply knockback through the owner's movement
system, or use `MassDriven` to let Mass execute it.

Owner health synchronization emits batch health events and enters the normal
death lifecycle at zero health, without generating a Mass hit. Confirmed death
is not reversed by a later owner health update. Mass health events reach the
component before automatic entity removal, including zero-duration lifecycles.
The Actor itself remains owned by gameplay code; handle death/despawn there.

The owner retains its physical collision settings. Mass movement queries for
the agent ignore its own Actor. To avoid *other* Mass units hitting an Actor's
capsule through the world sweep, use a dedicated Mass world query channel in
MovementTraits and set the Actor capsule to Ignore on that channel. Keeping
`ECC_WorldStatic` while ignoring it on the capsule can also affect unrelated
world queries, so configure this in the project collision profiles.

The owner transform is sampled by the component tick after physics. The Mass
simulation may use the previous sampled transform during the current frame.
Owner-driven separation is an approximate correction, not a hard no-overlap
guarantee. Networked Characters should apply the correction in their predicted
movement path before relying on it for authoritative multiplayer movement.
