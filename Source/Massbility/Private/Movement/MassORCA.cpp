#include "Movement/MassORCA.h"

// ORCA velocity-obstacle construction: van den Berg et al., Reciprocal n-Body
// Collision Avoidance (2011). Independent UE implementation, using cm and seconds.
namespace
{
double Det(FVector2D A, FVector2D B) { return A.X * B.Y - A.Y * B.X; }
FVector2D ClampSpeed(FVector2D V, double Speed)
{
	return V.SizeSquared() > Speed * Speed ? V.GetSafeNormal() * Speed : V;
}
}

FMassORCAPlane MassORCA::AgentPlane(const FMassORCASample& Self, const FMassORCASample& Other, float Dt)
{
	const FVector2D P(Other.Center.X - Self.Center.X, Other.Center.Y - Self.Center.Y);
	const FVector2D V = Self.Velocity - Other.Velocity;
	const double R = Self.Radius + Other.Radius;
	const double DistSq = P.SizeSquared();
	FVector2D Direction, Correction;
	if (DistSq > R * R)
	{
		const double InvT = 1.0 / FMath::Max(.1f, Self.Settings.TimeHorizon);
		const FVector2D W = V - P * InvT;
		const double Dot = FVector2D::DotProduct(W, P);
		if (Dot < 0 && Dot * Dot > R * R * W.SizeSquared())
		{
			const double Len = W.Size();
			const FVector2D Normal = W / FMath::Max(Len, 1.e-8);
			Direction = FVector2D(Normal.Y, -Normal.X);
			Correction = Normal * (R * InvT - Len);
		}
		else
		{
			const double Leg = FMath::Sqrt(FMath::Max(0., DistSq - R * R));
			Direction = Det(P, W) > 0
				? FVector2D(P.X * Leg - P.Y * R, P.X * R + P.Y * Leg) / DistSq
				: -FVector2D(P.X * Leg + P.Y * R, -P.X * R + P.Y * Leg) / DistSq;
			Correction = Direction * FVector2D::DotProduct(V, Direction) - V;
		}
	}
	else
	{
		const double InvDt = 1.0 / FMath::Max(.001f, Dt);
		const FVector2D W = V - P * InvDt;
		FVector2D Normal = W.GetSafeNormal();
		if (Normal.IsNearlyZero())
			Normal = FVector2D(Self.Entity.Index < Other.Entity.Index ? -1 : 1, 0);
		Direction = FVector2D(Normal.Y, -Normal.X);
		Correction = Normal * (R * InvDt - W.Size());
	}
	// A stationary/forced/owner-driven/non-ORCA neighbor makes no reciprocal promise.
	const double Share = Other.bReciprocal ? .5 : 1.;
	const FVector2D Normal(-Direction.Y, Direction.X);
	return {Normal, FVector2D::DotProduct(Normal, Self.Velocity + Correction * Share)};
}

bool MassORCA::Solve(TConstArrayView<FMassORCAPlane> Planes, FVector2D Preferred, float MaxSpeed, FVector2D& Result)
{
	const double Speed = FMath::Max(0.f, MaxSpeed);
	Result = ClampSpeed(Preferred, Speed);
	for (int32 I = 0; I < Planes.Num(); ++I)
	{
		const auto& P = Planes[I];
		if (FVector2D::DotProduct(P.Normal, Result) >= P.Offset - 1.e-5) continue;
		const FVector2D Base = P.Normal * P.Offset;
		const FVector2D Tangent(-P.Normal.Y, P.Normal.X);
		const double Discriminant = Speed * Speed - P.Offset * P.Offset;
		if (Discriminant < 0) return false;
		double Low = -FMath::Sqrt(Discriminant), High = -Low;
		for (int32 J = 0; J < I; ++J)
		{
			const double Denom = FVector2D::DotProduct(Planes[J].Normal, Tangent);
			const double Numer = Planes[J].Offset - FVector2D::DotProduct(Planes[J].Normal, Base);
			if (FMath::Abs(Denom) < 1.e-8) { if (Numer > 1.e-5) return false; else continue; }
			if (Denom > 0) Low = FMath::Max(Low, Numer / Denom);
			else High = FMath::Min(High, Numer / Denom);
			if (Low > High) return false;
		}
		Result = Base + Tangent * FMath::Clamp(FVector2D::DotProduct(Tangent, Preferred - Base), Low, High);
	}
	return !Result.ContainsNaN();
}
