# Mass local avoidance

UnitDefinition → Avoidance Trait selects None, Mass Unit Separation Trait, or ORCA Avoidance.
Legacy serialized SeparationTrait instances migrate to AvoidanceTrait on load; saving the asset persists the migration.
The existing separation class and its parameters are preserved. Select None after migration to disable avoidance.

ORCA is currently supported on MassDriven ground units. Set Ground Movement, a movement capsule, and ORCA Avoidance.
Navigate To still requires NavMesh Navigation and matching Project Settings → Navigation System → Supported Agents.

## Movement contract

Movement stores no avoidance algorithm settings. Factory adds FMassUnitAvoidanceFragment plus either FMassUnitSeparationFragment or FMassUnitORCAFragment according to the trait; None adds neither. Navigation waiting state lives in FMassUnitNavigationStateFragment. ORCA and Separation data headers are independent of their solver interfaces. ORCA neighbor snapshots still include units without avoidance fragments.

Navigation / direct Move → GroundMovement acceleration → ORCA horizontal velocity → UnitMovement collision → NavigationBoundary.
Mass owns the only authoritative position. ORCA reads the previous resolved position/velocity and never integrates a second simulation.
Its correction may exceed ordinary acceleration; ground height is sampled again at the corrected location.
ORCA does not also apply ordinary Separation. Separation mode retains its previous soft push behavior, including forced movement.

An ORCA unit with zero desired movement, MovementBlocked, a pending first navigation path, or an active ability holds position.
Active ability means any running ability instance in this first version, not just a particular attack type.
Forced movement bypasses ORCA. OwnerDriven and non-ORCA neighbors are observed but not controlled.
Moving ORCA units take full avoidance responsibility for these nonreciprocal neighbors.
Neighbors on non-overlapping vertical ranges are excluded.
Moving units with neighbors use a small consistent lateral preference (5% of preferred speed) to break head-on symmetry; the solved velocity still obeys the speed limit and wall constraints.

## Parameters

| ORCA property | Default | Meaning |
| --- | --- | --- |
| Radius | 0 | Inherit physical radius; an override cannot shrink below the movement capsule |
| NeighborDistance | 400 cm | Local neighbor search distance |
| MaxNeighbors | 12 | Closest sampled neighbors, clamped to 1–32 |
| TimeHorizon | 1.5 s | Agent collision prediction window |
| WallTimeHorizon | 0.5 s | Limit closing speed toward NavMesh wall boundaries |

The independent UE solver follows the ORCA velocity-obstacle construction described by van den Berg et al.,
Reciprocal n-Body Collision Avoidance (2011): https://gamma-web.iacs.umd.edu/ORCA/ .
It does not depend on the RVO2-UE Actor component or its attack/position simulation.

## Walls, congestion and limits

While Navigate To owns a valid path, navigation supplies nearby NavMesh wall segments. The cache refreshes after movement or roughly 0.25–0.39 s.
Navigation exposes a borrowed read-only view of visible boundary geometry. The navigation processor converts it immediately into ORCA constraints; the subsystem has no ORCA dependency. Visible-wall storage is reused per agent, and the view must not survive a service mutation.
The boundary has already been eroded by the NavMesh agent radius; only additional avoidance radius and a small margin are applied.
Wall constraints are conservative half-planes derived from nearby segments, not the complete RVO2 static polygon obstacle solver.
The final existing world collision and NavMesh boundary check remain authoritative. Direct Move without navigation has world collision but does not acquire these NavMesh wall constraints.

Per unit, neighbor search is bounded to 128 candidates and MaxNeighbors selected neighbors. Wall collection is bounded to 32 local polygons and 16 velocity planes.
These budgets, nonreciprocal neighbors, forced movement, and collision correction mean the integrated system does not claim mathematical collision-free guarantees.
Infeasible constraint sets yield with zero horizontal velocity. Initial severe overlaps may require spawn spacing; this version does not add a separate penetration solver.
Congestion can still occur when many units target the same occupied point. Brief ORCA yielding gets a bounded six-second grace period, after which normal navigation stuck retries/failure apply.
Visible later path corners can be selected early to reduce exact-corner convergence.

Use Insights scopes MassORCAAvoidance and MassNavigationLocalBoundary alongside movement/collision scopes.
Full 2000-unit map profiling is still required; passing small automated scenarios is not a frame-rate guarantee.

Automation: Massbility.Movement.ORCA (head-on clearance, wall constraints, infeasibility, legacy migration, active ability hold, forced bypass).
Massbility.AI.Navigation.NavMeshAndScale exercises real Recast wall detours with both Separation and ORCA processors.
