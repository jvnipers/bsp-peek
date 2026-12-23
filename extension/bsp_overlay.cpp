#include "bsp_overlay.h"
#include "bsp_lumps.h"
#include "engine_ifaces.h"
#include "bsp_seam.h"
#include "bsp_util.h"

#include "tier1/checksum_crc.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <list>
#include <map>
#include <memory>
#include <string>
#include <system_error>
#include <vector>

#ifdef _WIN32
#include <process.h>
#define getpid _getpid
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace BSPOverlay
{
	namespace
	{
		constexpr int kFloats = BSPSeam::EDGE_POINT_FLOATS;
		constexpr float kSlide = 16.0f; // half a hull: how far a point is tested toward its neighbour at a side wall
		constexpr uint32_t kFormat = 1;
		constexpr int kAllKinds = KIND_PIXELSURF | KIND_HEADSEAM | KIND_TEXTUREBUG | KIND_PIXELWALK | KIND_PIXELWALK_EXACT | KIND_PIXELSURF_WALK_IN;

		// BSPSeam's points for a spacing, which stay until map end.
		struct Points
		{
			const std::vector<float> *rows = nullptr;
			uint32_t crc = 0;

			int Count() const
			{
				return (int)(rows->size() / kFloats);
			}

			const float *Row(int i) const
			{
				return &(*rows)[(size_t)i * kFloats];
			}
		};

		// The kinds of mask caught at point row moved shift units along its edge.
		// Pixelsurf needs the wall to go on past the edge, something holding a hull over it against the wall, or the wall rising into it as a ramp;
		// head seam and texturebug come from bottom edges and from top edges a face goes on flush above (a seam the lower face's edge stands for).
		struct PointTest
		{
			int kinds = 0;

			void Start(const float *atRow, float shift, int kindMask, const float *values)
			{
				row = atRow;
				mask = kindMask;
				v = values;
				kinds = 0;
				stage = PIXELWALK;
				search.reset();
				const float at[3] = {row[0] - row[4] * shift, row[1] + row[3] * shift, row[2]}, normal[3] = {row[3], row[4], 0.0f};
				std::copy(at, at + 3, wall);
				std::copy(normal, normal + 3, flat);
			}

			// False once done.
			bool Step()
			{
				int bits = (int)std::floor(row[6]);
				switch (stage)
				{
					case PIXELWALK:
						// A covered top edge's end: only the exact-position pixelwalk; its stretch runs 1u along the edge from it.
						if (bits & BSPSeam::EDGE_END)
						{
							const float along[2] = {row[9] - row[7], row[10] - row[8]};
							float info[4];
							if ((mask & KIND_PIXELWALK_EXACT) && BSPSeam::PixelwalkEnd(wall, flat, along, row[2], info) > 0)
							{
								kinds |= KIND_PIXELWALK_EXACT;
							}
							return false;
						}
						stage = PIXELSURF;
						if ((mask & (KIND_PIXELWALK | KIND_PIXELWALK_EXACT)) && (bits & (BSPSeam::EDGE_TOP | BSPSeam::EDGE_ROW)))
						{
							float pw[4];
							int f = BSPSeam::PixelwalkCatch(wall, flat, row[2], pw);
							if (f > 0)
							{
								kinds |= (f & BSPSeam::CATCH_EXACT) ? KIND_PIXELWALK_EXACT : KIND_PIXELWALK;
							}
						}
						return true;
					case PIXELSURF:
						if (!(mask & (KIND_PIXELSURF | KIND_PIXELSURF_WALK_IN))
							|| !(bits & (BSPSeam::EDGE_CONTINUES | BSPSeam::EDGE_RESUMES | BSPSeam::EDGE_RAMP)))
						{
							stage = HEADSEAM;
						}
						else if (int f; !Searching(false, f))
						{
							kinds |= f <= 0 ? 0 : (f & BSPSeam::CATCH_WALK_IN) ? KIND_PIXELSURF_WALK_IN : KIND_PIXELSURF;
							stage = HEADSEAM;
						}
						return true;
					case HEADSEAM:
						if ((bits & BSPSeam::EDGE_TOP) && !(bits & BSPSeam::EDGE_CONTINUES))
						{
							break;
						}
						if (!(mask & KIND_HEADSEAM))
						{
							stage = TEXTUREBUG;
						}
						else if (int f; !Searching(true, f))
						{
							kinds |= f > 0 ? KIND_HEADSEAM : 0;
							stage = TEXTUREBUG;
						}
						return true;
					case TEXTUREBUG:
					{
						float info[2];
						if ((mask & KIND_TEXTUREBUG) && BSPSeam::TexturebugCatch(wall, flat, row[2], v[0], v[1], v[3], info) > 0)
						{
							kinds |= KIND_TEXTUREBUG;
						}
						break;
					}
				}
				kinds &= mask;
				return false;
			}

		private:
			enum
			{
				PIXELWALK,
				PIXELSURF,
				HEADSEAM,
				TEXTUREBUG,
			};

			bool Searching(bool head, int &result)
			{
				if (!search)
				{
					search = std::make_unique<BSPSeam::CatchSearch>(wall, flat, row[2], v[0], v[1], v[2], v[3], head, v[4] != 0.0f);
				}
				if (search->Step())
				{
					return true;
				}
				float speed[2], start[6];
				result = search->Result(speed, start);
				search.reset();
				return false;
			}

			const float *row = nullptr, *v = nullptr;
			float wall[3], flat[3];
			int mask = 0, stage = PIXELWALK;
			std::unique_ptr<BSPSeam::CatchSearch> search;
		};

		struct Current
		{
			int point = -1; // -1 none
			int turn = -1;  // -1 its own test, else NextSlide's
			PointTest test;
			int other = -1, pointKinds = 0, otherKinds = 0;
			int miss = 0, wanted = 0, got = 0;
			float dir = 0.0f, slide = 0.0f;
		};

		struct Pass
		{
			float values[kValues];
			float spacing;
			std::vector<int> kinds; // -1 untested
			std::vector<int> order;
			size_t next = 0;
			Current current;
			bool saved = false;

			bool Done() const
			{
				return Left() == 0;
			}

			int Left() const
			{
				return (int)(order.size() - next) + (current.point >= 0);
			}
		};

		struct QueueEntry
		{
			float values[kValues];
			float spacing;
			bool done; // on this map: loaded or finished
		};

		bool g_mapReady = false;
		// g_map: the name in file names (no slashes).
		std::string g_mapName, g_map, g_cacheDir;
		uint32_t g_bspKey = 0, g_buildKey = 0;
		// The map's key, worked out on the first save or load: it reads the BSP file, which a map no plugin tests needn't.
		bool g_keyTried = false, g_cacheOk = false;
		// Each warning once per process: they'd repeat every map.
		bool g_warnedSave = false, g_warnedKey = false;

		// This map's points per spacing and passes per (values, spacing); g_active is the one the natives step and read.
		std::map<float, Points> g_points;
		std::list<Pass> g_passes;
		Pass *g_active = nullptr;
		std::vector<QueueEntry> g_queue;

		struct Crc
		{
			CRC32_t c;

			Crc()
			{
				CRC32_Init(&c);
			}

			void Add(const void *p, size_t n)
			{
				CRC32_ProcessBuffer(&c, p, (int)n);
			}

			uint32_t Done()
			{
				CRC32_t r = c;
				CRC32_Final(&r);
				return (uint32_t)r;
			}
		};

		bool SameValues(const float a[kValues], const float b[kValues])
		{
			return std::equal(a, a + kValues, b);
		}

		Pass *FindPass(const float values[kValues], float spacing)
		{
			for (Pass &p : g_passes)
			{
				if (p.spacing == spacing && SameValues(p.values, values))
				{
					return &p;
				}
			}
			return nullptr;
		}

		const Points &PointsOf(const Pass &p)
		{
			return g_points.at(p.spacing);
		}

		// The same edge's next stretch from point i in direction step (a stretch has a point per height it's tested at), -1 if none.
		int NextStretch(const Points &pts, int i, int step)
		{
			const float *ri = pts.Row(i);
			for (int j = i + step; j >= 0 && j < pts.Count() && pts.Row(j)[5] == ri[5]; j += step)
			{
				const float *rj = pts.Row(j);
				if (!std::equal(rj + 7, rj + 11, ri + 7))
				{
					return j;
				}
			}
			return -1;
		}

		bool StartSlide(Current &c, const Pass &p, const Points &pts, int miss, int other, int kinds)
		{
			if (!kinds)
			{
				return false;
			}
			const float *a = pts.Row(miss), *b = pts.Row(other);
			// A side wall at the edge: just above it where the hull stands over the edge (pixelsurf, pixelwalk), just under it for the rest.
			int px = kinds & (KIND_PIXELSURF | KIND_PIXELSURF_WALK_IN | KIND_PIXELWALK | KIND_PIXELWALK_EXACT), rest = kinds & ~px;
			const float flat[3] = {a[3], a[4], 0.0f};
			kinds = 0;
			if (px && BSPSeam::SideWallAt(a, flat, a[2] + 0.04f))
			{
				kinds |= px;
			}
			if (rest && BSPSeam::SideWallAt(a, flat, a[2] - 1.04f))
			{
				kinds |= rest;
			}
			if (!kinds)
			{
				return false;
			}
			c.dir = (b[0] - a[0]) * -a[4] + (b[1] - a[1]) * a[3] > 0.0f ? 1.0f : -1.0f;
			c.miss = miss;
			c.slide = kSlide * 0.5f;
			c.wanted = kinds;
			c.got = 0;
			c.test.Start(a, c.dir * c.slide, kinds, p.values);
			return true;
		}

		// Where the face goes on behind a side wall, a hull against a point can be inside that wall and miss what its neighbour catches.
		// Moved up to kSlide toward the neighbour it still covers the point: so a beam reaches the side wall.
		bool NextSlide(Pass &p, const Points &pts)
		{
			Current &c = p.current;
			while (++c.turn < 4)
			{
				if (c.turn % 2 == 0)
				{
					c.other = NextStretch(pts, c.point, c.turn ? 1 : -1);
					// An edge's end point stands alone.
					if (c.other >= 0 && (((int)std::floor(pts.Row(c.point)[6]) | (int)std::floor(pts.Row(c.other)[6])) & BSPSeam::EDGE_END))
					{
						c.other = -1;
					}
					c.pointKinds = p.kinds[c.point];
					c.otherKinds = c.other >= 0 ? p.kinds[c.other] : -1;
				}
				if (c.otherKinds < 0)
				{
					continue;
				}
				if (c.turn % 2 == 0 ? StartSlide(c, p, pts, c.other, c.point, c.pointKinds & ~c.otherKinds)
									: StartSlide(c, p, pts, c.point, c.other, c.otherKinds & ~c.pointKinds))
				{
					return true;
				}
			}
			return false;
		}

		// Not a whole point: one can take 50 ms.
		void RunSome(Pass &p)
		{
			const Points &pts = PointsOf(p);
			Current &c = p.current;
			if (c.point < 0)
			{
				c.point = p.order[p.next++];
				c.turn = -1;
				c.test.Start(pts.Row(c.point), 0.0f, -1, p.values);
			}
			if (c.test.Step())
			{
				return;
			}
			if (c.turn < 0)
			{
				p.kinds[c.point] = c.test.kinds;
			}
			else
			{
				c.got |= c.test.kinds;
				c.slide += kSlide * 0.5f;
				if (c.slide <= kSlide && (c.wanted & ~c.got))
				{
					c.test.Start(pts.Row(c.miss), c.dir * c.slide, c.wanted & ~c.got, p.values);
					return;
				}
				p.kinds[c.miss] |= c.got;
			}
			if (!NextSlide(p, pts))
			{
				c.point = -1;
			}
		}

		const Points *EnsurePoints(float spacing)
		{
			auto it = g_points.find(spacing);
			if (it != g_points.end())
			{
				return &it->second;
			}
			const std::vector<float> *rows = BSPSeam::WallEdgePoints(spacing);
			if (!rows)
			{
				return nullptr;
			}
			Points &pts = g_points[spacing];
			pts.rows = rows;
			Crc crc;
			crc.Add(rows->data(), rows->size() * sizeof(float));
			pts.crc = crc.Done();
			return &pts;
		}

		// Untested points nearest origin first (null: in point order).
		void Order(Pass &p, const float *origin)
		{
			const Points &pts = PointsOf(p);
			std::vector<std::pair<float, int>> left;
			for (int i = 0; i < pts.Count(); ++i)
			{
				if (p.kinds[i] != -1 || i == p.current.point)
				{
					continue;
				}
				float d = 0.0f;
				if (origin)
				{
					const float *r = pts.Row(i);
					d = (r[0] - origin[0]) * (r[0] - origin[0]) + (r[1] - origin[1]) * (r[1] - origin[1]) + (r[2] - origin[2]) * (r[2] - origin[2]);
				}
				left.push_back({d, i});
			}
			std::stable_sort(left.begin(), left.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
			p.order.clear();
			for (const auto &l : left)
			{
				p.order.push_back(l.second);
			}
			p.next = 0;
		}

		bool CacheOk();

		// <cacheDir>/<map>/: one file per BSP version, extension build and pass.
		std::string MapDir()
		{
			return g_cacheDir + "/" + g_map;
		}

		// <BSP key>_<build key>_: the start of every current file's name in MapDir.
		std::string CurrentPrefix()
		{
			char prefix[32];
			snprintf(prefix, sizeof(prefix), "%08x_%08x_", g_bspKey, g_buildKey);
			return prefix;
		}

		std::string CachePath(const Pass &p)
		{
			Crc key;
			key.Add(&kFormat, sizeof(kFormat));
			key.Add(&p.spacing, sizeof(p.spacing));
			key.Add(p.values, sizeof(p.values));
			char name[16];
			snprintf(name, sizeof(name), "%08x.bin", key.Done());
			return MapDir() + "/" + CurrentPrefix() + name;
		}

		bool IsHex8(const std::string &s, size_t at)
		{
			return at + 8 <= s.size() && std::all_of(s.begin() + at, s.begin() + at + 8, [](char c) { return std::isxdigit((unsigned char)c); });
		}

		// Unused for this long, another BSP version's or extension build's file is stale.
		// Servers on other builds can share the folder: a load marks a file used.
		constexpr auto kStaleAfter = std::chrono::hours(24 * 30);

		bool OlderThan(const fs::path &path, fs::file_time_type::duration age)
		{
			std::error_code ec;
			fs::file_time_type t = fs::last_write_time(path, ec);
			return !ec && fs::file_time_type::clock::now() - t > age;
		}

		// Files of this map's other BSP versions and extension builds unused for kStaleAfter:
		// in MapDir, and in the flat <map>_<8 hex>_<8 hex>.bin layout of earlier builds. And crashed saves' temp files.
		void PruneStale()
		{
			std::string current = CurrentPrefix();
			std::vector<fs::path> stale;
			auto scan = [&](const std::string &dir, const char *ext, auto isStale)
			{
				std::error_code ec;
				for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec))
				{
					const fs::path &path = it->path();
					std::string name = path.filename().string();
					if (it->is_regular_file(ec) && path.extension() == ext && isStale(path, name))
					{
						stale.push_back(path);
					}
				}
			};
			scan(MapDir(), ".bin", [&](const fs::path &path, const std::string &name)
				 { return name.compare(0, current.size(), current) != 0 && OlderThan(path, kStaleAfter); });
			// A crashed save's. Another server sharing the folder may be writing a younger one.
			scan(MapDir(), ".tmp", [](const fs::path &path, const std::string &) { return OlderThan(path, std::chrono::hours(1)); });
			scan(g_cacheDir, ".bin",
				 [&](const fs::path &path, const std::string &name)
				 {
					 size_t stem = name.size() - 4; // <map>_XXXXXXXX_XXXXXXXX
					 return stem == g_map.size() + 18 && name.compare(0, g_map.size(), g_map) == 0 && name[g_map.size()] == '_'
							&& IsHex8(name, g_map.size() + 1) && name[g_map.size() + 9] == '_' && IsHex8(name, g_map.size() + 10)
							&& OlderThan(path, kStaleAfter);
				 });
			for (const fs::path &path : stale)
			{
				std::error_code ec;
				fs::remove(path, ec);
			}
		}

		// "BSPO", format, BSP key, build key, spacing, values, point count, points' CRC; a kind per point follows it.
		std::string Header(const Pass &p)
		{
			const Points &pts = PointsOf(p);
			std::string h("BSPO", 4);
			auto put = [&h](const void *v, size_t n) { h.append(static_cast<const char *>(v), n); };
			uint32_t count = (uint32_t)pts.Count();
			put(&kFormat, 4);
			put(&g_bspKey, 4);
			put(&g_buildKey, 4);
			put(&p.spacing, 4);
			put(p.values, sizeof(p.values));
			put(&count, 4);
			put(&pts.crc, 4);
			return h;
		}

		// A finished pass stays in memory for the map whether or not it could be saved.
		void Save(Pass &p)
		{
			p.saved = true;
			if (!CacheOk())
			{
				return;
			}
			std::error_code ec;
			fs::create_directories(MapDir(), ec);
			std::string path = CachePath(p);
			// Per process: servers sharing the folder don't write into each other's file.
			char pid[32];
			snprintf(pid, sizeof(pid), ".%ld.tmp", (long)getpid());
			std::string tmp = path + pid;
			FILE *f = fopen(tmp.c_str(), "wb");
			bool ok = f != nullptr;
			if (f)
			{
				std::string h = Header(p);
				ok = fwrite(h.data(), 1, h.size(), f) == h.size() && fwrite(p.kinds.data(), sizeof(int), p.kinds.size(), f) == p.kinds.size();
				ok = fclose(f) == 0 && ok;
			}
			if (ok)
			{
				remove(path.c_str());
				ok = rename(tmp.c_str(), path.c_str()) == 0;
			}
			if (ok)
			{
				PruneStale();
			}
			if (!ok)
			{
				remove(tmp.c_str());
				if (!g_warnedSave)
				{
					g_warnedSave = true;
					EngineIfaces::LogError("Seam overlay pass not saved to %s", path.c_str());
				}
			}
		}

		bool Load(Pass &p)
		{
			if (!CacheOk())
			{
				return false;
			}
			std::string path = CachePath(p);
			FILE *f = fopen(path.c_str(), "rb");
			if (!f)
			{
				return false;
			}
			std::string want = Header(p), got(want.size(), '\0');
			std::vector<int> kinds(PointsOf(p).Count());
			bool ok = fread(&got[0], 1, got.size(), f) == got.size() && got == want
					  && fread(kinds.data(), sizeof(int), kinds.size(), f) == kinds.size() && fgetc(f) == EOF;
			fclose(f);
			if (!ok || std::any_of(kinds.begin(), kinds.end(), [](int k) { return k < 0 || (k & ~kAllKinds) != 0; }))
			{
				return false;
			}
			p.kinds = std::move(kinds);
			p.order.clear();
			p.next = 0;
			p.saved = true;
			// Used: PruneStale of a server on another build leaves it.
			std::error_code ec;
			fs::last_write_time(path, fs::file_time_type::clock::now(), ec);
			return true;
		}

		Pass &NewPass(const float values[kValues], float spacing)
		{
			g_passes.emplace_back();
			Pass &p = g_passes.back();
			std::copy(values, values + kValues, p.values);
			p.spacing = spacing;
			p.kinds.assign(g_points.at(spacing).Count(), -1);
			return p;
		}

		// The next bit while hibernating: the active pass, then the queued values not done on this map. False when there is none.
		bool WorkSome()
		{
			if (!g_mapReady)
			{
				return false;
			}
			if (g_active && !g_active->Done())
			{
				RunSome(*g_active);
				if (g_active->Done())
				{
					Save(*g_active);
				}
				return true;
			}
			for (QueueEntry &q : g_queue)
			{
				if (q.done)
				{
					continue;
				}
				const Points *pts = EnsurePoints(q.spacing);
				if (!pts)
				{
					return false; // the edges are still being built
				}
				if (!pts->Count())
				{
					q.done = true;
					continue;
				}
				Pass *p = FindPass(q.values, q.spacing);
				if (!p)
				{
					p = &NewPass(q.values, q.spacing);
					if (!Load(*p))
					{
						Order(*p, nullptr);
					}
				}
				if (p->Done())
				{
					q.done = true;
					continue;
				}
				RunSome(*p);
				if (p->Done())
				{
					Save(*p);
					q.done = true;
				}
				return true;
			}
			return false;
		}

		bool FileCrc(const char *path, uint32_t &out)
		{
			FILE *f = fopen(path, "rb");
			if (!f)
			{
				return false;
			}
			Crc crc;
			std::vector<char> buf(1 << 16);
			size_t n;
			while ((n = fread(buf.data(), 1, buf.size(), f)) > 0)
			{
				crc.Add(buf.data(), n);
			}
			fclose(f);
			out = crc.Done();
			return true;
		}

		// The lump directory, the size and the entity lump: a recompile moves lumps, an entity edit changes the entity lump.
		bool BspKey(uint32_t &out)
		{
			const BSPFile::Header *header = BSPLumps::Header();
			int64_t size = BSPLumps::FileSize();
			if (!header || size < 0)
			{
				return false;
			}
			const std::string &ents = BSPLumps::EntityRaw();
			Crc crc;
			crc.Add(header->raw, sizeof(header->raw));
			crc.Add(&size, sizeof(size));
			crc.Add(ents.data(), ents.size());
			out = crc.Done();
			return true;
		}

		bool CacheOk()
		{
			if (!g_keyTried)
			{
				g_keyTried = true;
				g_cacheOk = g_buildKey != 0 && BSPLumps::IsLoaded(g_mapName.c_str()) && BspKey(g_bspKey);
				if (!g_cacheOk && !g_warnedKey)
				{
					g_warnedKey = true;
					EngineIfaces::LogError("Seam overlay passes of %s not saved: its BSP lumps didn't load, or no extension build key",
										   g_mapName.c_str());
				}
			}
			return g_cacheOk;
		}
	} // namespace

	int Start(const float values[kValues], float spacing, const float *origin, bool useCache)
	{
		if (!g_mapReady)
		{
			return -1;
		}
		const Points *pts = EnsurePoints(spacing);
		if (!pts)
		{
			return -2;
		}
		if (!pts->Count())
		{
			return -1;
		}
		Pass *p = FindPass(values, spacing);
		if (useCache && !p)
		{
			p = &NewPass(values, spacing);
			if (Load(*p))
			{
				g_active = p;
				return 1;
			}
		}
		else if (!useCache && p)
		{
			p->kinds.assign(p->kinds.size(), -1);
			p->current = Current();
			p->saved = false;
		}
		else if (!p)
		{
			p = &NewPass(values, spacing);
		}
		g_active = p;
		Order(*p, origin);
		if (p->Done())
		{
			if (!p->saved)
			{
				Save(*p);
			}
			return 1;
		}
		return 0;
	}

	int Nearest(const float origin[3])
	{
		if (!g_active)
		{
			return -1;
		}
		Order(*g_active, origin);
		return g_active->Left();
	}

	int Step(float seconds)
	{
		if (!g_active)
		{
			return -1;
		}
		auto until = BSPUtil::Deadline(seconds);
		while (!g_active->Done() && std::chrono::steady_clock::now() < until)
		{
			RunSome(*g_active);
		}
		if (g_active->Done() && !g_active->saved)
		{
			Save(*g_active);
		}
		return g_active->Left();
	}

	const std::vector<int> *Kinds()
	{
		return g_active ? &g_active->kinds : nullptr;
	}

	void Queue(const float values[kValues], float spacing)
	{
		for (const QueueEntry &q : g_queue)
		{
			if (SameValues(q.values, values) && q.spacing == spacing)
			{
				return;
			}
		}
		QueueEntry q {{}, spacing, false};
		std::copy(values, values + kValues, q.values);
		g_queue.push_back(q);
	}

	void OnLoad(const char *extensionPath)
	{
		if (!FileCrc(extensionPath, g_buildKey))
		{
			g_buildKey = 0;
		}
	}

	void Work(std::chrono::steady_clock::time_point until)
	{
		while (std::chrono::steady_clock::now() < until && WorkSome())
		{
		}
	}

	void OnMapStart(const char *mapname, const char *cacheDir)
	{
		g_mapName = g_map = mapname;
		std::replace(g_map.begin(), g_map.end(), '/', '_');
		std::replace(g_map.begin(), g_map.end(), '\\', '_');
		g_cacheDir = cacheDir;
		g_keyTried = g_cacheOk = false;
		g_mapReady = true;
	}

	void OnMapEnd()
	{
		g_mapReady = false;
		g_active = nullptr;
		g_passes.clear();
		g_points.clear();
		g_queue.clear();
	}
} // namespace BSPOverlay
