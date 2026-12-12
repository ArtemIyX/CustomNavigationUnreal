// Created by Stalker7274

#include "Tests/CustomNavigationTestMeshProvider.h"

#if WITH_DEV_AUTOMATION_TESTS

FCustomNavTestMeshProvider::FCustomNavTestMeshProvider()
	: FCustomNavStaticMeshProviderBase(FName(TEXT("TestMeshes")))
{
}

void FCustomNavTestMeshProvider::SetGeometry(FCustomNavStaticMeshGeometry InGeometry)
{
	LocalGeometry = MoveTemp(InGeometry);
	LocalBounds = FBox(ForceInit);
	for (const FVector& Vertex : LocalGeometry.Vertices)
	{
		if (!Vertex.ContainsNaN())
		{
			LocalBounds += Vertex;
		}
	}
	++Stamp;
}

void FCustomNavTestMeshProvider::ExtractGeometry(const FCustomNavStaticMeshSource& Source,
	FCustomNavStaticMeshGeometry& OutGeometry, FCustomNavDiagnostics& Diagnostics)
{
	OutGeometry.Vertices.Reserve(LocalGeometry.Vertices.Num());
	for (const FVector& Vertex : LocalGeometry.Vertices)
	{
		OutGeometry.Vertices.Add(Source.ComponentToWorld.TransformPosition(Vertex));
	}
	OutGeometry.Indices = LocalGeometry.Indices;
}

FBox FCustomNavTestMeshProvider::ComputeLocalBounds(const FCustomNavStaticMeshSource& Source)
{
	return LocalBounds;
}

uint64 FCustomNavTestMeshProvider::ComputeCollisionStamp(const FCustomNavStaticMeshSource& Source) const
{
	return Stamp;
}

#endif
