// CustomNavigationUnreal: the vendored Recast and Detour live in their own namespace.
//
// Unreal's Navmesh module ships its own Recast/Detour with the same global symbol names (rcErodeWalkableArea,
// dtAllocNavMesh, ...). In a monolithic (Game) build both end up in one binary and the linker reports duplicates,
// and inline functions with the same name but different bodies would silently break the one definition rule.
// Every vendored declaration and definition is therefore wrapped in CustomNavRecast.
// Code that uses the API writes `using namespace CustomNavRecast;` or qualifies the names.

#pragma once

#define CUSTOMNAV_RECAST_BEGIN namespace CustomNavRecast {
#define CUSTOMNAV_RECAST_END }
