#include "bsp_brush_geom.h"
#include "bsp_data.h"
#include "collide.h"

#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

namespace BSPGeom
{
	namespace
	{
		float DotV(const float a[3], const float b[3])
		{
			return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
		}

		double DotD(const double a[3], const double b[3])
		{
			return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
		}

		void CrossD(const double a[3], const double b[3], double o[3])
		{
			o[0] = a[1] * b[2] - a[2] * b[1];
			o[1] = a[2] * b[0] - a[0] * b[2];
			o[2] = a[0] * b[1] - a[1] * b[0];
		}

		void NormD(double a[3])
		{
			double l = std::sqrt(DotD(a, a));
			if (l > 1e-12)
			{
				a[0] /= l;
				a[1] /= l;
				a[2] /= l;
			}
		}
	} // namespace

	bool PointInBrush(int brushIdx, const float pos[3])
	{
		// Box-optimized brushes have stripped/bevel-padded sides, so their planes are not usable.
		// Their solid IS the SIMD box AABB, test against that directly.
		int bi = BSPData::BoxIndexForBrush(brushIdx);
		if (bi >= 0)
		{
			float mn[3], mx[3];
			if (!BSPData::BoxBrushBounds(bi, mn, mx))
			{
				return false;
			}
			return pos[0] >= mn[0] && pos[0] <= mx[0] && pos[1] >= mn[1] && pos[1] <= mx[1] && pos[2] >= mn[2] && pos[2] <= mx[2];
		}
		int numsides = BSPData::BrushSideCount(brushIdx);
		if (numsides <= 0)
		{
			return false;
		}
		for (int i = 0; i < numsides; ++i)
		{
			float n[3], d;
			if (!BSPData::BrushSidePlane(brushIdx, i, n, d))
			{
				return false;
			}
			if (DotV(n, pos) - d > 0.0f)
			{
				return false; // strictly in front of a side -> outside
			}
		}
		return true;
	}

	int PointContentsBrushes(const float pos[3])
	{
		int leaf = BSPData::LeafAtPoint(pos);
		if (leaf < 0)
		{
			return 0;
		}
		const uint16_t *brushes = nullptr;
		int n = BSPData::LeafBrushes(leaf, brushes);
		int contents = 0;
		for (int i = 0; i < n; ++i)
		{
			if (PointInBrush(brushes[i], pos))
			{
				contents |= BSPData::BrushContents(brushes[i]);
			}
		}
		return contents;
	}

	bool BrushColumnSpan(int brushIdx, float x, float y, float slack, float &zMin, float &zMax)
	{
		// Box-optimized brush:
		// authoritative extent is the SIMD box AABB (an axis box is exactly its AABB), not the stripped cbrush_t planes.
		int bi = BSPData::BoxIndexForBrush(brushIdx);
		if (bi >= 0)
		{
			float mn[3], mx[3];
			if (!BSPData::BoxBrushBounds(bi, mn, mx))
			{
				return false;
			}
			if (x < mn[0] - slack || x > mx[0] + slack || y < mn[1] - slack || y > mx[1] + slack)
			{
				return false;
			}
			zMin = mn[2];
			zMax = mx[2];
			return true;
		}
		int numsides = BSPData::BrushSideCount(brushIdx);
		if (numsides <= 0)
		{
			return false;
		}
		// Line L(t) = (x, y, t).
		// Each side n.L <= d becomes n.z*t <= d - n.x*x - n.y*y.
		float lo = -1e30f, hi = 1e30f;
		for (int i = 0; i < numsides; ++i)
		{
			float n[3], d;
			if (!BSPData::BrushSidePlane(brushIdx, i, n, d))
			{
				return false;
			}
			float rhs = d - n[0] * x - n[1] * y;
			if (n[2] > 1e-6f)
			{
				float t = rhs / n[2]; // upper bound
				if (t < hi)
				{
					hi = t;
				}
			}
			else if (n[2] < -1e-6f)
			{
				float t = rhs / n[2]; // lower bound (divide by negative flips)
				if (t > lo)
				{
					lo = t;
				}
			}
			else
			{
				// Vertical plane: column is outside the XY footprint if rhs < 0.
				if (rhs < -slack)
				{
					return false;
				}
			}
		}
		if (lo > hi)
		{
			return false;
		}
		zMin = lo;
		zMax = hi;
		return true;
	}

	int BrushSideWinding(int brushIdx, int sideIdx, std::vector<float> &out)
	{
		out.clear();
		int numsides = BSPData::BrushSideCount(brushIdx);
		if (sideIdx < 0 || sideIdx >= numsides)
		{
			return -1;
		}

		float n[3], d;
		if (!BSPData::BrushSidePlane(brushIdx, sideIdx, n, d))
		{
			return -1;
		}

		// Seed a huge quad on the side's plane, oriented by an axis least parallel to the normal,
		// then clip it down by every other side's half-space.
		// In double: a float resolves only ~1/64 unit at this radius.
		double seed[3] = {0, 0, 0};
		int least = 0;
		for (int k = 1; k < 3; ++k)
		{
			if (std::fabs(n[k]) < std::fabs(n[least]))
			{
				least = k;
			}
		}
		seed[least] = 1.0;
		const double nd[3] = {n[0], n[1], n[2]};
		double right[3], up[3];
		CrossD(seed, nd, right);
		NormD(right);
		CrossD(nd, right, up);
		NormD(up);

		const double R = 131072.0; // > 4 * MAX_COORD (32768) to span any CSGO map
		double center[3] = {nd[0] * d, nd[1] * d, nd[2] * d};

		struct V3
		{
			double v[3];
		};

		std::vector<V3> poly;
		poly.reserve(8);
		for (int s = 0; s < 4; ++s)
		{
			// corners: (-,-), (+,-), (+,+), (-,+) about center in (right, up)
			double sr = (s == 1 || s == 2) ? R : -R;
			double su = (s >= 2) ? R : -R;
			V3 p;
			for (int k = 0; k < 3; ++k)
			{
				p.v[k] = center[k] + right[k] * sr + up[k] * su;
			}
			poly.push_back(p);
		}

		// Clip by each other side: keep the part with normal.p - dist <= 0.
		for (int j = 0; j < numsides && !poly.empty(); ++j)
		{
			if (j == sideIdx)
			{
				continue;
			}
			float nj[3], dj;
			if (!BSPData::BrushSidePlane(brushIdx, j, nj, dj))
			{
				continue;
			}
			const double njd[3] = {nj[0], nj[1], nj[2]};
			std::vector<V3> clipped;
			clipped.reserve(poly.size() + 1);
			size_t cnt = poly.size();
			for (size_t a = 0; a < cnt; ++a)
			{
				const V3 &A = poly[a];
				const V3 &B = poly[(a + 1) % cnt];
				double da = DotD(njd, A.v) - dj;
				double db = DotD(njd, B.v) - dj;
				if (da <= 0.0)
				{
					clipped.push_back(A);
				}
				if ((da <= 0.0) != (db <= 0.0))
				{
					double t = da / (da - db);
					V3 p;
					for (int k = 0; k < 3; ++k)
					{
						p.v[k] = A.v[k] + t * (B.v[k] - A.v[k]);
					}
					clipped.push_back(p);
				}
			}
			poly.swap(clipped);
			// A convex polygon gains at most one vertex a clip: past 256 the sides are garbage, no polygon.
			if (poly.size() > 256)
			{
				return 0;
			}
		}

		for (const V3 &p : poly)
		{
			out.insert(out.end(), {(float)p.v[0], (float)p.v[1], (float)p.v[2]});
		}
		return (int)poly.size();
	}

	void BrushFaces(int brushIdx, std::vector<Face> &out)
	{
		out.clear();
		float mn[3], mx[3];
		if (BSPData::IsBoxBrush(brushIdx) && BSPData::BrushBounds(brushIdx, mn, mx))
		{
			for (int axis = 0; axis < 3; ++axis)
			{
				for (int sign : {-1, 1})
				{
					const int u = axis == 0 ? 1 : 0, w = axis == 2 ? 1 : 2;
					Face f = {};
					f.normal[axis] = (float)sign;
					for (int k = 0; k < 4; ++k)
					{
						float v[3];
						v[axis] = sign > 0 ? mx[axis] : mn[axis];
						v[u] = k == 1 || k == 2 ? mx[u] : mn[u];
						v[w] = k < 2 ? mn[w] : mx[w];
						f.verts.insert(f.verts.end(), v, v + 3);
					}
					out.push_back(std::move(f));
				}
			}
			return;
		}
		for (int s = 0, sides = BSPData::BrushSideCount(brushIdx); s < sides; ++s)
		{
			Face f;
			float d;
			if (BSPData::BrushSideBevel(brushIdx, s) == 0 && BSPData::BrushSidePlane(brushIdx, s, f.normal, d)
				&& BrushSideWinding(brushIdx, s, f.verts) > 0)
			{
				out.push_back(std::move(f));
			}
		}
	}

	int BrushClipBox(int brushIdx, const float start[3], const float end[3], const float mins[3], const float maxs[3], float &fraction,
					 float normal[3], bool &startSolid)
	{
		fraction = 1.0f;
		normal[0] = normal[1] = normal[2] = 0.0f;
		startSolid = false;

		collide::Ray ray = collide::MakeRay(start, end, mins, maxs);
		collide::Trace tr;
		collide::ClearTrace(tr);

		int bi = BSPData::BoxIndexForBrush(brushIdx);
		if (bi >= 0)
		{
			float mn[3], mx[3];
			if (!BSPData::BoxBrushBounds(bi, mn, mx))
			{
				return -1;
			}
			collide::ClipBoxToBoxBrush(ray, tr, mn, mx);
		}
		else
		{
			int numsides = BSPData::BrushSideCount(brushIdx);
			if (numsides <= 0)
			{
				return -1;
			}
			std::vector<collide::Plane> planes(numsides);
			std::vector<collide::Side> sides(numsides);
			for (int i = 0; i < numsides; ++i)
			{
				if (!BSPData::BrushSidePlane(brushIdx, i, planes[i].normal, planes[i].dist))
				{
					return -1;
				}
				sides[i].plane = &planes[i];
				sides[i].bevel = BSPData::BrushSideBevel(brushIdx, i) == 1;
			}
			if (ray.isPoint)
			{
				collide::ClipRayToBrush(ray, tr, sides.data(), numsides);
			}
			else
			{
				collide::ClipBoxToBrush(ray, tr, sides.data(), numsides);
			}
		}

		startSolid = tr.startSolid;
		fraction = tr.fraction;
		if (startSolid)
		{
			return 1;
		}
		if (fraction < 1.0f)
		{
			normal[0] = tr.plane.normal[0];
			normal[1] = tr.plane.normal[1];
			normal[2] = tr.plane.normal[2];
			return 1;
		}
		return 0;
	}
} // namespace BSPGeom
