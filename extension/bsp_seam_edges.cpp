#include "bsp_seam_edge_builder.h"
#include "bsp_collideable.h"
#include "bsp_data.h"
#include "bsp_disp.h"
#include "bsp_props.h"
#include "bsp_trace.h"
#include "engine_ifaces.h"
#include "sm_host.h"

#include "bspflags.h"
#include "engine/IEngineTrace.h"
#include "gametrace.h"

#include <chrono>
#include <memory>

namespace BSPSeam
{
	namespace
	{
		// Finished builds by spacing, for the map.
		std::map<float, EdgePoints> s_edgePoints;
		// Spacings asked for while another's build runs, built next in turn.
		std::vector<float> s_waiting;

		// Flush: within 1/4u of where the face would be at p (expect, for a leaning face), facing the same way. World first:
		// displacements are world. A box, not a ray: it meets a vphysics model where movement does, a ray meets the brush.
		// back: how far behind where it would be the nearest face facing the same way is, unchanged if none.
		int Continuation(const float p[3], const float fn[2], float expect, float *back = nullptr)
		{
			const float h = 0.0625f;
			Vector from(p[0] + fn[0], p[1] + fn[1], p[2]), to(p[0] - fn[0], p[1] - fn[1], p[2]);
			Ray_t ray;
			ray.Init(from, to, Vector(-h, -h, -h), Vector(h, h, h));

			// A face met from outside, turned as this one, and how far in front of p it is.
			struct Met
			{
				bool facing;
				float depth;
			};

			auto measure = [&](const CGameTrace &tr)
			{
				return Met {tr.fraction < 1.0f && !tr.startsolid && tr.plane.normal.x * fn[0] + tr.plane.normal.y * fn[1] > 0.9f,
							(tr.endpos.x - p[0]) * fn[0] + (tr.endpos.y - p[1]) * fn[1] - h * (std::fabs(fn[0]) + std::fabs(fn[1]))};
			};
			auto flush = [&](const Met &m) { return m.facing && std::fabs(m.depth - expect) < 0.25f; };
			CGameTrace tw;
			BSPTrace::RayWorld(ray, MASK_PLAYERSOLID, false, tw);
			Met inWorld = measure(tw);
			if (back && inWorld.facing)
			{
				*back = expect - inWorld.depth;
			}
			if (flush(inWorld))
			{
				return EDGE_CONTINUES | (tw.dispFlags ? EDGE_NONWORLD : 0);
			}
			CGameTrace tm;
			TraceMovement(ray, tm);
			Met inMovement = measure(tm);
			// A prop or entity face in front of the world's (or with none behind) gives back too.
			if (back && inMovement.facing && (!inWorld.facing || tm.fraction < tw.fraction))
			{
				*back = expect - inMovement.depth;
			}
			return flush(inMovement) ? (EDGE_CONTINUES | EDGE_NONWORLD) : 0;
		}

		// Faces on one plane share it: up units above e (a leaning face moves in going up).
		std::tuple<int, int, int> PlaneKey(const WallEdge &e, float up = 0.0f)
		{
			return FaceKey(e.fn, e.fn[0] * e.a[0] + e.fn[1] * e.a[1] - e.lean * up);
		}

		// Height to 1/2u, flat normal to 1/250.
		std::array<int, 3> NearKey(float z, float fx, float fy)
		{
			return {(int)std::lround(z * 2.0f), (int)std::lround(fx * 250.0f), (int)std::lround(fy * 250.0f)};
		}

		std::unique_ptr<EdgeBuilder> s_build;

		// Nothing flush above the top edge: a hull over it, closing the last 1u to the face's plane,
		// can still meet something that holds it (the plane starting again higher up, an overhang), as a pixelsurf's wall.
		bool Resumes(const WallEdge &e, const float p[3], float ez)
		{
			float reach = HullReach(e.fn);
			Vector from(p[0] + e.fn[0] * (reach + 1.0f), p[1] + e.fn[1] * (reach + 1.0f), ez + 0.1f);
			// On to 0.5u past the plane: a face on it stops the hull 1/32u short.
			Vector to(p[0] + e.fn[0] * (reach - 0.5f), p[1] + e.fn[1] * (reach - 0.5f), ez + 0.1f);
			Ray_t hull;
			hull.Init(from, to, HullMins(), HullMaxs());
			CGameTrace th;
			TraceMovement(hull, th);
			return th.startsolid || th.fraction < 1.0f;
		}

		struct EdgeHeights
		{
			float z[4];
			int count = 0;

			void Add(float at)
			{
				if (std::none_of(z, z + count, [at](float o) { return std::fabs(o - at) < 1.0f / 64.0f; }))
				{
					z[count++] = at;
				}
			}
		};

		// Where a hull meets e at `at` units along it: a displacement row needn't be level.
		EdgeHeights HeightsAt(const WallEdge &e, const EdgeLine &line, float at, bool first, bool last)
		{
			// On an axial face the hull meets it across its whole width, standing on its highest point there and meeting its lowest
			// with its head: both; else only the corner nearest the face meets it, off the point.
			bool axial = std::fabs(e.fn[0]) > 0.999f || std::fabs(e.fn[1]) > 0.999f;
			float corner = -collide::kHullHalf * ((e.fn[0] > 0.0f ? line.dir[0] : -line.dir[0]) + (e.fn[1] > 0.0f ? line.dir[1] : -line.dir[1]));
			float lo = axial ? at - collide::kHullHalf : at + corner, hi = axial ? at + collide::kHullHalf : at + corner;
			float zlo = e.z + e.slope * std::clamp(lo, 0.0f, line.span), zhi = e.z + e.slope * std::clamp(hi, 0.0f, line.span);
			EdgeHeights zs;
			zs.Add(axial && std::fabs(zhi - zlo) < 1.0f / 64.0f ? e.z + e.slope * at : zlo);
			zs.Add(zhi);
			// And its corners' heights at its ends: a hull over the end, or past it, meets the corner.
			if (e.slope != 0.0f && first)
			{
				zs.Add(e.z);
			}
			if (e.slope != 0.0f && last)
			{
				zs.Add(e.z + e.slope * line.span);
			}
			return zs;
		}
	} // namespace

	// EDGE_* bits, -1 for no point. endBits: an END point's there, 0 for none.
	int EdgeBuilder::PointBits(const WallEdge &e, const float p[3], float ez, float past, bool ownAbove, bool hair, int &endBits) const
	{
		endBits = 0;
		// Solid in front, just past the edge: a floor or ceiling meets the face here.
		Vector front(p[0] + e.fn[0], p[1] + e.fn[1], p[2]);
		if (m_et->GetPointContents(front, MASK_PLAYERSOLID) & MASK_PLAYERSOLID)
		{
			return -1;
		}
		int bits = (e.Is(EK_TOP) ? EDGE_TOP : 0) | (e.Is(EK_ROW) ? EDGE_ROW : 0);
		if (e.Is(EK_SHEET_END))
		{
			// The sheet goes on above and below, edge-on: no face for a probe to meet.
			return bits | EDGE_CONTINUES | EDGE_NONWORLD;
		}
		if (e.Is(EK_RAMP))
		{
			return bits | EDGE_RAMP;
		}
		if (e.Is(EK_FLOOR))
		{
			// A wall flush above it or set back under 1u.
			float back = 0.0f;
			bool wall = (Continuation(p, e.fn, 0.0f, &back) & EDGE_CONTINUES) || (back > 0.0f && back < 1.0f);
			return wall ? bits | EDGE_LEDGE : -1;
		}
		if (e.shrunk)
		{
			// A bottom edge gets no pixelsurf test: the floor under it is lower, and has a top edge of its own.
			if (!e.Is(EK_TOP))
			{
				return bits;
			}
			// Its own floor carries the seam, with any face flush above: a world brush's bottom edge is higher.
			bits |= Continuation(p, e.fn, -e.lean * past);
			if (bits & EDGE_CONTINUES)
			{
				return bits;
			}
			return Resumes(e, p, ez) ? bits | EDGE_RESUMES : -1;
		}
		float back = 0.0f;
		bits |= Continuation(p, e.fn, -e.lean * past, &back);
		// A face below under 1u tall: a covered top's seam is this edge's.
		if (!e.Is(EK_TOP) && !(bits & EDGE_CONTINUES))
		{
			const float q[3] = {p[0], p[1], ez - 0.25f};
			bits |= Continuation(q, e.fn, e.lean * 0.25f);
		}
		if (hair)
		{
			bits = (bits & ~(EDGE_CONTINUES | EDGE_NONWORLD)) | EDGE_LEDGE;
		}
		if (!e.Is(EK_TOP))
		{
			return bits;
		}
		// A ledge: the face above set back 0.25 to 1u.
		if (!(bits & EDGE_CONTINUES) && back > 0.25f && back < 1.0f)
		{
			bits |= EDGE_LEDGE;
		}
		if (!e.Is(EK_PROP) && !(bits & EDGE_CONTINUES) && Resumes(e, p, ez))
		{
			bits |= EDGE_RESUMES;
		}
		// A covered top edge's ends (exact pixelwalks), before the skip: the cover's bottom edge carrying the seam has other ends.
		if (!e.Is(EK_PROP) && (bits & EDGE_CONTINUES))
		{
			endBits = bits | EDGE_END;
		}
		// A wall leaning back holds like a ramp, whatever is above (a brush on its own bevel).
		// Under its own bottom edge, which has the pixelsurf, only as a ramp.
		if ((e.lean > 0.001f || e.Is(EK_OUT_BELOW)) && !(bits & EDGE_LEDGE))
		{
			bits |= EDGE_RAMP;
			if (ownAbove && !(bits & EDGE_NONWORLD))
			{
				bits &= ~EDGE_CONTINUES;
			}
		}
		// Under a world face only inside it, the brush above reaching lower: else that brush's bottom edge has the seam.
		if (!(bits & (EDGE_NONWORLD | EDGE_LEDGE | EDGE_RAMP | EDGE_RESUMES)) && (ownAbove || !(bits & EDGE_CONTINUES)))
		{
			return -1;
		}
		return bits;
	}

	void EdgeBuilder::SampleAt(const Span &span, int k)
	{
		const WallEdge &e = m_edges[m_sampled];
		const EdgeLine line(e);
		const float (&dir)[2] = line.dir;
		const float s0 = span.s0, s1 = span.s1;
		const int samples = span.samples;
		// Above a shrunk top edge a shrunk brush starts up to 1u higher.
		float past = e.Is(EK_TOP) ? (e.shrunk ? 1.5f : 1.0f) : -1.0f;
		float c0 = s0 + (s1 - s0) * (float)k / (float)samples, c1 = s0 + (s1 - s0) * (float)(k + 1) / (float)samples, at = (c0 + c1) * 0.5f;
		const bool atEnd[2] = {k == 0 && s0 <= 0.001f, k == samples - 1 && std::fabs(s1 - line.span) <= 0.001f};
		const EdgeHeights zs = HeightsAt(e, line, at, atEnd[0], atEnd[1]);
		for (int zi = 0; zi < zs.count; ++zi)
		{
			float ez = zs.z[zi];
			const float p[3] = {e.a[0] + dir[0] * at, e.a[1] + dir[1] * at, ez + past};
			int endBits, bits = PointBits(e, p, ez, past, span.ownAbove, span.hair, endBits);
			for (int end = 0; end < 2 && zi == 0 && endBits; ++end)
			{
				if (!(m_sampledEnds & (1 << end)) || !atEnd[end])
				{
					continue;
				}
				const float *q = end ? e.c : e.a;
				float in = end ? -1.0f : 1.0f;
				m_ends.push_back({{q[0], q[1], e.z},
								  {e.fn[0], e.fn[1]},
								  (float)m_sampled,
								  (float)endBits,
								  {q[0], q[1]},
								  {q[0] + dir[0] * in, q[1] + dir[1] * in}});
			}
			if (bits < 0)
			{
				continue;
			}
			m_points.Add({{p[0], p[1], ez},
						  {e.fn[0], e.fn[1]},
						  (float)m_sampled,
						  (float)bits,
						  {e.a[0] + dir[0] * c0, e.a[1] + dir[1] * c0},
						  {e.a[0] + dir[0] * c1, e.a[1] + dir[1] * c1}});
		}
	}

	void EdgeBuilder::AddEdge(const float a[2], const float c[2], float z, const float fn[2], float lean, unsigned kind, float slope)
	{
		if ((c[0] - a[0]) * (c[0] - a[0]) + (c[1] - a[1]) * (c[1] - a[1]) < 1.0f)
		{
			return;
		}
		m_edges.push_back({{a[0], a[1]}, {c[0], c[1]}, z, {fn[0], fn[1]}, lean, kind, slope, false});
	}

	namespace
	{
		std::array<int, 3> EndKey(const float q[2], float z, float off = 0.0f)
		{
			return {(int)std::lround((q[0] + off) * 16.0f), (int)std::lround((q[1] + off) * 16.0f), (int)std::lround((z + off) * 16.0f)};
		}

		template<typename Map>
		void FindKey(const Map &map, const typename Map::key_type &key, std::vector<int> &found)
		{
			auto it = map.find(key);
			if (it != map.end())
			{
				found.insert(found.end(), it->second.begin(), it->second.end());
			}
		}

		// Under every key from lo to hi.
		void FindKeys(const std::map<std::array<int, 3>, std::vector<int>> &map, const std::array<int, 3> &lo, const std::array<int, 3> &hi,
					  std::vector<int> &found)
		{
			for (int x = lo[0]; x <= hi[0]; ++x)
			{
				for (int y = lo[1]; y <= hi[1]; ++y)
				{
					for (int z = lo[2]; z <= hi[2]; ++z)
					{
						FindKey(map, {x, y, z}, found);
					}
				}
			}
		}
	} // namespace

	// One entity of the running entity phase, false when none is left.
	template<typename F>
	bool EdgeBuilder::NextEntity(F &&edges)
	{
		if (m_next >= (int)m_ents.size())
		{
			return false;
		}
		if (ICollideable *c = SMHost::RefCollideable(m_ents[m_next++]))
		{
			edges(c);
		}
		return true;
	}

	int EdgeBuilder::EndsAt(int i) const
	{
		const WallEdge &e = m_edges[i];
		const EdgeLine line(e);
		int ends = 3;
		for (int end = 0; end < 2 && e.Is(EK_TOP); ++end)
		{
			// A corner on a bucket boundary splits on vertex noise.
			const float *corner = end ? e.c : e.a;
			std::vector<int> there;
			FindKeys(m_topEnds, EndKey(corner, e.z, -0.01f), EndKey(corner, e.z, 0.01f), there);
			for (int j : there)
			{
				const WallEdge &t = m_edges[j];
				if (j == i || t.fn[0] * e.fn[0] + t.fn[1] * e.fn[1] <= 0.999f)
				{
					continue;
				}
				// Only one that goes on past the end: an overlapping or duplicate brush ending there too doesn't.
				for (const float *q : {t.a, t.c})
				{
					float along = (q[0] - e.a[0]) * line.dir[0] + (q[1] - e.a[1]) * line.dir[1];
					if (end ? along > line.span + 0.5f : along < -0.5f)
					{
						ends &= ~(1 << end);
					}
				}
			}
		}
		return ends;
	}

	// Edges near e's plane at its height, a shrunk top edge's up to 1u above it.
	std::vector<int> EdgeBuilder::FacesAt(const WallEdge &e) const
	{
		std::vector<int> found;
		if (e.shrunk)
		{
			// 0.49 to 1.01u above it: on a leaning plane, under the keys of that whole stretch.
			auto lo = PlaneKey(e, 0.49f);
			int d0 = std::get<2>(lo), d1 = std::get<2>(PlaneKey(e, 1.01f));
			// One bucket either side: a distance on a bucket boundary splits on vertex noise.
			for (int d = (std::min)(d0, d1) - 1; d <= (std::max)(d0, d1) + 1; ++d)
			{
				FindKey(m_onPlane, std::make_tuple(std::get<0>(lo), std::get<1>(lo), d), found);
			}
			return found;
		}
		FindKeys(m_nearBy, NearKey(e.z - 0.01f, e.fn[0] - 0.002f, e.fn[1] - 0.002f), NearKey(e.z + 0.01f, e.fn[0] + 0.002f, e.fn[1] + 0.002f), found);
		return found;
	}

	// A face on e's plane crossing its height: a pillar through a trim.
	void EdgeBuilder::CutAtCrossings(const WallEdge &e, const EdgeLine &line, std::vector<float> &cuts) const
	{
		// A key's neighbours too: a normal or distance on a bucket boundary splits on vertex noise.
		float de = FaceDist(e.fn, e.lean, e.a[0], e.a[1], e.z);
		auto key = FaceKey(e.fn, de);
		for (int nb = 0; nb < 27; ++nb)
		{
			auto crossing = m_wallFaces.find({std::get<0>(key) + nb % 3 - 1, std::get<1>(key) + nb / 3 % 3 - 1, std::get<2>(key) + nb / 9 - 1});
			if (crossing == m_wallFaces.end())
			{
				continue;
			}
			for (const WallFace &f : crossing->second)
			{
				if (f.zMin > e.z - 0.01f || f.zMax < e.z + 0.01f || std::fabs(f.fn[0] - e.fn[0]) >= 0.001f || std::fabs(f.fn[1] - e.fn[1]) >= 0.001f
					|| std::fabs(f.d - de) >= 1.0f / 64.0f)
				{
					continue;
				}
				for (size_t k = 0; k < f.w.size(); ++k)
				{
					const Vector &p = f.w[k], &q = f.w[(k + 1) % f.w.size()];
					if (p.z == q.z || (p.z - e.z) * (q.z - e.z) > 0.0f)
					{
						continue;
					}
					Vector x = p + (q - p) * ((e.z - p.z) / (q.z - p.z));
					float at = (x.x - e.a[0]) * line.dir[0] + (x.y - e.a[1]) * line.dir[1];
					if (at > 0.5f && at < line.span - 0.5f)
					{
						cuts.push_back(at);
					}
				}
			}
		}
	}

	// A flush face can cover only part of a seam edge, a few units at its end:
	// cut the edge where those faces start and end, so even a short flush stretch gets a point of its own.
	// A bottom edge's are top edges at its height, a top edge's bottom edges, a shrunk top edge's bottom edges up to 1u above it.
	// Not floor or ramp edges: no wall face of the plane.
	void EdgeBuilder::StartSampling(int i)
	{
		const WallEdge &e = m_edges[i];
		const EdgeLine line(e);
		float span = line.span;
		const float (&dir)[2] = line.dir;
		std::vector<float> cuts = {0.0f, span};
		std::vector<std::array<float, 4>> above; // t's ends along e; how far e stands in front at each
		m_sampled = i;
		m_sampledEnds = EndsAt(i);
		m_sample = 0;
		if (e.Is(EK_TOP) || !e.shrunk)
		{
			for (int j : FacesAt(e))
			{
				const WallEdge &t = m_edges[j];
				float up = t.z - e.z;
				if (std::fabs(t.fn[0] - e.fn[0]) > 0.002f || std::fabs(t.fn[1] - e.fn[1]) > 0.002f || t.Is(EK_TOP) == e.Is(EK_TOP)
					|| t.Is(EK_FLOOR | EK_RAMP) || (e.shrunk ? up < 0.49f || up > 1.01f : std::fabs(up) > 0.01f))
				{
					continue;
				}
				// How far e stands in front of t's face at e's height, at t's ends: t's normal can be a little off e's.
				float at[2], front[2];
				for (int k = 0; k < 2; ++k)
				{
					const float *q = k ? t.c : t.a;
					at[k] = (q[0] - e.a[0]) * dir[0] + (q[1] - e.a[1]) * dir[1];
					front[k] = (e.a[0] - q[0]) * e.fn[0] + (e.a[1] - q[1]) * e.fn[1] - t.lean * up;
				}
				auto frontAt = [&](float s) { return front[0] + (front[1] - front[0]) * (s - at[0]) / (at[1] - at[0]); };
				float from = (std::max)(0.0f, (std::min)(at[0], at[1])), to = (std::min)(span, (std::max)(at[0], at[1]));
				if (!e.shrunk && (std::fabs(frontAt(from)) > 0.015625f || std::fabs(frontAt(to)) > 0.015625f))
				{
					continue;
				}
				for (int k = 0; k < 2; ++k)
				{
					if (at[k] > 0.5f && at[k] < span - 0.5f)
					{
						cuts.push_back(at[k]);
					}
				}
				if (e.Is(EK_TOP))
				{
					above.push_back({at[0], at[1], front[0], front[1]});
				}
			}
			CutAtCrossings(e, line, cuts);
			std::sort(cuts.begin(), cuts.end());
		}
		// Out past it by more than the vertices' float noise: a ledge thinner than the plane key's 1/64u.
		float noise = FloatNoise((std::max)({std::fabs(e.a[0]), std::fabs(e.a[1]), std::fabs(e.c[0]), std::fabs(e.c[1])}));
		for (size_t k = 0; k + 1 < cuts.size(); ++k)
		{
			if (cuts[k + 1] - cuts[k] >= 0.5f)
			{
				float mid = (cuts[k] + cuts[k + 1]) * 0.5f;
				bool ownAbove = false, hair = false;
				for (const auto &r : above)
				{
					if ((std::min)(r[0], r[1]) <= mid && mid <= (std::max)(r[0], r[1]))
					{
						(r[2] + (r[3] - r[2]) * (mid - r[0]) / (r[1] - r[0]) > noise ? hair : ownAbove) = true;
					}
				}
				int samples = (std::max)(1, (int)std::lround((cuts[k + 1] - cuts[k]) / m_spacing));
				m_spans.push_back({cuts[k], cuts[k + 1], samples, ownAbove || e.Is(EK_PROP), hair && !ownAbove});
			}
		}
		std::reverse(m_spans.begin(), m_spans.end());
	}

	namespace
	{
		// False when it was empty.
		template<typename Map>
		bool FreeSome(Map &map)
		{
			bool any = !map.empty();
			for (int n = 0; n < 256 && !map.empty(); ++n)
			{
				map.erase(map.begin());
			}
			return any;
		}
	} // namespace

	bool EdgeBuilder::Unit()
	{
		switch (m_phase)
		{
			case LIST_WORLD:
				m_world = BSPData::ModelBrushes(0);
				break;
			case WORLD:
				if (m_next < (int)m_world.size())
				{
					int brush = m_world[m_next++];
					if (BSPData::BrushContents(brush) & MASK_PLAYERSOLID)
					{
						AddBrush(brush, nullptr);
					}
					return true;
				}
				break;
			case LIST_BRUSH_ENTITIES:
				m_ents = BrushEntities();
				break;
			case BRUSH_ENTITIES:
				if (EntityPart() || NextEntity([this](ICollideable *c) { StartEntity(c); }))
				{
					return true;
				}
				break;
			case DISPLACEMENTS:
				// All its back edges before its wall ends'.
				if (m_edge < m_last)
				{
					for (int n = 0; n < kPart && m_edge < m_last; ++n)
					{
						WallEdge e = m_edges[m_edge++];
						if (m_backs)
						{
							AddDispBack(e);
						}
						else
						{
							AddDispWallEnds(e);
						}
					}
					if (m_edge == m_last && m_backs)
					{
						m_backs = false;
						m_edge = m_first;
					}
					return true;
				}
				if (BSPDisp::EngineReady() && m_next < BSPDisp::EngineCount())
				{
					m_first = m_edge = m_edges.size();
					AddDisplacement(m_next++);
					m_last = m_edges.size();
					m_backs = true;
					return true;
				}
				break;
			case STATIC_PROPS:
				if (!m_mesh.normal.empty() && MeshPart(BSPProps::RtProp(m_next - 1)))
				{
					return true;
				}
				if (m_next < BSPProps::RtCount())
				{
					ICollideable *c = BSPProps::RtProp(m_next++);
					if (c && BSPCollideable::Solid(c))
					{
						StartMesh(c);
					}
					return true;
				}
				break;
			case LIST_DYNAMIC_PROPS:
				m_ents = SolidEntities({"prop_dynamic", "prop_dynamic_override"});
				break;
			case DYNAMIC_PROPS:
				if ((!m_mesh.normal.empty() && MeshPart(SMHost::RefCollideable(m_ents[m_next - 1])))
					|| NextEntity([this](ICollideable *c) { StartMesh(c); }))
				{
					return true;
				}
				break;
			case INDEX:
				// A batch a unit: a big map has a hundred thousand edges.
				if (m_next < (int)m_edges.size())
				{
					for (int end = (std::min)((int)m_edges.size(), m_next + 256); m_next < end; ++m_next)
					{
						int i = m_next;
						const WallEdge &e = m_edges[i];
						m_onPlane[PlaneKey(e)].push_back(i);
						m_nearBy[NearKey(e.z, e.fn[0], e.fn[1])].push_back(i);
						if (e.Is(EK_TOP) && !e.Is(EK_FLOOR))
						{
							m_topEnds[EndKey(e.a, e.z)].push_back(i);
							m_topEnds[EndKey(e.c, e.z)].push_back(i);
						}
					}
					return true;
				}
				break;
			case SAMPLE:
				if (!m_spans.empty())
				{
					SampleAt(m_spans.back(), m_sample);
					if (++m_sample == m_spans.back().samples)
					{
						m_spans.pop_back();
						m_sample = 0;
					}
					return true;
				}
				if (m_next < (int)m_edges.size())
				{
					StartSampling(m_next++);
					return true;
				}
				break;
			case FREE:
				// Freeing a big map's at once takes 50 ms.
				if (FreeSome(m_wallFaces) || FreeSome(m_onPlane) || FreeSome(m_nearBy) || FreeSome(m_topEnds))
				{
					return true;
				}
				if (!m_edges.empty())
				{
					m_edges.resize(m_edges.size() - (std::min)(m_edges.size(), (size_t)4096));
					return true;
				}
				break;
			case END_POINTS:
				for (const EdgePoint &end : m_ends)
				{
					m_points.Add(end);
				}
				break;
			case DONE:
				return false;
		}
		++m_phase;
		m_next = 0;
		return m_phase != DONE;
	}

	namespace
	{
		// Without the engine's trace or tables a spacing gets no points.
		void StartBuild(float spacing)
		{
			IEngineTrace *et = EngineIfaces::EngineTrace();
			if (et && BSPData::Ready())
			{
				s_build = std::make_unique<EdgeBuilder>(et, spacing);
			}
			else
			{
				s_edgePoints[spacing];
			}
		}

		void StartWaiting()
		{
			while (!s_build && !s_waiting.empty())
			{
				float spacing = s_waiting.front();
				s_waiting.erase(s_waiting.begin());
				if (!s_edgePoints.count(spacing))
				{
					StartBuild(spacing);
				}
			}
		}
	} // namespace

	void EdgePoints::Add(const EdgePoint &point)
	{
		if (m_count % kChunk == 0)
		{
			m_chunks.emplace_back(new EdgePoint[kChunk]);
		}
		m_chunks.back()[m_count % kChunk] = point;
		++m_count;
		m_crc.Add(&point, sizeof(point));
	}

	const EdgePoints *WallEdgePoints(float spacing)
	{
		auto it = s_edgePoints.find(spacing);
		if (it != s_edgePoints.end())
		{
			return &it->second;
		}
		if (!s_build)
		{
			StartBuild(spacing);
		}
		else if (s_build->Spacing() != spacing && std::find(s_waiting.begin(), s_waiting.end(), spacing) == s_waiting.end())
		{
			s_waiting.push_back(spacing);
		}
		it = s_edgePoints.find(spacing);
		return it != s_edgePoints.end() ? &it->second : nullptr;
	}

	bool EdgeBuildStep(std::chrono::steady_clock::time_point until)
	{
		while (s_build)
		{
			if (!s_build->Unit())
			{
				s_edgePoints[s_build->Spacing()] = s_build->TakePoints();
				s_build.reset();
				StartWaiting();
			}
			if (std::chrono::steady_clock::now() >= until)
			{
				break;
			}
		}
		return EdgeBuilding();
	}

	bool EdgeBuilding()
	{
		return s_build != nullptr;
	}

	void ClearEdges()
	{
		s_edgePoints.clear();
		s_waiting.clear();
		s_build.reset();
	}
} // namespace BSPSeam
