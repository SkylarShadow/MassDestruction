# Spawn placement

`FMassSpawnRequest.Placement` controls placement when the queue consumes a request:

| Mode | Behavior |
| --- | --- |
| AlwaysSpawn (default) | Create at the requested transform without scene queries. |
| ProjectToGround | One downward line trace; adjust Z using Movement Shape half-height and rotated local offset. No hit, initial penetration, or a downward-facing surface returns NoGround. |
| DontSpawnIfColliding | One blocking overlap using the Movement Shape capsule and rotation. Overlap returns Blocked without creating or adjusting the unit. |

The collision channel is explicit in Placement (default WorldStatic). These queries use world collision, not Mass spatial neighbors. Shape sizes ignore transform scale, matching the current movement collision implementation.

ProjectToGround traces from shape center + TraceStartHeight to shape center - TraceDepth. Defaults are 200 cm up, 1000 cm down, and 2 cm clearance. Point and upright capsule are supported; tilted capsules return InvalidOptions. The trace only sets height and does not validate side walls, ceilings, walkable slope, or full-volume clearance on slopes.

DontSpawnIfColliding requires Capsule; Point returns InvalidOptions because it has no volume. AlwaysSpawn ignores placement-specific options. Placement does not provide penetration recovery during later movement.

Every consumed request, including failed placement checks, uses one slot of MaxSpawnsPerSimulationTick. Results include the initial transform on success and the requested transform on failure. NoGround, Blocked, InvalidOptions, and CreateFailed distinguish failure stages.

OnCompleted is an optional native callback invoked on the game thread after the batch queue mutations finish. RequestOwner allows CancelRequestsForOwner to remove unprocessed requests; cancellation does not destroy completed entities or invoke completion callbacks for removed requests. Callers own cleanup of successful entities. GetCompletedResults remains a per-tick snapshot.

The project MassDestructionTestActor exposes Placement and submits at most 256 requests per actor tick, constrained by available queue capacity. This allows tests larger than the queue capacity. Creation and scene queries still occur only in the subsystem's budgeted consumption. Clearing/restarting the actor cancels pending requests and destroys its tracked entities. The actor root defines the requested grid origin.

## Manual checks

1. AlwaysSpawn: spawn a capsule intersecting a floor; creation succeeds at the requested transform.
2. ProjectToGround: spawn over a flat floor; capsule bottom equals floor Z + GroundClearance after accounting for LocalOffset. With no floor in range, expect NoGround and no entity.
3. DontSpawnIfColliding: floor/wall overlap returns Blocked; a clear position succeeds without position adjustment. Point returns InvalidOptions.
4. Use a small per-tick spawn budget and a batch larger than queue capacity. Counts should finish at the requested total, including failed attempts.
5. Clear/restart during a batch and stop PIE; no canceled requests should create units later.
