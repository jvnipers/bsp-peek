#ifndef _INCLUDE_BSPPEEK_BSP_DISP_H_
#define _INCLUDE_BSPPEEK_BSP_DISP_H_

#include <cstddef>
#include <vector>

namespace SourceMod
{
	class IGameConfig;
}

// Two backends:
//   Engine - the CDispCollTree array in engine memory (gamedata): canonical post-stitching verts. Used when ready.
//   Disk   - triangle meshes built from BSPLumps' DISPINFO, DISP_VERTS and face lumps. Fallback when the engine reader is down.
namespace BSPDisp
{
	// The engine reader. False (err filled) without its gamedata.
	bool Init(SourceMod::IGameConfig *gc, char *err, size_t errLen);
	void Shutdown();

	// The disk meshes are built from what BSPLumps holds on first use; Clear drops them.
	void Clear();

	// Engine-first, disk fallback. Heights are BSPUtil::kNoHit without one, distances -1.
	// The highest height at (x, y); outIdx: its displacement (-1 none), normal: that triangle's ((0, 0, 0) without one).
	float HeightAt(float x, float y, int *outIdx = nullptr, float normal[3] = nullptr);
	// Every height at (x, y).
	void HeightAtMulti(float x, float y, std::vector<float> &out);
	// Nearest displacement triangle within maxDist: its distance, displacement, normal and 3 world-space verts (zeros without one).
	float NearestTri(const float pos[3], float maxDist, int *outIdx, float normal[3], float v0[3], float v1[3], float v2[3]);
	// The z of every triangle corner, of triangles reaching over the box in x and y, inside the box.
	void VertexZsInBox(const float mins[3], const float maxs[3], std::vector<float> &out);

	// The globals read sane, on a map without displacements too.
	bool EngineResolved();
	// And the map has displacements.
	bool EngineReady();
	int EngineCount();
	bool EngineBounds(int idx, float mins[3], float maxs[3]);
	int EnginePower(int idx);
	int EngineContents(int idx);
	bool EngineSurfaceProps(int idx, int props[5]);
	int EngineVertCount(int idx);
	int EngineTriCount(int idx);
	bool EngineVert(int idx, int vertIdx, float pos[3]);
	// Triangle triIdx of tree idx, its 3 vertices. false if either is invalid.
	bool EngineTri(int idx, int triIdx, float v0[3], float v1[3], float v2[3]);
	// Tree idx's triangles, 12 floats each: the three vertices, then the triangle's normal;
	// with verts, their vertex indices (row-major on the (2^power + 1)-wide grid), 3 per triangle. false if the tree is unreadable.
	bool EngineTriangles(int idx, std::vector<float> &out, std::vector<int> *verts = nullptr);

	// One slot per dispinfo, so a disk index is the engine tree index.
	int DiskCount();
	bool DiskBounds(int idx, float mins[3], float maxs[3]);
} // namespace BSPDisp

#endif
