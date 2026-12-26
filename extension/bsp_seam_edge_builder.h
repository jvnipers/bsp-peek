#ifndef _INCLUDE_BSPPEEK_BSP_SEAM_EDGE_BUILDER_H_
#define _INCLUDE_BSPPEEK_BSP_SEAM_EDGE_BUILDER_H_

#include "bsp_seam_edges.h"
#include "bsp_seam_move.h"

#include "mathlib/mathlib.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <deque>
#include <initializer_list>
#include <map>
#include <tuple>
#include <utility>
#include <vector>

// The wall edge build: bsp_seam_edge_brushes.cpp and bsp_seam_edge_meshes.cpp add edges, bsp_seam_edges.cpp samples them.
namespace BSPSeam
{
	// A wall face's normal z and a row's or prop side's slope, at most.
	constexpr float kWallZ = 0.3f;
	constexpr float kMaxSlope = 0.3f;

	inline bool IsWall(float normalZ)
	{
		return std::fabs(normalZ) <= kWallZ;
	}

	inline bool IsRamp(float normalZ)
	{
		return normalZ > kWallZ && normalZ < kFloorZ;
	}

	enum EdgeKind : unsigned
	{
		EK_TOP = 1,
		EK_PROP = 2, // a prop's top edge; a wall top kept only under a displacement, prop or entity (a prop under the world never hovers)
		EK_RAMP = 4,
		EK_FLOOR = 8, // a displacement floor side or wall top end, a ledge for pixelwalks only
		// The face under the top edge reaches out past it by more than float noise,
		// leaning back too little for lean (a displacement sheet whose top vbsp welded onto the wall above).
		EK_OUT_BELOW = 16,
		EK_ROW = 32,       // a row inside a displacement or prop wall
		EK_SHEET_END = 64, // a displacement row's end at the sheet's border, facing along the row: a hull meets the sheet edge-on
	};

	struct WallEdge
	{
		float a[2], c[2], z, fn[2];
		float lean;    // the face normal's z over its flat length, how far the face moves in per unit up
		unsigned kind; // EK_*
		float slope;   // how much a row's height changes per unit from a (z is its height at a)
		bool shrunk;   // moved down or up with a vphysics brush entity's collision model (SettleEdge)

		bool Is(unsigned kinds) const
		{
			return (kind & kinds) != 0;
		}
	};

	struct EdgeLine
	{
		float span;
		float dir[2]; // from a

		explicit EdgeLine(const WallEdge &e)
			: span(std::sqrt((e.c[0] - e.a[0]) * (e.c[0] - e.a[0]) + (e.c[1] - e.a[1]) * (e.c[1] - e.a[1]))),
			  dir {(e.c[0] - e.a[0]) / span, (e.c[1] - e.a[1]) / span}
		{
		}
	};

	// Not a vector, which copies a big map's 300k on growing.
	using Edges = std::deque<WallEdge>;

	// Four float steps at the largest coordinate, at least 1e-4: vertices' float noise.
	inline float FloatNoise(float extent)
	{
		return (std::max)(1e-4f, 4.0f * (std::nextafter(extent, 2.0f * extent + 1.0f) - extent));
	}

	// A plane's key: flat normal to 1/1000, distance to 1/64u.
	inline std::tuple<int, int, int> FaceKey(const float fn[2], float d)
	{
		return std::make_tuple((int)std::lround(fn[0] * 1000.0f), (int)std::lround(fn[1] * 1000.0f), (int)std::lround(d * 64.0f));
	}

	// A wall face, for cutting the edges of other faces on its plane where it crosses their height.
	// fn, d: its flat normal and its plane's distance at z 0.
	struct WallFace
	{
		float zMin, zMax;
		float fn[2], d;
		std::vector<Vector> w;
	};

	// The plane's distance at z 0.
	inline float FaceDist(const float fn[2], float lean, float x, float y, float z)
	{
		return fn[0] * x + fn[1] * y + lean * z;
	}

	// A displacement's wall tops or rows by corner: the other ends of those meeting there.
	using RowEnds = std::map<std::array<float, 3>, std::vector<std::array<float, 3>>>;
	// A row corner's face: flat normal, lean.
	using RowFaces = std::map<std::array<float, 3>, std::array<float, 3>>;

	// Edges or brushes a unit works through at once.
	constexpr int kPart = 16;

	// References to the world's entities of these classes that block movement.
	std::vector<int32_t> SolidEntities(std::initializer_list<const char *> classes);
	// Brush entities that stay put, or stay put until used, broken or touched.
	std::vector<int32_t> BrushEntities();

	class EdgeBuilder
	{
	public:
		EdgeBuilder(IEngineTrace *et, float spacing) : m_et(et), m_spacing(spacing) {}

		float Spacing() const
		{
			return m_spacing;
		}

		// A small part of a phase; false when the build is done.
		bool Unit();

		EdgePoints TakePoints()
		{
			return std::move(m_points);
		}

	private:
		enum Phase
		{
			LIST_WORLD,
			WORLD,
			LIST_BRUSH_ENTITIES,
			BRUSH_ENTITIES,
			DISPLACEMENTS,
			STATIC_PROPS,
			LIST_DYNAMIC_PROPS,
			DYNAMIC_PROPS,
			INDEX,
			SAMPLE,
			FREE,
			END_POINTS,
			DONE,
		};

		// s0 to s1 units along an edge from a.
		// ownAbove: a bottom edge at this height covers the stretch (set for a prop's).
		// hair: the edge stands out past that bottom edge by more than float noise and under 1/64u (a ledge).
		struct Span
		{
			float s0, s1;
			int samples;
			bool ownAbove, hair;
		};

		struct Mesh
		{
			std::vector<float> tris; // 9 a triangle
			std::vector<Vector> normal;
			std::vector<std::pair<std::array<int, 6>, size_t>> sides; // triangle sides by their corners, sorted
			size_t next = 0;
		};

		void AddEdge(const float a[2], const float c[2], float z, const float fn[2], float lean, unsigned kind, float slope = 0.0f);
		void AddBrush(int b, const matrix3x4_t *xf);
		void StartEntity(ICollideable *c);
		bool EntityPart();
		template<typename F>
		bool NextEntity(F &&edges);
		void AddDisplacement(int d);
		void AddRowEnds(const RowEnds &rows, const RowFaces *faces);
		void AddDispBack(const WallEdge &e);
		void AddDispWallEnds(const WallEdge &e);
		void StartMesh(ICollideable *c);
		bool MeshPart(ICollideable *c);
		void AddMeshTriangle(ICollideable *c, size_t t);
		int EndsAt(int i) const;
		void StartSampling(int i);
		std::vector<int> FacesAt(const WallEdge &e) const;
		void CutAtCrossings(const WallEdge &e, const EdgeLine &line, std::vector<float> &cuts) const;
		int PointBits(const WallEdge &e, const float p[3], float ez, float past, bool ownAbove, bool hair, int &endBits) const;
		void SampleAt(const Span &span, int k);

		IEngineTrace *m_et;
		float m_spacing;
		int m_phase = LIST_WORLD;
		int m_next = 0; // the phase's next item
		std::vector<int> m_world;
		// The entities of the running entity phase, by reference: one removed between frames is skipped.
		std::vector<int32_t> m_ents;
		// What's left of the last entity's brushes, then of the edges the last entity or displacement added.
		std::vector<int> m_brushes;
		size_t m_first = 0, m_edge = 0, m_last = 0;
		bool m_backs = false;
		Mesh m_mesh;
		// The edge being sampled: its spans left, taken from the back, and the next point of the last one.
		std::vector<Span> m_spans;
		int m_sampled = 0, m_sample = 0;
		int m_sampledEnds = 0; // END points may go at a (bit 0) and c (bit 1)
		Edges m_edges;
		std::map<std::tuple<int, int, int>, std::vector<WallFace>> m_wallFaces;
		std::map<std::tuple<int, int, int>, std::vector<int>> m_onPlane;
		// Faces meeting at an edge with normals a little apart can be far apart in distance: an unshrunk edge's by height and normal.
		std::map<std::array<int, 3>, std::vector<int>> m_nearBy;
		// Top edge ends by corner, 1/16u: where another top edge on the same line goes on, the top doesn't end.
		std::map<std::array<int, 3>, std::vector<int>> m_topEnds;
		EdgePoints m_points;
		// End points, after every edge's cells: in among them they'd split neighbouring cells of one edge.
		std::vector<EdgePoint> m_ends;
	};
} // namespace BSPSeam

#endif
