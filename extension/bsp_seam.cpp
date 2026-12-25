#include "bsp_seam.h"
#include "bsp_seam_filter.h"
#include "bsp_data.h"
#include "bsp_disp.h"
#include "bsp_props.h"
#include "bsp_util.h"
#include "engine_ifaces.h"
#include "collide.h"

#include "bspflags.h"
#include "const.h"
#include "mathlib/mathlib.h"
#include "engine/ICollideable.h"
#include "engine/IEngineTrace.h"
#include "engine/IStaticPropMgr.h"
#include "gametrace.h"
#include "tier1/utlvector.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstring>
#include <iterator>
#include <vector>

namespace BSPSeam
{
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
		// Movement pads its list box (MovementListBox): a brush only touching the hull's box is in it.
		const Vector kListPad(18.0f, 18.0f, 18.0f);

		// Owns its trace list (null if the engine gave none). The standing hull until Hull(true).
		struct MoveTrace
		{
			IEngineTrace *et;
			ITraceListData *list;
			MovementFilter filter;
			Vector mins {-16.0f, -16.0f, 0.0f}, maxs {16.0f, 16.0f, 72.0f};
			// gokz-momsurffix replaces TryPlayerMove (AirMove).
			bool surfFix;

			explicit MoveTrace(IEngineTrace *engineTrace, bool surfFix = false)
				: et(engineTrace), list(engineTrace->AllocTraceListData()), surfFix(surfFix)
			{
			}

			MoveTrace(const MoveTrace &) = delete;
			MoveTrace &operator=(const MoveTrace &) = delete;

			~MoveTrace()
			{
				if (list)
				{
					et->FreeTraceListData(list);
				}
			}

			void Hull(bool ducked)
			{
				maxs.z = ducked ? 54.0f : 72.0f;
			}

			// boxMins, boxMaxs: another box than the hull's.
			void Run(const Vector &from, const Vector &to, CGameTrace &tr, const Vector *boxMins = nullptr, const Vector *boxMaxs = nullptr)
			{
				Ray_t ray;
				ray.Init(from, to, boxMins ? *boxMins : mins, boxMaxs ? *boxMaxs : maxs);
				tr.fraction = 1.0f;
				tr.startsolid = false;
				tr.allsolid = false;
				if (list->CanTraceRay(ray))
				{
					et->TraceRayAgainstLeafAndEntityList(ray, list, MASK_PLAYERSOLID, &filter, &tr);
				}
				else
				{
					et->TraceRay(ray, MASK_PLAYERSOLID, &filter, &tr);
				}
			}

			// The list movement sets up for a tick from origin at vel (MovementListBox).
			void ListForMove(const Vector &origin, const float vel[3], float maxspeed, float frametime)
			{
				const float o[3] = {origin.x, origin.y, origin.z};
				float mn[3], mx[3];
				collide::MovementListBox(o, vel, maxspeed, frametime, collide::STEP_SIZE, mn, mx);
				et->SetupLeafAndEntityListBox(Vector(mn[0], mn[1], mn[2]), Vector(mx[0], mx[1], mx[2]), list);
			}

			// Run with the list box around the sweep, padded as movement pads it, reaching extraDown lower too.
			void RunListed(const Vector &from, const Vector &to, CGameTrace &tr, float extraDown = 0.0f)
			{
				Vector lo, hi;
				VectorMin(from, to, lo);
				VectorMax(from, to, hi);
				lo.z -= extraDown;
				et->SetupLeafAndEntityListBox(lo + mins - kListPad, hi + maxs + kListPad, list);
				Run(from, to, tr);
			}
		};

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
				if (Stuck(p) || tr.startsolid || tr.fraction >= 1.0f || tr.plane.normal.z < 0.7f)
				{
					return false;
				}
				Vector rest = tr.endpos;
				mt.Run(rest, rest - Vector(0.0f, 0.0f, 20.0f), tr);
				groundZ = tr.endpos.z;
				return !tr.startsolid && tr.fraction < 1.0f && tr.plane.normal.z >= 0.7f && tr.endpos.z > rest.z - 0.1f;
			}

			// Exactly on a face the point test and the sweeps round its distance differently: every move can stop at once.
			// drop: a drop from 2u up must land there too (a prop's face only needs the rise).
			bool Moves(const Vector &p, bool drop)
			{
				Vector up(p.x, p.y, p.z + 2.0f), down(p.x, p.y, p.z - 2.0f);
				CGameTrace tr;
				mt.RunListed(up, down, tr);
				if (drop && (tr.startsolid || tr.fraction <= 0.0f || tr.fraction >= 1.0f || tr.plane.normal.z < 0.7f))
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
				return !tr.startsolid && tr.fraction < 1.0f && tr.plane.normal.z >= 0.7f;
			}
		};

		// A displacement hit on an axis-aligned normal reports that face's coordinate as dist: the sign is off on a negative axis.
		// A vphysics hit (a prop) reports the plane through the hull's origin,
		// far from the contact: then the face is taken 1/32 behind the contact, and own is false.
		// tr.plane.dist in world space: a brush entity's is in its model space.
		float WorldPlaneDist(const CGameTrace &tr)
		{
			IHandleEntity *hit = reinterpret_cast<IHandleEntity *>(tr.m_pEnt);
			bool prop = !hit || EngineIfaces::IsStaticProp(hit);
			ICollideable *ent = prop ? nullptr : static_cast<IServerUnknown *>(hit)->GetCollideable();
			return tr.plane.dist + (ent && ent->GetSolid() == SOLID_BSP ? DotProduct(tr.plane.normal, ent->GetCollisionOrigin()) : 0.0f);
		}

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
			return plane ? d : c - 0.03125f;
		}

		// The wall ok accepts, swept at z from 48u out, then from just past a hull's reach (a side wall can fill the far start).
		// listed: through the trace list, as movement traces.
		template<typename Ok>
		bool FindWall(MoveTrace &mt, const float wallPos[3], const float normal[3], float z, bool listed, Ok ok, CGameTrace &hit)
		{
			float reach = 16.0f * (std::fabs(normal[0]) + std::fabs(normal[1]));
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
					Ray_t ray;
					ray.Init(from, to, mt.mins, mt.maxs);
					mt.et->TraceRay(ray, MASK_PLAYERSOLID, &mt.filter, &hit);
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

		// AirAccelerate's step for this hull: ducked, the input is 0.34 of it;
		// CategorizePosition leaves friction 0.25 after a rise of 140 u/s or less, and the last tick moved at vz + halfG.
		float AirScale(const MoveTrace &mt, float vz, float halfG)
		{
			return (mt.maxs.z < 72.0f ? 0.34f : 1.0f) * ((vz + halfG > 0.0f && vz + halfG <= 140.0f) ? 0.25f : 1.0f);
		}

		// ClipVelocity (server.so 0x7081C0), overbounce 1.
		Vector ClipVelocity(const Vector &in, const Vector &n)
		{
			Vector out = in - n * DotProduct(in, n);
			float adjust = DotProduct(out, n);
			if (adjust < 0.0f)
			{
				out -= n * (std::min)(adjust, -collide::DIST_EPSILON);
			}
			return out;
		}

		// TryPlayerMove (server.so 0x70C600) in the air, sv_bounce 0: planes collect while the hull doesn't move; one clips,
		// several clip until one fits them all, else two slide along their crease and more stop it. False if it starts solid.
		bool VanillaAirMove(MoveTrace &mt, Vector &origin, Vector &vel, float frametime)
		{
			const int kMaxPlanes = 5;
			Vector planes[kMaxPlanes], original = vel, primal = vel;
			int numPlanes = 0;
			float timeLeft = frametime, allFraction = 0.0f;
			CGameTrace tr;
			for (int bump = 0; bump < 4 && vel.Length() != 0.0f; ++bump)
			{
				mt.Run(origin, origin + vel * timeLeft, tr);
				if (tr.startsolid)
				{
					return false;
				}
				float fraction = (tr.fraction > 0.0f && tr.fraction < 0.0001f) ? 0.0f : tr.fraction;
				allFraction += fraction;
				if (fraction == 1.0f)
				{
					// A sweep can end stuck in a displacement's triangles: the move stops.
					Vector end = tr.endpos;
					mt.Run(end, end, tr);
					if (tr.startsolid || tr.fraction != 1.0f)
					{
						vel.Init();
						break;
					}
					origin = end;
					break;
				}
				if (fraction > 0.0f)
				{
					origin = tr.endpos;
					original = vel;
					numPlanes = 0;
				}
				Vector n = tr.plane.normal;
				if (std::fabs(n.z) < 0.0001f)
				{
					n.z = 0.0f;
				}
				timeLeft -= timeLeft * fraction;
				if (numPlanes >= kMaxPlanes)
				{
					vel.Init();
					break;
				}
				planes[numPlanes++] = n;
				if (numPlanes == 1)
				{
					vel = original = ClipVelocity(original, planes[0]);
					continue;
				}
				int i, j;
				for (i = 0; i < numPlanes; ++i)
				{
					vel = ClipVelocity(original, planes[i]);
					for (j = 0; j < numPlanes && (j == i || DotProduct(vel, planes[j]) >= 0.0f); ++j)
					{
					}
					if (j == numPlanes)
					{
						break;
					}
				}
				if (i == numPlanes)
				{
					if (numPlanes != 2)
					{
						vel.Init();
						break;
					}
					Vector crease = CrossProduct(planes[0], planes[1]);
					crease *= 1.0f / (crease.Length() + FLT_EPSILON);
					vel = crease * DotProduct(vel, crease);
				}
				// Turned against the move it began with: stop, as in a sloping corner.
				if (DotProduct(primal, vel) <= 0.0f)
				{
					vel.Init();
					break;
				}
			}
			if (allFraction == 0.0f)
			{
				vel.Init();
			}
			return true;
		}

		bool NearZero(const Vector &v)
		{
			return std::fabs(v.x) <= FLT_EPSILON && std::fabs(v.y) <= FLT_EPSILON && std::fabs(v.z) <= FLT_EPSILON;
		}

		bool InUnit(const Vector &v)
		{
			return std::fabs(v.x) <= 1.0f && std::fabs(v.y) <= 1.0f && std::fabs(v.z) <= 1.0f;
		}

		// gokz-momsurffix's IsValidMovementTrace: plane.type as the plugin reads it, though it doesn't follow the normal on box brushes.
		bool SurfFixValid(MoveTrace &mt, const CGameTrace &pm, const Vector &n)
		{
			if (pm.allsolid || pm.startsolid || (std::fabs(pm.fraction) <= FLT_EPSILON && pm.plane.type >= PLANE_Z && n.z < 0.7f) || !InUnit(n))
			{
				return false;
			}
			CGameTrace stuck;
			mt.Run(pm.endpos, pm.endpos, stuck);
			return !stuck.startsolid && std::fabs(stuck.fraction - 1.0f) <= FLT_EPSILON;
		}

		// Its stuck-on-ramp retrace: 27 boxes around the move, the normals of those that hit summed. False when none is found.
		bool SurfFixRampPlane(MoveTrace &mt, const Vector &fixedOrigin, const Vector &end, int bump, Vector &plane)
		{
			const float retrace = collide::DIST_EPSILON;
			const float offsets[3] = {bump * 2.0f * -retrace, 0.0f, bump * 2.0f * retrace};
			plane.Init();
			int found = 0;
			CGameTrace tr;
			for (int i = 0; i < 27; ++i)
			{
				Vector offset(offsets[i / 9], offsets[(i / 3) % 3], offsets[i % 3]), mins, maxs;
				for (int k = 0; k < 3; ++k)
				{
					float low = offset[k] * 0.5f, high = offset[k] * 0.5f;
					if (offset[k] > 0.0f)
					{
						low /= 2.0f;
					}
					if (offset[k] < 0.0f)
					{
						high /= 2.0f;
					}
					mins[k] = mt.mins[k] - low;
					maxs[k] = mt.maxs[k] + high;
				}
				mt.Run(fixedOrigin + offset, end - offset, tr, &mins, &maxs);
				if (InUnit(tr.plane.normal) && tr.fraction > 0.0f && tr.fraction < 1.0f && !tr.startsolid)
				{
					++found;
					plane += tr.plane.normal;
				}
			}
			if (!found || NearZero(plane))
			{
				return false;
			}
			VectorNormalize(plane);
			return true;
		}

		// gokz-momsurffix's TryPlayerMove in the air (GOKZ's version), sv_bounce 0; GOTAS's SurfFixMove, checked on the server.
		// False if it starts solid.
		bool SurfFixAirMove(MoveTrace &mt, Vector &origin, Vector &vel, float frametime)
		{
			const int kMaxPlanes = 5, kBumps = 8;
			Vector planes[kMaxPlanes], original = vel, primal = vel, fixedOrigin = origin;
			Vector validPlane(0.0f, 0.0f, 0.0f), end(0.0f, 0.0f, 0.0f), pmNormal(0.0f, 0.0f, 0.0f);
			CGameTrace pm;
			float timeLeft = frametime, allFraction = 0.0f;
			int numPlanes = 0;
			bool stuckOnRamp = false, hasValidPlane = false;
			for (int bump = 0; bump < kBumps && vel.LengthSqr() != 0.0f; ++bump)
			{
				if (stuckOnRamp)
				{
					if (!hasValidPlane)
					{
						if (!NearZero(pmNormal) && validPlane != pmNormal)
						{
							validPlane = pmNormal;
							hasValidPlane = true;
						}
						else
						{
							for (int i = numPlanes - 1; i >= 0; --i)
							{
								if (!NearZero(planes[i]) && InUnit(planes[i]) && validPlane != planes[i])
								{
									validPlane = planes[i];
									hasValidPlane = true;
									break;
								}
							}
						}
					}
					if (hasValidPlane)
					{
						vel = original = ClipVelocity(vel, validPlane);
					}
					else if ((vel.z < -6.25f || vel.z > 0.0f) && SurfFixRampPlane(mt, fixedOrigin, end, bump, validPlane))
					{
						hasValidPlane = true;
						continue;
					}
					if (!hasValidPlane)
					{
						stuckOnRamp = false;
						continue;
					}
					fixedOrigin += validPlane * collide::DIST_EPSILON;
				}
				end = fixedOrigin + vel * timeLeft;
				if (stuckOnRamp)
				{
					mt.Run(fixedOrigin, end, pm);
					pmNormal = validPlane;
				}
				else
				{
					mt.Run(origin, end, pm);
					pmNormal = pm.plane.normal;
					if (bump == 0 && pm.startsolid)
					{
						return false;
					}
				}
				if (bump > 0 && !SurfFixValid(mt, pm, pmNormal))
				{
					hasValidPlane = false;
					stuckOnRamp = true;
					continue;
				}
				if (pm.fraction > 0.0f)
				{
					if (bump == 0 && pm.fraction == 1.0f)
					{
						CGameTrace stuck;
						mt.Run(pm.endpos, pm.endpos, stuck);
						if (stuck.startsolid || stuck.fraction != 1.0f)
						{
							hasValidPlane = false;
							stuckOnRamp = true;
							continue;
						}
					}
					hasValidPlane = false;
					stuckOnRamp = false;
					original = vel;
					origin = fixedOrigin = pm.endpos;
					allFraction += pm.fraction;
					numPlanes = 0;
				}
				if (std::fabs(pm.fraction - 1.0f) <= FLT_EPSILON)
				{
					break;
				}
				timeLeft -= timeLeft * pm.fraction;
				if (numPlanes >= kMaxPlanes)
				{
					vel.Init();
					break;
				}
				planes[numPlanes++] = pmNormal;
				int i, j;
				for (i = 0; i < numPlanes; ++i)
				{
					vel = ClipVelocity(original, planes[i]);
					for (j = 0; j < numPlanes && (j == i || DotProduct(vel, planes[j]) >= 0.0f); ++j)
					{
					}
					if (j == numPlanes)
					{
						break;
					}
				}
				if (i == numPlanes)
				{
					if (numPlanes != 2)
					{
						vel.Init();
						break;
					}
					if (std::fabs(planes[0].x - planes[1].x) <= FLT_EPSILON && std::fabs(planes[0].y - planes[1].y) <= FLT_EPSILON
						&& std::fabs(planes[0].z - planes[1].z) <= FLT_EPSILON)
					{
						vel.x = original.x + planes[0].x * 2.0f;
						vel.y = original.y + planes[0].y * 2.0f;
						break;
					}
					Vector crease = CrossProduct(planes[0], planes[1]);
					VectorNormalize(crease);
					vel = crease * DotProduct(vel, crease);
				}
				if (DotProduct(vel, primal) <= 0.0f)
				{
					vel.Init();
					break;
				}
			}
			if (std::fabs(allFraction) <= FLT_EPSILON)
			{
				vel.Init();
			}
			return true;
		}

		bool AirMove(MoveTrace &mt, Vector &origin, Vector &vel, float frametime)
		{
			return mt.surfFix ? SurfFixAirMove(mt, origin, vel, frametime) : VanillaAirMove(mt, origin, vel, frametime);
		}

		// AirAccelerate's add along the wish into the wall: 30 u/s at most, the hull's step at a time.
		float WallAdd(const MoveTrace &mt, const Vector &vel, const float normal[3], float frametime, float halfG, float airaccelerate,
					  float maxspeed)
		{
			float vin = -(vel.x * normal[0] + vel.y * normal[1]);
			return (std::min)((std::max)(30.0f - vin, 0.0f), airaccelerate * maxspeed * frametime * AirScale(mt, vel.z, halfG));
		}

		// The tick before the hover, pressing into the wall:
		// from one tick's travel past the seam (above it for a fall, under it for a rise) to the hover's start height at origin.
		// In: the hover tick's start (origin, vel). Out: where the arrival ends, which must be off the ground and in the window:
		// the feet (or the head) at most 2 DIST_EPSILON from the seam, on its side.
		bool Arrive(MoveTrace &mt, Vector &origin, Vector &vel, float seamZ, const float normal[3], float frametime, float halfG, float airaccelerate,
					float maxspeed, bool head)
		{
			Vector v(vel.x, vel.y, vel.z + 2.0f * halfG);
			Vector p(origin.x, origin.y, origin.z - (vel.z + halfG) * frametime);
			mt.ListForMove(p, &v.x, maxspeed, frametime);
			float add = WallAdd(mt, v, normal, frametime, halfG, airaccelerate, maxspeed);
			v.z -= halfG;
			v.x -= normal[0] * add;
			v.y -= normal[1] * add;
			if (!AirMove(mt, p, v, frametime))
			{
				return false;
			}
			// CategorizePosition: ground within 2u unless rising faster than 140 u/s.
			CGameTrace tr;
			if (v.z <= 140.0f)
			{
				mt.Run(p, p - Vector(0.0f, 0.0f, 2.0f), tr);
				if (!tr.startsolid && tr.fraction < 1.0f && tr.plane.normal.z >= 0.7f)
				{
					return false;
				}
			}
			v.z -= halfG;
			float off = head ? seamZ - (p.z + mt.maxs.z) : p.z - seamZ;
			if (!(off > 0.0f && off <= 2.0f * collide::DIST_EPSILON))
			{
				return false;
			}
			origin = p;
			vel = v;
			return true;
		}

		// head: rising into a ceiling (normals flipped); a start whose rise meets an overhang isn't one.
		bool Caught(MoveTrace &mt, const Vector &start, const Vector &vel, const float normal[3], float frametime, float gravity, float airaccelerate,
					float maxspeed, bool head, bool &wallNonAxial)
		{
			float up = head ? -1.0f : 1.0f;
			mt.ListForMove(start, &vel.x, maxspeed, frametime);

			float halfG = gravity * 0.5f * frametime;
			float add = WallAdd(mt, vel, normal, frametime, halfG, airaccelerate, maxspeed);
			Vector v(vel.x - normal[0] * add, vel.y - normal[1] * add, vel.z - halfG);
			CGameTrace tr;
			mt.Run(start, start + v * frametime, tr);
			if (tr.startsolid || tr.fraction >= 0.0001f || up * tr.plane.normal.z <= 0.7f)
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
			return tr.startsolid || tr.fraction >= 1.0f || up * tr.plane.normal.z < 0.7f;
		}

		// Heights where c's collision changes inside the box mn..mx: its bounds (a vcollide's box stands 0.25 off its surface),
		// its collision mesh's corners, and a brush entity's brushes' tops and bottoms at its origin.
		void AddBounds(ICollideable *c, const float mn[3], const float mx[3], std::vector<float> &zs)
		{
			// World-space boxes of model-space ones: a turned entity's box turns with it.
			const matrix3x4_t &xf = c->CollisionToWorldTransform();
			Vector lo, hi;
			TransformAABB(xf, c->OBBMins(), c->OBBMaxs(), lo, hi);
			zs.insert(zs.end(), {hi.z, hi.z - 0.25f, lo.z, lo.z + 0.25f});
			int model = EngineIfaces::BrushModelIndex(c->GetCollisionModel());
			if (c->GetSolid() == SOLID_BSP && model >= 0)
			{
				std::vector<int> brushes;
				BSPData::ModelBrushes(model, brushes);
				for (int b : brushes)
				{
					float bmn[3], bmx[3];
					if (!BSPData::BrushBounds(b, bmn, bmx) || !(BSPData::BrushContents(b) & MASK_PLAYERSOLID))
					{
						continue;
					}
					TransformAABB(xf, Vector(bmn[0], bmn[1], bmn[2]), Vector(bmx[0], bmx[1], bmx[2]), lo, hi);
					if (lo.x <= mx[0] && hi.x >= mn[0] && lo.y <= mx[1] && hi.y >= mn[1])
					{
						zs.insert(zs.end(), {lo.z, hi.z});
					}
				}
				return;
			}
			std::vector<float> mesh;
			BSPProps::CollisionMesh(c, mesh);
			// Corners of triangles reaching over the box.
			for (size_t t = 0; t + 8 < mesh.size(); t += 9)
			{
				const float *v = &mesh[t];
				if ((std::max)({v[0], v[3], v[6]}) < mn[0] || (std::min)({v[0], v[3], v[6]}) > mx[0] || (std::max)({v[1], v[4], v[7]}) < mn[1]
					|| (std::min)({v[1], v[4], v[7]}) > mx[1])
				{
					continue;
				}
				zs.insert(zs.end(), {v[2], v[5], v[8]});
			}
		}

		// A brush entity's brushes are in model space: placed at its collision origin.
		struct PlacedBrush
		{
			int brush;
			Vector origin;
		};

		// Player-solid brushes touching mn..mx: the world's and unturned solid brush entities' (AddBounds gives turned ones' heights).
		void SolidBrushesInBox(const float mn[3], const float mx[3], std::vector<PlacedBrush> &out)
		{
			out.clear();
			std::vector<int> brushes;
			BSPData::WorldBrushesInBox(mn, mx, MASK_PLAYERSOLID, brushes);
			for (int b : brushes)
			{
				out.push_back({b, Vector(0.0f, 0.0f, 0.0f)});
			}
			if (!EngineIfaces::EngineTrace())
			{
				return;
			}
			auto brushEntities = MovementEntities(Vector(mn[0], mn[1], mn[2]), Vector(mx[0], mx[1], mx[2]),
												  [](IHandleEntity *, ICollideable *c) { return c->GetSolid() == SOLID_BSP; });
			for (ICollideable *c : brushEntities)
			{
				int model = EngineIfaces::BrushModelIndex(c->GetCollisionModel());
				const QAngle &a = c->GetCollisionAngles();
				if (model < 0 || a.x != 0.0f || a.y != 0.0f || a.z != 0.0f)
				{
					continue;
				}
				const Vector &o = c->GetCollisionOrigin();
				brushes.clear();
				BSPData::ModelBrushes(model, brushes);
				for (int b : brushes)
				{
					float bmn[3], bmx[3];
					if (!(BSPData::BrushContents(b) & MASK_PLAYERSOLID) || !BSPData::BrushBounds(b, bmn, bmx))
					{
						continue;
					}
					for (int k = 0; k < 3; ++k)
					{
						bmn[k] += o[k];
						bmx[k] += o[k];
					}
					if (BSPUtil::BoxesOverlap(bmn, bmx, mn, mx))
					{
						out.push_back({b, o});
					}
				}
			}
		}

		// A box brush with its bottom at z and a side on the face (axis, sign) that a hull at wallPos reaches along it.
		// A fall crossing that bottom in a tick that started higher, or past the box's top too, stops the same way:
		// only the bottom's own height is the seam.
		bool BoxBottomAt(int axis, float sign, float face, const float wallPos[3], float z)
		{
			int o = 1 - axis;
			float qmn[3], qmx[3];
			qmn[axis] = face - 0.01f;
			qmx[axis] = face + 0.01f;
			qmn[o] = wallPos[o] - 16.0f;
			qmx[o] = wallPos[o] + 16.0f;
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
				if (std::fabs(mn[2] - z) > 0.01f || std::fabs((sign > 0.0f ? mx[axis] : mn[axis]) - face) > 0.01f || mn[o] >= wallPos[o] + 16.0f
					|| mx[o] <= wallPos[o] - 16.0f)
				{
					continue;
				}
				return true;
			}
			return false;
		}
	} // namespace

	// A catch counts when a tick arriving at its start (Arrive) ends where it holds.
	// The exact state (feet 1/32u up, the hull 1/32u off the wall) is one height no fall lands on, though Arrive reaches it:
	// a pixelsurf holding only from there is a walk-in.
	struct CatchSearch::State
	{
		MoveTrace mt;
		float wallPos[3], normal[3];
		float seamZ, frametime, gravity, airaccelerate, maxspeed;
		bool head;

		int duck = 0;
		size_t dz = 0, gap = 0, speed = 0;
		bool haveWall = false, haveStart = false;
		CGameTrace hit;
		Vector start;

		int flags = 0, walkIn = 0;
		bool speedHit[std::size(kCatchSpeeds)] = {}, walkInSpeedHit[std::size(kCatchSpeeds)] = {};
		float outStart[6] = {};

		State(IEngineTrace *et, bool surfFix) : mt(et, surfFix) {}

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
			haveWall = FindWall(mt, wallPos, normal, z, false, [](const CGameTrace &tr) { return std::fabs(tr.plane.normal.z) <= 0.7f; }, hit);
			start.z = z;
			return haveWall;
		}

		bool FindStart()
		{
			float into = 0.03125f - kCatchGaps[gap];
			start.x = hit.endpos.x - normal[0] * into;
			start.y = hit.endpos.y - normal[1] * into;
			CGameTrace at;
			Ray_t ray;
			ray.Init(start, start, mt.mins, mt.maxs);
			mt.et->TraceRay(ray, MASK_PLAYERSOLID, &mt.filter, &at);
			haveStart = !at.startsolid;
			return haveStart;
		}

		void TestSpeed(size_t s)
		{
			int stance = duck ? CATCH_DUCKED : CATCH_STANDING;
			if (speedHit[s] && (flags & stance))
			{
				return;
			}
			// Arrive's push stops a hull further out 1/32u off the wall too.
			bool exact = !head && dz == 0 && kCatchGaps[gap] >= 0.03125f;
			float halfG = gravity * 0.5f * frametime;
			for (float vin : kCatchIn)
			{
				Vector sample(-normal[0] * vin, -normal[1] * vin, head ? kCatchSpeeds[s] : -kCatchSpeeds[s]);
				Vector p = start, vel = sample;
				bool nonAxial = false;
				bool held = exact ? Caught(mt, start, sample, normal, frametime, gravity, airaccelerate, maxspeed, head, nonAxial)
								  : Arrive(mt, p, vel, seamZ, normal, frametime, halfG, airaccelerate, maxspeed, head)
										&& Caught(mt, p, vel, normal, frametime, gravity, airaccelerate, maxspeed, head, nonAxial);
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

	CatchSearch::CatchSearch(const float wallPos[3], const float normal[3], float seamZ, float frametime, float gravity, float airaccelerate,
							 float maxspeed, bool head, bool surfFix)
	{
		IEngineTrace *et = EngineIfaces::EngineTrace();
		if (!et)
		{
			return;
		}
		m_state = std::make_unique<State>(et, surfFix);
		if (!m_state->mt.list)
		{
			m_state.reset();
			return;
		}
		std::copy(wallPos, wallPos + 3, m_state->wallPos);
		std::copy(normal, normal + 3, m_state->normal);
		m_state->seamZ = seamZ;
		m_state->frametime = frametime;
		m_state->gravity = gravity;
		m_state->airaccelerate = airaccelerate;
		m_state->maxspeed = maxspeed;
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

	int Catch(const float wallPos[3], const float normal[3], float seamZ, float frametime, float gravity, float airaccelerate, float maxspeed,
			  float outSpeed[2], float outStart[6], bool head, bool surfFix)
	{
		CatchSearch search(wallPos, normal, seamZ, frametime, gravity, airaccelerate, maxspeed, head, surfFix);
		while (search.Step())
		{
		}
		return search.Result(outSpeed, outStart);
	}

	int TexturebugCatch(const float wallPos[3], const float normal[3], float edgeZ, float frametime, float gravity, float maxspeed, float outInfo[2])
	{
		outInfo[0] = 0.0f;
		outInfo[1] = 0.0f;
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
		int flags = 0;
		float halfG = gravity * 0.5f * frametime;
		MoveTrace mt(et);
		if (!mt.list)
		{
			return -1;
		}
		float boxFace = NAN;
		bool boxBottom = false;
		for (int duck = 0; duck < 2; ++duck)
		{
			mt.Hull(duck);
			bool caught = false;
			for (float vz : kTbSpeeds)
			{
				float vm = vz + halfG;
				for (float top : kTbTops)
				{
					float z = edgeZ - mt.maxs.z + top * vm * frametime;
					CGameTrace hit;
					if (!FindWall(mt, wallPos, normal, z, false, [&](const CGameTrace &tr) { return tr.plane.normal[axis] * sign > 0.999f; }, hit))
					{
						continue;
					}
					bool own;
					float face = HitDist(hit, mt.mins, mt.maxs, &own) * sign;
					if (face != boxFace)
					{
						boxFace = face;
						boxBottom = own && BoxBottomAt(axis, sign, face, wallPos, edgeZ);
					}
					if (!boxBottom)
					{
						continue;
					}
					// The first clear float step off: the closest a hug gets.
					Vector start = hit.endpos;
					CGameTrace at;
					float coord = face + 16.0f * sign;
					bool clear = FirstClearStep(coord, sign,
												[&](float c)
												{
													start[axis] = c;
													Ray_t still;
													still.Init(start, start, mt.mins, mt.maxs);
													et->TraceRay(still, MASK_PLAYERSOLID, &mt.filter, &at);
													return !at.startsolid;
												});
					if (!clear)
					{
						continue;
					}
					// Ground within 2u: CategorizePosition would have landed the player at the end of the tick before.
					{
						const float fall[3] = {0.0f, 0.0f, -vz};
						mt.ListForMove(start, fall, maxspeed, frametime);
						mt.Run(start, start - Vector(0.0f, 0.0f, 2.0f), at);
					}
					if (!at.startsolid && at.fraction < 1.0f && at.plane.normal.z >= 0.7f)
					{
						continue;
					}
					float gap = (start[axis] - face) * sign - 16.0f;
					float pushes[std::size(kTbPushes) + std::size(kTbOverLow)];
					size_t n = 0;
					for (float k : kTbPushes)
					{
						pushes[n++] = k * vm;
					}
					for (float k : kTbOverLow)
					{
						pushes[n++] = k * gap / (top * frametime);
					}
					for (float push : pushes)
					{
						// Movement builds its list box before gravity.
						float vel[3] = {-normal[0] * push, -normal[1] * push, -vm}, listVel[3] = {vel[0], vel[1], -vz};
						mt.ListForMove(start, listVel, maxspeed, frametime);
						CGameTrace tr;
						mt.Run(start, start + Vector(vel[0], vel[1], vel[2]) * frametime, tr);
						// A floor at fraction 0 above the feet is the box's top.
						float boxTop = WorldPlaneDist(tr);
						if (!tr.startsolid && tr.fraction < 0.0001f && tr.plane.normal.z > 0.7f && boxTop > start.z + 1.0f)
						{
							if (!flags)
							{
								outInfo[0] = boxTop - edgeZ;
								outInfo[1] = gap;
							}
							caught = true;
							break;
						}
					}
					if (caught)
					{
						break;
					}
				}
				if (caught)
				{
					break;
				}
			}
			if (caught)
			{
				flags |= duck ? CATCH_DUCKED : CATCH_STANDING;
			}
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
		if (!mt.list)
		{
			return -1;
		}
		HullTests ht {mt};
		int creep = 0, exact = 0;
		for (int duck = 0; duck < 2; ++duck)
		{
			mt.Hull(duck);
			float z = edgeZ + 0.03125f;
			// The face the hull rests against, 1u up: lower, a ramp rising into the wall is in the way.
			CGameTrace hit;
			// Up to 1u behind the point (a ledge's wall); a face further out is another strip's.
			// Leaning out under ~2.6°, or back up to a ramp.
			auto resting = [&](const CGameTrace &tr)
			{
				const Vector &hn = tr.plane.normal;
				float behind = DotProduct(Vector(wallPos[0], wallPos[1], wallPos[2]), hn) - HitDist(tr, mt.mins, mt.maxs);
				return hn.x * n.x + hn.y * n.y > 0.999f * std::hypot(hn.x, hn.y) && hn.z > -0.045f && hn.z < 0.7f && behind > -0.1f && behind < 1.0f;
			};
			if (!FindWall(mt, wallPos, normal, z + 1.0f, true, resting, hit))
			{
				continue;
			}
			// gap: the hull's nearest edge to the face's plane.
			const Vector &f = hit.plane.normal;
			// Not plane.type: it doesn't follow the normal on a box brush's hit.
			// A prop's face isn't a plane movement clips exactly: search it as a slanted one.
			bool own;
			float dist = HitDist(hit, mt.mins, mt.maxs, &own);
			int axis = !own ? -1 : (std::fabs(f.x) == 1.0f ? 0 : (std::fabs(f.y) == 1.0f ? 1 : -1));
			float sign = axis >= 0 && f[axis] < 0.0f ? -1.0f : 1.0f;
			float onFace = axis >= 0 ? (dist + 16.0f) * sign : 0.0f, groundZ;
			Vector p(hit.endpos.x, hit.endpos.y, z);
			// A face leaning out meets the hull's top edge.
			double pGap = (double)p.x * f.x + (double)p.y * f.y + (double)p.z * f.z - dist - 16.0 * (std::fabs(f.x) + std::fabs(f.y))
						  + (std::min)(0.0, (double)mt.maxs.z * f.z);
			double h = (double)f.x * f.x + (double)f.y * f.y;
			auto at = [&](float gap)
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
			};
			// setposGap: where only a setpos stands it (exactly on an axial face; on a prop, closer than a creep stops).
			float creptGap, setposGap = 0.0f;
			if (axis >= 0)
			{
				// None clear: the crept hull starts solid and can't stand, the exact test below still runs.
				float c = onFace;
				FirstClearStep(c, sign, [&](float coord) { return ht.Clear(at((coord - onFace) * sign)); });
				creptGap = (c - onFace) * sign;
			}
			else
			{
				// Two float steps past the clear boundary: closer, list traces start solid at other heights.
				float lo = 0.0f, hi = 0.03125f;
				if (!ht.Clear(at(hi)))
				{
					continue;
				}
				for (int k = 0; k < 24 && at(lo) != at(hi); ++k)
				{
					float mid = (lo + hi) * 0.5f;
					(ht.Clear(at(mid)) ? hi : lo) = mid;
				}
				float c = (std::max)(std::fabs(p.x), std::fabs(p.y)), step = std::nextafter(c, 2.0f * c + 1.0f) - c;
				creptGap = hi + 2.0f * step;
				// Right outside a face leaning back it wins the ground trace's fraction-0 tie: from the first gap that stands.
				if (f.z > 0.001f && !ht.Stands(at(creptGap), groundZ))
				{
					float out = creptGap, last = creptGap;
					bool any = false;
					for (int k = 1; k <= 32 && !any; ++k)
					{
						last = out;
						out = creptGap + k / 1024.0f;
						any = ht.Stands(at(out), groundZ);
					}
					if (!any)
					{
						continue;
					}
					for (int k = 0; k < 16 && at(last) != at(out); ++k)
					{
						float mid = (last + out) * 0.5f;
						(ht.Stands(at(mid), groundZ) ? out : last) = mid;
					}
					creptGap = out + 2.0f * step;
				}
				// A creep against a vphysics face stops 0.9 ε off it (docs.femboykz.com/movement/in-depth/getting-on#creep).
				if (!own)
				{
					setposGap = creptGap;
					creptGap = (std::max)(creptGap, hi + 0.9f * 0.03125f);
				}
			}
			Vector crept = at(creptGap);
			int bit = duck ? CATCH_DUCKED : CATCH_STANDING;
			if (ht.Stands(at(1.0f), groundZ) || ht.FloorOut(at(1.0f)))
			{
				continue;
			}
			if (ht.Stands(crept, groundZ))
			{
				// The standing hull's origin: under an overhang the ducked one gets closer.
				if (!creep)
				{
					outInfo[1] = groundZ;
					outInfo[2] = crept.x;
					outInfo[3] = crept.y;
				}
				creep |= bit;
				float lo = creptGap, hi = 1.0f;
				for (int k = 0; k < 16 && at(lo) != at(hi); ++k)
				{
					float mid = (lo + hi) * 0.5f, g;
					(ht.Stands(at(mid), g) ? lo : hi) = mid;
				}
				// On a face leaning back, across at the edge's height.
				outInfo[0] = (std::max)(outInfo[0], f.z > 0.0f ? (lo - f.z * 0.03125f) / (float)std::sqrt(h) : lo);
			}
			else if ((axis >= 0 || !own) && !creep && ht.Stands(at(setposGap), groundZ) && ht.Moves(at(setposGap), own))
			{
				if (!exact)
				{
					Vector on = at(setposGap);
					outInfo[1] = groundZ;
					outInfo[2] = on.x;
					outInfo[3] = on.y;
				}
				exact |= bit;
			}
		}
		return creep ? creep : (exact ? exact | CATCH_EXACT : 0);
	}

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
		float sign = normal[axis] > 0.0f ? 1.0f : -1.0f, z = edgeZ + 0.03125f;
		MoveTrace mt(et);
		if (!mt.list)
		{
			return -1;
		}
		HullTests ht {mt};
		int flags = 0;
		for (int duck = 0; duck < 2; ++duck)
		{
			mt.Hull(duck);
			const float in[3] = {endPos[0] + along[0] * 17.0f, endPos[1] + along[1] * 17.0f, z};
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
			float onFace = dist * sign + 16.0f * sign;
			auto origin = [&](float s, float gap)
			{
				Vector q(endPos[0] + along[0] * s, endPos[1] + along[1] * s, z);
				q[axis] = onFace + sign * gap;
				return q;
			};
			// Held: on ground or stuck; inside: stuck. Both only grow from off the end along the edge.
			auto held = [&](float s)
			{
				CGameTrace tr;
				ht.Down(origin(s, 0.0f), tr);
				return tr.startsolid || ht.Stuck(origin(s, 0.0f)) || (tr.fraction < 1.0f && tr.plane.normal.z >= 0.7f);
			};
			auto inside = [&](float s)
			{
				CGameTrace tr;
				ht.Down(origin(s, 0.0f), tr);
				return tr.startsolid || ht.Stuck(origin(s, 0.0f));
			};
			if (held(-17.0f) || !inside(17.0f))
			{
				continue;
			}
			// The first s where test holds; a midpoint landing on an end's origin counts as that end.
			auto bisect = [&](auto test)
			{
				float a = -17.0f, b = 17.0f;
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
			bool floorIn = !tin.startsolid && tin.fraction < 1.0f && tin.plane.normal.z >= 0.7f;
			bool floorOut = ht.FloorOut(origin(mid, 1.0f));
			if (!stands || floorIn || floorOut)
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

	namespace
	{
		// A box whose XY holds the sample and whose top (bottom) is at seamZ, within kSeamSlack, is the lower (upper) one, the first of each.
		// True once both are found.
		bool SeamPairMatch(const float mn[3], const float mx[3], const float samplePos[3], float seamZ, int i, int &outLower, int &outUpper)
		{
			if (samplePos[0] < mn[0] - kSeamSlack || samplePos[0] > mx[0] + kSeamSlack || samplePos[1] < mn[1] - kSeamSlack
				|| samplePos[1] > mx[1] + kSeamSlack)
			{
				return false;
			}
			float top = std::fabs(mx[2] - seamZ), bottom = std::fabs(mn[2] - seamZ);
			bool lower = top < kSeamSlack, upper = bottom < kSeamSlack;
			if (lower && upper)
			{
				// A thin brush: its nearer end only, or it would pair with itself.
				lower = top <= bottom;
				upper = !lower;
			}
			if (lower && outLower < 0)
			{
				outLower = i;
			}
			if (upper && outUpper < 0)
			{
				outUpper = i;
			}
			return outLower >= 0 && outUpper >= 0;
		}

		// The world's player-solid brushes that can match, in brush order: a box a little wider than the match, which rounds differently.
		void SeamPairBrushes(const float samplePos[3], float seamZ, std::vector<int> &out)
		{
			const float pad = 2.0f * kSeamSlack;
			const float mn[3] = {samplePos[0] - pad, samplePos[1] - pad, seamZ - pad}, mx[3] = {samplePos[0] + pad, samplePos[1] + pad, seamZ + pad};
			BSPData::WorldBrushesInBox(mn, mx, MASK_PLAYERSOLID, out);
		}
	} // namespace

	bool FindBrushPairAtSeam(const float samplePos[3], float seamZ, int &outLower, int &outUpper)
	{
		outLower = outUpper = -1;
		std::vector<int> brushes;
		SeamPairBrushes(samplePos, seamZ, brushes);
		for (int b : brushes)
		{
			float mn[3], mx[3];
			if (BSPData::BrushBounds(b, mn, mx) && SeamPairMatch(mn, mx, samplePos, seamZ, b, outLower, outUpper))
			{
				return true;
			}
		}
		return false;
	}

	bool FindBoxBrushPairAtSeam(const float samplePos[3], float seamZ, int &outLower, int &outUpper)
	{
		outLower = outUpper = -1;
		std::vector<int> brushes;
		SeamPairBrushes(samplePos, seamZ, brushes);
		for (int b : brushes)
		{
			int box = BSPData::BoxIndexForBrush(b);
			float mn[3], mx[3];
			if (box >= 0 && BSPData::BoxBrushBounds(box, mn, mx) && SeamPairMatch(mn, mx, samplePos, seamZ, box, outLower, outUpper))
			{
				return true;
			}
		}
		return false;
	}

	bool LeafBrushPairAtSeam(const float samplePos[3], float seamZ, int &outLower, int &outUpper, int &outLeaf, int &outLowerPos, int &outUpperPos)
	{
		outLeaf = outLowerPos = outUpperPos = -1;
		if (!FindBrushPairAtSeam(samplePos, seamZ, outLower, outUpper))
		{
			return false;
		}
		// The leaf just below the seam, inside the lower brush.
		float leafSample[3] = {samplePos[0], samplePos[1], seamZ - 0.5f};
		outLeaf = BSPData::LeafAtPoint(leafSample);
		const uint16_t *brushes = nullptr;
		int n = BSPData::LeafBrushes(outLeaf, brushes);
		for (int i = 0; i < n; ++i)
		{
			if (brushes[i] == outLower && outLowerPos < 0)
			{
				outLowerPos = i;
			}
			if (brushes[i] == outUpper && outUpperPos < 0)
			{
				outUpperPos = i;
			}
		}
		return outLowerPos >= 0 && outUpperPos >= 0 && outLowerPos < outUpperPos;
	}

	bool SideWallAt(const float wallPos[3], const float normal[3], float z)
	{
		IEngineTrace *et = EngineIfaces::EngineTrace();
		if (!et)
		{
			return false;
		}
		float out = 16.0f * (std::fabs(normal[0]) + std::fabs(normal[1])) + 0.1f;
		Vector hull(wallPos[0] + normal[0] * out, wallPos[1] + normal[1] * out, z);
		Ray_t ray;
		ray.Init(hull, hull, Vector(-16.0f, -16.0f, 0.0f), Vector(16.0f, 16.0f, 1.0f));
		MovementFilter filter;
		CGameTrace tr;
		et->TraceRay(ray, MASK_PLAYERSOLID, &filter, &tr);
		return tr.startsolid;
	}

	void Candidates(const float wallPos[3], const float normal[3], float zMin, float zMax, std::vector<float> &out)
	{
		// Past the map the 1-unit scan below runs for ever (z + 1 == z from 2^24).
		zMin = (std::max)(zMin, -32768.0f);
		zMax = (std::min)(zMax, 32768.0f);
		std::vector<float> zs;
		float along[2] = {-normal[1], normal[0]};
		float mn[3] = {wallPos[0] - 24.0f, wallPos[1] - 24.0f, zMin};
		float mx[3] = {wallPos[0] + 24.0f, wallPos[1] + 24.0f, zMax};
		if (BSPData::Ready())
		{
			std::vector<PlacedBrush> brushes;
			SolidBrushesInBox(mn, mx, brushes);
			std::vector<float> v;
			for (const PlacedBrush &pb : brushes)
			{
				int b = pb.brush;
				const Vector &o = pb.origin;
				for (float off : {0.0f, -8.0f, 8.0f, -15.0f, 15.0f})
				{
					float top, bottom;
					float x = wallPos[0] - normal[0] * 0.25f + along[0] * off;
					float y = wallPos[1] - normal[1] * 0.25f + along[1] * off;
					if (BSPData::BrushColumnSpan(b, x - o.x, y - o.y, kSeamSlack, bottom, top))
					{
						zs.push_back(top + o.z);
						zs.push_back(bottom + o.z);
					}
				}
				// A box brush has no sides: its corners are its bounds'.
				float bmn[3], bmx[3];
				if (BSPData::IsBoxBrush(b) && BSPData::BrushBounds(b, bmn, bmx))
				{
					for (int c = 0; c < 4; ++c)
					{
						float x = ((c & 1) ? bmx[0] : bmn[0]) + o.x, y = ((c & 2) ? bmx[1] : bmn[1]) + o.y;
						if (x >= mn[0] && x <= mx[0] && y >= mn[1] && y <= mx[1])
						{
							zs.push_back(bmn[2] + o.z);
							zs.push_back(bmx[2] + o.z);
							break;
						}
					}
				}
				for (int s = 0, sides = BSPData::BrushSideCount(b); s < sides; ++s)
				{
					float n[3], d;
					if (BSPData::BrushSideBevel(b, s) || !BSPData::BrushSidePlane(b, s, n, d))
					{
						continue;
					}
					int nv = BSPData::BrushSideWinding(b, s, v);
					for (int i = 0; i < nv; ++i)
					{
						for (int k = 0; k < 3; ++k)
						{
							v[3 * i + k] += o[k];
						}
					}
					// Its corners in the box: a thin or sloped brush's edges the column misses.
					for (int i = 0; i < nv; ++i)
					{
						if (v[3 * i] >= mn[0] && v[3 * i] <= mx[0] && v[3 * i + 1] >= mn[1] && v[3 * i + 1] <= mx[1])
						{
							zs.push_back(v[3 * i + 2]);
						}
					}
					// The top of a face leaning back the way the wall faces: where the wall rises from a ramp, outside the column.
					if (n[2] <= 0.001f || n[2] >= 0.7f || n[0] * normal[0] + n[1] * normal[1] < 0.999f * std::sqrt(n[0] * n[0] + n[1] * n[1]))
					{
						continue;
					}
					float zTop = -FLT_MAX;
					for (int i = 0; i < nv; ++i)
					{
						zTop = (std::max)(zTop, v[3 * i + 2]);
					}
					if (nv >= 3)
					{
						zs.push_back(zTop);
					}
				}
			}
		}
		BSPDisp::VertexZsInBox(mn, mx, zs);

		if (EngineIfaces::EngineTrace())
		{
			Vector boxMin(mn[0], mn[1], mn[2]), boxMax(mx[0], mx[1], mx[2]);
			if (EngineIfaces::StaticPropMgr())
			{
				CUtlVector<ICollideable *> props;
				EngineIfaces::StaticPropMgr()->GetAllStaticPropsInAABB(boxMin, boxMax, &props);
				for (int i = 0; i < props.Count(); ++i)
				{
					AddBounds(props[i], mn, mx, zs);
				}
			}
			for (ICollideable *c : MovementEntities(boxMin, boxMax, [](IHandleEntity *, ICollideable *) { return true; }))
			{
				AddBounds(c, mn, mx, zs);
			}

			MovementFilter filter;
			Vector from(wallPos[0] + normal[0] * 2.0f, wallPos[1] + normal[1] * 2.0f, 0.0f);
			Vector to(wallPos[0] - normal[0] * 2.0f, wallPos[1] - normal[1] * 2.0f, 0.0f);

			struct Sample
			{
				bool hit;
				const void *ent;
				const char *surface;
				float depth;
			};

			auto probe = [&](float z)
			{
				from.z = to.z = z;
				Ray_t ray;
				ray.Init(from, to);
				CGameTrace tr;
				tr.fraction = 1.0f;
				EngineIfaces::EngineTrace()->TraceRay(ray, MASK_PLAYERSOLID, &filter, &tr);
				return Sample {tr.fraction < 1.0f, tr.m_pEnt, tr.surface.name, tr.endpos.x * normal[0] + tr.endpos.y * normal[1]};
			};
			auto same = [](const Sample &a, const Sample &b)
			{
				return a.hit == b.hit && a.ent == b.ent && (a.surface == b.surface || (a.surface && b.surface && !std::strcmp(a.surface, b.surface)))
					   && std::fabs(a.depth - b.depth) < 0.01f;
			};
			Sample last = probe(zMin);
			for (float z = zMin + 1.0f; z <= zMax; z += 1.0f)
			{
				Sample now = probe(z);
				if (!same(last, now))
				{
					float lo = z - 1.0f, hi = z;
					Sample low = last;
					// Down to neighbouring floats: the scan tests the height as found.
					for (int i = 0; i < 40; ++i)
					{
						float mid = (lo + hi) * 0.5f;
						if (mid <= lo || mid >= hi)
						{
							break;
						}
						if (same(low, probe(mid)))
						{
							lo = mid;
						}
						else
						{
							hi = mid;
						}
					}
					zs.push_back(hi);
				}
				last = now;
			}
		}

		std::sort(zs.begin(), zs.end());
		out.clear();
		for (float z : zs)
		{
			if (z < zMin || z > zMax || (!out.empty() && z - out.back() < 0.01f))
			{
				continue;
			}
			out.push_back(z);
		}
	}
} // namespace BSPSeam
