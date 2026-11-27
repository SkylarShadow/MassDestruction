# Execution bridge

Configure one MassGASBridgeDefinition in Massbility GAS settings. Register each execution
tag with a GAS class derived from UMassGASExecution and a configured Mass execution instance.
Both implementations declare the same identity, ordered attribute inputs, parameter tags
and defaults. Bind shared attribute tags to GAS attributes; Mass uses its entity layout.

## Basic damage example

- Execution: Massbility.Execution.Damage
- Parameter: Massbility.Data.Damage
- Mass: UMassDamageExecution
- GAS: UMassGASDamageExecution
- Incoming GE: UMassGASDamageGameplayEffect
- Bind the configured Mass HealthAttributeTag to the project's GAS Health attribute.

The example subtracts already-resolved nonnegative damage. Armor/critical hits are not
part of this example. Both classes call EvaluateMassBasicDamage.

## Contract

- Only authoritative, instantaneous, single-execution effects cross the bridge.
- No translation of modifiers, lifecycle, stacking, cues, conditional effects or unsupported GE components.
- Same-tag SetByCaller parameters only; name-based and undeclared parameters are rejected.
- Missing parameters use declared defaults. Request parameters override output defaults.
- Bridge scale must equal one; supply explicit parameters instead of hidden multipliers.
- Mass execution configuration must match the registration. Skill numbers belong in parameters.
- Source attributes are read-only and captured when the bridge accepts the request, not automatically
  when an ability starts. Target attributes are read when execution occurs. Local Mass-only executions
  read source attributes at execution time unless an explicit source snapshot is supplied.
- Attribute bindings locate data; they do not synchronize all attributes.
- Required missing attributes fail evaluation; optional missing attributes remain absent.
- Register GAS source ASCs as endpoints to retain source attribution.
- Mass results retain transactional effect evaluation and damage/death bookkeeping.
- GAS results are evaluated output modifiers applied by the target ASC.
- Server-local entity handles and source snapshots are not network serialized.
- Ability identity is independent of execution identity; no ability-to-ability mapping is necessary.

## Breaking migration

MassGASEffectMapping and its config key/redirects were removed. Replace old GE execution classes
with bridge-compatible implementations. Rename parameters to the shared contract and replace
scale fields with explicit numeric parameters. Persistent effects remain local.

The project commandlet -run=MassGASBridgeSetup creates /Game/Test/DA_ExecutionBridge if absent,
using the benchmark GAS Health attribute. This is a test preset: production actors must have
that attribute set or change the binding. Existing binary assets are not overwritten.

## Verification

Massbility.GAS.ExecutionBridge covers bidirectional damage, parity, attribution, contract mismatch,
unsupported input rejection and source attribute capture. Massbility.Effect.Execution covers
Mass transaction rollback and periodic behavior.
