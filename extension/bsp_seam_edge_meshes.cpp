#include "bsp_seam_edge_builder.h"
#include "bsp_collideable.h"
#include "bsp_disp.h"
#include "bsp_util.h"

#include "bspflags.h"
#include "engine/IEngineTrace.h"
#include "gametrace.h"

#include <cstdlib>

namespace BSPSeam
{
	// Top edges of displacement walls and ramps:
	// a level triangle side no other triangle of the displacement has, the third corner below.
	// Kept under a brush face too, unless that brush's bottom edge is on the same plane at the same height (a leaning one then only as a ramp).
	// Wall edges are listed on the sheet's back too where a standing hull fits behind it.
	// For pixelwalks: such floor sides (facing out) and wall top ends (facing along: a hull over the sheet stands on its top)
	// under a wall within 1u, and rows inside a face leaning back.
	// Rows inside any other wall, and the sheet's bottom border, as bottom edges: the triangles above and below meet there.
	// Rows and borders may slope up to 0.3; their ends face along them, and again the sheet just past them.
	// The back's and the wall ends' are AddDispBack's and AddDispWallEnds'.
	void EdgeBuilder::AddDisplacement(int d)
	{
		std::vector<float> tris;
		std::vector<int> vidx;
		if (!(BSPDisp::EngineContents(d) & MASK_PLAYERSOLID) || !BSPDisp::EngineTriangles(d, tris, &vidx))
		{
			return;
		}
		int side = (1 << BSPDisp::EnginePower(d)) + 1;
		// Corners are shared bit for bit within a displacement.
		std::map<std::array<float, 6>, std::vector<size_t>> uses; // the triangles with that side
		auto key = [&](size_t t, int i, int j)
		{
			const float *p = &tris[12 * t + 3 * i], *q = &tris[12 * t + 3 * j];
			std::array<float, 6> k = {p[0], p[1], p[2], q[0], q[1], q[2]};
			if (std::lexicographical_compare(q, q + 3, p, p + 3))
			{
				k = {q[0], q[1], q[2], p[0], p[1], p[2]};
			}
			return k;
		};
		size_t count = tris.size() / 12;
		for (size_t t = 0; t < count; ++t)
		{
			for (int i = 0; i < 3; ++i)
			{
				uses[key(t, i, (i + 1) % 3)].push_back(t);
			}
		}
		// A corner only one wall top side has is the top's end; one only one row side has, the row's.
		RowEnds tops, rows;
		RowFaces rowFace;
		for (size_t t = 0; t < count; ++t)
		{
			const float *n = &tris[12 * t + 9];
			float len = std::sqrt(n[0] * n[0] + n[1] * n[1]);
			bool ramp = IsRamp(n[2]), floor = n[2] >= kFloorZ;
			if (!floor && ((!IsWall(n[2]) && !ramp) || len < 0.5f))
			{
				continue;
			}
			for (int i = 0; i < 3; ++i)
			{
				const float *a = &tris[12 * t + 3 * i], *c = &tris[12 * t + 3 * ((i + 1) % 3)], *o = &tris[12 * t + 3 * ((i + 2) % 3)];
				const std::vector<size_t> &with = uses[key(t, i, (i + 1) % 3)];
				int u = (int)with.size();
				// A quad's diagonal: a crease only where the quad bends (on a flat one it can be nearly level), and never a row's end.
				int step = std::abs(vidx[3 * t + i] - vidx[3 * t + (i + 1) % 3]);
				bool diagonal = u == 2 && (step == side - 1 || step == side + 1);
				if (diagonal)
				{
					const float *m = &tris[12 * (with[0] == t ? with[1] : with[0]) + 9];
					if (n[0] * m[0] + n[1] * m[1] + n[2] * m[2] > 0.99999f)
					{
						continue;
					}
				}
				// levelZ: the edge's height when it's level.
				auto addRow = [&](float levelZ, unsigned kind)
				{
					float hl = std::hypot(c[0] - a[0], c[1] - a[1]);
					if (hl < 0.001f || std::fabs(c[2] - a[2]) > kMaxSlope * hl)
					{
						return;
					}
					const float fn[2] = {n[0] / len, n[1] / len};
					bool level = std::fabs(a[2] - c[2]) <= 0.01f;
					AddEdge(a, c, level ? levelZ : a[2], fn, n[2] / len, kind, level ? 0.0f : (c[2] - a[2]) / hl);
					if (!diagonal)
					{
						rows[{a[0], a[1], a[2]}].push_back({c[0], c[1], c[2]});
						rows[{c[0], c[1], c[2]}].push_back({a[0], a[1], a[2]});
						rowFace[{a[0], a[1], a[2]}] = rowFace[{c[0], c[1], c[2]}] = {fn[0], fn[1], n[2] / len};
					}
				};
				if (!floor && u == 2)
				{
					// A row inside the wall, its third corner under it: leaning back, a ramp's top; else a bottom edge.
					if (o[2] < (std::min)(a[2], c[2]) - 0.01f)
					{
						bool back = n[2] > 0.001f * len;
						addRow((std::max)(a[2], c[2]), (back ? EK_TOP | EK_RAMP : 0u) | EK_ROW);
					}
					continue;
				}
				if (!floor && !ramp && u == 1 && o[2] > (std::max)(a[2], c[2]) + 0.01f)
				{
					// The sheet's bottom border: a head meets a thin sheet's underside.
					addRow((std::min)(a[2], c[2]), 0u);
					continue;
				}
				if (std::fabs(a[2] - c[2]) > 0.01f || (!floor && o[2] > a[2] - 0.01f) || u != 1)
				{
					continue;
				}
				if (floor)
				{
					float ex = c[0] - a[0], ey = c[1] - a[1], el = std::sqrt(ex * ex + ey * ey);
					if (el < 0.001f)
					{
						continue;
					}
					float fn[2] = {ey / el, -ex / el};
					if ((o[0] - a[0]) * fn[0] + (o[1] - a[1]) * fn[1] > 0.0f)
					{
						fn[0] = -fn[0];
						fn[1] = -fn[1];
					}
					AddEdge(a, c, (std::max)(a[2], c[2]), fn, 0.0f, EK_TOP | EK_FLOOR);
					continue;
				}
				const float fn[2] = {n[0] / len, n[1] / len};
				float extent = (std::max)({std::fabs(a[0]), std::fabs(a[1]), std::fabs(c[0]), std::fabs(c[1]), std::fabs(o[0]), std::fabs(o[1])});
				bool out = !ramp && (o[0] - a[0]) * fn[0] + (o[1] - a[1]) * fn[1] > FloatNoise(extent);
				AddEdge(a, c, (std::max)(a[2], c[2]), fn, n[2] / len, EK_TOP | (ramp ? EK_RAMP : 0u) | (out ? EK_OUT_BELOW : 0u));
				if (!ramp)
				{
					tops[{a[0], a[1], a[2]}].push_back({c[0], c[1], c[2]});
					tops[{c[0], c[1], c[2]}].push_back({a[0], a[1], a[2]});
				}
			}
		}
		AddRowEnds(tops, nullptr);
		AddRowEnds(rows, &rowFace);
	}

	// faces null: wall tops.
	void EdgeBuilder::AddRowEnds(const RowEnds &rows, const RowFaces *faces)
	{
		for (const auto &[q, others] : rows)
		{
			if (others.size() != 1)
			{
				continue;
			}
			float dx = q[0] - others[0][0], dy = q[1] - others[0][1], dl = std::sqrt(dx * dx + dy * dy);
			if (dl < 0.001f)
			{
				continue;
			}
			const float fn[2] = {dx / dl, dy / dl};
			const float a[2] = {q[0] + fn[1], q[1] - fn[0]}, c[2] = {q[0] - fn[1], q[1] + fn[0]};
			if (!faces)
			{
				AddEdge(a, c, q[2], fn, 0.0f, EK_TOP | EK_FLOOR);
				continue;
			}
			AddEdge(a, c, q[2], fn, 0.0f, EK_ROW | EK_SHEET_END);
			// Facing the sheet, a hull past the end meets the row's corner.
			const std::array<float, 3> &f = faces->at(q);
			const float past[2] = {q[0] + fn[0] * collide::kHullHalf, q[1] + fn[1] * collide::kHullHalf}, ffn[2] = {f[0], f[1]};
			AddEdge(q.data(), past, q[2], ffn, f[2], EK_ROW);
		}
	}

	// Edge e of a displacement on the sheet's back.
	void EdgeBuilder::AddDispBack(const WallEdge &e)
	{
		if (e.Is(EK_FLOOR | EK_SHEET_END))
		{
			return;
		}
		// Across, over or under the edge, out by the sheet's lean over a hull's height (an overhang from behind).
		float reach = HullReach(e.fn) + 1.0f + std::fabs(e.lean) * collide::kHullStanding;
		auto clearAt = [&](float back, float z, const Vector &mins, const Vector &maxs)
		{
			Vector at((e.a[0] + e.c[0]) * 0.5f - e.fn[0] * back, (e.a[1] + e.c[1]) * 0.5f - e.fn[1] * back, z);
			Ray_t ray;
			ray.Init(at, at, mins, maxs);
			CGameTrace tr;
			TraceMovement(ray, tr);
			return !tr.startsolid;
		};
		auto fits = [&](float z) { return clearAt(reach, z, HullMins(), HullMaxs()); };
		// Open just behind the edge too: a sheet laid on a wall that ends there has the wall's edge.
		auto open = [&](float z) { return clearAt(1.0f, z, vec3_origin, vec3_origin); };
		if (!(fits(e.z - collide::kHullStanding * 0.5f) || fits(e.z + 0.1f) || fits(e.z - (collide::kHullStanding + 0.1f)))
			|| !(open(e.z + 0.5f) || open(e.z - 0.5f)))
		{
			return;
		}
		const float fn[2] = {-e.fn[0], -e.fn[1]};
		// Its rows lean out from the back: bottom edges.
		bool top = e.Is(EK_TOP) && !e.Is(EK_ROW);
		AddEdge(e.a, e.c, e.z, fn, -e.lean, (top ? EK_TOP : 0u) | (e.Is(EK_ROW) ? EK_ROW : 0u), e.slope);
	}

	// A wall the sheet meets (it ends at one, or one cuts across it):
	// a hull against that wall, its side on the sheet's front, meets the sheet's rows and bottom border where they reach the wall.
	void EdgeBuilder::AddDispWallEnds(const WallEdge &e)
	{
		if (e.Is(EK_TOP | EK_FLOOR | EK_SHEET_END))
		{
			return;
		}
		const EdgeLine line(e);
		float span = line.span;
		const float (&dir)[2] = line.dir;
		for (float sgn : {1.0f, -1.0f})
		{
			float s0 = sgn > 0.0f ? 0.0f : span;
			Vector start(e.a[0] + dir[0] * s0 + e.fn[0], e.a[1] + dir[1] * s0 + e.fn[1], e.z + e.slope * s0 + 0.1f);
			Ray_t ray;
			ray.Init(start, start + Vector(dir[0], dir[1], e.slope) * (sgn * (span + 2.0f)));
			CGameTrace tr;
			TraceMovement(ray, tr);
			float wl = std::hypot(tr.plane.normal.x, tr.plane.normal.y);
			if (tr.startsolid || tr.fraction >= 1.0f || !IsWall(tr.plane.normal.z) || wl < 0.5f)
			{
				continue;
			}
			const float wn[2] = {tr.plane.normal.x / wl, tr.plane.normal.y / wl};
			// Along the wall toward the sheet's front.
			float dot = e.fn[0] * wn[0] + e.fn[1] * wn[1], t[2] = {e.fn[0] - wn[0] * dot, e.fn[1] - wn[1] * dot}, tl = std::hypot(t[0], t[1]);
			if (tl < 0.1f)
			{
				continue;
			}
			t[0] /= tl;
			t[1] /= tl;
			float reach = HullReach(t);
			float at = s0 + sgn * tr.fraction * (span + 2.0f);
			const float p[2] = {tr.endpos.x + t[0] * reach, tr.endpos.y + t[1] * reach};
			const float a[2] = {p[0] - t[0], p[1] - t[1]}, c[2] = {p[0] + t[0], p[1] + t[1]};
			AddEdge(a, c, e.z + e.slope * std::clamp(at, 0.0f, span), wn, tr.plane.normal.z / wl, EK_ROW);
		}
	}

	namespace
	{
		// The same whichever way round.
		std::array<int, 6> SideKey(const std::vector<float> &m, size_t t, int i, int j)
		{
			const float *p = &m[9 * t + 3 * i], *q = &m[9 * t + 3 * j];
			std::array<int, 6> k = {(int)std::lround(p[0] * 256.0f), (int)std::lround(p[1] * 256.0f), (int)std::lround(p[2] * 256.0f),
									(int)std::lround(q[0] * 256.0f), (int)std::lround(q[1] * 256.0f), (int)std::lround(q[2] * 256.0f)};
			if (std::lexicographical_compare(k.begin() + 3, k.end(), k.begin(), k.begin() + 3))
			{
				std::rotate(k.begin(), k.begin() + 3, k.end());
			}
			return k;
		}
	} // namespace

	void EdgeBuilder::StartMesh(ICollideable *c)
	{
		m_mesh.next = 0;
		std::vector<float> &m = m_mesh.tris;
		std::vector<Vector> &normal = m_mesh.normal;
		auto &sides = m_mesh.sides;
		BSPCollideable::Mesh(c, m);
		size_t count = m.size() / 9;
		normal.resize(count);
		sides.clear();
		for (size_t t = 0; t < count; ++t)
		{
			const float *q = &m[9 * t];
			BSPUtil::Vec3 tn = BSPUtil::TriNormal({q[0], q[1], q[2]}, {q[3], q[4], q[5]}, {q[6], q[7], q[8]});
			normal[t].Init(tn.x, tn.y, tn.z);
			for (int i = 0; i < 3; ++i)
			{
				sides.push_back({SideKey(m, t, i, (i + 1) % 3), t});
			}
		}
		std::sort(sides.begin(), sides.end());
	}

	// False when no triangle is left. c: null when the prop is gone.
	bool EdgeBuilder::MeshPart(ICollideable *c)
	{
		size_t count = c ? m_mesh.normal.size() : 0;
		if (m_mesh.next >= count)
		{
			m_mesh.normal.clear();
			return false;
		}
		for (int n = 0; n < kPart * 4 && m_mesh.next < count; ++n)
		{
			AddMeshTriangle(c, m_mesh.next++);
		}
		return true;
	}

	// Top edges of a prop mesh's wall and ramp faces:
	// a triangle side no coplanar triangle shares, third corner below; bottom edges of its wall faces likewise, third corner above.
	// Such a side may slope up to 0.3 (an arch's curve).
	// A level side two coplanar wall triangles share, the other above, is a row inside the face (ROW); a sloped one is the face's diagonal.
	// The winding isn't reliable and combined props hide faces inside:
	// the front is the side a ray meets the face from; neither side, inside.
	void EdgeBuilder::AddMeshTriangle(ICollideable *c, size_t t)
	{
		const std::vector<float> &m = m_mesh.tris;
		const std::vector<Vector> &normal = m_mesh.normal;
		const auto &sides = m_mesh.sides;
		const Vector &n = normal[t];
		float len = std::sqrt(n.x * n.x + n.y * n.y);
		if (std::fabs(n.z) >= kFloorZ || len < 0.5f)
		{
			return;
		}
		for (int i = 0; i < 3; ++i)
		{
			const float *a = &m[9 * t + 3 * i], *b = &m[9 * t + 3 * ((i + 1) % 3)], *o = &m[9 * t + 3 * ((i + 2) % 3)];
			// The third corner above: a bottom edge.
			float hl = std::hypot(b[0] - a[0], b[1] - a[1]);
			bool level = std::fabs(a[2] - b[2]) <= 0.01f;
			bool bottom = o[2] > (std::max)(a[2], b[2]) + 0.01f;
			if ((!level && (hl < 0.001f || std::fabs(b[2] - a[2]) > kMaxSlope * hl)) || (!bottom && o[2] > (std::min)(a[2], b[2]) - 0.01f))
			{
				continue;
			}
			float slope = level ? 0.0f : (b[2] - a[2]) / hl;
			bool split = false;
			std::pair<std::array<int, 6>, size_t> first = {SideKey(m, t, i, (i + 1) % 3), 0};
			for (auto it = std::lower_bound(sides.begin(), sides.end(), first); it != sides.end() && it->first == first.first; ++it)
			{
				split |= it->second != t && std::fabs(normal[it->second].Dot(n)) > 0.99f;
			}
			if ((bottom || !level) && split)
			{
				continue; // the row, from the triangle under it
			}
			float z = level ? (bottom ? (std::min)(a[2], b[2]) : (std::max)(a[2], b[2])) : a[2];
			float mz = (a[2] + b[2]) * 0.5f;
			Vector q((a[0] + b[0]) * 0.5f, (a[1] + b[1]) * 0.5f, mz + (bottom ? 1.0f : -1.0f) * (std::min)(1.0f, std::fabs(mz - o[2]) * 0.5f));
			float side = 0.0f;
			for (float s : {1.0f, -1.0f})
			{
				Ray_t ray;
				CGameTrace tr;
				ray.Init(q + n * (2.0f * s), q - n * (2.0f * s));
				BSPTrace::ClearTrace(tr);
				m_et->ClipRayToCollideable(ray, MASK_PLAYERSOLID, c, &tr);
				// This face: not another one of the prop in front of it.
				bool onFace = std::fabs(n.Dot(tr.endpos - Vector(a[0], a[1], a[2]))) < 0.1f;
				if (tr.fraction < 1.0f && !tr.startsolid && onFace && tr.plane.normal.Dot(n) * s > 0.7f)
				{
					side = s;
					break;
				}
			}
			bool ramp = IsRamp(n.z * side);
			const float fn[2] = {n.x / len * side, n.y / len * side};
			if (bottom)
			{
				if (side != 0.0f && IsWall(n.z))
				{
					AddEdge(a, b, z, fn, n.z / len * side, EK_PROP, slope);
				}
			}
			else if (split)
			{
				// A row inside the face, between coplanar triangles: a seam with the face going on above and below.
				if (side != 0.0f && IsWall(n.z))
				{
					AddEdge(a, b, z, fn, n.z / len * side, EK_PROP | EK_ROW, slope);
				}
			}
			else if (side != 0.0f && (ramp || IsWall(n.z)))
			{
				AddEdge(a, b, z, fn, n.z / len * side, EK_TOP | EK_PROP | (ramp ? EK_RAMP : 0u), slope);
			}
		}
	}
} // namespace BSPSeam
