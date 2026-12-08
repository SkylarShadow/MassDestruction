# MassUnitMovement

## Configuration

`UMassUnitDefinition::MovementTrait` is an optional instanced UObject. A missing
trait means no ordinary locomotion. `UMassUnitGroundMovementTrait` and
`UMassUnitFloatingMovementTrait` add distinct Mass tags at spawn. Their
processors calculate ordinary displacement without an enum or per-entity
UObject. A new movement style can derive from `UMassUnitMovementTrait`, add a
tag, and supply a processor that fills `FMassUnitMovementFragment::DesiredDelta`.

`FMassDesiredMovementFragment::DesiredVelocity` is the input from AI or other
systems. The movement code does not choose a destination by itself. The unit's
MoveSpeed is the speed cap. The Mass movement and velocity fragments are kept
for compatibility with steering and avoidance input, while
`FMassCustomMovementTag` excludes the engine's default position writer.

MovementShape and HitShape are independently selected instanced shape traits
on the unit definition. A missing trait compiles to Point. Point movement uses
a line trace against world geometry; Point hit queries use a 1 cm tolerance by
default. Capsule movement uses a world sweep; Capsule hit queries use the
query-only spatial index. Neither creates a Chaos body for a Mass unit.

## Tick order

Ground or Floating processor calculates ordinary desired displacement. The
`UMassUnitMovementProcessor` then consumes forced requests. An active forced
move suppresses ordinary displacement. One collision resolution and one
transform/actual-velocity write follow. The spatial target index rebuilds
after movement. The actual velocity on the final forced tick becomes the
initial velocity for ordinary movement on the next tick.

The built-in resolver sweeps the upright movement capsule against the trait's
world collision channel. Ignore passes through; Stop ends on a hit; Slide
projects the remaining displacement along the hit surface and sweeps again.
Ground movement also traces downward and falls when no ground is found.
Mass entities are not physical blockers for these world queries. Optional soft
separation is handled before the world query as described below.

## Soft separation

Select `Mass Unit Separation Trait` in each UnitDef's `AvoidanceTrait`. Legacy
`SeparationTrait` assets migrate on load. ORCA is an alternative described in
[MassUnitAvoidance.md](MassUnitAvoidance.md). All separation-enabled
units share a snapshot grid regardless of definition or team. No trait means
no participation. Radius defaults to MovementShape radius; Point shapes need
an explicit radius. HalfHeight filters vertically separated units. Zero
PushWeight prevents separation from moving a unit, but it still repels others.
Dead/dying units are excluded. This is approximate XY overlap relief, not path
planning or rigid-body simulation.

Settings and cached velocity live in `FMassUnitMovementFragment`. Native skill
code can set `Movement.Separation.bSuppressed` for a dash and restore it when
the skill finishes; suppression removes both pushing and being pushed.
Forced movement otherwise participates. Its existing collision policy still
applies, including Ignore. No world Sweep frequency has been changed.

The movement processor builds an immutable position snapshot, computes each
unit's correction with ParallelFor, then adds it after ordinary/forced movement
selection and before world collision resolution. No worker accesses UWorld or
writes another unit. Existing MovementShape local offsets are respected.

Console settings: `mass.Separation.Candidates` (64),
`mass.Separation.Neighbors` (12), `mass.Separation.Interval` (1, clamped 1–16).
Intervals stagger by entity index, with exponentially decaying cached velocity
between updates. Candidate scans and accepted neighbors are both bounded;
bucket sampling rotates each tick. Cell width is the largest unit diameter,
so only nine cells are visited. Extremely mixed sizes/dense crowds reduce
sampling quality rather than increasing per-unit query work without bound.
Grid building remains linear in participating units every simulation tick.

Unreal Insights scopes: MassUnitMovement, MassSeparationSnapshot,
MassSeparationSolve. Profile 1k/10k/100k scenes separately; these budgets do not
guarantee 100k-unit frame rates, especially with existing per-unit world queries.

## Current limits

Ground movement is deliberately simpler than CharacterMovement: no steps,
walkable slope classification, moving-base following, or network prediction.
The collision implementation uses at most two sweeps per moving entity plus
one ground trace for Ground units. Tune trait choice and simulation rate after
profiling a representative crowd. `Additive` in forced requests combines
compatible forced velocity requests; it does not add ordinary locomotion.
