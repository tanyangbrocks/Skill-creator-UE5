#include "PlacementShape.h"
#include "DiagLog.h"
#include "WorldScale.h"

TArray<FIntVector> FPlacementShape::GetOffsets(EPlacementShape Shape, int32 Radius)
{
    switch (Shape)
    {
    case EPlacementShape::Single:   return { FIntVector::ZeroValue };
    case EPlacementShape::Cube:     return CubeOffsets(FMath::Max(0, Radius));
    case EPlacementShape::Sphere:   return SphereOffsets(FMath::Max(0, Radius));
    case EPlacementShape::Cylinder: return CylinderOffsets(FMath::Max(0, Radius), FMath::Max(1, Radius * 2));
    case EPlacementShape::Flat:     return FlatOffsets(FMath::Max(0, Radius));
    default:                        return { FIntVector::ZeroValue };
    }
}

namespace
{
    int32 PlaceShapeFloorDiv(int32 A, int32 B) { return A / B - ((A % B != 0) && ((A ^ B) < 0) ? 1 : 0); }
}

int32 FPlacementShape::SizeTiles(float SizeUnits)
{
    return FMath::Max(1, FMath::RoundToInt(SizeUnits * static_cast<float>(WorldScale::GrainCurrent)));
}

TArray<FIntVector> FPlacementShape::GetAlignedOffsets(EPlacementShape Shape, float SizeUnits, const FIntVector& Center)
{
    TArray<FIntVector> Out;
    if (Shape == EPlacementShape::Single) { SC_EXIT(VoxelExit, "FPlacementShape::GetAlignedOffsets", "Shape_EPlacementShape_Single"); Out.Add(FIntVector::ZeroValue); return Out; }

    const int32 G = WorldScale::GrainCurrent;
    const int32 N = SizeTiles(SizeUnits);
    const int32 C[3] = { Center.X, Center.Y, Center.Z };
    int32 Lo[3];
    for (int32 i = 0; i < 3; ++i)
    {
        if (N <= G) Lo[i] = PlaceShapeFloorDiv(C[i], N) * N;
        else        Lo[i] = PlaceShapeFloorDiv(C[i], G) * G - ((N - G) / 2 / G) * G;
    }
    if (Shape == EPlacementShape::Flat) Lo[1] = C[1];   // 平面只有 Center 那一層
    const int32 NY = (Shape == EPlacementShape::Flat) ? 1 : N;

    const float Mid[3] = { Lo[0] + (N - 1) * 0.5f, Lo[1] + (NY - 1) * 0.5f, Lo[2] + (N - 1) * 0.5f };
    const float R = N * 0.5f;
    for (int32 x = Lo[0]; x < Lo[0] + N; ++x)
    for (int32 y = Lo[1]; y < Lo[1] + NY; ++y)
    for (int32 z = Lo[2]; z < Lo[2] + N; ++z)
    {
        const float dx = x - Mid[0], dy = y - Mid[1], dz = z - Mid[2];
        if (Shape == EPlacementShape::Sphere   && dx * dx + dy * dy + dz * dz > R * R) { SC_EXIT(VoxelExit, "FPlacementShape::GetAlignedOffsets", "Shape_EPlacementShape_Sphere_dx_dx_dy_dy_dz_dz_R_R"); continue; }
        if (Shape == EPlacementShape::Cylinder && dx * dx + dz * dz > R * R) { SC_EXIT(VoxelExit, "FPlacementShape::GetAlignedOffsets", "Shape_EPlacementShape_Cylinder_dx_dx_dz_dz_R_R"); continue; }
        Out.Add(FIntVector(x - Center.X, y - Center.Y, z - Center.Z));
    }
    return Out;
}

TArray<FIntVector> FPlacementShape::CubeOffsets(int32 Radius)
{
    TArray<FIntVector> Out;
    for (int32 x = -Radius; x <= Radius; ++x)
    for (int32 y = -Radius; y <= Radius; ++y)
    for (int32 z = -Radius; z <= Radius; ++z)
        Out.Add(FIntVector(x, y, z));
    return Out;
}

TArray<FIntVector> FPlacementShape::SphereOffsets(int32 Radius)
{
    TArray<FIntVector> Out;
    const int32 R2 = Radius * Radius;
    for (int32 x = -Radius; x <= Radius; ++x)
    for (int32 y = -Radius; y <= Radius; ++y)
    for (int32 z = -Radius; z <= Radius; ++z)
        if (x*x + y*y + z*z <= R2)
            Out.Add(FIntVector(x, y, z));
    return Out;
}

TArray<FIntVector> FPlacementShape::CylinderOffsets(int32 Radius, int32 Height)
{
    TArray<FIntVector> Out;
    const int32 R2 = Radius * Radius;
    const int32 HalfH = Height / 2;
    for (int32 x = -Radius; x <= Radius; ++x)
    for (int32 z = -Radius; z <= Radius; ++z)
    {
        if (x*x + z*z > R2) { SC_EXIT(VoxelExit, "FPlacementShape::CylinderOffsets", "x_x_z_z_R2"); continue; }
        for (int32 y = -HalfH; y <= HalfH; ++y)
            Out.Add(FIntVector(x, y, z));
    }
    return Out;
}

TArray<FIntVector> FPlacementShape::FlatOffsets(int32 Radius)
{
    TArray<FIntVector> Out;
    for (int32 x = -Radius; x <= Radius; ++x)
    for (int32 z = -Radius; z <= Radius; ++z)
        Out.Add(FIntVector(x, 0, z));
    return Out;
}
