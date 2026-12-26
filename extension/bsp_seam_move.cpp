#include "bsp_seam_move.h"
#include "bsp_data.h"

#include <algorithm>
#include <cfloat>
#include <cmath>

namespace BSPSeam
{
	namespace
	{
		// AirAccelerate's step for this hull: ducked, the input is 0.34 of it;
		// CategorizePosition leaves friction 0.25 after a rise of 140 u/s or less, and the last tick moved at vz + halfG.
		float AirScale(const MoveTrace &mt, float vz, float halfG)
		{
			return (mt.maxs.z < collide::kHullStanding ? 0.34f : 1.0f) * ((vz + halfG > 0.0f && vz + halfG <= 140.0f) ? 0.25f : 1.0f);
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

		// vel: original clipped to the first plane whose clip runs into none of them. False, vel clipped to the last, when each does.
		bool ClipToPlanes(const Vector &original, const Vector *planes, int numPlanes, Vector &vel)
		{
			for (int i = 0; i < numPlanes; ++i)
			{
				vel = ClipVelocity(original, planes[i]);
				int j = 0;
				while (j < numPlanes && (j == i || DotProduct(vel, planes[j]) >= 0.0f))
				{
					++j;
				}
				if (j == numPlanes)
				{
					return true;
				}
			}
			return false;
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
				if (!ClipToPlanes(original, planes, numPlanes, vel))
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
			if (pm.allsolid || pm.startsolid || (std::fabs(pm.fraction) <= FLT_EPSILON && pm.plane.type >= PLANE_Z && n.z < kFloorZ) || !InUnit(n))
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
				if (!ClipToPlanes(original, planes, numPlanes, vel))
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
	} // namespace

	TraceLists::TraceLists(IEngineTrace *engineTrace) : m_et(engineTrace)
	{
		if (ITraceListData *data = m_et ? m_et->AllocTraceListData() : nullptr)
		{
			m_lists.push_back({data, {}});
		}
	}

	TraceLists::~TraceLists()
	{
		for (List &l : m_lists)
		{
			m_et->FreeTraceListData(l.data);
		}
	}

	ITraceListData *TraceLists::Get(const Vector &mins, const Vector &maxs)
	{
		for (size_t i = 0; i < m_used; ++i)
		{
			if (m_lists[i].range.Holds(mins.Base(), maxs.Base()))
			{
				return m_lists[i].data;
			}
		}

		constexpr size_t kMaxLists = 32;
		if (m_used == m_lists.size() && m_used < kMaxLists)
		{
			if (ITraceListData *data = m_et->AllocTraceListData())
			{
				m_lists.push_back({data, {}});
			}
		}
		List &l = m_lists[m_used < m_lists.size() ? m_used++ : m_oldest++ % m_lists.size()];

		// How much larger than the box a list may be: more entities to pass over in each trace.
		constexpr float kReach = 16.0f;
		// The engine lists entities by the 256u cells they share with the box, from its least corner's: the same cell keeps their order.
		constexpr float kCell = 256.0f, kSlack = 0.03125f;
		const collide::Bsp *bsp = BSPData::CollideBsp();
		if (bsp)
		{
			for (int k = 0; k < 3; ++k)
			{
				float cell = std::floor((mins[k] - 1.0f) / kCell) * kCell + 1.0f;
				l.range.minLo[k] = (std::max)(mins[k] - kReach, cell + kSlack);
				l.range.minHi[k] = (std::min)(mins[k] + kReach, cell + kCell - kSlack);
				l.range.maxLo[k] = maxs[k] - kReach;
				l.range.maxHi[k] = maxs[k] + kReach;
			}
			collide::NarrowToSameLeaves(*bsp, mins.Base(), maxs.Base(), l.range);
		}
		if (bsp && l.range.Holds(mins.Base(), maxs.Base()))
		{
			const float *lo = l.range.minLo, *hi = l.range.maxHi;
			m_et->SetupLeafAndEntityListBox(Vector(lo[0], lo[1], lo[2]), Vector(hi[0], hi[1], hi[2]), l.data);
		}
		else
		{
			// Holds no box: this one's list isn't used again.
			l.range = {{FLT_MAX, FLT_MAX, FLT_MAX}, {}, {}, {}};
			m_et->SetupLeafAndEntityListBox(mins, maxs, l.data);
		}
		return l.data;
	}

	bool AirMove(MoveTrace &mt, Vector &origin, Vector &vel, float frametime)
	{
		return mt.surfFix ? SurfFixAirMove(mt, origin, vel, frametime) : VanillaAirMove(mt, origin, vel, frametime);
	}

	float WallAdd(const MoveTrace &mt, const Vector &vel, const float normal[3], const MoveValues &values, float halfG)
	{
		float vin = -(vel.x * normal[0] + vel.y * normal[1]);
		return (std::min)((std::max)(30.0f - vin, 0.0f), values.airaccelerate * values.maxspeed * values.frametime * AirScale(mt, vel.z, halfG));
	}
} // namespace BSPSeam
