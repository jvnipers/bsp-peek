#include "bsp_seam.h"
#include "bsp_seam_brushes.h"
#include "bsp_seam_move.h"
#include "bsp_data.h"
#include "bsp_trace.h"
#include "engine_ifaces.h"
#include "collide.h"

#include "bspflags.h"
#include "const.h"
#include "mathlib/mathlib.h"
#include "engine/ICollideable.h"
#include "engine/IEngineTrace.h"
#include "gametrace.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <iterator>
#include <memory>
#include <vector>

namespace BSPSeam
{
	using collide::HULL_HALF;

	namespace
	{
		// A box hovers only at the top of the window at speed.
		const float kCatchGaps[] = {0.0002f, 0.002f, 0.008f, 0.016f, 0.024f, 0.030f, 0.03125f, 0.0318f};
		const float kCatchHeights[] = {0.03125f, 0.03025f, 0.015625f};
		const float kCatchSpeeds[] = {2.0f, 20.0f, 100.0f, 300.0f, 700.0f, 1500.0f, 3000.0f};
		const float kCatchIn[] = {5.0f, 60.0f, -20.0f}; // away: a hull pushed off a tilted face
		// Texturebug grid: tops as shares of the tick's drop, pushes as shares of the fall speed (window gap / top to eps / (H_brush + H_hull)).
		const float kTbSpeeds[] = {150.0f, 400.0f, 1000.0f, 2500.0f};
		const float kTbTops[] = {0.25f, 0.5f, 0.75f};
		// Pushes as a fraction of the fall, and over the window's lower bound g v / o (the hull reaches the wall before its
		// top passes the edge): the upper, v (eps - g) / (H_b + H_h - o + eps), is under twice that for a tall brush.
		const float kTbPushes[] = {1e-6f, 3e-6f, 1e-5f, 3e-5f, 1e-4f, 2e-4f, 4e-4f};
		const float kTbOverLow[] = {1.05f, 1.3f, 2.0f, 4.0f};

		// The axis of an axial wall normal (box brushes are axial), -1 for another. A plugin's normal is taken within 0.001;
		// an engine plane's normal of an axial face is exact (the tests on hits compare with 1.0).
		int AxisOf(const float normal[3])
		{
			return std::fabs(normal[0]) > 0.999f ? 0 : (std::fabs(normal[1]) > 0.999f ? 1 : -1);
		}

		// Pixelwalk hull tests, each with its own list box.
		struct HullTests
		{
			MoveTrace &mt;

			bool Clear(const Vector &p)
			{
				CGameTrace tr;
				mt.RunListed(p, p, tr);
				return !tr.startsolid;
			}

			// The list 2u lower too, for the on-ground trace from where this one ends.
			void Down(const Vector &p, CGameTrace &tr)
			{
				mt.RunListed(p, Vector(p.x, p.y, p.z - 2.0f), tr, 2.0f);
			}

			// Touching a cover. Uses the last test's list.
			bool Stuck(const Vector &p)
			{
				CGameTrace tr;
				mt.Run(p, p, tr);
				return tr.startsolid;
			}

			// Stuck is no standing, though the 2u trace may hit.
			// On ground CategorizePosition traces 2u + step size instead (server.so 0x7162B0), which can pass an edge the 2u trace stops on.
			bool Stands(const Vector &p, float &groundZ)
			{
				CGameTrace tr;
				Down(p, tr);
				if (Stuck(p) || !IsFloor(tr))
				{
					return false;
				}
				Vector rest = tr.endpos;
				mt.Run(rest, rest - Vector(0.0f, 0.0f, 20.0f), tr);
				groundZ = tr.endpos.z;
				return IsFloor(tr) && tr.endpos.z > rest.z - 0.1f;
			}

			// Exactly on a face the point test and the sweeps round its distance differently: every move can stop at once.
			// drop: a drop from 2u up must land there too (a prop's face only needs the rise).
			bool Moves(const Vector &p, bool drop)
			{
				Vector up(p.x, p.y, p.z + 2.0f), down(p.x, p.y, p.z - 2.0f);
				CGameTrace tr;
				mt.RunListed(up, down, tr);
				if (drop && (!IsFloor(tr) || tr.fraction <= 0.0f))
				{
					return false;
				}
				mt.Run(p, up, tr);
				return !tr.startsolid && tr.fraction > 0.0f;
			}

			// From 1u up: a floor out there a bit higher than the strip starts a hull at its height solid.
			bool FloorOut(const Vector &p)
			{
				Vector up(p.x, p.y, p.z + 1.0f), down(p.x, p.y, p.z - 2.0f);
				CGameTrace tr;
				mt.RunListed(up, down, tr);
				return IsFloor(tr);
			}
		};

		// tr.plane.dist in world space: a brush entity's is in its model space.
		float WorldPlaneDist(const CGameTrace &tr)
		{
			IHandleEntity *hit = BSPTrace::HitEntity(tr);
			ICollideable *ent = hit ? static_cast<IServerUnknown *>(hit)->GetCollideable() : nullptr;
			return tr.plane.dist + (ent && ent->GetSolid() == SOLID_BSP ? DotProduct(tr.plane.normal, ent->GetCollisionOrigin()) : 0.0f);
		}

		// The distance of the face tr hit.
		// A displacement hit on an axis-aligned normal reports that face's coordinate as dist: the sign is off on a negative axis.
		// A vphysics hit (a prop) reports the plane through the hull's origin, far from the contact:
		// then the face is taken 1/32 behind the contact, and own is false.
		float HitDist(const CGameTrace &tr, const Vector &mins, const Vector &maxs, bool *own = nullptr)
		{
			const Vector &n = tr.plane.normal;
			float c = 0.0f;
			for (int k = 0; k < 3; ++k)
			{
				c += n[k] * (tr.endpos[k] + (n[k] > 0.0f ? mins[k] : maxs[k]));
			}
			float d = WorldPlaneDist(tr);
			bool axial = std::fabs(n.x) == 1.0f || std::fabs(n.y) == 1.0f || std::fabs(n.z) == 1.0f;
			if (tr.dispFlags && axial && std::fabs(c + d) < std::fabs(c - d))
			{
				d = -d;
			}
			bool plane = std::fabs(c - d) < 0.5f;
			if (own)
			{
				*own = plane;
			}
			return plane ? d : c - collide::DIST_EPSILON;
		}

		// The wall ok accepts, swept at z from 48u out, then from just past a hull's reach (a side wall can fill the far start).
		// listed: through the trace list, as movement traces.
		template<typename Ok>
		bool FindWall(MoveTrace &mt, const float wallPos[3], const float normal[3], float z, bool listed, Ok ok, CGameTrace &hit)
		{
			float reach = HullReach(normal);
			for (float out : {48.0f, reach + 2.0f})
			{
				Vector from(wallPos[0] + normal[0] * out, wallPos[1] + normal[1] * out, z);
				Vector to(wallPos[0] - normal[0] * 8.0f, wallPos[1] - normal[1] * 8.0f, z);
				if (listed)
				{
					mt.RunListed(from, to, hit);
				}
				else
				{
					mt.RunUnlisted(from, to, hit);
				}
				if (!hit.startsolid && hit.fraction < 1.0f && ok(hit))
				{
					return true;
				}
			}
			return false;
		}

		// On the face itself the clip takes the hull as inside, and in a coordinate-stop band (docs.femboykz.com/movement/in-depth/stuck#coordinate-stop)
		// the first float step off rounds back onto it: up to 4 steps. False (coord at the 4th) when none clears.
		template<typename Clear>
		bool FirstClearStep(float &coord, float sign, Clear clear)
		{
			for (int k = 0; k < 4; ++k)
			{
				coord = std::nextafter(coord, coord + 64.0f * sign);
				if (clear(coord))
				{
					return true;
				}
			}
			return false;
		}

		struct Arrival
		{
			Vector from, fromVel; // the arrival tick's start
			Vector origin, vel;   // its end, the hover tick's start
			float endVz;          // before the tick's last half of gravity
		};

		// The tick before the hover, pressing into the wall:
		// from one tick's travel past the seam (above it for a fall, under it for a rise) to the hover's start height at origin.
		// It must end in the window: the feet (or the head) at most 2 DIST_EPSILON from the seam, on its side.
		bool Arrive(MoveTrace &mt, const Vector &origin, const Vector &vel, float seamZ, const float normal[3], const MoveValues &values, bool head,
					Arrival &out)
		{
			float frametime = values.frametime, halfG = values.gravity * 0.5f * frametime;
			Vector v(vel.x, vel.y, vel.z + 2.0f * halfG);
			Vector p(origin.x, origin.y, origin.z - (vel.z + halfG) * frametime);
			out.from = p;
			out.fromVel = v;
			mt.ListForMove(p, &v.x, values.maxspeed, frametime);
			float add = WallAdd(mt, v, normal, values, halfG);
			v.z -= halfG;
			v.x -= normal[0] * add;
			v.y -= normal[1] * add;
			if (!AirMove(mt, p, v, frametime))
			{
				return false;
			}
			out.endVz = v.z;
			v.z -= halfG;
			float off = head ? seamZ - (p.z + mt.maxs.z) : p.z - seamZ;
			if (!(off > 0.0f && off <= 2.0f * collide::DIST_EPSILON))
			{
				return false;
			}
			out.origin = p;
			out.vel = v;
			return true;
		}

		// CategorizePosition at the arrival's end: ground within 2u unless rising faster than 140 u/s.
		bool LandsOnGround(MoveTrace &mt, const Arrival &a, const MoveValues &values)
		{
			if (a.endVz > 140.0f)
			{
				return false;
			}
			CGameTrace tr;
			mt.ListForMove(a.from, &a.fromVel.x, values.maxspeed, values.frametime);
			mt.Run(a.origin, a.origin - Vector(0.0f, 0.0f, 2.0f), tr);
			return IsFloor(tr);
		}

		// head: rising into a ceiling (normals flipped); a start whose rise meets an overhang isn't one.
		bool Caught(MoveTrace &mt, const Vector &start, const Vector &vel, const float normal[3], const MoveValues &values, bool head,
					bool &wallNonAxial)
		{
			float up = head ? -1.0f : 1.0f;
			float frametime = values.frametime, halfG = values.gravity * 0.5f * frametime;
			mt.ListForMove(start, &vel.x, values.maxspeed, frametime);

			float add = WallAdd(mt, vel, normal, values, halfG);
			Vector v(vel.x - normal[0] * add, vel.y - normal[1] * add, vel.z - halfG);
			CGameTrace tr;
			mt.Run(start, start + v * frametime, tr);
			if (tr.startsolid || tr.fraction >= 0.0001f || up * tr.plane.normal.z <= kFloorZ)
			{
				return false;
			}
			Vector moved = start, left = v;
			// The next bump can carry the hull on to a lip, and a face leaning out drops it.
			v.z = 0.0f;
			mt.Run(start, start + v * frametime, tr);
			if (!mt.surfFix && (tr.startsolid || (tr.fraction < 1.0f && up * tr.plane.normal.z < -0.001f)))
			{
				return false;
			}
			// From the normal: plane.type doesn't follow it on a box brush's or a prop's hit.
			const Vector &wn = tr.plane.normal;
			wallNonAxial = tr.fraction < 0.0001f && std::fabs(wn.x) != 1.0f && std::fabs(wn.y) != 1.0f && std::fabs(wn.z) != 1.0f;
			// A hover keeps its height: a floor at fraction 0 that isn't flat clips the hull along it, up or down,
			// and gokz-momsurffix's later bumps can move the hull off a slanted wall.
			if (!AirMove(mt, moved, left, frametime) || std::fabs(moved.z - start.z) > 0.001f)
			{
				return false;
			}
			// A head from the start: the second bump can leave an overhang.
			Vector from = head ? start : moved;
			mt.Run(from, from - Vector(0.0f, 0.0f, up * 2.0f), tr);
			return tr.startsolid || tr.fraction >= 1.0f || up * tr.plane.normal.z < kFloorZ;
		}

		// A box brush with its bottom at z and a side within slack of the face (axis, sign) that a hull at wallPos reaches along it.
		// A fall crossing that bottom in a tick that started higher, or past the box's top too, stops the same way:
		// only the bottom's own height is the seam.
		bool BoxBottomAt(int axis, float sign, float face, float slack, const float wallPos[3], float z)
		{
			int o = 1 - axis;
			float qmn[3], qmx[3];
			qmn[axis] = face - slack;
			qmx[axis] = face + slack;
			qmn[o] = wallPos[o] - HULL_HALF;
			qmx[o] = wallPos[o] + HULL_HALF;
			qmn[2] = z - 0.01f;
			qmx[2] = z + 0.01f;
			std::vector<PlacedBrush> brushes;
			SolidBrushesInBox(qmn, qmx, brushes);
			for (const PlacedBrush &pb : brushes)
			{
				float mn[3], mx[3];
				if (!BSPData::IsBoxBrush(pb.brush) || !BSPData::BrushBounds(pb.brush, mn, mx))
				{
					continue;
				}
				for (int k = 0; k < 3; ++k)
				{
					mn[k] += pb.origin[k];
					mx[k] += pb.origin[k];
				}
				if (std::fabs(mn[2] - z) > 0.01f || std::fabs((sign > 0.0f ? mx[axis] : mn[axis]) - face) > slack || mn[o] >= wallPos[o] + HULL_HALF
					|| mx[o] <= wallPos[o] - HULL_HALF)
				{
					continue;
				}
				return true;
			}
			return false;
		}

		struct TexturebugTest
		{
			MoveTrace &mt;
			const float *wallPos, *normal;
			float edgeZ;
			const MoveValues &values;
			int axis;
			float sign;
			// The last face found, and whether a box's bottom is at edgeZ on it.
			float face = NAN;
			bool boxBottom = false;

			bool Run(float info[2])
			{
				for (float vz : kTbSpeeds)
				{
					for (float top : kTbTops)
					{
						if (Tick(vz, top, info))
						{
							return true;
						}
					}
				}
				return false;
			}

			// top: the share of the tick's drop before the hull's top passes the edge.
			bool Tick(float vz, float top, float info[2])
			{
				float frametime = values.frametime, vm = vz + values.gravity * 0.5f * frametime;
				float z = edgeZ - mt.maxs.z + top * vm * frametime;
				CGameTrace hit;
				if (!FindWall(mt, wallPos, normal, z, false, [&](const CGameTrace &tr) { return tr.plane.normal[axis] * sign > 0.999f; }, hit))
				{
					return false;
				}
				bool own;
				float at = HitDist(hit, mt.mins, mt.maxs, &own) * sign;
				if (at != face)
				{
					face = at;
					boxBottom = own && BoxBottomAt(axis, sign, face, 0.01f, wallPos, edgeZ);
				}
				if (!boxBottom)
				{
					return false;
				}
				// The first clear float step off: the closest a hug gets.
				Vector start = hit.endpos;
				CGameTrace tr;
				float coord = face + HULL_HALF * sign;
				bool clear = FirstClearStep(coord, sign,
											[&](float c)
											{
												start[axis] = c;
												mt.RunUnlisted(start, start, tr);
												return !tr.startsolid;
											});
				if (!clear)
				{
					return false;
				}
				// Ground within 2u: CategorizePosition would have landed the player at the end of the tick before.
				const float fall[3] = {0.0f, 0.0f, -vz};
				mt.ListForMove(start, fall, values.maxspeed, frametime);
				mt.Run(start, start - Vector(0.0f, 0.0f, 2.0f), tr);
				if (IsFloor(tr))
				{
					return false;
				}
				float gap = (start[axis] - face) * sign - HULL_HALF;
				auto pushed = [&](float push)
				{
					// Movement builds its list box before gravity.
					const float vel[3] = {-normal[0] * push, -normal[1] * push, -vm}, listVel[3] = {vel[0], vel[1], -vz};
					mt.ListForMove(start, listVel, values.maxspeed, frametime);
					mt.Run(start, start + Vector(vel[0], vel[1], vel[2]) * frametime, tr);
					// A floor at fraction 0 above the feet is the box's top.
					float boxTop = WorldPlaneDist(tr);
					info[0] = boxTop - edgeZ;
					info[1] = gap;
					return !tr.startsolid && tr.fraction < 0.0001f && tr.plane.normal.z > kFloorZ && boxTop > start.z + 1.0f;
				};
				return std::any_of(std::begin(kTbPushes), std::end(kTbPushes), [&](float k) { return pushed(k * vm); })
					   || std::any_of(std::begin(kTbOverLow), std::end(kTbOverLow), [&](float k) { return pushed(k * gap / (top * frametime)); });
			}
		};

		struct FaceGaps
		{
			Vector f, p; // the face's normal, the hull where it hit
			bool own;    // the hit gave the face's own plane (HitDist): no prop's
			int axis;    // an axial face's, else -1. A prop's face isn't a plane movement clips exactly: taken as a slanted one.
			float sign, onFace, dist;
			double pGap, h;

			FaceGaps(const CGameTrace &hit, const MoveTrace &mt, float z) : f(hit.plane.normal), p(hit.endpos.x, hit.endpos.y, z)
			{
				dist = HitDist(hit, mt.mins, mt.maxs, &own);
				// Not plane.type: it doesn't follow the normal on a box brush's hit.
				axis = !own ? -1 : (std::fabs(f.x) == 1.0f ? 0 : (std::fabs(f.y) == 1.0f ? 1 : -1));
				sign = axis >= 0 && f[axis] < 0.0f ? -1.0f : 1.0f;
				onFace = axis >= 0 ? (dist + HULL_HALF) * sign : 0.0f;
				// A face leaning out meets the hull's top edge.
				pGap = (double)p.x * f.x + (double)p.y * f.y + (double)p.z * f.z - dist - (double)HULL_HALF * (std::fabs(f.x) + std::fabs(f.y))
					   + (std::min)(0.0, (double)mt.maxs.z * f.z);
				h = (double)f.x * f.x + (double)f.y * f.y;
			}

			Vector At(float gap) const
			{
				Vector q = p;
				if (axis >= 0)
				{
					q[axis] = onFace + sign * gap;
				}
				else
				{
					q.x = (float)(p.x + f.x * (gap - pGap) / h);
					q.y = (float)(p.y + f.y * (gap - pGap) / h);
				}
				return q;
			}
		};

		// crept: as close as a creep gets. setpos: where only a setpos stands (exactly on an axial face; on a prop, closer than a creep stops).
		// False when no gap up to 1/32u is clear, or none of a face leaning back stands.
		bool ClosestGaps(HullTests &ht, const FaceGaps &g, float &crept, float &setpos)
		{
			setpos = 0.0f;
			if (g.axis >= 0)
			{
				// None clear: the crept hull starts solid and can't stand, the exact test still runs.
				float c = g.onFace;
				FirstClearStep(c, g.sign, [&](float coord) { return ht.Clear(g.At((coord - g.onFace) * g.sign)); });
				crept = (c - g.onFace) * g.sign;
				return true;
			}
			// Two float steps past the clear boundary: closer, list traces start solid at other heights.
			float lo = 0.0f, hi = collide::DIST_EPSILON, groundZ;
			if (!ht.Clear(g.At(hi)))
			{
				return false;
			}
			for (int k = 0; k < 24 && g.At(lo) != g.At(hi); ++k)
			{
				float mid = (lo + hi) * 0.5f;
				(ht.Clear(g.At(mid)) ? hi : lo) = mid;
			}
			float c = (std::max)(std::fabs(g.p.x), std::fabs(g.p.y)), step = std::nextafter(c, 2.0f * c + 1.0f) - c;
			crept = hi + 2.0f * step;
			// Right outside a face leaning back it wins the ground trace's fraction-0 tie: from the first gap that stands.
			if (g.f.z > 0.001f && !ht.Stands(g.At(crept), groundZ))
			{
				float out = crept, last = crept;
				bool any = false;
				for (int k = 1; k <= 32 && !any; ++k)
				{
					last = out;
					out = crept + (float)k / 1024.0f;
					any = ht.Stands(g.At(out), groundZ);
				}
				if (!any)
				{
					return false;
				}
				for (int k = 0; k < 16 && g.At(last) != g.At(out); ++k)
				{
					float mid = (last + out) * 0.5f;
					(ht.Stands(g.At(mid), groundZ) ? out : last) = mid;
				}
				crept = out + 2.0f * step;
			}
			// A creep against a vphysics face stops 0.9 ε off it (docs.femboykz.com/movement/in-depth/getting-on#creep).
			if (!g.own)
			{
				setpos = crept;
				crept = (std::max)(crept, hi + 0.9f * collide::DIST_EPSILON);
			}
			return true;
		}

		// On a face leaning back, across at the edge's height.
		float StripWidth(HullTests &ht, const FaceGaps &g, float crept)
		{
			float lo = crept, hi = 1.0f, groundZ;
			for (int k = 0; k < 16 && g.At(lo) != g.At(hi); ++k)
			{
				float mid = (lo + hi) * 0.5f;
				(ht.Stands(g.At(mid), groundZ) ? lo : hi) = mid;
			}
			return g.f.z > 0.0f ? (lo - g.f.z * collide::DIST_EPSILON) / (float)std::sqrt(g.h) : lo;
		}
	} // namespace

	// A catch counts when a tick arriving at its start (Arrive) ends where it holds.
	// The exact state (feet 1/32u up, the hull 1/32u off the wall) is one height no fall lands on, though Arrive reaches it:
	// a pixelsurf holding only from there is a walk-in.
	struct CatchSearch::State
	{
		MoveTrace mt;
		float wallPos[3], normal[3];
		float seamZ;
		MoveValues values;
		bool head;

		int duck = 0;
		size_t dz = 0, gap = 0, speed = 0;
		bool haveWall = false, haveStart = false;
		CGameTrace hit;
		Vector start;
		// Hover starts at this height that don't hold: the wall stops many of the grid's arrivals at the same one.
		std::vector<std::array<Vector, 2>> missed;

		int flags = 0, walkIn = 0;
		bool speedHit[std::size(kCatchSpeeds)] = {}, walkInSpeedHit[std::size(kCatchSpeeds)] = {};
		float outStart[6] = {};

		State(IEngineTrace *et, const MoveValues &values) : mt(et, values.surfFix), values(values) {}

		void NextGap()
		{
			haveStart = false;
			speed = 0;
			if (++gap == std::size(kCatchGaps))
			{
				NextHeight();
			}
		}

		void NextHeight()
		{
			haveWall = false;
			missed.clear();
			gap = 0;
			if (++dz == std::size(kCatchHeights))
			{
				dz = 0;
				++duck;
			}
		}

		bool FindHeight()
		{
			mt.Hull(duck);
			float z = head ? seamZ - mt.maxs.z - kCatchHeights[dz] : seamZ + kCatchHeights[dz];
			haveWall = FindWall(mt, wallPos, normal, z, false, [](const CGameTrace &tr) { return std::fabs(tr.plane.normal.z) <= kFloorZ; }, hit);
			start.z = z;
			return haveWall;
		}

		bool FindStart()
		{
			float into = collide::DIST_EPSILON - kCatchGaps[gap];
			start.x = hit.endpos.x - normal[0] * into;
			start.y = hit.endpos.y - normal[1] * into;
			CGameTrace at;
			mt.RunUnlisted(start, start, at);
			haveStart = !at.startsolid;
			return haveStart;
		}

		// Whether a tick from start at sample arrives at a hover that holds; its start in p, vel.
		bool Holds(const Vector &sample, Vector &p, Vector &vel, bool &nonAxial)
		{
			Arrival a;
			if (!Arrive(mt, start, sample, seamZ, normal, values, head, a))
			{
				return false;
			}
			p = a.origin;
			vel = a.vel;
			if (std::any_of(missed.begin(), missed.end(), [&](const std::array<Vector, 2> &m) { return m[0] == p && m[1] == vel; }))
			{
				return false;
			}
			if (!BSPSeam::Caught(mt, p, vel, normal, values, head, nonAxial))
			{
				missed.push_back({p, vel});
				return false;
			}
			// Last: few get here.
			return !LandsOnGround(mt, a, values);
		}

		void TestSpeed(size_t s)
		{
			int stance = duck ? CATCH_DUCKED : CATCH_STANDING;
			if (speedHit[s] && (flags & stance))
			{
				return;
			}
			// Arrive's push stops a hull further out 1/32u off the wall too.
			bool exact = !head && dz == 0 && kCatchGaps[gap] >= collide::DIST_EPSILON;
			for (float vin : kCatchIn)
			{
				Vector sample(-normal[0] * vin, -normal[1] * vin, head ? kCatchSpeeds[s] : -kCatchSpeeds[s]);
				Vector p = start, vel = sample;
				bool nonAxial = false;
				bool held = exact ? BSPSeam::Caught(mt, start, sample, normal, values, head, nonAxial) : Holds(sample, p, vel, nonAxial);
				if (!held)
				{
					continue;
				}
				if (!flags && !(exact && walkIn))
				{
					outStart[0] = p.x;
					outStart[1] = p.y;
					outStart[2] = p.z;
					outStart[3] = vel.x;
					outStart[4] = vel.y;
					outStart[5] = vel.z;
				}
				(exact ? walkInSpeedHit : speedHit)[s] = true;
				(exact ? walkIn : flags) |= stance | (nonAxial ? CATCH_WALL_NON_AXIAL : 0);
				break;
			}
		}
	};

	CatchSearch::CatchSearch(const float wallPos[3], const float normal[3], float seamZ, const MoveValues &values, bool head)
	{
		IEngineTrace *et = EngineIfaces::EngineTrace();
		if (!et)
		{
			return;
		}
		m_state = std::make_unique<State>(et, values);
		if (!m_state->mt.lists.Valid())
		{
			m_state.reset();
			return;
		}
		std::copy(wallPos, wallPos + 3, m_state->wallPos);
		std::copy(normal, normal + 3, m_state->normal);
		m_state->seamZ = seamZ;
		m_state->head = head;
	}

	CatchSearch::~CatchSearch() = default;

	bool CatchSearch::Step()
	{
		if (!m_state || m_state->duck == 2)
		{
			return false;
		}
		State &st = *m_state;
		if (!st.haveWall && !st.FindHeight())
		{
			st.NextHeight();
		}
		else if (!st.haveStart && !st.FindStart())
		{
			st.NextGap();
		}
		else
		{
			st.TestSpeed(st.speed);
			if (++st.speed == std::size(kCatchSpeeds))
			{
				st.NextGap();
			}
		}
		return st.duck < 2;
	}

	void CatchSearch::NewFrame()
	{
		if (m_state)
		{
			m_state->mt.lists.Drop();
			m_state->missed.clear();
		}
	}

	bool CatchSearch::Caught() const
	{
		return m_state && m_state->flags != 0;
	}

	int CatchSearch::Result(float outSpeed[2], float outStart[6]) const
	{
		std::fill(outStart, outStart + 6, 0.0f);
		outSpeed[0] = outSpeed[1] = -1.0f;
		if (!m_state)
		{
			return -1;
		}
		int flags = m_state->flags ? m_state->flags : m_state->walkIn;
		if (!flags)
		{
			return 0;
		}
		const bool *speedHit = m_state->flags ? m_state->speedHit : m_state->walkInSpeedHit;
		std::copy(std::begin(m_state->outStart), std::end(m_state->outStart), outStart);
		// To the next grid speed with no catch.
		size_t first = 0, last = std::size(kCatchSpeeds) - 1;
		while (!speedHit[first])
		{
			++first;
		}
		while (!speedHit[last])
		{
			--last;
		}
		outSpeed[0] = first == 0 ? 0.0f : kCatchSpeeds[first - 1];
		outSpeed[1] = last + 1 == std::size(kCatchSpeeds) ? collide::SPEED_MAX : kCatchSpeeds[last + 1];
		return m_state->flags ? flags : flags | CATCH_WALK_IN;
	}

	int Catch(const float wallPos[3], const float normal[3], float seamZ, const MoveValues &values, bool head, float outSpeed[2], float outStart[6])
	{
		CatchSearch search(wallPos, normal, seamZ, values, head);
		while (search.Step())
		{
		}
		return search.Result(outSpeed, outStart);
	}

	int TexturebugCatch(const float wallPos[3], const float normal[3], float edgeZ, const MoveValues &values, float outInfo[2])
	{
		outInfo[0] = outInfo[1] = 0.0f;
		IEngineTrace *et = EngineIfaces::EngineTrace();
		if (!et)
		{
			return -1;
		}
		int axis = AxisOf(normal);
		if (axis < 0)
		{
			return 0;
		}
		float sign = normal[axis] > 0.0f ? 1.0f : -1.0f;
		MoveTrace mt(et);
		if (!mt.lists.Valid())
		{
			return -1;
		}
		// 48u: every face FindWall can find.
		if (!BoxBottomAt(axis, sign, wallPos[axis], 48.0f, wallPos, edgeZ))
		{
			return 0;
		}
		TexturebugTest test {mt, wallPos, normal, edgeZ, values, axis, sign};
		int flags = 0;
		for (int duck = 0; duck < 2; ++duck)
		{
			mt.Hull(duck);
			float info[2];
			if (!test.Run(info))
			{
				continue;
			}
			if (!flags)
			{
				std::copy(info, info + 2, outInfo);
			}
			flags |= duck ? CATCH_DUCKED : CATCH_STANDING;
		}
		return flags;
	}

	int PixelwalkCatch(const float wallPos[3], const float normal[3], float edgeZ, float outInfo[4])
	{
		outInfo[0] = outInfo[1] = outInfo[2] = outInfo[3] = 0.0f;
		IEngineTrace *et = EngineIfaces::EngineTrace();
		if (!et)
		{
			return -1;
		}
		Vector n(normal[0], normal[1], 0.0f);
		MoveTrace mt(et);
		if (!mt.lists.Valid())
		{
			return -1;
		}
		HullTests ht {mt};
		int creep = 0, exact = 0;
		for (int duck = 0; duck < 2; ++duck)
		{
			mt.Hull(duck);
			float z = edgeZ + collide::DIST_EPSILON;
			// The face the hull rests against, 1u up: lower, a ramp rising into the wall is in the way.
			CGameTrace hit;
			// Up to 1u behind the point (a ledge's wall); a face further out is another strip's.
			// Leaning out under ~2.6°, or back up to a ramp.
			auto resting = [&](const CGameTrace &tr)
			{
				const Vector &hn = tr.plane.normal;
				float behind = DotProduct(Vector(wallPos[0], wallPos[1], wallPos[2]), hn) - HitDist(tr, mt.mins, mt.maxs);
				return hn.x * n.x + hn.y * n.y > 0.999f * std::hypot(hn.x, hn.y) && hn.z > -0.045f && hn.z < kFloorZ && behind > -0.1f
					   && behind < 1.0f;
			};
			if (!FindWall(mt, wallPos, normal, z + 1.0f, true, resting, hit))
			{
				continue;
			}
			const FaceGaps g(hit, mt, z);
			float creptGap, setposGap, groundZ;
			if (!ClosestGaps(ht, g, creptGap, setposGap) || ht.Stands(g.At(1.0f), groundZ) || ht.FloorOut(g.At(1.0f)))
			{
				continue;
			}
			int bit = duck ? CATCH_DUCKED : CATCH_STANDING;
			auto standsAt = [&](const Vector &at)
			{
				outInfo[1] = groundZ;
				outInfo[2] = at.x;
				outInfo[3] = at.y;
			};
			if (ht.Stands(g.At(creptGap), groundZ))
			{
				// The standing hull's origin: under an overhang the ducked one gets closer.
				if (!creep)
				{
					standsAt(g.At(creptGap));
				}
				creep |= bit;
				outInfo[0] = (std::max)(outInfo[0], StripWidth(ht, g, creptGap));
			}
			else if ((g.axis >= 0 || !g.own) && !creep && ht.Stands(g.At(setposGap), groundZ) && ht.Moves(g.At(setposGap), g.own))
			{
				if (!exact)
				{
					standsAt(g.At(setposGap));
				}
				exact |= bit;
			}
		}
		return creep ? creep : (exact ? exact | CATCH_EXACT : 0);
	}

	// Clear of the end's corner.
	constexpr float kEndSlide = HULL_HALF + 1.0f;

	int PixelwalkEnd(const float endPos[3], const float normal[3], const float along[2], float edgeZ, float outInfo[4])
	{
		outInfo[0] = outInfo[1] = outInfo[2] = outInfo[3] = 0.0f;
		IEngineTrace *et = EngineIfaces::EngineTrace();
		if (!et)
		{
			return -1;
		}
		int axis = AxisOf(normal);
		if (axis < 0)
		{
			return 0;
		}
		float sign = normal[axis] > 0.0f ? 1.0f : -1.0f, z = edgeZ + collide::DIST_EPSILON;
		MoveTrace mt(et);
		if (!mt.lists.Valid())
		{
			return -1;
		}
		HullTests ht {mt};
		int flags = 0;
		for (int duck = 0; duck < 2; ++duck)
		{
			mt.Hull(duck);
			const float in[3] = {endPos[0] + along[0] * kEndSlide, endPos[1] + along[1] * kEndSlide, z};
			CGameTrace hit;
			if (!FindWall(mt, in, normal, z, true, [&](const CGameTrace &tr) { return tr.plane.normal[axis] * sign > 0.999f; }, hit))
			{
				continue;
			}
			bool own;
			float dist = HitDist(hit, mt.mins, mt.maxs, &own);
			if (!own || std::fabs((endPos[axis] - dist * sign) * sign) > 0.1f)
			{
				continue;
			}
			float onFace = dist * sign + HULL_HALF * sign;
			auto origin = [&](float s, float gap)
			{
				Vector q(endPos[0] + along[0] * s, endPos[1] + along[1] * s, z);
				q[axis] = onFace + sign * gap;
				return q;
			};
			// Held: on ground or stuck; inside: stuck. Both only grow from off the end along the edge.
			auto stuckOr = [&](float s, bool ground)
			{
				CGameTrace tr;
				ht.Down(origin(s, 0.0f), tr);
				return tr.startsolid || ht.Stuck(origin(s, 0.0f)) || (ground && IsFloor(tr));
			};
			auto held = [&](float s) { return stuckOr(s, true); };
			auto inside = [&](float s) { return stuckOr(s, false); };
			if (held(-kEndSlide) || !inside(kEndSlide))
			{
				continue;
			}
			// The first s where test holds; a midpoint landing on an end's origin counts as that end.
			auto bisect = [&](auto test)
			{
				float a = -kEndSlide, b = kEndSlide;
				for (int k = 0; k < 24; ++k)
				{
					float m = (a + b) * 0.5f;
					Vector at = origin(m, 0.0f);
					bool holds = at == origin(a, 0.0f) ? false : (at == origin(b, 0.0f) || test(m));
					(holds ? b : a) = m;
				}
				return b;
			};
			float sa = bisect(held), sb = bisect(inside);
			if (sb <= sa)
			{
				continue;
			}
			float mid = (sa + sb) * 0.5f, groundZ;
			// As PixelwalkCatch's exact class: stands, a drop from 2u up lands, a 2u rise moves.
			bool stands = ht.Stands(origin(mid, 0.0f), groundZ) && ht.Moves(origin(mid, 0.0f), true);
			// Not a floor 1u into the wall either (the top past the cover), nor 1u out.
			CGameTrace tin;
			ht.Down(origin(mid, -1.0f), tin);
			bool floorOut = ht.FloorOut(origin(mid, 1.0f));
			if (!stands || IsFloor(tin) || floorOut)
			{
				continue;
			}
			if (!flags)
			{
				// The standing hull's strip where both stand.
				Vector m = origin(mid, 0.0f);
				outInfo[0] = sb - sa;
				outInfo[1] = groundZ;
				outInfo[2] = m.x;
				outInfo[3] = m.y;
			}
			flags |= duck ? CATCH_DUCKED : CATCH_STANDING;
		}
		return flags ? flags | CATCH_EXACT : 0;
	}

	bool SideWallAt(const float wallPos[3], const float normal[3], float z)
	{
		IEngineTrace *et = EngineIfaces::EngineTrace();
		if (!et)
		{
			return false;
		}
		float out = HullReach(normal) + 0.1f;
		Vector hull(wallPos[0] + normal[0] * out, wallPos[1] + normal[1] * out, z);
		Ray_t ray;
		ray.Init(hull, hull, HullMins(), HullMaxs(1.0f));
		MovementFilter filter;
		CGameTrace tr;
		et->TraceRay(ray, MASK_PLAYERSOLID, &filter, &tr);
		return tr.startsolid;
	}
} // namespace BSPSeam
