#ifndef _INCLUDE_BSPPEEK_BSP_BRUSH_GEOM_H_
#define _INCLUDE_BSPPEEK_BSP_BRUSH_GEOM_H_

#include <vector>

// Exact brush geometry / collision (plane-accurate).
// A cbrush_t is a convex polytope:
// the intersection of its sides' half-spaces (p is inside when normal.p <= dist for every side).
// These solve that polytope directly (box-optimized brushes: their cboxbrush_t AABB).
namespace BSPGeom
{
	// True if pos lies inside (or on) brush brushIdx.
	bool PointInBrush(int brushIdx, const float pos[3]);

	// Brush-accurate contents at pos: walk to the leaf, then OR the contents of every leaf-brush that actually contains pos.
	// More precise than leaf-aggregate PointContents for thin clip/trigger brushes that share a mostly-empty leaf.
	// 0 if outside the map or no brush contains pos.
	int PointContentsBrushes(const float pos[3]);

	// Vertical extent of brush brushIdx at column (x, y), by clipping the infinite line (x, y, t) against every brush plane.
	// Fills [zMin, zMax]. false if the column misses the footprint (slack past a vertical side counts as inside) or the brush is degenerate.
	bool BrushColumnSpan(int brushIdx, float x, float y, float slack, float &zMin, float &zMax);

	// World-space polygon of brush side sideIdx, built by clipping the side's plane against all other sides of the brush.
	// out: 3 floats a vert, counter-clockwise seen from in front of the side. Returns the vert count, 0 if degenerate, -1 if invalid.
	int BrushSideWinding(int brushIdx, int sideIdx, std::vector<float> &out);

	// normal outward; verts: 3 floats each, in order around the face.
	struct Face
	{
		float normal[3];
		std::vector<float> verts;
	};

	// The brush's faces but its bevels; a box brush's four upright ones, from its bounds: it has no sides.
	void BrushFaces(int brushIdx, std::vector<Face> &out);

	// Sweep an AABB [mins,maxs] (relative to its center) from start to end against brush brushIdx.
	// Port of CM_ClipBoxToBrush / IntersectRayWithBoxBrush (DIST_EPSILON = 1/32): matches a real hull trace against this one brush.
	// mins == maxs is a point trace (bevel sides skipped).
	// Fills fraction (1.0 = no hit), the hit plane normal, and startSolid.
	// Returns -1 = invalid brush, 0 = no contact, 1 = contact (or startSolid).
	int BrushClipBox(int brushIdx, const float start[3], const float end[3], const float mins[3], const float maxs[3], float &fraction,
					 float normal[3], bool &startSolid);
} // namespace BSPGeom

#endif
